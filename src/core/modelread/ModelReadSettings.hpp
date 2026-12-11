#pragma once

#include "ModelReadOnlineResult.hpp"
#include <atomic>

namespace iec61850sim {

using OnlineModelIndex = QHash<QString, QHash<QString, qsizetype>>;

// Value requests precede associated metadata. An index is owned by one plan
// and identifies one original MMS domain/item, including the actual FC.
OnlineSettingsResult PlanModelReadSettings(const OnlineCategoryResult& model, const OnlineModelIndex& index,
    int remainingRecords, const std::atomic_bool& canceled);
SettingType SettingValueType(const QString& protocolType);

} // namespace iec61850sim
