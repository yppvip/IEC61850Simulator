#include "ModelReadExport.hpp"

#include "CsvRecord.hpp"
#include "ModelReadExportIO.hpp"
#include "ModelReadSettingFields.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QVariant>

namespace iec61850sim {
namespace {
const char* SourceKey(SettingSource source)
{
    switch (source) {
    case SettingSource::None: return "none";
    case SettingSource::Online: return "online";
    case SettingSource::File: return "scl";
    case SettingSource::FileObject: return "scl-object";
    case SettingSource::OnlineAndFile: return "online-with-scl-enums";
    case SettingSource::FileAndDefault: return "scl-with-rule-default";
    case SettingSource::Standard: return "standard";
    }
    return "none";
}

const char* TypeKey(SettingType type)
{
    switch (type) {
    case SettingType::Numeric: return "numeric";
    case SettingType::Enumeration: return "enum";
    case SettingType::Boolean: return "boolean";
    case SettingType::Composite: return "composite";
    case SettingType::Other: return "other";
    }
    return "other";
}

const char* FileStatusKey(ModelReadFileStatus status)
{
    switch (status) {
    case ModelReadFileStatus::NoFile: return "no-file";
    case ModelReadFileStatus::Stale: return "stale";
    case ModelReadFileStatus::Unmatched: return "unmatched";
    case ModelReadFileStatus::Ambiguous: return "ambiguous";
    case ModelReadFileStatus::Matched: return "matched";
    case ModelReadFileStatus::Limited: return "limited";
    }
    return "unmatched";
}

QString Timestamp(const QDateTime& utc)
{
    return utc.isValid() ? utc.toUTC().toString(Qt::ISODateWithMs) : QString();
}

QJsonObject Choice(const SettingChoice& value)
{
    QJsonObject result{{"source", SourceKey(value.source)}, {"status", value.status}};
    if (!value.value.isNull())
        result.insert("value", value.value);
    if (*value.reason)
        result.insert("reason", value.reason);
    return result;
}

QJsonObject Observation(const SettingRow& row, int index, bool applicable = true)
{
    if (!applicable)
        return {{"source", "none"}, {"status", "not-applicable"}};
    auto result = Choice(row.Observation(index));
    const auto* sample = row.Sample(index);
    if (!sample)
        return result;
    result.insert("domain", sample->domain);
    result.insert("item", sample->item);
    result.insert("fc", sample->fc);
    result.insert("mmsType", sample->type);
    if (sample->typeSize >= 0)
        result.insert("mmsTypeSize", sample->typeSize);
    if (!sample->service.isEmpty())
        result.insert("service", sample->service);
    if (sample->serviceError >= 0)
        result.insert("mmsError", sample->serviceError);
    if (sample->observedUtc.isValid())
        result.insert("observedUtc", Timestamp(sample->observedUtc));
    QJsonArray components;
    for (const auto& field : sample->fields) {
        QJsonObject raw{{"component", field.name}, {"mmsType", field.type}, {"status", OnlineStatusKey(field.status)}};
        if (field.status == OnlineStatus::Available || !field.value.isEmpty())
            raw.insert("value", field.value);
        if (field.status != OnlineStatus::Available)
            raw.insert("reason", OnlineStatusKey(field.status));
        if (field.accessError >= 0)
            raw.insert("dataAccessError", field.accessError);
        components.append(raw);
    }
    if (!components.isEmpty())
        result.insert("components", components);
    return result;
}

QJsonObject FileField(const std::optional<SettingFileField>& field, const char* missing)
{
    if (!field)
        return {{"source", "none"}, {"status", "unknown"}, {"reason", missing}};
    return {{"value", field->value}, {"source", field->fromTemplate ? "scl-template" : "scl-instance"},
        {"line", field->line}, {"status", "available"}};
}

QJsonObject RowReport(const SettingRow& row, const SettingFileEvidence& evidence, bool includeStandard)
{
    const auto& value = row.Value();
    const auto& entry = row.entry;
    const auto& file = row.file;
    const auto bounds = row.Bounds();
    const auto group = row.Group();
    const auto unit = row.Unit();
    const auto description = row.Description(includeStandard);
    const bool sg = value.fc == "SG";
    const bool numeric = row.Type() == SettingType::Numeric || row.Type() == SettingType::Enumeration;
    const auto* fileMissing = file.matched ? "no-confirmed-file-field"
        : evidence.status == ModelReadFileStatus::Matched ? "file-reference-unconfirmed" : FileStatusKey(evidence.status);
    QJsonObject fileFields{{"attributeDescription", FileField(file.description, fileMissing)},
        {"objectDescription", FileField(file.objectDescription, fileMissing)}, {"value", FileField(file.value, fileMissing)},
        {"lower", FileField(file.lower, fileMissing)}, {"upper", FileField(file.upper, fileMissing)},
        {"enumLiteral", FileField(file.enumValue, fileMissing)}, {"unitLiteral", FileField(file.unitLiteral, fileMissing)},
        {"multiplierLiteral", FileField(file.multiplierLiteral, fileMissing)}, {"unit", FileField(file.fileUnit, fileMissing)}};
    if (file.fileUnit) {
        auto declared = fileFields["unit"].toObject();
        declared.insert("multiplierRuleDefault", file.unitDefault);
        if (file.multiplierLine > 0)
            declared.insert("multiplierLine", file.multiplierLine);
        fileFields.insert("unit", declared);
    }
    auto interpretedGroup = Choice({group.active ? QString::number(*group.active) : QString(),
        group.active ? SettingSource::Online : SettingSource::None,
        group.active ? "available" : sg ? "unknown" : "not-applicable", group.active || !sg ? "" : group.reason});
    if (group.count)
        interpretedGroup.insert("groupCount", qint64(*group.count));
    auto interpretedValue = Choice(row.Observation(entry.value));
    if (row.Type() == SettingType::Composite)
        interpretedValue.insert("componentCount", int(value.fields.size()));
    if (row.Type() == SettingType::Enumeration && !file.enumValue)
        interpretedValue.insert("enumReason", "enum-literal-unconfirmed");
    return {{"domain", value.domain}, {"item", value.item}, {"fc", value.fc}, {"observedUtc", Timestamp(value.observedUtc)},
        {"status", OnlineStatusKey(value.status)}, {"mmsType", value.type}, {"mmsTypeSize", value.typeSize},
        {"typeCategory", TypeKey(row.Type())}, {"sclMatched", file.matched}, {"cdc", file.cdc}, {"sclBasicType", file.basicType},
        {"effective", QJsonObject{{"value", interpretedValue}, {"description", Choice(description)}, {"unit", Choice(unit)},
            {"lower", Choice(bounds.lower)}, {"upper", Choice(bounds.upper)},
            {"limits", QJsonObject{{"status", bounds.status}, {"reason", bounds.reason}}}, {"activeGroup", interpretedGroup}}},
        {"online", QJsonObject{{"value", Observation(row, entry.value)}, {"description", Observation(row, entry.description)},
            {"unicodeDescription", Observation(row, entry.unicodeDescription)}, {"siUnit", Observation(row, entry.siUnit, numeric)},
            {"multiplier", Observation(row, entry.multiplier, numeric)}, {"lower", Observation(row, entry.lower, numeric)},
            {"upper", Observation(row, entry.upper, numeric)}, {"activeGroup", Observation(row, entry.activeGroup, sg)},
            {"groupCount", Observation(row, entry.groupCount, sg)}}}, {"file", fileFields}};
}

QJsonObject SettingsReport(const ModelReadConnectionEvidence& online, const SettingFileEvidence& file, bool includeStandard)
{
    const auto& settings = online.model->settings;
    const auto& progress = online.progress;
    QJsonArray rows;
    for (int i = 0; i < settings.rows.size(); ++i)
        rows.append(RowReport({settings, settings.rows[i], SettingFileAt(&file, i)}, file, includeStandard));
    return {{"status", OnlineStatusKey(settings.status)}, {"recordCount", int(settings.rows.size())},
        {"coverage", QJsonObject{{"directoryComplete", settings.directoryComplete}, {"planLimited", settings.planLimited},
            {"untypedCandidates", settings.untypedCandidates}, {"planned", progress.settingsPlanned}, {"processed", progress.settingsProcessed},
            {"succeeded", progress.settingsSucceeded}, {"denied", progress.settingsDenied},
            {"otherFailures", progress.settingsProcessed - progress.settingsSucceeded - progress.settingsDenied},
            {"unattempted", progress.settingsPlanned - progress.settingsProcessed}}},
        {"scl", QJsonObject{{"status", FileStatusKey(file.status)}, {"scope", file.scope}, {"fileName", file.fileName},
            {"sha256", QString::fromLatin1(file.sha256)}}}, {"rows", rows}};
}

QByteArray SettingsCsv(const ModelReadExportContext& context, const QJsonObject& settings)
{
    QByteArray bytes = QByteArray::fromHex("efbbbf")
        + "schemaVersion,source,session,endpoint,category,categoryStatus,locale,displayTimeZone,displayOffset,"
          "domain,item,fc,mmsType,mmsTypeSize,typeCategory,settingStatus,settingObservedUtc,cdc,sclBasicType,"
          "layer,field,component,value,status,reason,fieldSource,sourceDomain,sourceItem,sourceFc,sourceType,sourceTypeSize,"
          "service,observedUtc,mmsError,dataAccessError,fileName,fileSha256,fileScope,line,multiplierLine,multiplierRuleDefault,"
          "groupCount,componentCount,enumReason\r\n";
    const auto& online = context.online;
    const auto scl = settings["scl"].toObject();
    const QStringList common{"2", "MMS_ONLINE_READ_ONLY", online.id.toString(QUuid::WithoutBraces),
        online.endpoint.target + ':' + QString::number(online.endpoint.port), "settings", settings["status"].toString(),
        context.locale, context.displayTimeZone, context.displayOffset};
    const QStringList noIdentity(10, QString());
    const auto text = [](const QJsonObject& json, const char* key) { return json[QLatin1StringView(key)].toVariant().toString(); };
    const auto append = [&](const QStringList& identity, const QString& layer, const QString& field, const QJsonObject& detail) {
        bytes += CsvRecord(common + identity + QStringList{layer, field, text(detail, "component"), text(detail, "value"),
            text(detail, "status"), text(detail, "reason"), text(detail, "source"), text(detail, "domain"), text(detail, "item"),
            text(detail, "fc"), text(detail, "mmsType"), text(detail, "mmsTypeSize"), text(detail, "service"), text(detail, "observedUtc"),
            text(detail, "mmsError"), text(detail, "dataAccessError"), scl["fileName"].toString(), scl["sha256"].toString(), scl["scope"].toString(),
            text(detail, "line"), text(detail, "multiplierLine"), text(detail, "multiplierRuleDefault"), text(detail, "groupCount"),
            text(detail, "componentCount"), text(detail, "enumReason")});
    };
    append(noIdentity, "scope", "recordCount", {{"status", settings["status"]}, {"value", settings["recordCount"]},
        {"observedUtc", Timestamp(online.finishedUtc)}});
    append(noIdentity, "scope", "scl", {{"status", scl["status"]}});
    const auto coverage = settings["coverage"].toObject();
    for (auto i = coverage.begin(); i != coverage.end(); ++i)
        append(noIdentity, "scope", i.key(), {{"value", i.value()}});
    for (const auto entry : settings["rows"].toArray()) {
        const auto row = entry.toObject();
        const QStringList identity{text(row, "domain"), text(row, "item"), text(row, "fc"), text(row, "mmsType"),
            text(row, "mmsTypeSize"), text(row, "typeCategory"), text(row, "status"), text(row, "observedUtc"),
            text(row, "cdc"), text(row, "sclBasicType")};
        for (const auto* layer : {"effective", "online", "file"}) {
            const auto fields = row[QLatin1StringView(layer)].toObject();
            for (auto i = fields.begin(); i != fields.end(); ++i) {
                const auto detail = i.value().toObject();
                append(identity, QString::fromLatin1(layer), i.key(), detail);
                for (const auto part : detail["components"].toArray()) {
                    auto component = detail;
                    component.insert("value", QJsonValue::Undefined);
                    component.insert("reason", QJsonValue::Undefined);
                    const auto raw = part.toObject();
                    for (auto f = raw.begin(); f != raw.end(); ++f)
                        component.insert(f.key(), f.value());
                    append(identity, "component", i.key(), component);
                }
            }
        }
    }
    return bytes;
}
}

QString ExportModelRead(const ModelReadExportContext& context, ModelReadExportFormat format, OnlineCategory category, const QString& path)
{
    const auto& online = context.online;
    if (format == ModelReadExportFormat::LegacyReport)
        return ModelReadConnectionService::ExportReadingReport(online, path);
    if (format == ModelReadExportFormat::CategoryCsv)
        return ModelReadConnectionService::ExportCategoryCsv(online, category, path);
    if (!online.model || !online.finishedUtc.isValid())
        return "no-model-result";
    SettingFileEvidence projection;
    if (context.stale)
        projection.status = ModelReadFileStatus::Stale;
    else if (!context.projected && context.snapshot) {
        Scl::TaskControl task;
        projection = ProjectSettingFileEvidence(*context.snapshot, online, context.scope, task);
    }
    const auto& file = context.projected && !context.stale ? *context.projected : projection;
    const bool collectionReport = online.fullRead && format == ModelReadExportFormat::Report;
    const auto settings = SettingsReport(online, file, true);
    if (format == ModelReadExportFormat::SettingsCsv)
        return WriteOnlineExport(path, SettingsCsv(context, settings), "csv");
    auto report = LegacyModelReadReport(online, collectionReport);
    report.insert("schemaVersion", collectionReport ? 3 : 2);
    if (collectionReport) {
        auto collection = ModelReadCollection(online);
        collection.insert("fileProjection", QString::fromLatin1(FileStatusKey(file.status)));
        QJsonArray names;
        for (int i = 0; i < file.rows.size() && i < online.model->settings.rows.size(); ++i) {
            const auto& term = file.rows[i].standardName;
            if (term.name.isEmpty())
                continue;
            const auto& sample = online.model->settings.samples[online.model->settings.rows[i].value];
            names.append(QJsonObject{{"domain", sample.domain}, {"item", sample.item},
                {"name", term.name}, {"evidence", term.evidence}});
        }
        collection.insert("standardNames", names);
        const auto& records = online.model->categories[int(OnlineCategory::Model)].records;
        QVector<int> indexes;
        indexes.reserve(records.size());
        for (int i = 0; i < records.size(); ++i)
            indexes.append(i);
        Scl::TaskControl task;
        const auto descriptions = ProjectModelReadDescriptions(online, context.snapshot, context.stale, context.scope, indexes, task);
        QJsonArray modelNames;
        for (int i = 0; i < records.size(); ++i) {
            const auto found = descriptions.records.constFind(i);
            if (found == descriptions.records.cend() || (found->name.text.isEmpty() && !found->standardName.contextRequired))
                continue;
            QJsonObject name{{"domain", records[i].domain}, {"item", records[i].item}, {"fc", records[i].fc}};
            if (!found->name.text.isEmpty()) {
                name.insert("name", found->name.text);
                switch (found->name.source) {
                case ModelReadNameSource::Online: name.insert("source", "online"); break;
                case ModelReadNameSource::Attribute: name.insert("source", "scl"); break;
                case ModelReadNameSource::Object: name.insert("source", "scl-object"); break;
                case ModelReadNameSource::Standard: name.insert("source", "standard"); break;
                case ModelReadNameSource::None: break;
                }
            }
            if (!found->standardName.evidence.isEmpty())
                name.insert("standardEvidence", found->standardName.evidence);
            if (found->standardName.contextRequired)
                name.insert("termReason", "term-context-required");
            modelNames.append(name);
        }
        collection.insert("modelNames", modelNames);
        collection.insert("modelFileProjection", QString::fromLatin1(FileStatusKey(descriptions.fileStatus)));
        report.insert("collection", collection);
    }
    report.insert("locale", context.locale);
    report.insert("displayTimeZone", context.displayTimeZone);
    report.insert("displayOffset", context.displayOffset);
    report.insert("settings", settings);
    return WriteOnlineExport(path, QJsonDocument(report).toJson(QJsonDocument::Indented), "json");
}

} // namespace iec61850sim
