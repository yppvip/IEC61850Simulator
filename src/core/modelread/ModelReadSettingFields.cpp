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
    if (!sample || sample->status != OnlineStatus::Available || sample->fields.size() != 1 || !sample->fields.front().name.isEmpty())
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

SettingChoice SettingRow::Description() const
{
    for (const auto index : {entry.unicodeDescription, entry.description}) {
        const auto value = Text(index);
        if (!value.isEmpty())
            return {value, SettingSource::Online, "available"};
    }
    if (file.description)
        return {file.description->value, SettingSource::File, "available"};
    if (file.objectDescription)
        return {file.objectDescription->value, SettingSource::FileObject, "available"};
    const auto preferred = entry.unicodeDescription >= 0 || (entry.description < 0 && entry.unicodeDescription != OnlineSetting::Missing)
        ? entry.unicodeDescription : entry.description;
    return Observation(preferred);
}

SettingChoice SettingRow::Unit() const
{
    if (!file.onlineUnit.isEmpty())
        return {file.onlineUnit, SettingSource::OnlineAndFile, "available"};
    if (file.fileUnit)
        return {file.fileUnit->value, file.unitDefault ? SettingSource::FileAndDefault : SettingSource::File, "available"};
    if (Type() == SettingType::Boolean || Type() == SettingType::Enumeration)
        return {{}, SettingSource::None, "not-applicable"};
    if (entry.siUnit == OnlineSetting::Missing && entry.multiplier == OnlineSetting::Missing && result.directoryComplete)
        return {{}, SettingSource::None, "missing", "not-declared"};
    return {{}, SettingSource::None, "unknown", "unit-unconfirmed"};
}

SettingBounds SettingRow::Bounds() const
{
    if (Type() == SettingType::Boolean || Type() == SettingType::Enumeration) {
        const SettingChoice unavailable{{}, SettingSource::None, "not-applicable"};
        return {unavailable, unavailable, "not-applicable"};
    }
    const auto& type = Value().type;
    const auto side = [&](int index, const std::optional<SettingFileField>& declared) {
        auto choice = Observation(index);
        if (!choice.value.isNull()) {
            if (Sample(index)->type != type || !CompareNumber(type, choice.value, choice.value)) {
                choice.status = "unknown";
                choice.reason = "incompatible-limit";
            }
            return choice;
        }
        if (!declared)
            return choice;
        const bool valid = CompareNumber(type, declared->value, declared->value).has_value();
        return SettingChoice{declared->value, SettingSource::File, valid ? "available" : "unknown", valid ? "" : "incompatible-limit"};
    };
    SettingBounds bounds{side(entry.lower, file.lower), side(entry.upper, file.upper)};
    const auto& lower = bounds.lower;
    const auto& upper = bounds.upper;
    const bool hasLower = !lower.value.isNull(), hasUpper = !upper.value.isNull();
    if ((hasLower && QLatin1StringView(lower.status) != "available") || (hasUpper && QLatin1StringView(upper.status) != "available"))
        bounds.reason = "incompatible-limit";
    else if (hasLower && hasUpper) {
        const auto order = CompareNumber(type, lower.value, upper.value);
        if (lower.source != upper.source)
            bounds.reason = "mixed-sources";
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
    return bounds;
}

SettingGroup SettingRow::Group() const
{
    if (Value().fc != "SG")
        return {{}, {}, "not-applicable"};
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
