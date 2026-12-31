#include "IedSimRuntime.hpp"

#include <QSet>
#include <algorithm>

namespace iec61850sim::iedsim {

QString Runtime::Load(std::shared_ptr<const Model> model, const Scenario& scenario, Scl::TaskControl* task)
{
    if (m_running) return QStringLiteral("stop-before-loading");
    if (!model || !model->complete()) return QStringLiteral("model-incomplete");
    try {
        auto prepared = PrepareScenario(scenario, *model, task);
        if (!prepared.error.isEmpty()) return prepared.error;
        QVector<ValueRecord> values;
        values.reserve(model->fields.size());
        for (const auto& field : model->fields) {
            Scl::checkpoint(task);
            ValueRecord record;
            record.value = field.initial;
            record.source = field.initialSource;
            values.push_back(std::move(record));
        }
        QVector<PreparedField> fixed;
        for (auto& field : prepared.fields) {
            Scl::checkpoint(task);
            if (field.initial) {
                values[field.slot].value = std::move(*field.initial);
                values[field.slot].source = ValueSource::Scenario;
            }
            if (field.fixedEnabled) fixed.push_back(std::move(field));
        }
        QSet<QString> favorites;
        QHash<QString, QSet<QString>> groups;
        for (const auto& key : scenario.favorites) { Scl::checkpoint(task); favorites.insert(key); }
        for (auto it = scenario.groups.cbegin(); it != scenario.groups.cend(); ++it)
            for (const auto& key : it.value()) { Scl::checkpoint(task); groups[it.key()].insert(key); }
        Scl::checkpoint(task);
        m_model = std::move(model);
        m_scenario = scenario;
        m_values = std::move(values);
        m_fixed = std::move(fixed);
        m_favoriteKeys = std::move(favorites);
        m_groupKeys = std::move(groups);
        m_identity = {QUuid::createUuid(), 0};
        m_commit = 0;
        m_monotonic = -1;
        return {};
    } catch (const Scl::TaskCancelled&) {
        return QStringLiteral("cancelled");
    }
}

bool Runtime::Start()
{
    if (!m_model || m_running) return false;
    ++m_identity.epoch;
    m_generatorSteps.clear();
    m_running = true;
    return true;
}

void Runtime::Stop()
{
    if (!m_running) return;
    ++m_identity.epoch;
    m_running = false;
}

Page Runtime::QueryValues(const Query& query, Scl::TaskControl* task) const
{
    Page page;
    page.revision = revision();
    page.stale = !m_running;
    if (!m_model) page.error = QStringLiteral("model-required");
    else if (query.expected && !(*query.expected == page.revision)) page.error = QStringLiteral("stale-view");
    else if (query.cursor < 0 || query.cursor > m_values.size() || query.count < 1 || query.count > 200 ||
             query.scanLimit < 1 || query.scanLimit > 10'000 || query.text.size() > 256 || query.exactKey.size() > 2048 || query.group.size() > 128)
        page.error = QStringLiteral("query-budget-or-cursor");
    if (!page.error.isEmpty()) return page;
    try {
        const auto text = query.text.trimmed();
        const auto group = m_groupKeys.constFind(query.group);
        const auto matches = [&](const Field& field) {
            return (!query.favoritesOnly || m_favoriteKeys.contains(field.key)) &&
                (query.group.isEmpty() || (group != m_groupKeys.cend() && group->contains(field.key))) &&
                (query.fc.isEmpty() || query.fc == field.fc) &&
                (text.isEmpty() || field.key.contains(text, Qt::CaseInsensitive) || field.description.contains(text, Qt::CaseInsensitive));
        };
        if (!query.exactKey.isEmpty()) {
            Scl::checkpoint(task);
            const auto slot = m_model->slotsByKey.value(query.exactKey, NoSlot);
            if (slot >= 0 && matches(m_model->fields[slot])) page.rows.push_back({slot, m_values[slot]});
            page.next = m_values.size(); page.exhausted = true;
            return page;
        }
        page.next = query.cursor;
        int scanned = 0;
        Scl::checkpoint(task);
        while (page.next < m_values.size() && scanned++ < query.scanLimit && page.rows.size() < query.count) {
            Scl::checkpoint(task);
            const auto slot = page.next++;
            const auto& field = m_model->fields[slot];
            if (!matches(field)) continue;
            page.rows.push_back({slot, m_values[slot]});
        }
        page.exhausted = page.next == m_values.size();
    } catch (const Scl::TaskCancelled&) {
        page.rows.clear();
        page.next = query.cursor;
        page.error = QStringLiteral("cancelled");
    }
    return page;
}

bool Runtime::ClockValid(const CommitClock& clock) const
{
    return clock.utc.isValid() && clock.monotonicMs >= 0 && clock.monotonicMs >= m_monotonic;
}

void Runtime::Publish(CommitResult& result, const CommitClock& clock)
{
    if (!result.changes.isEmpty()) {
        for (const auto& change : result.changes) m_values[change.slot] = change.record;
        ++m_commit;
        m_monotonic = clock.monotonicMs;
    }
    result.revision = revision();
    if (m_observer && !result.changes.isEmpty()) m_observer(result, clock);
}

const ValueRecord* Runtime::Record(SlotId slot) const
{
    return slot >= 0 && slot < m_values.size() ? &m_values[slot] : nullptr;
}

CommitResult Runtime::Submit(RuntimeIdentity identity, const QVector<Edit>& edits, const CommitClock& clock,
                             const ValueValidator& validator)
{
    return SubmitImpl(identity, edits, clock, ValueSource::Manual, validator);
}

CommitResult Runtime::Generate(RuntimeIdentity run, const QString& key, quint64 expectedRevision,
                               const CommitClock& clock, const ValueValidator& validator)
{
    if (!m_running || !(run == m_identity) || !m_scenario.generators.contains(key))
        return {revision(), "generator-denied-or-stale", {}, {}};
    const auto step = m_generatorSteps.value(key);
    Edit edit;
    edit.key = key;
    edit.expectedRevision = expectedRevision;
    edit.value = QString::number(m_scenario.generators.value(key).at(step));
    auto result = SubmitImpl(run, {edit}, clock, ValueSource::Generator, validator);
    if (!result.changes.isEmpty()) m_generatorSteps[key] = step + 1;
    return result;
}

CommitResult Runtime::SubmitMms(RuntimeIdentity identity, SlotId slot, const QString& text,
                                const CommitClock& clock, const ValueValidator& validator)
{
    const auto* current = Record(slot);
    if (!m_running || !(identity == m_identity) || !current)
        return {revision(), QStringLiteral("stale-or-stopped"), {}, {}};
    const auto& field = m_model->fields[slot];
    if (field.fc != "SP" || !m_scenario.fields.value(field.key).allowWrite)
        return {revision(), QStringLiteral("write-denied"), {}, {}};
    Edit edit;
    edit.key = field.key;
    edit.expectedRevision = current->revision;
    edit.value = text;
    // The protocol decoder provided an already represented wire value.
    edit.confirmPrecision = true;
    return SubmitImpl(identity, {edit}, clock, ValueSource::Mms, validator);
}

CommitResult Runtime::SubmitControl(RuntimeIdentity identity, const QString& controlKey, bool value,
                                    const CommitClock& clock, const ValueValidator& validator)
{
    if (!m_running || !(identity == m_identity) || !m_scenario.controls.contains(controlKey))
        return {revision(), QStringLiteral("control-denied-or-stale"), {}, {}};
    const auto key = m_scenario.controls.value(controlKey);
    const auto slot = m_model->slotsByKey.value(key, NoSlot);
    if (slot < 0) return {revision(), QStringLiteral("control-feedback-unbound"), {}, {}};
    Edit edit;
    edit.key = key;
    edit.expectedRevision = m_values[slot].revision;
    edit.value = value ? QStringLiteral("true") : QStringLiteral("false");
    return SubmitImpl(identity, {edit}, clock, ValueSource::Control, validator);
}

CommitResult Runtime::SubmitImpl(RuntimeIdentity identity, const QVector<Edit>& edits, const CommitClock& clock,
                                 ValueSource source, const ValueValidator& validator)
{
    CommitResult result;
    result.revision = revision();
    if (!m_model || !(identity == m_identity)) result.error = QStringLiteral("stale-run");
    else if (edits.isEmpty() || edits.size() > BatchLimit) result.error = QStringLiteral("batch-budget");
    else if (!ClockValid(clock)) result.error = QStringLiteral("clock-invalid");
    if (!result.error.isEmpty()) return result;

    QSet<QString> seen;
    for (const auto& edit : edits) {
        EditResult item{edit.key, {}};
        const auto slot = m_model->slotsByKey.value(edit.key, NoSlot);
        if (seen.contains(edit.key)) item.error = QStringLiteral("duplicate-edit");
        else if (slot == NoSlot) item.error = QStringLiteral("field-missing");
        seen.insert(edit.key);
        if (!item.error.isEmpty()) {
            result.items.push_back(std::move(item));
            continue;
        }

        const auto& current = m_values[slot];
        const auto& field = m_model->fields[slot];
        const bool updates = edit.value.has_value() || edit.quality.has_value() || edit.sourceTime.has_value();
        ValueRecord next = current;
        if (field.protocolOwned || (field.cdc == "SPC" && field.fc == "CF")) item.error = QStringLiteral("protocol-owned-field");
        else if (edit.expectedRevision != current.revision) item.error = QStringLiteral("stale-field-revision");
        else if (!updates && !edit.forced) item.error = QStringLiteral("empty-edit");
        else if (current.forced && updates && !edit.overrideForced) item.error = QStringLiteral("forced");
        else if ((edit.quality && edit.quality->bits > 0x1fff) || (edit.sourceTime && !edit.sourceTime->isValid()))
            item.error = QStringLiteral("metadata-invalid");
        else if (edit.value) {
            auto parsed = ParseValue(field.type, *edit.value);
            item.error = parsed.error;
            if (item.error.isEmpty() && parsed.precisionChanged && !edit.confirmPrecision)
                item.error = QStringLiteral("precision-confirmation-required");
            if (item.error.isEmpty() && validator) item.error = validator(slot, parsed.value);
            if (item.error.isEmpty()) next.value = std::move(parsed.value);
        }
        if (item.error.isEmpty()) {
            if (updates) {
                if (edit.quality) next.quality = edit.quality;
                next.sourceUtc = edit.sourceTime.value_or(clock.utc).toUTC();
                next.observedMonotonicMs = clock.monotonicMs;
                next.source = source;
            }
            if (edit.forced) next.forced = *edit.forced;
            ++next.revision;
            const bool valueChanged = current.value != next.value;
            const bool qualityChanged = current.quality != next.quality ||
                (field.type.kind == ValueKind::Quality && valueChanged);
            result.changes.push_back({slot, std::move(next), valueChanged, qualityChanged, updates});
        }
        result.items.push_back(std::move(item));
    }
    Publish(result, clock);
    return result;
}

FixedResult Runtime::ApplyFixed(RuntimeIdentity identity, int cursor, int limit, const CommitClock& clock,
                                const ValueValidator& validator)
{
    FixedResult result;
    result.commit.revision = revision();
    result.next = cursor;
    if (!(identity == m_identity) || !m_running) result.commit.error = QStringLiteral("stale-or-stopped");
    else if (cursor < 0 || cursor > m_fixed.size() || limit < 1 || limit > BatchLimit)
        result.commit.error = QStringLiteral("fixed-budget-or-cursor");
    else if (!ClockValid(clock)) result.commit.error = QStringLiteral("clock-invalid");
    if (!result.commit.error.isEmpty()) return result;

    const auto end = std::min(cursor + limit, int(m_fixed.size()));
    for (; result.next < end; ++result.next) {
        const auto& action = m_fixed[result.next];
        const auto& current = m_values[action.slot];
        if (current.forced || current.value == *action.fixed) continue;
        if (validator) {
            const auto error = validator(action.slot, *action.fixed);
            if (!error.isEmpty()) {
                result.commit.items.push_back({m_model->fields[action.slot].key, error});
                continue;
            }
        }
        auto next = current;
        next.value = *action.fixed;
        next.source = ValueSource::Fixed;
        next.sourceUtc = clock.utc.toUTC();
        next.observedMonotonicMs = clock.monotonicMs;
        ++next.revision;
        result.commit.changes.push_back({action.slot, std::move(next), true,
            m_model->fields[action.slot].type.kind == ValueKind::Quality, true});
    }
    result.exhausted = result.next == m_fixed.size();
    Publish(result.commit, clock);
    return result;
}

} // namespace iec61850sim::iedsim
