#include "ModelReadConnectionService.hpp"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace iec61850sim {

const char* OnlineCategoryKey(OnlineCategory category)
{
    switch (category) {
    case OnlineCategory::Model: return "mmsModel";
    case OnlineCategory::DataSets: return "dataSets";
    case OnlineCategory::Reports: return "reports";
    case OnlineCategory::Goose: return "goose";
    case OnlineCategory::Sv: return "sv";
    case OnlineCategory::Count: break;
    }
    return "unknown";
}

const char* OnlineStatusKey(OnlineStatus status)
{
    switch (status) {
    case OnlineStatus::Unread: return "unread";
    case OnlineStatus::Available: return "available";
    case OnlineStatus::Partial: return "partial";
    case OnlineStatus::Denied: return "denied";
    case OnlineStatus::Unsupported: return "unsupported";
    case OnlineStatus::Missing: return "missing";
    case OnlineStatus::Timeout: return "timeout";
    case OnlineStatus::Disconnected: return "disconnected";
    case OnlineStatus::Limited: return "limited";
    case OnlineStatus::Unknown: return "unknown";
    case OnlineStatus::Canceled: return "canceled";
    }
    return "unknown";
}

namespace {
QJsonObject RecordJson(const OnlineRecord& record)
{
    QJsonObject json{
        {"domain", record.domain}, {"item", record.item}, {"kind", record.kind},
        {"fc", record.fc}, {"status", QString::fromLatin1(OnlineStatusKey(record.status))}
    };
    if (!record.type.isEmpty())
        json.insert("mmsType", record.type);
    if (record.typeSize >= 0)
        json.insert("mmsTypeSize", record.typeSize);
    if (record.serviceError >= 0)
        json.insert("mmsError", record.serviceError);
    if (!record.service.isEmpty())
        json.insert("service", record.service);
    if (record.observedUtc.isValid())
        json.insert("observedUtc", record.observedUtc.toString(Qt::ISODateWithMs));
    if (record.memberOrdinal > 0) {
        QJsonObject target{{"domain", record.memberDomain}, {"item", record.memberItem}};
        if (record.arrayIndex >= 0)
            target.insert("arrayIndex", record.arrayIndex);
        if (!record.component.isEmpty())
            target.insert("component", record.component);
        json.insert("memberOrdinal", record.memberOrdinal);
        json.insert("member", target);
    }
    QJsonArray fields;
    for (const auto& field : record.fields) {
        QJsonObject entry{{"name", field.name}, {"mmsType", field.type},
            {"status", QString::fromLatin1(OnlineStatusKey(field.status))}};
        if (field.status == OnlineStatus::Available)
            entry.insert("value", field.value);
        if (field.accessError >= 0)
            entry.insert("dataAccessError", field.accessError);
        fields.append(entry);
    }
    if (!fields.isEmpty())
        json.insert("fields", fields);
    return json;
}
}

QByteArray ModelReadConnectionService::ReadingReport(const ModelReadConnectionEvidence& evidence)
{
    if (!evidence.model || !evidence.finishedUtc.isValid())
        return {};
    const auto& model = *evidence.model;
    QJsonObject categories;
    for (int i = 0; i < int(OnlineCategory::Count); ++i) {
        const auto& category = model.categories[i];
        QJsonArray records;
        for (const auto& record : category.records)
            records.append(RecordJson(record));
        QJsonArray issues;
        for (const auto& issue : category.issues) {
            QJsonObject entry{{"domain", issue.domain}, {"item", issue.item}, {"service", issue.service},
                {"status", QString::fromLatin1(OnlineStatusKey(issue.status))}};
            if (issue.serviceError >= 0)
                entry.insert("mmsError", issue.serviceError);
            issues.append(entry);
        }
        categories.insert(QString::fromLatin1(OnlineCategoryKey(OnlineCategory(i))),
            QJsonObject{{"status", QString::fromLatin1(OnlineStatusKey(category.status))},
                {"recordCount", int(category.records.size())}, {"records", records}, {"issues", issues}});
    }
    const QJsonObject endpoint{{"ipv4", evidence.endpoint.target}, {"port", evidence.endpoint.port},
        {"sourceIpv4", evidence.endpoint.source}, {"interfaceIndex", evidence.endpoint.interfaceIndex},
        {"stageTimeoutMs", evidence.endpoint.timeoutMs}};
    const QJsonObject budget{{"recordsAndFields", model.limits.records}, {"requests", model.limits.requests},
        {"pages", model.limits.pages}, {"depth", model.limits.depth}, {"valueBytes", model.limits.valueBytes},
        {"totalTimeoutMs", model.limits.totalTimeoutMs}};
    return QJsonDocument(QJsonObject{{"schemaVersion", 1}, {"source", "MMS_ONLINE_READ_ONLY"},
        {"session", evidence.id.toString(QUuid::WithoutBraces)}, {"endpoint", endpoint},
        {"startedUtc", evidence.startedUtc.toString(Qt::ISODateWithMs)},
        {"sampledUtc", model.sampledUtc.toString(Qt::ISODateWithMs)},
        {"finishedUtc", evidence.finishedUtc.toString(Qt::ISODateWithMs)},
        {"status", QString::fromLatin1(OnlineStatusKey(model.status))},
        {"associationClosed", true}, {"budget", budget}, {"requests", model.requests},
        {"directoryPages", model.pages}, {"categories", categories}}).toJson(QJsonDocument::Indented);
}

QString ModelReadConnectionService::ExportReadingReport(const ModelReadConnectionEvidence& evidence, const QString& path)
{
    const QFileInfo target(path);
    if (target.suffix().compare("json", Qt::CaseInsensitive) != 0 || target.fileName().contains(':'))
        return "json-extension-required";
    if (target.exists() || target.isSymLink())
        return "destination-exists";
    const auto bytes = ReadingReport(evidence);
    if (bytes.isEmpty())
        return "no-model-result";

#ifdef Q_OS_WIN
    QString stagePath;
    {
        QTemporaryFile stage(target.absoluteDir().filePath(".online-model-read.XXXXXX"));
        if (!stage.open() || stage.write(bytes) != bytes.size() || !stage.flush())
            return "write-failed";
        stagePath = stage.fileName();
        stage.setAutoRemove(false);
    }
    const auto from = QDir::toNativeSeparators(stagePath);
    const auto to = QDir::toNativeSeparators(target.absoluteFilePath());
    if (!MoveFileExW(reinterpret_cast<LPCWSTR>(from.utf16()), reinterpret_cast<LPCWSTR>(to.utf16()), MOVEFILE_WRITE_THROUGH)) {
        QFile::remove(stagePath);
        return QFileInfo::exists(path) ? "destination-exists" : "publish-failed";
    }
    return {};
#else
    return "online-export-unavailable";
#endif
}

} // namespace iec61850sim
