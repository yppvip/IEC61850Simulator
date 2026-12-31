#include "IedSimSv.hpp"

#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <limits>

namespace iec61850sim::iedsim {

bool SvWaveform::valid() const
{
    if (unit != "A" && unit != "V") return false;
    if (!std::isfinite(unitsPerCode) || unitsPerCode < 1e-9 || unitsPerCode > 1e6 ||
        !std::isfinite(amplitude) || std::abs(amplitude) > 1e12 ||
        !std::isfinite(phaseDegrees) || std::abs(phaseDegrees) > 180 ||
        quality < 0 || quality > 0x1fff || (quality & 3) == 2) return false;
    if (mode == Mode::Fixed) return phaseDegrees == 0;
    return (mode == Mode::Peak || mode == Mode::Rms) && amplitude >= 0;
}

double SvWaveform::peak() const
{
    return mode == Mode::Rms ? amplitude * std::sqrt(2.0) : amplitude;
}

double SvWaveform::at(quint64 sample) const
{
    if (mode == Mode::Fixed) return amplitude;
    constexpr double Pi = 3.14159265358979323846;
    const auto position = sample % SvScheduler::SamplesPerCycle;
    return peak() * std::sin(2 * Pi * position / SvScheduler::SamplesPerCycle + phaseDegrees * Pi / 180);
}

namespace {
using namespace Scl;

bool ReadAddress(const Document& doc, NodeId endpoint, SvLayout& layout)
{
    QMap<QString, QString> parameters;
    int addresses = 0;
    for (auto id = doc.nodes[endpoint].firstChild; id != NoNode; id = doc.nodes[id].nextSibling) {
        const auto& node = doc.nodes[id];
        if (!node.isScl() || node.name != "Address") continue;
        if (++addresses != 1) return false;
        for (auto p = node.firstChild; p != NoNode; p = doc.nodes[p].nextSibling) {
            const auto& child = doc.nodes[p];
            if (!child.isScl() || child.name != "P") continue;
            const auto key = doc.attribute(p, "type");
            if (parameters.contains(key) || child.text.size() > 32) return false;
            parameters.insert(key, child.text.trimmed());
        }
    }
    static const QRegularExpression mac("^01-0[Cc]-[Cc][Dd]-04-00-[0-9a-fA-F]{2}$");
    static const QRegularExpression app("^[4-7][0-9a-fA-F]{3}$");
    static const QRegularExpression vlan("^[0-9a-fA-F]{3}$");
    const auto address = parameters.value("MAC-Address");
    const auto appId = parameters.value("APPID");
    if (!mac.match(address).hasMatch() || !app.match(appId).hasMatch()) return false;
    layout.destination = QByteArray::fromHex(address.toLatin1());
    layout.appId = appId.toUShort(nullptr, 16);
    if (parameters.contains("VLAN-ID") || parameters.contains("VLAN-PRIORITY")) {
        const auto id = parameters.value("VLAN-ID");
        const auto priority = parameters.value("VLAN-PRIORITY");
        if (!vlan.match(id).hasMatch() || priority.size() != 1 || priority[0] < '0' || priority[0] > '7') return false;
        layout.vlan = id.toInt(nullptr, 16);
        layout.priority = priority.toInt();
    }
    return layout.vlan < 4095;
}

bool Profile(const Document& doc, NodeId control, SvLayout& layout)
{
    const auto id = doc.attribute(control, "smvID");
    if (id.isEmpty() || id.size() > 64 || !std::all_of(id.begin(), id.end(), [](QChar c) {
            return c.unicode() >= 32 && c.unicode() <= 126;
        })) return false;
    layout.svId = id.toLatin1();
    bool ok = false;
    layout.confRev = doc.attribute(control, "confRev").toUInt(&ok);
    if (!ok || !layout.confRev || doc.attribute(control, "smpMod") != "SmpPerPeriod" ||
        doc.attribute(control, "smpRate") != QString::number(SvScheduler::SamplesPerCycle) ||
        doc.attribute(control, "nofASDU") != "1" || doc.attribute(control, "multicast") != "true") return false;
    int options = 0;
    for (auto child = doc.nodes[control].firstChild; child != NoNode; child = doc.nodes[child].nextSibling) {
        const auto& node = doc.nodes[child];
        if (!node.isScl() || node.name != "SmvOpts") continue;
        if (++options != 1 || doc.attribute(child, "sampleSynchronized") != "true") return false;
        for (int i = node.firstAttribute; i < node.firstAttribute + node.attributeCount; ++i) {
            const auto& attr = doc.attributes[i];
            if (attr.name != "sampleSynchronized" && attr.value != "false") return false;
        }
    }
    return options == 1;
}

SvPlan CompilePlan(const Model& model, const ControlBlock& block, const QSet<NodeId>& endpoints)
{
    SvPlan p;
    p.key = block.key;
    const auto& snapshot = *model.snapshot;
    const auto& doc = *snapshot.analysis.document;
    const auto* stream = snapshot.tasks.FindStream(block.declaration);
    if (snapshot.mms.profile != MmsProfile::Explicit2007B4 || snapshot.tasks.declarationsLimited ||
        !stream || stream->service != SclVirtualService::Sv || !stream->membersComplete ||
        block.dataSet < 0 || !Profile(doc, block.declaration, p.layout)) {
        p.error = "sv-profile-or-dataset";
        return p;
    }
    const auto& set = model.dataSets[block.dataSet];
    p.dataSet = set.key;
    if (!set.complete || set.declaration != stream->dataSet || set.members.isEmpty() ||
        set.members.size() > 32 || set.members.size() % 2) {
        p.error = "sv-dataset-layout";
        return p;
    }
    if (stream->endpoints.size() != 1 || !endpoints.contains(doc.nodes[stream->endpoints.front()].parent) ||
        !ReadAddress(doc, stream->endpoints.front(), p.layout)) {
        p.error = "sv-endpoint";
        return p;
    }
    QSet<SlotId> used;
    for (int i = 0; i < set.members.size(); i += 2) {
        const auto leaf = [&](const Member& member) -> const Field* {
            if (member.state != LinkState::Resolved || member.fields.size() != 1 ||
                member.arrayIndex >= 0 || !member.component.isEmpty() || member.fc != "MX") return nullptr;
            const auto slot = member.fields.front();
            const auto& field = model.fields[slot];
            if (used.contains(slot) || field.arrayIndex >= 0 || field.cdc != "SAV" ||
                field.key != member.domain + '/' + member.item || field.fc != "MX") return nullptr;
            used.insert(slot);
            return &field;
        };
        const auto* value = leaf(set.members[i]);
        const auto* quality = leaf(set.members[i + 1]);
        if (!value || !quality || value->basicType != "INT32" || value->attributePath != "instMag.i" ||
            quality->basicType != "Quality" || quality->attributePath != "q" ||
            value->key.chopped(QStringLiteral("instMag$i").size()) + "q" != quality->key) {
            p.error = "sv-channel-pair";
            return p;
        }
        p.channels.append(SvChannel{value->key, quality->key, {}});
    }
    p.layout.channels = p.channels.size();
    return p;
}
}

SvScheduler::SvScheduler(Sink sink) : m_sink(std::move(sink)) {}

void SvScheduler::Load(const Model& model, const Scenario& scene)
{
    StopAll();
    m_states.clear();
    m_limited = false;
    QSet<NodeId> endpoints;
    for (const auto& endpoint : model.snapshot->mms.endpoints)
        if (endpoint.accessPoint.target() == model.scope.accessPoint && endpoint.server == model.scope.server)
            endpoints.insert(endpoint.node);
    for (const auto& block : model.blocks) {
        if (block.kind != ControlBlock::Kind::SampledValues) continue;
        if (m_states.size() == 64) { m_limited = true; break; }
        SvStatus state;
        state.plan = CompilePlan(model, block, endpoints);
        const auto settings = scene.sv.value(block.key);
        for (auto& channel : state.plan.channels) channel.waveform = settings.value(channel.key);
        for (auto& other : m_states) {
            const auto& a = other.plan.layout;
            const auto& b = state.plan.layout;
            if (other.plan.key == block.key || (!b.svId.isEmpty() && a.svId == b.svId) ||
                (!b.destination.isEmpty() && a.destination == b.destination && a.appId == b.appId && a.vlan == b.vlan))
                other.plan.error = state.plan.error = "sv-stream-conflict";
        }
        m_states.append(std::move(state));
    }
    if (m_limited) for (auto& state : m_states) state.plan.error = "sv-plan-budget";
}

int SvScheduler::Find(const QString& key) const
{
    for (int i = 0; i < m_states.size(); ++i) if (m_states[i].plan.key == key) return i;
    return -1;
}

QString SvScheduler::Check(const QString& key)
{
    const int index = Find(key);
    if (index < 0) return "sv-key";
    auto& state = m_states[index];
    if (state.active) return "sv-running";
    state.checked = false;
    if (!state.plan.error.isEmpty()) return state.plan.error;
    if (m_streams.size() >= 2) return "sv-active-budget";
    for (const auto& channel : state.plan.channels)
        if (!channel.waveform.valid()) return "sv-channel-unconfigured";
    if (!m_sink || !SvFrame{}.Prepare(state.plan.layout)) return "sv-frame-layout";
    state.generation = ++m_generation;
    state.checked = true;
    state.fault.clear();
    return {};
}

QString SvScheduler::Start(const QString& key, quint64 generation)
{
    const int index = Find(key);
    if (index < 0 || !m_states[index].checked || m_states[index].generation != generation) return "sv-stale-check";
    auto& state = m_states[index];
    state.checked = false;
    if (m_streams.size() >= 2) return "sv-active-budget";
    auto plan = std::move(state.plan);
    state = {};
    state.plan = std::move(plan);
    state.generation = generation;
    state.active = true;
    state.waveformRevision = 1;
    state.codes.resize(state.plan.channels.size());
    m_streams[index].codes.resize(state.plan.channels.size());
    if (!m_streams[index].frame.Prepare(state.plan.layout)) return Fault(index, "sv-frame-layout");
    return Sample(index, 0);
}

QString SvScheduler::Queue(const QString& key, quint64 generation, const SvSettings& settings)
{
    const int index = Find(key);
    if (index < 0 || !m_states[index].active || m_states[index].generation != generation) return "sv-stale-run";
    auto& state = m_states[index];
    if (settings.size() != state.plan.channels.size()) return "sv-channel-count";
    QVector<SvWaveform> next;
    for (const auto& channel : state.plan.channels) {
        const auto wave = settings.value(channel.key);
        if (!wave.valid() || wave.unit != channel.waveform.unit || wave.unitsPerCode != channel.waveform.unitsPerCode)
            return "sv-restart-required";
        next.append(wave);
    }
    m_streams[index].pending = std::move(next);
    state.pending = true;
    return {};
}

bool SvScheduler::Stop(const QString& key, quint64 generation)
{
    const int index = Find(key);
    if (index < 0 || m_states[index].generation != generation || (!m_states[index].active && !m_states[index].checked)) return false;
    auto& state = m_states[index];
    state.active = state.checked = state.pending = false;
    m_streams.remove(index);
    return true;
}

void SvScheduler::StopAll()
{
    for (auto& state : m_states) state.active = state.checked = state.pending = false;
    m_streams.clear();
}

QString SvScheduler::Fault(int index, const QString& error)
{
    auto& state = m_states[index];
    state.fault = error;
    ++state.failures;
    Stop(state.plan.key, state.generation);
    return error;
}

QString SvScheduler::Sample(int index, qint64 nowNs)
{
    auto& state = m_states[index];
    auto& stream = m_streams[index];
    if (nowNs < 0 || nowNs < stream.lastNs) return Fault(index, "sv-clock-regression");
    stream.lastNs = nowNs;
    const auto sample = quint64(nowNs / PeriodNs);
    const auto next = state.frames ? state.sampleIndex + 1 : 0;
    if (sample < next) return {};
    const auto delay = nowNs - qint64(next) * PeriodNs;
    if (delay) ++state.late;
    state.maxLateNs = std::max(state.maxLateNs, delay);
    state.missed += sample - next;
    stream.consecutiveSkips = sample > next ? stream.consecutiveSkips + 1 : 0;
    if (stream.consecutiveSkips >= 3) return Fault(index, "sv-overload");
    if (state.pending) {
        for (int i = 0; i < state.plan.channels.size(); ++i)
            state.plan.channels[i].waveform = stream.pending[i];
        state.pending = false;
        ++state.waveformRevision;
    }
    for (int i = 0; i < state.plan.channels.size(); ++i) {
        const auto& wave = state.plan.channels[i].waveform;
        const double code = std::round(wave.at(sample) / wave.unitsPerCode);
        const auto bounded = std::clamp(code, double(INT32_MIN), double(INT32_MAX));
        auto quality = quint32(wave.quality);
        if (bounded != code) {
            ++state.saturated;
            quality = (quality & ~3u) | 0x05u; // invalid + overflow
        }
        stream.codes[i] = {qint32(bounded), quality};
    }
    if (!stream.frame.Encode(quint16(sample % SamplesPerSecond), stream.codes) || !m_sink(stream.frame.bytes()))
        return Fault(index, "sv-memory-failure");
    state.sampleIndex = sample;
    state.codes.swap(stream.codes);
    state.latest = stream.frame.bytes();
    ++state.frames;
    return {};
}

QString SvScheduler::Tick(const QString& key, quint64 generation, qint64 nowNs)
{
    const int index = Find(key);
    if (index < 0 || !m_states[index].active || m_states[index].generation != generation) return "sv-stale-run";
    return Sample(index, nowNs);
}

QString SvScheduler::Advance(const QString& key, quint64 generation, int count, Scl::TaskControl* task)
{
    const int index = Find(key);
    if (index < 0 || !m_states[index].active || m_states[index].generation != generation) return "sv-stale-run";
    if (count < 1 || count > SamplesPerSecond) return "sv-step-budget";
    for (int i = 0; i < count; ++i) {
        if (task && task->cancelled.load()) return "cancelled";
        if (m_states[index].sampleIndex >= quint64(INT64_MAX / PeriodNs)) return Fault(index, "sv-clock-limit");
        const auto error = Sample(index, qint64(m_states[index].sampleIndex + 1) * PeriodNs);
        if (!error.isEmpty()) return error;
    }
    return {};
}

} // namespace iec61850sim::iedsim
