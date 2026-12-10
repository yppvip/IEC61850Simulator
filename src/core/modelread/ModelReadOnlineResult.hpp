#pragma once

#include <QDateTime>
#include <QString>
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

enum class ModelReadPhase { Association, Directory, Types, Closing };

struct ModelReadProgress {
    ModelReadPhase phase = ModelReadPhase::Association;
    int pagesReceived = 0;
    int modelRecords = 0;
    int requests = 0;
    int typesProcessed = 0;
    int typesPlanned = 0;
};

struct ModelReadOnlineResult {
    std::array<OnlineCategoryResult, int(OnlineCategory::Count)> categories;
    OnlineReadLimits limits;
    int pages = 0;
    int requests = 0;
    OnlineStatus status = OnlineStatus::Unread;
    QDateTime sampledUtc;
};

const char* OnlineCategoryKey(OnlineCategory category);
const char* OnlineStatusKey(OnlineStatus status);

} // namespace iec61850sim
