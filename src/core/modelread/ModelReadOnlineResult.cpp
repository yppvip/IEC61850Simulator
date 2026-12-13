#include "ModelReadConnectionService.hpp"
#include "ModelReadExportIO.hpp"
#include "CsvRecord.hpp"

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
QJsonObject RecordJson(const OnlineRecord& record, bool includeAssociation = false)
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
    if (includeAssociation && !record.association.isNull())
        json.insert("association", record.association.toString(QUuid::WithoutBraces));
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

const char* ReadStopKey(ReadStop reason)
{
    switch (reason) {
    case ReadStop::None: return "";
    case ReadStop::Requests: return "request-budget";
    case ReadStop::Pages: return "page-budget";
    case ReadStop::Records: return "record-budget";
    case ReadStop::Bytes: return "value-byte-budget";
    case ReadStop::Time: return "elapsed-budget";
    case ReadStop::Batches: return "batch-budget";
    case ReadStop::Timeout: return "request-timeout";
    case ReadStop::Disconnected: return "disconnected";
    case ReadStop::Identity: return "model-identity";
    case ReadStop::Canceled: return "canceled";
    case ReadStop::Directory: return "directory-unavailable";
    case ReadStop::Plan: return "field-plan-budget";
    }
    return "";
}

QJsonObject ModelReadCollection(const ModelReadConnectionEvidence& evidence)
{
    const auto& model = *evidence.model;
    QJsonArray batches, samples, groups;
    QJsonObject fieldStatus;
    const auto utc = [](const QDateTime& time) { return time.toString(Qt::ISODateWithMs); };
    const auto id = [](const QUuid& uuid) { return uuid.toString(QUuid::WithoutBraces); };
    for (const auto& batch : model.batches) {
        batches.append(QJsonObject{{"id", id(batch.id)}, {"startedUtc", utc(batch.startedUtc)},
            {"finishedUtc", utc(batch.finishedUtc)}, {"requests", batch.requests}, {"pageRequests", batch.pages},
            {"stop", QString::fromLatin1(ReadStopKey(batch.stop))}});
    }
    for (const auto& sample : model.settings.samples) {
        const auto status = QString::fromLatin1(OnlineStatusKey(sample.status));
        fieldStatus.insert(status, fieldStatus.value(status).toInt() + 1);
        auto entry = RecordJson(sample, true);
        if (sample.sampledGroup > 0)
            entry.insert("sampledGroup", int(sample.sampledGroup));
        if (sample.sampledGroupCount > 0)
            entry.insert("sampledGroupCount", int(sample.sampledGroupCount));
        samples.append(entry);
    }
    for (const auto& group : model.groups) {
        QJsonObject entry{{"association", id(group.association)}, {"domain", group.domain},
            {"startedUtc", utc(group.startedUtc)}, {"finishedUtc", utc(group.finishedUtc)}};
        if (group.before > 0)
            entry.insert("before", int(group.before));
        if (group.after > 0)
            entry.insert("after", int(group.after));
        if (group.count > 0)
            entry.insert("count", int(group.count));
        groups.append(entry);
    }
    return {{"batches", batches}, {"stop", QString::fromLatin1(ReadStopKey(model.stop))}, {"groupObservations", groups},
        {"domainScope", evidence.domainScope},
        {"resumable", model.resumable}, {"planFrozen", model.planFrozen},
        {"directoryComplete", model.settings.directoryComplete},
        {"retainedRecords", model.retainedRecords}, {"retainedValueBytes", qint64(model.retainedValueBytes)},
        {"modelRecords", int(model.categories[int(OnlineCategory::Model)].records.size())},
        {"settingsRows", int(model.settings.rows.size())}, {"fieldsPlanned", evidence.progress.settingsPlanned},
        {"fieldsAttempted", evidence.progress.settingsProcessed}, {"fieldStatuses", fieldStatus}, {"samples", samples}};
}

QString ModelReadConnectionService::ExportCollectionReport(const ModelReadConnectionEvidence& evidence, const QString& path)
{
    if (!evidence.model || !evidence.fullRead || !evidence.finishedUtc.isValid())
        return "no-model-result";
    auto report = LegacyModelReadReport(evidence, true);
    report.insert("schemaVersion", 3);
    report.insert("collection", ModelReadCollection(evidence));
    return WriteOnlineExport(path, QJsonDocument(report).toJson(QJsonDocument::Indented), "json");
}

