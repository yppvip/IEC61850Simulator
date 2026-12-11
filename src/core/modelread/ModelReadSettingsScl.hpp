#pragma once

#include "ModelReadSclComparison.hpp"
#include <optional>

namespace iec61850sim {

struct SettingFileField {
    QString value;
    int line = 0;
    bool fromTemplate = false;
};

struct SettingFileRow {
    bool matched = false;
    QString cdc, basicType;
    std::optional<SettingFileField> description, objectDescription, value, lower, upper;
    std::optional<SettingFileField> enumValue, unitLiteral, multiplierLiteral, fileUnit;
    QString onlineUnit;
    int unitLine = 0, multiplierLine = 0;
    bool unitDefault = false;
};

enum class SettingFileStatus { NoFile, Stale, Unmatched, Ambiguous, Matched, Limited };

struct SettingFileEvidence {
    SettingFileStatus status = SettingFileStatus::NoFile;
    QString scope;
    QVector<SettingFileRow> rows;
};

SettingFileEvidence ProjectSettingFileEvidence(const SclSnapshot& snapshot, const ModelReadConnectionEvidence& online,
    const std::optional<ModelReadSclScope>& selected, Scl::TaskControl& task);

} // namespace iec61850sim
