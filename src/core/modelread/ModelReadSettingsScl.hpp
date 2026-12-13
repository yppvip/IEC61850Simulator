#pragma once

#include "ModelReadSclEvidence.hpp"
#include "terminology/ModelReadTerminology.hpp"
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
    std::optional<SettingFileField> deviceDescription, nodeDescription;
    QString logicalNodeClass;
    QString onlineUnit;
    int unitLine = 0, multiplierLine = 0;
    bool unitDefault = false;
    ModelReadTerm standardName;
};

struct SettingFileEvidence {
    ModelReadFileStatus status = ModelReadFileStatus::NoFile;
    QString scope, fileName;
    QByteArray sha256;
    QVector<SettingFileRow> rows;
};

SettingFileEvidence ProjectSettingFileEvidence(const SclSnapshot& snapshot, const ModelReadConnectionEvidence& online,
    const std::optional<ModelReadSclScope>& selected, Scl::TaskControl& task);

} // namespace iec61850sim
