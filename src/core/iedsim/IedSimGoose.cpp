#include "IedSimGoose.hpp"

#include <QRegularExpression>
#include <algorithm>

namespace iec61850sim::iedsim {
namespace {
using namespace Scl;

bool Text(const QString& value)
{
    return !value.isEmpty() && value.size() <= 129 &&
        std::all_of(value.cbegin(), value.cend(), [](QChar c) { return c.unicode() >= 32 && c.unicode() <= 126; });
}

bool Address(const Document& doc, NodeId endpoint, GoosePlan& plan)
{
    QMap<QString, QString> parameters;
    int addresses = 0;
    for (auto id = doc.nodes[endpoint].firstChild; id != NoNode; id = doc.nodes[id].nextSibling) {
        const auto& node = doc.nodes[id];
        if (!node.isScl()) continue;
        if (node.name == "Address") {
            if (++addresses != 1) return false;
            for (auto p = node.firstChild; p != NoNode; p = doc.nodes[p].nextSibling) {
                const auto& child = doc.nodes[p];
                if (!child.isScl() || child.name != "P") continue;
                const auto name = doc.attribute(p, "type");
                if (parameters.contains(name) || child.text.size() > 32) return false;
                parameters.insert(name, child.text.trimmed());
            }
        } else if (node.name == "MinTime" || node.name == "MaxTime") {
            auto& period = node.name == "MinTime" ? plan.minMs : plan.maxMs;
            const auto unit = doc.attribute(id, "unit");
            const auto multiplier = doc.attribute(id, "multiplier");
            if (period || (!unit.isEmpty() && unit != "s") || (!multiplier.isEmpty() && multiplier != "m")) return false;
            bool ok = false;
            period = node.text.trimmed().toInt(&ok);
            if (!ok || period < 10 || period > 60000) return false;
        }
    }
    static const QRegularExpression mac("^01-0[Cc]-[Cc][Dd]-01-00-[0-9A-Fa-f]{2}$");
    static const QRegularExpression app("^[0-9A-Fa-f]{4}$");
    static const QRegularExpression vlan("^[0-9A-Fa-f]{3}$");
    const auto address = parameters.value("MAC-Address");
    const auto appId = parameters.value("APPID");
    if (!mac.match(address).hasMatch() || !app.match(appId).hasMatch()) return false;
    plan.destination = QByteArray::fromHex(address.toLatin1());
    plan.appId = appId.toUShort(nullptr, 16);
    if (parameters.contains("VLAN-ID") || parameters.contains("VLAN-PRIORITY")) {
        const auto id = parameters.value("VLAN-ID");
        const auto priority = parameters.value("VLAN-PRIORITY");
        if (!vlan.match(id).hasMatch() || priority.size() != 1 || priority[0] < '0' || priority[0] > '7') return false;
        plan.vlan = id.toInt(nullptr, 16);
        plan.priority = priority.toInt();
    }
    return plan.appId <= 0x3fff && plan.vlan < 4095 && plan.minMs >= 10 && plan.maxMs >= plan.minMs;
}

GoosePlan CompilePlan(const Runtime& runtime, const ControlBlock& block, const QSet<NodeId>& endpoints)
{
    const auto& model = *runtime.model();
    const auto& snapshot = *model.snapshot;
    const auto& doc = *snapshot.analysis.document;
    GoosePlan plan;
    plan.key = block.key;
    plan.reference = block.key.section('$', 0, 0) + "$GO$" + block.key.section('$', -1);
    plan.goId = doc.attribute(block.declaration, "appID");
    bool valid = false;
    plan.confRev = doc.attribute(block.declaration, "confRev").toUInt(&valid);
    const auto* stream = snapshot.tasks.FindStream(block.declaration);
    if (snapshot.mms.profile != MmsProfile::Explicit2007B4 || snapshot.tasks.declarationsLimited ||
        !stream || stream->service != SclVirtualService::Goose || !stream->membersComplete ||
        block.dataSet < 0 || !valid || !plan.confRev || !Text(plan.reference) || !Text(plan.goId)) {
        plan.error = "goose-control-or-dataset";
        return plan;
    }
    const auto& set = model.dataSets[block.dataSet];
    plan.dataSet = set.key;
    if (!set.complete || set.declaration != stream->dataSet || !Text(set.key) ||
        set.members.isEmpty() || set.members.size() > 128) {
        plan.error = "goose-dataset-layout";
        return plan;
    }
    if (stream->endpoints.size() != 1 || !endpoints.contains(doc.nodes[stream->endpoints.front()].parent) ||
        !Address(doc, stream->endpoints.front(), plan)) {
        plan.error = "goose-endpoint-or-timing";
        return plan;
    }
    QSet<SlotId> used;
    GooseFrame worst;
    worst.changedUtc = QDateTime::fromMSecsSinceEpoch(0).toUTC();
    worst.stNum = worst.sqNum = UINT32_MAX;
    worst.ttl = 2 * plan.maxMs;
    for (const auto& member : set.members) {
        const auto slot = member.fields.value(0, NoSlot);
        if (member.state != LinkState::Resolved || member.fields.size() != 1 || slot < 0 ||
            member.arrayIndex >= 0 || !member.component.isEmpty() || used.contains(slot)) {
            plan.error = "goose-member-ambiguous";
            return plan;
        }
        const auto& field = model.fields[slot];
        const auto bytes = EncodeGooseData(runtime.Record(slot)->value);
        if (field.protocolOwned || field.arrayIndex >= 0 || field.key != member.domain + '/' + member.item ||
            field.fc != member.fc || bytes.isEmpty()) {
            plan.error = "goose-member-type";
            return plan;
        }
        used.insert(slot);
        plan.memberSlots.append(slot);
        plan.members.append(QString::number(member.ordinal) + "  " + field.key + "  " + field.basicType);
        // All supported scalar encodings fit an unsigned 64-bit BER value.
        worst.data += QByteArray(11, 0);
    }
    if (EncodeGooseFrame(plan, worst).isEmpty()) plan.error = "goose-frame-budget";
    return plan;
}

quint32 Next(quint32 value) { return value == UINT32_MAX ? 1 : value + 1; }
}

GooseScheduler::GooseScheduler(Runtime& runtime, GooseTransport transport)
    : m_runtime(runtime), m_transport(std::move(transport)) {}

void GooseScheduler::Load()
{
    StopAll();
    m_states.clear();
    m_limited = false;
    const auto& model = *m_runtime.model();
    QSet<NodeId> endpoints;
    for (const auto& endpoint : model.snapshot->mms.endpoints)
        if (endpoint.accessPoint.target() == model.scope.accessPoint && endpoint.server == model.scope.server)
            endpoints.insert(endpoint.node);
    for (const auto& block : model.blocks) {
        if (block.kind != ControlBlock::Kind::Goose) continue;
        if (m_states.size() == 64) { m_limited = true; break; }
        GooseStatus state;
        state.plan = CompilePlan(m_runtime, block, endpoints);
        m_states.append(std::move(state));
    }
    for (int i = 0; i < m_states.size(); ++i) {
        auto& plan = m_states[i].plan;
        for (int j = 0; j < i; ++j) {
            auto& other = m_states[j].plan;
            if (other.key == plan.key || (!plan.destination.isEmpty() && other.appId == plan.appId &&
                other.destination == plan.destination && other.vlan == plan.vlan)) {
                other.error = plan.error = "goose-address-conflict";
            }
        }
    }
    if (m_limited) for (auto& state : m_states) state.plan.error = "goose-plan-budget";
}

int GooseScheduler::Find(const QString& key) const
{
    for (int i = 0; i < m_states.size(); ++i) if (m_states[i].plan.key == key) return i;
    return -1;
}

QString GooseScheduler::Check(const QString& key, bool test, bool simulation)
{
    const int index = Find(key);
    if (index < 0) return "goose-key";
    auto& state = m_states[index];
    if (state.active) return "goose-running";
    state.checked = false;
    m_checks.remove(index);
    if (!state.plan.error.isEmpty()) return state.plan.error;
    if (m_running.size() >= 4) return "goose-active-budget";
    if (!m_transport.available || !m_transport.send || !m_transport.available()) return "goose-interface-unavailable";
    state.fault.clear();
    state.checkedTest = test;
    state.checkedSimulation = simulation;
    state.generation = ++m_generation;
    state.checked = true;
    m_checks.insert(index, m_runtime.revision());
    return {};
}

QString GooseScheduler::Start(const QString& key, quint64 generation, const CommitClock& now)
{
    const int index = Find(key);
    if (index < 0) return "goose-key";
    auto& state = m_states[index];
    if (!state.checked || state.generation != generation) return "goose-stale-check";
    state.checked = false;
    if (!(m_checks.take(index) == m_runtime.revision())) return "goose-stale-check";
    if (m_running.size() >= 4) return "goose-active-budget";
    if (!m_runtime.running()) {
        m_runtime.Start();
        for (int pending : m_checks.keys()) m_states[pending].checked = false;
        m_checks.clear();
    }
    state.active = true;
    state.frames = state.late = state.failures = 0;
    state.latest.clear();
    state.frame = {};
    state.frame.test = state.checkedTest;
    state.frame.simulation = state.checkedSimulation;
    m_running.insert(index, {m_runtime.revision().run, now.monotonicMs, state.plan.minMs});
    EmitFrame(index, now, true);
    return state.fault;
}

bool GooseScheduler::Stop(const QString& key, quint64 generation)
{
    const int index = Find(key);
    if (index < 0 || m_states[index].generation != generation || (!m_states[index].active && !m_states[index].checked)) return false;
    m_states[index].active = m_states[index].checked = false;
    m_running.remove(index);
    m_checks.remove(index);
    return true;
}

void GooseScheduler::StopAll()
{
    for (auto& state : m_states) state.active = state.checked = false;
    m_checks.clear();
    m_running.clear();
}

void GooseScheduler::Fault(int index, const QString& error)
{
    auto& state = m_states[index];
    state.fault = error;
    ++state.failures;
    Stop(state.plan.key, state.generation);
}

void GooseScheduler::EmitFrame(int index, const CommitClock& now, bool changed)
{
    auto& stream = m_running[index];
    auto& state = m_states[index];
    auto& frame = state.frame;
    if (!m_transport.available()) { Fault(index, "goose-interface-lost"); return; }
    if (!m_runtime.running() || !(stream.run == m_runtime.revision().run)) { Fault(index, "goose-stale-run"); return; }
    if (changed) {
        if (state.frames) frame.stNum = Next(frame.stNum);
        frame.sqNum = 0;
        frame.changedUtc = now.utc;
        frame.data.clear();
        for (auto slot : state.plan.memberSlots) {
            const auto bytes = EncodeGooseData(m_runtime.Record(slot)->value);
            if (bytes.isEmpty()) { Fault(index, "goose-data-invalid"); return; }
            frame.data += bytes;
        }
        state.commit = m_runtime.revision().commit;
        stream.interval = state.plan.minMs;
    } else {
        if (now.monotonicMs > stream.due) ++state.late;
        frame.sqNum = Next(frame.sqNum);
        stream.interval = std::min(stream.interval * 2, state.plan.maxMs);
    }
    frame.ttl = 2 * stream.interval;
    const auto bytes = EncodeGooseFrame(state.plan, frame);
    if (bytes.isEmpty() || !m_transport.send(bytes)) { Fault(index, "goose-transport-failure"); return; }
    state.latest = bytes;
    ++state.frames;
    stream.due = now.monotonicMs + stream.interval;
}

void GooseScheduler::Pump(const CommitClock& now)
{
    for (int index : m_running.keys()) {
        if (!m_transport.available()) Fault(index, "goose-interface-lost");
        else if (now.monotonicMs >= m_running[index].due) EmitFrame(index, now, false);
    }
}

void GooseScheduler::Committed(const CommitResult& result, const CommitClock& now)
{
    if (!(result.revision == m_runtime.revision())) return;
    for (int index : m_checks.keys()) {
        m_states[index].checked = false;
        m_checks.remove(index);
    }
    for (int index : m_running.keys()) {
        if (m_states[index].commit >= result.revision.commit) continue;
        const auto& memberSlots = m_states[index].plan.memberSlots;
        for (const auto& change : result.changes) {
            if (change.valueChanged && memberSlots.contains(change.slot)) {
                EmitFrame(index, now, true);
                break;
            }
        }
    }
}

} // namespace iec61850sim::iedsim
