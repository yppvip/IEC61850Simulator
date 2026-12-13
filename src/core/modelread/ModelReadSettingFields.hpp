#pragma once

#include "ModelReadSettingsScl.hpp"

namespace iec61850sim {

enum class SettingSource { None, Online, File, FileObject, OnlineAndFile, FileAndDefault, Standard };
struct SettingChoice {
    QString value;
    SettingSource source = SettingSource::None;
    const char* status = "unknown";
    const char* reason = "";
};
struct SettingBounds {
    SettingChoice lower, upper;
    const char* status = "unknown";
    const char* reason = "";
};
struct SettingGroup {
    std::optional<uint> active, count;
    const char* reason = "";
};

struct SettingRow {
    const OnlineSettingsResult& result;
    const OnlineSetting& entry;
    const SettingFileRow& file;

    const OnlineRecord* Sample(int index) const;
    const OnlineRecord& Value() const { return *Sample(entry.value); }
    QString Text(int index) const;
    SettingType Type() const;
    SettingChoice Observation(int index) const;
    SettingChoice Description(bool includeStandard = true) const;
    SettingChoice Unit() const;
    SettingBounds Bounds() const;
    SettingGroup Group() const;
};

const SettingFileRow& SettingFileAt(const SettingFileEvidence* evidence, int index);

} // namespace iec61850sim