QJsonObject LegacyModelReadReport(const ModelReadConnectionEvidence& evidence, bool includeAssociations)
{
    if (!evidence.model || !evidence.finishedUtc.isValid())
        return {};
    const auto& model = *evidence.model;
    QJsonObject categories;
    for (int i = 0; i < int(OnlineCategory::Count); ++i) {
        const auto& category = model.categories[i];
        QJsonArray records;
        for (const auto& record : category.records)
            records.append(RecordJson(record, includeAssociations));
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
    return {{"schemaVersion", 1}, {"source", "MMS_ONLINE_READ_ONLY"},
        {"session", evidence.id.toString(QUuid::WithoutBraces)}, {"endpoint", endpoint},
        {"startedUtc", evidence.startedUtc.toString(Qt::ISODateWithMs)},
        {"sampledUtc", model.sampledUtc.toString(Qt::ISODateWithMs)},
        {"finishedUtc", evidence.finishedUtc.toString(Qt::ISODateWithMs)},
        {"status", QString::fromLatin1(OnlineStatusKey(model.status))},
        {"associationClosed", true}, {"budget", budget}, {"requests", model.requests},
        {"directoryPages", model.pages}, {"categories", categories}};
}

QByteArray ModelReadConnectionService::ReadingReport(const ModelReadConnectionEvidence& evidence)
{
    const auto report = LegacyModelReadReport(evidence);
    return report.isEmpty() ? QByteArray{} : QJsonDocument(report).toJson(QJsonDocument::Indented);
}

QString ModelReadConnectionService::ExportReadingReport(const ModelReadConnectionEvidence& evidence, const QString& path)
{
    return WriteOnlineExport(path, ReadingReport(evidence), "json");
}

QString ModelReadConnectionService::ExportCategoryCsv(const ModelReadConnectionEvidence& evidence,
    OnlineCategory category, const QString& path)
{
    if (!evidence.model || !evidence.finishedUtc.isValid() || int(category) < 0 || category >= OnlineCategory::Count)
        return "no-model-result";
    const auto& group = evidence.model->categories[int(category)];
    QByteArray bytes = QByteArray::fromHex("efbbbf")
        + "source,session,endpoint,category,categoryStatus,kind,domain,item,fc,memberOrdinal,memberDomain,memberItem,"
          "arrayIndex,component,mmsType,mmsTypeSize,field,value,status,service,mmsError,dataAccessError,observedUtc\r\n";
    const QStringList context{"MMS_ONLINE_READ_ONLY", evidence.id.toString(QUuid::WithoutBraces),
        evidence.endpoint.target + ':' + QString::number(evidence.endpoint.port),
        QString::fromLatin1(OnlineCategoryKey(category)), QString::fromLatin1(OnlineStatusKey(group.status))};
    const auto number = [](int n) { return n < 0 ? QString() : QString::number(n); };
    const auto append = [&bytes, &context](QStringList cells) { bytes += CsvRecord(context + cells); };
    append({"scope", {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {},
        QString::fromLatin1(OnlineStatusKey(evidence.model->status)), {}, {}, {},
        evidence.finishedUtc.toString(Qt::ISODateWithMs)});
    for (const auto& row : group.records) {
        const QStringList identity{row.kind, row.domain, row.item, row.fc, number(row.memberOrdinal ? row.memberOrdinal : -1),
            row.memberDomain, row.memberItem, number(row.arrayIndex), row.component};
        append(identity + QStringList{row.type, number(row.typeSize), {}, {},
            QString::fromLatin1(OnlineStatusKey(row.status)), row.service, number(row.serviceError), {},
            row.observedUtc.toString(Qt::ISODateWithMs)});
        for (const auto& field : row.fields)
            append(identity + QStringList{field.type, {}, field.name,
                field.status == OnlineStatus::Available ? field.value : QString(),
                QString::fromLatin1(OnlineStatusKey(field.status)), row.service, number(row.serviceError),
                number(field.accessError), row.observedUtc.toString(Qt::ISODateWithMs)});
    }
    for (const auto& issue : group.issues)
        append({"issue", issue.domain, issue.item, {}, {}, {}, {}, {}, {}, {}, {}, {}, {},
            QString::fromLatin1(OnlineStatusKey(issue.status)), issue.service, number(issue.serviceError), {}, {}});
    return WriteOnlineExport(path, bytes, "csv");
}

QString WriteOnlineExport(const QString& path, const QByteArray& bytes, const QString& suffix)
{
    const QFileInfo target(path);
    if (target.suffix().compare(suffix, Qt::CaseInsensitive) != 0 || target.fileName().contains(':'))
        return suffix + "-extension-required";
    if (target.exists() || target.isSymLink())
        return "destination-exists";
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
        const auto error = GetLastError();
        QFile::remove(stagePath);
        return error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS || QFileInfo::exists(path)
            ? "destination-exists" : "publish-failed";
    }
    return {};
#else
    return "online-export-unavailable";
#endif
}
} // namespace iec61850sim
