#pragma once

#include <QDateTime>
#include <QHash>
#include <QString>
#include <QUuid>
#include <QVector>
#include <array>

namespace iec61850sim {

enum class OnlineCategory { Model, DataSets, Reports, Goose, Sv, Count };
enum class OnlineStatus { Unread, Available, Partial, Denied, Unsupported, Missing, Timeout, Disconnected, Limited, Unknown, Canceled };

struct OnlineField {
    QString name;
    QString type;
    QString value;
    OnlineStatus status = OnlineStatus::Available;
    int accessError = -1;
};

struct OnlineRecord {
    QString domain;
    QString item;
    QString kind;
    QString fc;
    QString type;
    int typeSize = -1;
    OnlineStatus status = OnlineStatus::Available;
    int serviceError = -1;
    int memberOrdinal = 0;
    QString memberDomain;
    QString memberItem;
    int arrayIndex = -1;
    QString component;
    QVector<OnlineField> fields;
    QString service;
    QDateTime observedUtc;
    QUuid association;
    uint sampledGroup = 0;
    uint sampledGroupCount = 0;
};

struct OnlineIssue {
    QString domain;
    QString item;
    QString service;
    OnlineStatus status = OnlineStatus::Unknown;
    int serviceError = -1;
};

struct OnlineCategoryResult {
    QVector<OnlineRecord> records;
    QVector<OnlineIssue> issues;
    OnlineStatus status = OnlineStatus::Unread;
};

struct OnlineReadLimits {
    int records = 75000;
    int requests = 2400;
    int pages = 768;
    int depth = 32;
    int valueBytes = 8 * 1024 * 1024;
    int totalTimeoutMs = 60000;
};

enum class SettingType { Numeric, Enumeration, Boolean, Composite, Other };

struct OnlineSetting {
    static constexpr int Missing = -1;
    static constexpr int Unconfirmed = -2;
    static constexpr int Ambiguous = -3;
    int value = Missing;
    int description = Missing, unicodeDescription = Missing;
    int siUnit = Missing, multiplier = Missing;
    int lower = Missing, upper = Missing;
    int activeGroup = Missing, groupCount = Missing;
};

struct OnlineSettingsResult {
    QVector<OnlineSetting> rows;
    QVector<OnlineRecord> samples;
    OnlineStatus status = OnlineStatus::Unread;
    bool planLimited = false;
    bool directoryComplete = false;
    bool untypedCandidates = false;
};

enum class ModelReadPhase { Association, Directory, Types, Settings, Closing };

struct ModelReadProgress {
    ModelReadPhase phase = ModelReadPhase::Association;
    int pagesReceived = 0;
    int modelRecords = 0;
    int requests = 0;
    int typesProcessed = 0;
    int typesPlanned = 0;
    int settingsProcessed = 0;
    int settingsPlanned = 0;
    int settingsSucceeded = 0;
    int settingsDenied = 0;
    int batches = 0;
};

enum class ReadStop { None, Requests, Pages, Records, Bytes, Time, Batches, Timeout, Disconnected, Identity, Canceled, Directory, Plan };

struct ModelReadBatch {
    QUuid id;
    QDateTime startedUtc, finishedUtc;
    int requests = 0;
    int pages = 0;
    ReadStop stop = ReadStop::None;
};

struct ModelReadGroupObservation {
    QUuid association;
    QString domain;
    QDateTime startedUtc, finishedUtc;
    uint before = 0, after = 0, count = 0;
};

struct ModelReadOnlineResult {
    std::array<OnlineCategoryResult, int(OnlineCategory::Count)> categories;
    OnlineReadLimits limits;
    int pages = 0;
    int requests = 0;
    OnlineStatus status = OnlineStatus::Unread;
    QDateTime sampledUtc;
    OnlineSettingsResult settings;
    QVector<ModelReadBatch> batches;
    QVector<ModelReadGroupObservation> groups;
    int retainedRecords = 0;
    qsizetype retainedValueBytes = 0;
    ReadStop stop = ReadStop::None;
    bool resumable = false;
    bool planFrozen = false;
};

const char* OnlineCategoryKey(OnlineCategory category);
const char* OnlineStatusKey(OnlineStatus status);
const char* ReadStopKey(ReadStop reason);

} // namespace iec61850sim
