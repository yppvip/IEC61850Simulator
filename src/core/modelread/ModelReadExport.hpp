#pragma once

#include "ModelReadSettingsScl.hpp"

namespace iec61850sim {

enum class ModelReadExportFormat { Report, LegacyReport, CategoryCsv, SettingsCsv, ReportV2 };
struct ModelReadExportContext {
    ModelReadConnectionEvidence online;
    std::shared_ptr<const SclSnapshot> snapshot;
    std::optional<ModelReadSclScope> scope;
    std::shared_ptr<const SettingFileEvidence> projected;
    bool stale = false;
    QString locale, displayTimeZone, displayOffset;
};

QString ExportModelRead(const ModelReadExportContext& context, ModelReadExportFormat format,
    OnlineCategory category, const QString& path);

} // namespace iec61850sim
