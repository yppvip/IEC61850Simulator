#include "ModelReadSettingsScl.hpp"

#include "SclDescriptionResolver.hpp"
#include "SclObjectEvidence.hpp"
#include "SclUnitEvidence.hpp"

namespace iec61850sim {
namespace {
using namespace Scl;
struct WorkLimit {};

bool SameScope(const ModelReadSclScope& a, const ModelReadSclScope& b)
{
    return a.ied == b.ied && a.accessPoint == b.accessPoint && a.server == b.server && a.connectedAp == b.connectedAp;
}

class Projection {
public:
    Projection(const SclSnapshot& snapshot, SclMmsScope scope, Scl::TaskControl& task)
        : m_snapshot(snapshot), m_document(*snapshot.analysis.document), m_scope(scope), m_task(task) {}

    SettingFileRow Row(const OnlineSetting& row, const QVector<OnlineRecord>& samples);

private:
    enum class ValueMatch { Absent, Found, Ambiguous };
    void Tick();
    std::shared_ptr<const SclObjectEvidence> Match(const QString& domain, const QString& item, const QString& fc);
    std::optional<SettingFileField> Literal(const SclObjectEvidence& evidence);
    std::optional<SettingFileField> EnumValue(NodeId enumType, const QString& raw);
    std::optional<SettingFileField> Bound(const OnlineRecord& value, const SclObjectEvidence& object,
        const OnlineRecord* sample, const QString& field);
    void ApplyUnits(SettingFileRow& row, const SclObjectEvidence& object,
        const OnlineRecord* si, const OnlineRecord* multiplier);

