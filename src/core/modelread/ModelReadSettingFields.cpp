#include "ModelReadSettingFields.hpp"

#include "ModelReadSettings.hpp"
#include <cmath>

namespace iec61850sim {
namespace {
std::optional<int> CompareNumber(const QString& type, const QString& left, const QString& right)
{
    bool a = false, b = false;
    const auto order = [](auto first, auto second) { return first < second ? -1 : first > second ? 1 : 0; };
    int comparison = 0;
    if (type == "INTEGER") {
        const auto l = left.toLongLong(&a), r = right.toLongLong(&b);
        comparison = order(l, r);
    } else if (type == "UNSIGNED") {
        const auto l = left.toULongLong(&a), r = right.toULongLong(&b);
        comparison = order(l, r);
    } else if (type == "FLOAT") {
        const auto l = left.toDouble(&a), r = right.toDouble(&b);
        a = a && std::isfinite(l);
        b = b && std::isfinite(r);
        comparison = order(l, r);
    }
    return a && b ? std::optional<int>{comparison} : std::nullopt;
}
}

const OnlineRecord* SettingRow::Sample(int index) const
{
    return index >= 0 && index < result.samples.size() ? &result.samples[index] : nullptr;
}

QString SettingRow::Text(int index) const
{
    const auto* sample = Sample(index);
    if (!sample || sample->status != OnlineStatus::Available || sample->fields.size() != 1
        || !sample->fields.front().name.isEmpty() || sample->fields.front().status != OnlineStatus::Available)
        return {};
    // An available zero-length scalar is distinct from a sample without a value.
    const auto& raw = sample->fields.front().value;
    return raw.isNull() ? QStringLiteral("") : raw;
}

SettingType SettingRow::Type() const
{
    return file.basicType == "Enum" && Value().type == "INTEGER" ? SettingType::Enumeration : SettingValueType(Value().type);
}

SettingChoice SettingRow::Observation(int index) const
{
    if (const auto* sample = Sample(index)) {
        const auto* status = OnlineStatusKey(sample->status);
        const auto raw = Text(index);
        auto reason = sample->status == OnlineStatus::Available ? "" : status;
        if (sample->status == OnlineStatus::Unread && (result.status == OnlineStatus::Limited || result.status == OnlineStatus::Canceled
                || result.status == OnlineStatus::Timeout || result.status == OnlineStatus::Disconnected))
            reason = OnlineStatusKey(result.status);
        if (sample->status == OnlineStatus::Available && !raw.isNull() && raw.isEmpty())
            reason = "empty-value";
        return {raw, SettingSource::Online, status, reason};
    }
    if (index == OnlineSetting::Ambiguous)
        return {{}, SettingSource::None, "ambiguous", "multiple-declarations"};
    if (index == OnlineSetting::Unconfirmed)
        return {{}, SettingSource::None, "unknown", "field-unconfirmed"};
    if (!result.directoryComplete)
        return {{}, SettingSource::None, "unknown", "incomplete-directory"};
    return {{}, SettingSource::None, "missing", "not-declared"};
}

SettingChoice SettingRow::Description(bool includeStandard) const
{
    QString online;
    for (const auto index : {entry.unicodeDescription, entry.description}) {
        const auto value = Text(index);
        if (IsModelReadSpecificName(Value().item, value)) {
            online = value;
            break;
        }
    }
    const auto name = SelectModelReadName(Value().item, file.description ? file.description->value : QString(),
        file.objectDescription ? file.objectDescription->value : QString(), online,
        includeStandard ? file.standardName : ModelReadTerm{});
    switch (name.source) {
    case ModelReadNameSource::Online: return {name.text, SettingSource::Online, "available"};
    case ModelReadNameSource::Attribute: return {name.text, SettingSource::File, "available"};
    case ModelReadNameSource::Object: return {name.text, SettingSource::FileObject, "available"};
    case ModelReadNameSource::Standard: return {name.text, SettingSource::Standard, "available"};
    case ModelReadNameSource::None: break;
    }
    if (file.standardName.contextRequired)
        return {{}, SettingSource::None, "unknown", "term-context-required"};
    const auto preferred = entry.unicodeDescription >= 0 || (entry.description < 0 && entry.unicodeDescription != OnlineSetting::Missing)
        ? entry.unicodeDescription : entry.description;
    auto observation = Observation(preferred);
    if (!observation.value.isNull()) {
        observation.value.clear();
        observation.status = "unknown";
        observation.reason = "description-not-specific";
    }
    return observation;
}

SettingChoice SettingRow::Unit() const
{
    if (Type() == SettingType::Boolean || Type() == SettingType::Enumeration)
        return {{}, SettingSource::None, "not-applicable"};
    if (!file.onlineUnit.isEmpty() && file.fileUnit && file.onlineUnit != file.fileUnit->value)
        return {{}, SettingSource::None, "unknown", "unit-conflict"};
    if (!file.onlineUnit.isEmpty())
        return {file.onlineUnit, SettingSource::OnlineAndFile, "available"};
    if (file.fileUnit)
        return {file.fileUnit->value, file.unitDefault ? SettingSource::FileAndDefault : SettingSource::File, "available"};
    if (entry.siUnit == OnlineSetting::Missing && entry.multiplier == OnlineSetting::Missing && result.directoryComplete)
        return {{}, SettingSource::None, "missing", "not-declared"};
    return {{}, SettingSource::None, "unknown", "unit-unconfirmed"};
}

SettingBounds SettingRow::Bounds() const
{
    if (Type() != SettingType::Numeric) {
        const SettingChoice unavailable{{}, SettingSource::None, "not-applicable"};
        return {unavailable, unavailable, "not-applicable"};
    }
    const auto& type = Value().type;
    const auto unconfirmed = [](const char* reason) {
        return SettingChoice{{}, SettingSource::None, "unknown", reason};
    };
    const auto side = [&](int index, const std::optional<SettingFileField>& declared) {
        if (index == OnlineSetting::Ambiguous)
            return unconfirmed("multiple-declarations");
        auto choice = Observation(index);
        if (!choice.value.isNull()) {
            const auto* sample = Sample(index);
            if (sample->type != type || sample->fields.front().type != type || !CompareNumber(type, choice.value, choice.value))
                return unconfirmed("incompatible-limit");
            if (declared) {
                const auto comparison = CompareNumber(type, choice.value, declared->value);
                if (comparison && *comparison != 0)
                    return unconfirmed("limit-source-conflict");
            }
            return choice;
        }
        if (!declared)
            return choice;
        const bool valid = CompareNumber(type, declared->value, declared->value).has_value();
        return valid ? SettingChoice{declared->value, SettingSource::File, "available"} : unconfirmed("incompatible-limit");
    };
    SettingBounds bounds{side(entry.lower, file.lower), side(entry.upper, file.upper)};
    const auto& lower = bounds.lower;
    const auto& upper = bounds.upper;
    const bool hasLower = !lower.value.isNull(), hasUpper = !upper.value.isNull();
    const auto* lowSample = Sample(entry.lower);
    const auto* highSample = Sample(entry.upper);
    if (QLatin1StringView(Unit().reason) == "unit-conflict")
        bounds.reason = "unit-conflict";
    else if (QLatin1StringView(lower.reason) == "limit-source-conflict" || QLatin1StringView(upper.reason) == "limit-source-conflict")
        bounds.reason = "limit-source-conflict";
    else if (hasLower && hasUpper) {
        const auto order = CompareNumber(type, lower.value, upper.value);
        if (lower.source != upper.source)
            bounds.reason = "mixed-sources";
        else if (lower.source == SettingSource::Online && lowSample->association != highSample->association)
            bounds.reason = "limit-association-mismatch";
        else if (!order || *order > 0 || (*order == 0 && lower.source == SettingSource::Online))
            bounds.reason = "range-order-unconfirmed";
        else
            bounds.status = "available";
    } else if (hasLower || hasUpper) {
        bounds.status = "partial";
        bounds.reason = "single-limit";
    } else {
        bounds.reason = "no-confirmed-limit";
    }
    if (QLatin1StringView(bounds.status) == "unknown" && (hasLower || hasUpper)) {
        bounds.lower = unconfirmed(bounds.reason);
        bounds.upper = unconfirmed(bounds.reason);
    }
    return bounds;
}

SettingGroup SettingRow::Group() const
{
    if (Value().fc != "SG")
        return {{}, {}, "not-applicable"};
    if (!Value().association.isNull()) {
        if (Value().sampledGroup == 0)
            return {{}, {}, "group-unconfirmed"};
        return {Value().sampledGroup, Value().sampledGroupCount > 0
            ? std::optional{Value().sampledGroupCount} : std::nullopt, ""};
    }
    bool validGroup = false, validCount = false;
    const auto active = Text(entry.activeGroup).toUInt(&validGroup);
    const auto count = Text(entry.groupCount).toUInt(&validCount);
    return {validGroup && active > 0 && (!validCount || active <= count) ? std::optional{active} : std::nullopt,
        validCount ? std::optional{count} : std::nullopt, validGroup ? "invalid-group" : "group-unconfirmed"};
}

const SettingFileRow& SettingFileAt(const SettingFileEvidence* evidence, int index)
{
    static const SettingFileRow empty;
    return evidence && index < evidence->rows.size() ? evidence->rows[index] : empty;
}

} // namespace iec61850sim
