#include "ModelReadSclEvidence.hpp"

namespace iec61850sim {

QString ModelReadFileScope::Label() const
{
    return scope ? scope->iedName + " / " + scope->apName + " / " + scope->serverPath : QString();
}

bool SameModelReadScope(const std::optional<ModelReadSclScope>& a, const std::optional<ModelReadSclScope>& b)
{
    if (!a || !b)
        return bool(a) == bool(b);
    return a->ied == b->ied && a->accessPoint == b->accessPoint && a->server == b->server && a->connectedAp == b->connectedAp;
}

ModelReadFileScope ResolveModelReadFileScope(const SclSnapshot& snapshot, const QString& target,
    const std::optional<ModelReadSclScope>& selected, const std::atomic_bool& canceled)
{
    const auto candidates = ListModelReadSclScopes(snapshot, canceled);
    if (candidates.limited)
        return {ModelReadFileStatus::Limited, {}};
    const ModelReadSclScope* match = nullptr;
    for (const auto& scope : candidates.scopes) {
        if (scope.address != target || (selected && !SameModelReadScope(selected, scope)))
            continue;
        if (match)
            return {ModelReadFileStatus::Ambiguous, {}};
        match = &scope;
    }
    return match && match->unique ? ModelReadFileScope{ModelReadFileStatus::Matched, *match} : ModelReadFileScope{};
}

ModelReadSclEvidence::ModelReadSclEvidence(const SclSnapshot& snapshot, const ModelReadSclScope& scope, Scl::TaskControl& task)
    : m_snapshot(snapshot), m_scope{scope.ied, scope.accessPoint, scope.server}, m_task(task)
{
}

void ModelReadSclEvidence::Tick()
{
    Scl::checkpoint(&m_task);
    if (--m_workLeft <= 0)
        throw WorkLimit{};
}

ModelReadSclEvidence::Match ModelReadSclEvidence::Find(const QString& domain, const QString& item, const QString& fc)
{
    Tick();
    SclMmsRequest request;
    request.kind = SclMmsQueryKind::OfflineCheck;
    request.identityDocument = m_snapshot.analysis.document;
    request.scope = m_scope;
    request.check = {SclCheckInputKind::MmsItem, item, domain, fc};
    request.check.includeDataSetCoverage = false;
    request.workLimit = qMin(100000, m_workLeft);
    const auto result = QuerySclMms(m_snapshot, request, &m_task);
    m_workLeft -= result.workUsed;
    if (result.limited)
        throw WorkLimit{};
    if (!result.check)
        return {};
    const auto& check = *result.check;
    if (!check.mappingPassed || !check.target || !result.objectEvidence)
        return {{}, SclMmsDirectState::Unavailable, check.candidates.size() > 1 || check.typeCandidates.size() > 1};
    const auto& target = *check.target;
    if (target.domain != domain || target.item != item || target.fc != fc || target.arrayIndex >= 0 || !target.component.isEmpty()
        || result.objectEvidence->state != Scl::LinkState::Resolved || result.objectEvidence->objectPath.isEmpty())
        return {};
    return {result.objectEvidence, target.direct, false};
}

SclDescription ModelReadSclEvidence::Describe(const SclObjectEvidence& evidence)
{
    Tick();
    auto object = DescribeSclSignal(m_snapshot.analysis, evidence.logicalNode, evidence.objectPath, &m_task);
    if (!evidence.attributePath.isEmpty() && !evidence.declarations.isEmpty()) {
        QList<Scl::NodeId> declarations;
        for (const auto& source : evidence.declarations) {
            Tick();
            const auto& name = m_snapshot.analysis.document->nodes[source.node].name;
            if (name == "DA" || name == "BDA")
                declarations.append(source.node);
        }
        if (!declarations.isEmpty()) {
            const auto attribute = DescribeSclAttribute(m_snapshot.analysis, object, evidence.attributePath, evidence.fc, declarations, &m_task);
            object.fields += attribute.fields;
        }
    }
    return object;
}

ModelReadDescriptionPage ProjectModelReadDescriptions(const ModelReadConnectionEvidence& online,
    const std::shared_ptr<const SclSnapshot>& snapshot, bool stale, const std::optional<ModelReadSclScope>& selected,
    const QVector<int>& records, Scl::TaskControl& task)
{
    ModelReadDescriptionPage page;
    if (!online.model)
        return page;
    const auto& model = online.model->categories[int(OnlineCategory::Model)].records;
    const auto& settings = online.model->settings;
    using Key = QPair<QString, QString>;
    const auto key = [](const OnlineRecord& row) { return Key{row.domain, row.item}; };
    QHash<Key, const OnlineSetting*> bindings;
    QHash<Key, int> samples;
    for (const auto& setting : settings.rows) {
        if (task.cancelled.load())
            return {};
        const auto& value = settings.samples[setting.value];
        bindings.insert(key(value), &setting);
        for (const auto index : {setting.description, setting.unicodeDescription})
            if (index >= 0)
                samples.insert(key(settings.samples[index]), index);
    }

    try {
        std::optional<ModelReadSclEvidence> reader;
        std::optional<ModelReadTerminology> terms;
        if (online.fullRead)
            terms.emplace();
        if (stale) {
            page.fileStatus = ModelReadFileStatus::Stale;
        } else if (snapshot && snapshot->analysis.document) {
            const auto matched = ResolveModelReadFileScope(*snapshot, online.endpoint.target, selected, task.cancelled);
            page.fileStatus = matched.status;
            page.scope = matched.Label();
            if (matched.scope)
                reader.emplace(*snapshot, *matched.scope, task);
        }
        bool limited = false;
        for (const auto index : records) {
            Scl::checkpoint(&task);
            if (index < 0)
                continue;
            const auto& record = model[index];
            auto& description = page.records[index];
            if (record.arrayIndex >= 0 || !record.component.isEmpty() || record.item.contains("[]")) {
                description.state = ModelDescriptionState::Array;
                continue;
            }
            if (record.fc.isEmpty() || record.item.count('$') < 2) {
                if (terms) {
                    description.standardName = terms->BusinessName(record.item, nullptr);
                    description.name = SelectModelReadName(record.item, {}, {}, {}, description.standardName);
                }
                continue;
            }
            description.state = ModelDescriptionState::Unmatched;
            if (const auto* binding = bindings.value(key(record)); binding && settings.samples[binding->value].fc == record.fc) {
                description.description = binding->description;
                description.unicodeDescription = binding->unicodeDescription;
            }
            const auto sample = samples.value(key(record), OnlineSetting::Missing);
            if (sample >= 0 && settings.samples[sample].fc == record.fc)
                description.description = sample;

            if (record.type == "ARRAY") {
                description.state = ModelDescriptionState::Array;
            } else if (limited) {
                description.state = ModelDescriptionState::Limited;
            } else if (reader) {
                try {
                    const auto match = reader->Find(record.domain, record.item, record.fc);
                    if (match.object) {
                        description.declared = reader->Describe(*match.object);
                        description.state = ModelDescriptionState::Matched;
                        if (terms)
                            description.standardName = terms->BusinessName(record.item, match.object.get());
                    } else if (match.ambiguous) {
                        description.state = ModelDescriptionState::Ambiguous;
                    }
                } catch (const ModelReadSclEvidence::WorkLimit&) {
                    limited = true;
                    description.state = ModelDescriptionState::Limited;
                }
            }
            if (terms && description.state == ModelDescriptionState::Unmatched)
                description.standardName = terms->BusinessName(record.item, nullptr);
            QString onlineText;
            for (const auto index : {description.unicodeDescription, description.description}) {
                if (index < 0)
                    continue;
                const auto& sample = settings.samples[index];
                if (sample.status == OnlineStatus::Available && sample.fields.size() == 1
                    && IsModelReadSpecificName(record.item, sample.fields.front().value)) {
                    onlineText = sample.fields.front().value;
                    break;
                }
            }
            QString attributeTitle;
            for (const auto& field : description.declared.fields) {
                if (field.source != SclDescriptionSource::InstanceAttribute && field.source != SclDescriptionSource::TemplateAttribute)
                    continue;
                if (field.state == SclDescriptionState::Present)
                    attributeTitle = field.value;
                if (field.state != SclDescriptionState::Missing)
                    break;
            }
            const auto* objectTitle = description.declared.ObjectTitle();
            description.name = SelectModelReadName(record.item, attributeTitle,
                objectTitle ? objectTitle->value : QString(), onlineText, description.standardName);
        }
        if (limited)
            page.fileStatus = ModelReadFileStatus::Limited;
    } catch (const Scl::TaskCancelled&) {
        return {};
    }
    return page;
}

} // namespace iec61850sim