    const SclSnapshot& m_snapshot;
    const Document& m_document;
    SclMmsScope m_scope;
    Scl::TaskControl& m_task;
    int m_workLeft = 300000;
};

QString Scalar(const OnlineRecord* sample)
{
    return sample && sample->status == OnlineStatus::Available && sample->fields.size() == 1
        && sample->fields.front().name.isEmpty() ? sample->fields.front().value : QString();
}

void Projection::Tick()
{
    checkpoint(&m_task);
    if (--m_workLeft < 0)
        throw WorkLimit{};
}

std::shared_ptr<const SclObjectEvidence> Projection::Match(const QString& domain, const QString& item, const QString& fc)
{
    Tick();
    SclMmsRequest request;
    request.kind = SclMmsQueryKind::OfflineCheck;
    request.identityDocument = m_snapshot.analysis.document;
    request.scope = m_scope;
    request.check = {SclCheckInputKind::MmsItem, item, domain, fc};
    request.workLimit = qMin(100000, m_workLeft);
    const auto result = QuerySclMms(m_snapshot, request, &m_task);
    m_workLeft -= result.workUsed;
    if (result.limited)
        throw WorkLimit{};
    if (!result.check || !result.check->mappingPassed || !result.check->target || !result.objectEvidence)
        return {};
    const auto& target = *result.check->target;
    return target.domain == domain && target.item == item && target.fc == fc && target.arrayIndex < 0
        && target.direct == SclMmsDirectState::Mapped ? result.objectEvidence : nullptr;
}

std::optional<SettingFileField> Projection::Literal(const SclObjectEvidence& evidence)
{
    const auto read = [&](NodeId node, bool fromTemplate) -> std::pair<ValueMatch, SettingFileField> {
        SettingFileField value;
        if (node == NoNode)
            return {ValueMatch::Absent, value};
        bool have = false;
        for (auto n = m_document.nodes[node].firstChild; n != NoNode; n = m_document.nodes[n].nextSibling) {
            Tick();
            const auto& child = m_document.nodes[n];
            if (!child.isScl() || child.name != "Val")
                continue;
            if (have || !m_document.attribute(n, "sGroup").isNull() || child.firstChild != NoNode)
                return {ValueMatch::Ambiguous, {}};
            have = true;
            value = {child.text, child.source.line, fromTemplate};
        }
        return {have ? ValueMatch::Found : ValueMatch::Absent, value};
    };
    if (evidence.instance.state == SclInstanceLocationState::Exact) {
        const auto [result, value] = read(evidence.instance.target.node, false);
        if (result != ValueMatch::Absent)
            return result == ValueMatch::Found ? std::optional{value} : std::nullopt;
    } else if (evidence.instance.state != SclInstanceLocationState::Ancestor) {
        return {};
    }
    const auto [result, value] = read(evidence.basicTypeEvidence.node, true);
    return result == ValueMatch::Found ? std::optional{value} : std::nullopt;
}

std::optional<SettingFileField> Projection::EnumValue(NodeId enumType, const QString& raw)
{
    bool valid = false;
    const auto ordinal = raw.toLongLong(&valid);
    if (!valid || enumType == NoNode || m_document.nodes[enumType].name != "EnumType")
        return {};
    std::optional<SettingFileField> match;
    QHash<QString, int> literals;
    for (auto n = m_document.nodes[enumType].firstChild; n != NoNode; n = m_document.nodes[n].nextSibling) {
        Tick();
        const auto& child = m_document.nodes[n];
        if (!child.isScl() || child.name != "EnumVal")
            continue;
        const auto literal = child.text.trimmed();
        ++literals[literal];
        const auto declared = m_document.attribute(n, "ord").toLongLong(&valid);
        if (valid && declared == ordinal) {
            if (match)
                return {};
            match = SettingFileField{literal, child.source.line, true};
        }
    }
    return match && literals.value(match->value) == 1 ? match : std::nullopt;
}

std::optional<SettingFileField> Projection::Bound(const OnlineRecord& value, const SclObjectEvidence& object,
    const OnlineRecord* sample, const QString& field)
{
    const auto component = value.item.endsWith("$setMag$f") || value.item.endsWith("$setMag$i")
        ? '$' + value.item.section('$', -1) : QString();
    auto path = object.objectPath;
    path.replace('.', '$');
    const auto candidate = [&](const QString& fc) {
        const auto item = value.item.section('$', 0, 0) + '$' + fc + '$' + path + '$' + field + component;
        auto match = Match(value.domain, item, fc);
        return match && match->logicalNode == object.logicalNode && match->objectType == object.objectType
            && match->objectPath == object.objectPath && match->basicType == object.basicType ? match : nullptr;
    };
    if (sample) {
        const auto match = candidate(sample->fc);
        return match ? Literal(*match) : std::nullopt;
    }
    const auto config = candidate(QStringLiteral("CF"));
    const auto preset = candidate(QStringLiteral("SP"));
    if (bool(config) == bool(preset))
        return {};
    return Literal(config ? *config : *preset);
}

void Projection::ApplyUnits(SettingFileRow& row, const SclObjectEvidence& object,
    const OnlineRecord* si, const OnlineRecord* multiplier)
{
    const auto unit = ProjectSclUnitEvidence(m_snapshot, object, [this] { Tick(); });
    if (unit.kind != UnitValueKind::Setting)
        return;
    if (!unit.combined.isEmpty()) {
        row.unitDefault = unit.multiplier.origin == SclUnitOrigin::RuleDefault;
        row.unitLine = unit.siUnit.value.location.line;
        row.multiplierLine = unit.multiplier.value.location.line;
        row.fileUnit = SettingFileField{unit.combined, row.unitLine, unit.siUnit.origin == SclUnitOrigin::Template};
    }
    row.unitLiteral = EnumValue(unit.siUnit.enumType.node, Scalar(si));
    const auto raw = Scalar(multiplier);
    row.multiplierLiteral = EnumValue(unit.multiplier.enumType.node, raw);
    if (!row.unitLiteral || !row.multiplierLiteral || !IsSupportedUnitLiteral(row.unitLiteral->value))
        return;
    bool ok = false;
    const auto ordinal = raw.toInt(&ok);
    const auto exponent = ok ? UnitMultiplierExponent(row.multiplierLiteral->value, ordinal) : std::nullopt;
    if (exponent)
        row.onlineUnit = ComposeUnit(row.unitLiteral->value, *exponent);
}

SettingFileRow Projection::Row(const OnlineSetting& row, const QVector<OnlineRecord>& samples)
{
    SettingFileRow result;
    const auto sample = [&](int i) -> const OnlineRecord* { return i >= 0 ? &samples[i] : nullptr; };
    const auto& value = samples[row.value];
    const auto object = Match(value.domain, value.item, value.fc);
    if (!object)
        return result;
    result.matched = true;
    result.cdc = object->cdc;
    result.basicType = object->basicType;
    result.value = Literal(*object);

    auto title = DescribeSclSignal(m_snapshot.analysis, object->logicalNode, object->objectPath, &m_task);
    if (const auto* field = title.ObjectTitle(); field && field->state == SclDescriptionState::Present) {
        const bool instance = field->source == SclDescriptionSource::InstanceObject || field->source == SclDescriptionSource::InstanceDU;
        result.objectDescription = SettingFileField{field->value, m_document.nodes[field->node].source.line, !instance};
    }
    QList<NodeId> declarations;
    for (const auto& source : object->declarations)
        declarations.append(source.node);
    const auto desc = DescribeSclAttribute(m_snapshot.analysis, title, object->attributePath, object->fc, declarations, &m_task);
    for (const auto& field : desc.fields) {
        Tick();
        if (field.source != SclDescriptionSource::InstanceAttribute && field.source != SclDescriptionSource::TemplateAttribute)
            continue;
        if (field.state == SclDescriptionState::Present)
            result.description = SettingFileField{field.value, m_document.nodes[field.node].source.line,
                field.source == SclDescriptionSource::TemplateAttribute};
        if (field.state != SclDescriptionState::Missing)
            break;
    }
    if (object->basicType == "Enum") {
        const auto refs = m_snapshot.analysis.outgoing.equal_range(object->basicTypeEvidence.node);
        int links = 0;
        NodeId enumType = NoNode;
        for (auto i = refs.first; i != refs.second; ++i) {
            Tick();
            const auto& ref = m_snapshot.analysis.references[i.value()];
            if (ref.kind != LinkKind::MemberType)
                continue;
            ++links;
            if (ref.state == LinkState::Resolved && ref.candidates.size() == 1)
                enumType = ref.candidates.front();
        }
        if (links == 1)
            result.enumValue = EnumValue(enumType, Scalar(&value));
    }
    if (value.type == "FLOAT" || value.type == "INTEGER" || value.type == "UNSIGNED") {
        ApplyUnits(result, *object, sample(row.siUnit), sample(row.multiplier));
        if (object->cdc == "ASG" || object->cdc == "ING") {
            if (row.lower >= OnlineSetting::Missing)
                result.lower = Bound(value, *object, sample(row.lower), QStringLiteral("minVal"));
            if (row.upper >= OnlineSetting::Missing)
                result.upper = Bound(value, *object, sample(row.upper), QStringLiteral("maxVal"));
        }
    }
    return result;
}
}

SettingFileEvidence ProjectSettingFileEvidence(const SclSnapshot& snapshot, const ModelReadConnectionEvidence& online,
    const std::optional<ModelReadSclScope>& selected, Scl::TaskControl& task)
{
    SettingFileEvidence result;
    if (!online.model || !snapshot.analysis.document)
        return result;
    try {
        const auto candidates = ListModelReadSclScopes(snapshot, task.cancelled);
        if (candidates.limited)
            throw WorkLimit{};
        QVector<ModelReadSclScope> matches;
        for (const auto& scope : candidates.scopes)
            if (scope.address == online.endpoint.target && (!selected || SameScope(*selected, scope)))
                matches.append(scope);
        if (matches.size() != 1 || !matches.front().unique) {
            result.status = matches.size() > 1 ? SettingFileStatus::Ambiguous : SettingFileStatus::Unmatched;
            return result;
        }
        const auto& scope = matches.front();
        result.status = SettingFileStatus::Matched;
        result.scope = scope.iedName + " / " + scope.apName + " / " + scope.serverPath;
        Projection projection(snapshot, {scope.ied, scope.accessPoint, scope.server}, task);
        const auto& settings = online.model->settings;
        for (const auto& row : settings.rows)
            result.rows.append(projection.Row(row, settings.samples));
    } catch (const WorkLimit&) {
        result.status = SettingFileStatus::Limited;
    } catch (const Scl::TaskCancelled&) {
        return {};
    }
    return result;
}

} // namespace iec61850sim
