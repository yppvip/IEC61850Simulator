#include "ModelReadSettingsScl.hpp"

#include "SclUnitEvidence.hpp"
#include <QFileInfo>

namespace iec61850sim {
namespace {
using namespace Scl;
class Projection {
public:
    Projection(const SclSnapshot& snapshot, const ModelReadSclScope& scope, Scl::TaskControl& task)
        : m_snapshot(snapshot), m_document(*snapshot.analysis.document), m_evidence(snapshot, scope, task) {}

    SettingFileRow Row(const OnlineSetting& row, const QVector<OnlineRecord>& samples, ModelReadTerminology* terms);

private:
    enum class ValueMatch { Absent, Found, Ambiguous };
    std::shared_ptr<const SclObjectEvidence> Match(const QString& domain, const QString& item, const QString& fc);
    std::optional<SettingFileField> Literal(const SclObjectEvidence& evidence);
    std::optional<SettingFileField> EnumValue(NodeId enumType, const QString& raw);
    std::optional<SettingFileField> Bound(const OnlineRecord& value, const SclObjectEvidence& object,
        const OnlineRecord* sample, const QString& field);
    void ApplyUnits(SettingFileRow& row, const SclObjectEvidence& object,
        const OnlineRecord* si, const OnlineRecord* multiplier);

    const SclSnapshot& m_snapshot;
    const Document& m_document;
    ModelReadSclEvidence m_evidence;
};

QString Scalar(const OnlineRecord* sample)
{
    return sample && sample->status == OnlineStatus::Available && sample->fields.size() == 1
        && sample->fields.front().name.isEmpty() ? sample->fields.front().value : QString();
}

std::shared_ptr<const SclObjectEvidence> Projection::Match(const QString& domain, const QString& item, const QString& fc)
{
    const auto match = m_evidence.Find(domain, item, fc);
    return match.direct == SclMmsDirectState::Mapped ? match.object : nullptr;
}

std::optional<SettingFileField> Projection::Literal(const SclObjectEvidence& evidence)
{
    const auto read = [&](NodeId node, bool fromTemplate) -> std::pair<ValueMatch, SettingFileField> {
        SettingFileField value;
        if (node == NoNode)
            return {ValueMatch::Absent, value};
        bool have = false;
        for (auto n = m_document.nodes[node].firstChild; n != NoNode; n = m_document.nodes[n].nextSibling) {
            m_evidence.Tick();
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
        m_evidence.Tick();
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
    const auto unit = ProjectSclUnitEvidence(m_snapshot, object, [this] { m_evidence.Tick(); });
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

SettingFileRow Projection::Row(const OnlineSetting& row, const QVector<OnlineRecord>& samples, ModelReadTerminology* terms)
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
    const auto instanceDescription = [&](NodeId node) -> std::optional<SettingFileField> {
        if (node == NoNode)
            return {};
        const auto desc = m_document.attribute(node, QStringLiteral("desc"));
        if (desc.trimmed().isEmpty())
            return {};
        return SettingFileField{desc, m_document.nodes[node].source.line};
    };
    result.deviceDescription = instanceDescription(object->logicalDevice);
    result.nodeDescription = instanceDescription(object->logicalNode);
    if (object->logicalNode != NoNode)
        result.logicalNodeClass = m_document.attribute(object->logicalNode, QStringLiteral("lnClass"));
    if (terms)
        result.standardName = terms->BusinessName(value.item, object.get());

    const auto desc = m_evidence.Describe(*object);
    if (const auto* field = desc.ObjectTitle()) {
        const bool instance = field->source == SclDescriptionSource::InstanceObject || field->source == SclDescriptionSource::InstanceDU;
        result.objectDescription = SettingFileField{field->value, m_document.nodes[field->node].source.line, !instance};
    }
    for (const auto& field : desc.fields) {
        m_evidence.Tick();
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
            m_evidence.Tick();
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
        const auto match = ResolveModelReadFileScope(snapshot, online.endpoint.target, selected, task.cancelled);
        result.status = match.status;
        if (!match.scope)
            return result;
        result.scope = match.Label();
        result.fileName = QFileInfo(snapshot.path).fileName();
        result.sha256 = snapshot.analysis.sha256;
        Projection projection(snapshot, *match.scope, task);
        std::optional<ModelReadTerminology> terms;
        if (online.fullRead)
            terms.emplace();
        const auto& settings = online.model->settings;
        for (const auto& row : settings.rows)
            result.rows.append(projection.Row(row, settings.samples, terms ? &*terms : nullptr));
    } catch (const ModelReadSclEvidence::WorkLimit&) {
        result.status = ModelReadFileStatus::Limited;
    } catch (const Scl::TaskCancelled&) {
        return {};
    }
    return result;
}

} // namespace iec61850sim
