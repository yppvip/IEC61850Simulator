#include "ModelReadSettings.hpp"

#include <algorithm>

namespace iec61850sim {
namespace {
constexpr int MaxSettingsRows = 2048;
constexpr int MaxSettingsFields = 8192;

bool ValuePath(const OnlineRecord& row)
{
    if ((row.fc != "SG" && row.fc != "SP") || row.item.contains("[]") || row.item.count('$') < 3)
        return false;
    if (row.item.endsWith("$setVal"))
        return true;
    if (row.item.endsWith("$setMag"))
        return row.type == "ARRAY";
    return row.item.endsWith("$setMag$f") || row.item.endsWith("$setMag$i");
}

bool Numeric(const OnlineRecord& row)
{
    return SettingValueType(row.type) == SettingType::Numeric;
}

bool Text(const OnlineRecord& row)
{
    return row.type == "VISIBLE STRING" || row.type == "MMS STRING";
}

bool Integer(const OnlineRecord& row)
{
    return row.type == "INTEGER" || row.type == "UNSIGNED";
}
}

SettingType SettingValueType(const QString& type)
{
    if (type == "INTEGER" || type == "UNSIGNED" || type == "FLOAT")
        return SettingType::Numeric;
    if (type == "BOOLEAN")
        return SettingType::Boolean;
    if (type == "ARRAY" || type == "STRUCTURE")
        return SettingType::Composite;
    return SettingType::Other;
}

OnlineSettingsResult PlanModelReadSettings(const OnlineCategoryResult& model, const OnlineModelIndex& index,
    int remainingRecords, const std::atomic_bool& canceled)
{
    OnlineSettingsResult plan;
    plan.directoryComplete = model.status == OnlineStatus::Available;
    const int rowLimit = std::clamp(remainingRecords, 0, MaxSettingsRows);
    const int fieldLimit = std::clamp(remainingRecords, 0, MaxSettingsFields);
    QHash<QString, QHash<QString, int>> planned;
    const auto add = [&](const OnlineRecord& row) {
        auto& domain = planned[row.domain];
        const auto seen = domain.constFind(row.item);
        if (seen != domain.cend())
            return *seen;
        if (plan.samples.size() >= fieldLimit) {
            plan.planLimited = true;
            return OnlineSetting::Unconfirmed;
        }
        const int key = int(plan.samples.size());
        domain.insert(row.item, key);
        OnlineRecord sample{row.domain, row.item, "setting-field", row.fc, row.type, row.typeSize, OnlineStatus::Unread};
        plan.samples.append(std::move(sample));
        return key;
    };

    for (const auto& row : model.records) {
        if (canceled.load())
            break;
        if (!ValuePath(row))
            continue;
        if (row.status != OnlineStatus::Available || row.type.isEmpty()) {
            plan.untypedCandidates = true;
            continue;
        }
        if (plan.rows.size() >= rowLimit) {
            plan.planLimited = true;
            break;
        }
        const auto entry = add(row);
        if (entry >= 0)
            plan.rows.append(OnlineSetting{entry});
    }

    for (auto& setting : plan.rows) {
        if (canceled.load())
            break;
        // Adding metadata can reallocate samples. Retain only the identity here.
        const auto value = plan.samples[setting.value];
        const auto scoped = index.constFind(value.domain);
        if (scoped == index.cend())
            continue;
        const auto lookup = [&](const QString& item) -> const OnlineRecord* {
            const auto hit = scoped->constFind(item);
            return hit == scoped->cend() ? nullptr : &model.records[*hit];
        };
        const auto metadata = [&](const QString& item, bool (*supported)(const OnlineRecord&), const QString& alternate = {}) {
            const auto* first = lookup(item);
            const auto* second = alternate.isEmpty() ? nullptr : lookup(alternate);
            if (first && second)
                return OnlineSetting::Ambiguous;
            const auto* found = first ? first : second;
            if (!found)
                return OnlineSetting::Missing;
            return found->status == OnlineStatus::Available && supported(*found)
                ? add(*found) : OnlineSetting::Unconfirmed;
        };
        const bool magnitude = value.item.endsWith("$setMag$f") || value.item.endsWith("$setMag$i");
        const auto object = value.item.section('$', 2, magnitude ? -3 : -2);
        const auto ln = value.item.section('$', 0, 0);
        const auto config = ln + "$CF$" + object;
        const auto preset = ln + "$SP$" + object;
        const auto description = ln + "$DC$" + object;
        setting.description = metadata(description + "$d", Text);
        setting.unicodeDescription = metadata(description + "$dU", Text);
        if (Numeric(value)) {
            setting.siUnit = metadata(config + "$units$SIUnit", Integer);
            setting.multiplier = metadata(config + "$units$multiplier", Integer);
            const auto component = magnitude ? '$' + value.item.section('$', -1) : QString();
            setting.lower = metadata(config + "$minVal" + component, Numeric, preset + "$minVal" + component);
            setting.upper = metadata(config + "$maxVal" + component, Numeric, preset + "$maxVal" + component);
        }
        if (value.fc == "SG") {
            setting.activeGroup = metadata(QStringLiteral("LLN0$SP$SGCB$ActSG"), Integer);
            setting.groupCount = metadata(QStringLiteral("LLN0$SP$SGCB$NumOfSG"), Integer);
        }
    }
    return plan;
}

} // namespace iec61850sim
