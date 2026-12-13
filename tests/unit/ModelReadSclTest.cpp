#include "modelread/ModelReadSclComparison.hpp"
#include "modelread/ModelReadExport.hpp"
#include "modelread/ModelReadSettingsScl.hpp"
#include "modelread/ModelReadSettingFields.hpp"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>
#include <future>

using namespace iec61850sim;
using Category = OnlineCategory;
using Difference = ModelReadDifference;

namespace {
constexpr auto Domain = "DemoDomain";

const ModelReadComparisonRow* Find(const ModelReadComparison& comparison, Category category,
    const QString& reference, const QString& field = {})
{
    const auto found = std::find_if(comparison.rows.cbegin(), comparison.rows.cend(), [&](const auto& row) {
        return row.category == category && row.reference == reference && row.field == field;
    });
    return found == comparison.rows.cend() ? nullptr : &*found;
}

struct Fixture {
    QTemporaryDir temp;
    SclAnalysisService scl;
    std::atomic_bool canceled{false};

    bool Open(bool duplicate)
    {
        QFile source(QFINDTESTDATA("../fixtures/scl/Task6Mms.scd"));
        if (!source.open(QIODevice::ReadOnly))
            return false;
        auto fixture = source.readAll();
        fixture.replace("<P type=\"OSI-TSEL\">0001</P></Address></ConnectedAP>",
            "<P type=\"OSI-TSEL\">0001</P></Address>"
            "<GSE ldInst=\"LD0\" cbName=\"EventsGo\"><Address><P type=\"APPID\">00FF</P>"
            "<P type=\"MAC-Address\">01-0C-CD-01-00-01</P></Address></GSE>"
            "</ConnectedAP>");
        fixture.replace("<ReportControl name=\"brStatus\"",
            "<GSEControl name=\"EventsGo\" type=\"GOOSE\" datSet=\"Events\" appID=\"Synthetic\" confRev=\"2\"/>\n"
            "        <SampledValueControl name=\"Samples\" datSet=\"Events\" smvID=\"SamplesId\" multicast=\"true\" confRev=\"1\"/>\n"
            "        <ReportControl name=\"brStatus\"");
        if (duplicate)
            fixture.replace("</SubNetwork>", "<ConnectedAP iedName=\"Publisher\" apName=\"Model\">"
                "<Address><P type=\"IP\">192.0.2.10</P></Address></ConnectedAP></SubNetwork>");
        const auto path = temp.filePath("P3.scd");
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(fixture) != fixture.size())
            return false;
        file.close();
        scl.Open(path);
        QElapsedTimer clock;
        clock.start();
        while (scl.state() == SclAnalysisService::State::Loading && clock.elapsed() < 3500)
            QTest::qWait(10);
        return bool(scl.snapshot());
    }

    ModelReadSclCandidates Candidates() const
    {
        return ListModelReadSclScopes(*scl.snapshot(), canceled);
    }
};

OnlineRecord Member(int ordinal, const char* item)
{
    OnlineRecord row{Domain, "LLN0$Events", "data-set-member", "ST"};
    row.memberOrdinal = ordinal;
    row.memberDomain = Domain;
    row.memberItem = QString::fromLatin1(item);
    return row;
}
} // namespace

class ModelReadSclTest final : public QObject {
    Q_OBJECT

private slots:
    void ExportSettingsSnapshot()
    {
#ifndef Q_OS_WIN
        QSKIP("Read-only report publication uses the Windows runtime");
#else
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        ModelReadExportContext context;
        auto& online = context.online;
        online.id = QUuid::createUuid();
        online.endpoint.target = "127.0.0.1";
        online.endpoint.port = 102;
        online.finishedUtc = QDateTime::fromString("2026-12-11T11:00:00.000Z", Qt::ISODateWithMs);
        online.startedUtc = online.finishedUtc.addSecs(-1);
        online.progress.settingsPlanned = 6;
        online.progress.settingsProcessed = 5;
        online.progress.settingsDenied = 1;
        online.progress.settingsSucceeded = 4;
        auto model = std::make_shared<ModelReadOnlineResult>();
        online.model = model;
        auto& settings = model->settings;
        settings.status = OnlineStatus::Limited;
        settings.directoryComplete = true;
        const auto sample = [&](const char* item, const char* fc, const char* type, const QString& raw, OnlineStatus status) {
            OnlineRecord record{"DeviceLD0", QString::fromLatin1(item), "setting-field", QString::fromLatin1(fc),
                QString::fromLatin1(type), 64, status};
            if (status != OnlineStatus::Unread)
                record.observedUtc = online.finishedUtc;
            if (status == OnlineStatus::Available)
                record.fields.append({{}, record.type, raw});
            settings.samples.append(std::move(record));
            return int(settings.samples.size() - 1);
        };
        const auto caption = QStringLiteral("\t\ufeff=SafeTest(\"quoted, string\")\ncontinued");
        settings.rows = {OnlineSetting{sample("GGIO1$SG$P$setVal", "SG", "INTEGER", "9007199254740993", OnlineStatus::Available)}};
        auto& entry = settings.rows.front();
        entry.description = sample("GGIO1$DC$P$d", "DC", "VISIBLE STRING", caption, OnlineStatus::Available);
        entry.unicodeDescription = sample("GGIO1$DC$P$dU", "DC", "MMS STRING", QStringLiteral(""), OnlineStatus::Available);
        entry.lower = sample("GGIO1$CF$P$minVal", "CF", "INTEGER", {}, OnlineStatus::Denied);
        settings.samples[entry.lower].fields.append({{}, "DATA ACCESS ERROR", {}, OnlineStatus::Denied, 3});
        entry.upper = sample("GGIO1$CF$P$maxVal", "CF", "INTEGER", {}, OnlineStatus::Unread);
        entry.activeGroup = sample("LLN0$SP$SGCB$ActSG", "SP", "UNSIGNED", "1", OnlineStatus::Available);
        auto projected = std::make_shared<SettingFileEvidence>();
        projected->status = ModelReadFileStatus::Matched;
        projected->scope = "Device / AP / Server";
        projected->fileName = "@fixture.scd";
        projected->sha256 = QByteArray(64, 'a');
        projected->rows.resize(1);
        projected->rows.front().matched = true;
        projected->rows.front().lower = SettingFileField{"-1", 13, true};
        projected->rows.front().objectDescription = SettingFileField{"File caption", 7};
        context.projected = projected;

        const auto exportFile = [&](ModelReadExportFormat format, const QString& path) {
            return ExportModelRead(context, format, Category::Model, path);
        };
        const auto bytes = [](const QString& path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };
        const auto jsonPath = folder.filePath("report.json");
        QCOMPARE(exportFile(ModelReadExportFormat::Report, jsonPath), QString());
        auto json = QJsonDocument::fromJson(bytes(jsonPath)).object();
        QCOMPARE(json["schemaVersion"].toInt(), 2);
        const auto exportedSettings = json.take("settings").toObject();
        QCOMPARE(exportedSettings["coverage"].toObject()["unattempted"].toInt(), 1);
        const auto row = exportedSettings["rows"].toArray().first().toObject();
        const auto effective = row["effective"].toObject();
        QCOMPARE(effective["value"].toObject()["value"].toString(), QString("9007199254740993"));
        QCOMPARE(effective["lower"].toObject()["source"].toString(), QString("scl"));
        QCOMPARE(effective["activeGroup"].toObject()["value"].toString(), QString("1"));
        QCOMPARE(row["observedUtc"].toString(), QString("2026-12-11T11:00:00.000Z"));
        const auto captured = row["online"].toObject();
        QCOMPARE(captured["description"].toObject()["value"].toString(), caption);
        QVERIFY(captured["unicodeDescription"].toObject()["value"].isString());
        QCOMPARE(captured["unicodeDescription"].toObject()["reason"].toString(), QString("empty-value"));
        QCOMPARE(captured["upper"].toObject()["reason"].toString(), QString("limited"));
        QCOMPARE(captured["lower"].toObject()["components"].toArray().first().toObject()["dataAccessError"].toInt(), 3);
        QCOMPARE(row["file"].toObject()["lower"].toObject()["line"].toInt(), 13);
        for (const auto* key : {"locale", "displayTimeZone", "displayOffset"})
            json.remove(key);
        json.insert("schemaVersion", 1);
        const auto v1 = folder.filePath("legacy.json");
        QCOMPARE(exportFile(ModelReadExportFormat::LegacyReport, v1), QString());
        QCOMPARE(bytes(v1), ModelReadConnectionService::ReadingReport(online));
        QCOMPARE(json, QJsonDocument::fromJson(bytes(v1)).object());

        const auto csvPath = folder.filePath("settings.csv");
        auto competing = std::async(std::launch::async, [&] { return exportFile(ModelReadExportFormat::SettingsCsv, csvPath); });
        const auto first = exportFile(ModelReadExportFormat::SettingsCsv, csvPath);
        const auto second = competing.get();
        QVERIFY((first.isEmpty() && second == "destination-exists") || (second.isEmpty() && first == "destination-exists"));
        const auto csv = bytes(csvPath);
        QVERIFY(csv.startsWith(QByteArray::fromHex("efbbbf")));
        QVERIFY(csv.contains("\"9007199254740993\""));
        QVERIFY(csv.contains("\"'-1\""));
        QVERIFY(csv.contains("\"'@fixture.scd\""));
        QVERIFY(csv.contains(QStringLiteral("\"'\t\ufeff=SafeTest(\"\"quoted, string\"\")\ncontinued\"").toUtf8()));
        QVERIFY(csv.contains("\"unread\",\"limited\""));
        QCOMPARE(exportFile(ModelReadExportFormat::SettingsCsv, csvPath), QString("destination-exists"));
        QCOMPARE(bytes(csvPath), csv);
        QCOMPARE(exportFile(ModelReadExportFormat::Report, v1), QString("destination-exists"));
        QCOMPARE(bytes(v1), ModelReadConnectionService::ReadingReport(online));
        context.stale = true;
        const auto stalePath = folder.filePath("stale.json");
        QCOMPARE(exportFile(ModelReadExportFormat::Report, stalePath), QString());
        const auto stale = QJsonDocument::fromJson(bytes(stalePath)).object()["settings"].toObject();
        QCOMPARE(stale["scl"].toObject()["status"].toString(), QString("stale"));
        QVERIFY(stale["scl"].toObject()["sha256"].toString().isEmpty());
        const auto staleLower = stale["rows"].toArray().first().toObject()["effective"].toObject()["lower"].toObject();
        QCOMPARE(staleLower["status"].toString(), QString("denied"));
        QVERIFY(!staleLower.contains("value"));
#endif
    }

    void ExactScopeAndCompleteKeys()
    {
        Fixture fixture;
        QVERIFY(fixture.Open(false));
        const auto candidates = fixture.Candidates();
        QCOMPARE(candidates.scopes.size(), 2);
        const auto scope = candidates.scopes[0];
        QVERIFY(scope.unique);
        QCOMPARE(scope.address, "192.0.2.10");
        QCOMPARE(scope.server, candidates.scopes[1].server);
        QVERIFY(scope.accessPoint != candidates.scopes[1].accessPoint);
        auto online = std::make_shared<ModelReadOnlineResult>();
        auto& model = online->categories[int(Category::Model)];
        model.status = OnlineStatus::Available;
        model.records = {{Domain, {}, "logical-device"}, {Domain, "LLN0", "logical-node"},
            {Domain, "GGIO2", "logical-node"}, {Domain, "LLN0$ST", "functional-constraint"}};
        auto& sets = online->categories[int(Category::DataSets)];
        sets.status = OnlineStatus::Partial;
        sets.records = {{Domain, "LLN0$Events", "data-set"}, Member(1, "GGIO1$ST$Ind1$stVal"),
            Member(2, "GGIO1$MX$Ind1$stVal")};
        auto& reports = online->categories[int(Category::Reports)];
        reports.status = OnlineStatus::Partial;
        OnlineRecord report{Domain, "LLN0$BR$brStatus01", "control-block", "BR"};
        report.fields = {{"RptID", "VISIBLE_STRING", "CustomReport01"},
            {"ConfRev", "UNSIGNED", "2"}, {"DatSet", "VISIBLE_STRING", {}, OnlineStatus::Denied, 3}};
        reports.records = {report};
        auto& goose = online->categories[int(Category::Goose)];
        goose.status = OnlineStatus::Available;
        OnlineRecord control{Domain, "LLN0$GO$EventsGo", "control-block", "GO"};
        control.fields = {{"GoID", "VISIBLE_STRING", "Synthetic"}, {"ConfRev", "UNSIGNED", "2"},
            {"DstAddress$APPID", "UNSIGNED", "255"}, {"DstAddress$Addr", "OCTET_STRING", "01:0C:CD:01:00:01"}};
        goose.records = {control};
        online->categories[int(Category::Sv)].status = OnlineStatus::Available;
        ModelReadConnectionEvidence evidence;
        evidence.endpoint.target = scope.address;
        evidence.model = online;
        auto result = CompareModelRead(*fixture.scl.snapshot(), evidence, scope, fixture.canceled);
        QVERIFY(result.scopeMatched);
        const auto expect = [&](Category cat, const QString& reference, Difference verdict, const QString& field = {}) {
            const auto* row = Find(result, cat, reference, field);
            QVERIFY2(row, qPrintable(reference + " " + field));
            QCOMPARE(row->difference, verdict);
            if (!row->declared.isEmpty()) {
                QVERIFY(row->node != Scl::NoNode);
                QVERIFY(fixture.scl.snapshot()->analysis.document->nodes[row->node].source.line > 0);
            }
        };
        expect(Category::Model, "DemoDomain/LLN0", Difference::Same);
        expect(Category::Model, "DemoDomain/GGIO1", Difference::FileOnly);
        expect(Category::Model, "DemoDomain/GGIO2", Difference::OnlineOnly);
        expect(Category::Model, "DemoDomain/LLN0$ST", Difference::Incomparable);
        expect(Category::DataSets, "DemoDomain/LLN0$Events [1] → DemoDomain/GGIO1$ST$Ind1$stVal", Difference::Same);
        expect(Category::DataSets, "DemoDomain/LLN0$Events [2] → DemoDomain/GGIO1$ST$Ind1$stVal", Difference::Incomparable);
        expect(Category::DataSets, "DemoDomain/LLN0$Events [2] → DemoDomain/GGIO1$MX$Ind1$stVal", Difference::OnlineOnly);
        expect(Category::Reports, "DemoDomain/LLN0$BR$brStatus01", Difference::Same, "RptID");
        expect(Category::Reports, "DemoDomain/LLN0$BR$brStatus01", Difference::Different, "ConfRev");
        expect(Category::Reports, "DemoDomain/LLN0$BR$brStatus02", Difference::Incomparable);
        expect(Category::Goose, "DemoDomain/LLN0$GO$EventsGo", Difference::Same, "DstAddress$APPID");
        expect(Category::Goose, "DemoDomain/LLN0$GO$EventsGo", Difference::Same, "DstAddress$Addr");
        expect(Category::Sv, "DemoDomain/LLN0$MS$Samples", Difference::FileOnly);
        const auto capped = CompareModelRead(*fixture.scl.snapshot(), evidence, scope, fixture.canceled, 2);
        QVERIFY(capped.limited);
        QCOMPARE(capped.rows.size(), 2);
        const auto wrongAp = CompareModelRead(*fixture.scl.snapshot(), evidence, candidates.scopes[1], fixture.canceled);
        QVERIFY(!wrongAp.scopeMatched);
        QVERIFY(std::all_of(wrongAp.rows.cbegin(), wrongAp.rows.cend(), [](const auto& row) {
            return row.difference == Difference::Incomparable;
        }));
    }

    void DuplicateAndCancel()
    {
        Fixture fixture;
        QVERIFY(fixture.Open(true));
        const auto candidates = fixture.Candidates();
        QCOMPARE(candidates.scopes.size(), 3);
        QCOMPARE(std::count_if(candidates.scopes.cbegin(), candidates.scopes.cend(), [](const auto& scope) {
            return scope.address == "192.0.2.10" && !scope.unique;
        }), 2);
        ModelReadConnectionEvidence online;
        online.model = std::make_shared<ModelReadOnlineResult>();
        online.endpoint.target = "192.0.2.10";
        Scl::TaskControl task;
        const auto projection = ProjectSettingFileEvidence(*fixture.scl.snapshot(), online, std::nullopt, task);
        QCOMPARE(projection.status, ModelReadFileStatus::Ambiguous);
        QVERIFY(projection.rows.isEmpty());
        const auto modelPage = ProjectModelReadDescriptions(online, fixture.scl.snapshot(), false, std::nullopt, {}, task);
        QCOMPARE(modelPage.fileStatus, ModelReadFileStatus::Ambiguous);
        QVERIFY(modelPage.scope.isEmpty());
        fixture.canceled.store(true);
        QVERIFY(fixture.Candidates().scopes.isEmpty());
    }

    void TerminologyAndCollectionReport()
    {
        ModelReadTerminology terminology;
        const auto abbreviation = terminology.Lookup({"abbreviation", "CT"});
        QCOMPARE(abbreviation.name, QStringLiteral("电流互感器"));
        QVERIFY(abbreviation.evidence.contains("PDF 5"));
        QCOMPARE(terminology.Lookup({"do", "Mod", {}, "LLN0", {}, {}, {}, "INC"}).name, QStringLiteral("模式"));
        QVERIFY(terminology.Lookup({"do", "Mod", {}, "TCTR", {}, {}, {}, "INC"}).name.isEmpty());
        QVERIFY(terminology.BusinessName("TCTR1$ST$Mod$stVal", nullptr).contextRequired);
        QVERIFY(terminology.Lookup({"do", "Mod", {}, "LLN0"}).name.isEmpty());
        QVERIFY(terminology.Lookup({"da", "q", {}, {}, {}, {}, "ST", "INC"}).name.isEmpty());
        QVERIFY(terminology.Lookup({"do", "ARtg", {}, "TCTR", {}, {}, {}, "ASG"}).name.isEmpty());
        QVERIFY(!IsModelReadSpecificName("TCTR1$SP$ARtg$setMag$f", "CT"));
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        ModelReadTerminology unavailable(folder.filePath("absent.sqlite"));
        QVERIFY(unavailable.Lookup({"abbreviation", "CT"}).name.isEmpty());
        QVERIFY(!QFile::exists(folder.filePath("absent.sqlite")));

        ModelReadConnectionEvidence online;
        online.fullRead = true;
        online.id = QUuid::createUuid();
        online.finishedUtc = QDateTime::currentDateTimeUtc();
        auto model = std::make_shared<ModelReadOnlineResult>();
        model->categories[int(OnlineCategory::Model)].records.append({Domain, "LLN0", "logical-node"});
        model->batches.append({QUuid::createUuid(), online.finishedUtc, online.finishedUtc, 4, 2, ReadStop::None});
        online.model = model;
        Scl::TaskControl task;
        const auto page = ProjectModelReadDescriptions(online, {}, false, {}, {0}, task);
        QCOMPARE(page.records.value(0).standardName.name, QStringLiteral("逻辑节点零"));

        for (const auto format : {ModelReadExportFormat::Report, ModelReadExportFormat::ReportV2, ModelReadExportFormat::LegacyReport}) {
            const auto version = format == ModelReadExportFormat::Report ? 3 : format == ModelReadExportFormat::ReportV2 ? 2 : 1;
            const auto path = folder.filePath(QString::number(version) + ".json");
            QCOMPARE(ExportModelRead({online}, format, OnlineCategory::Model, path), QString());
            QFile report(path);
            QVERIFY(report.open(QIODevice::ReadOnly));
            const auto json = QJsonDocument::fromJson(report.readAll()).object();
            QCOMPARE(json.value("schemaVersion").toInt(), version);
            QCOMPARE(json.contains("collection"), version == 3);
            QCOMPARE(json.contains("settings"), version >= 2);
        }
    }

    void LimitPresentation()
    {
        OnlineSettingsResult settings;
        settings.directoryComplete = true;
        OnlineSetting entry;
        const auto sample = [&](const char* item, const char* type, const QString& value) {
            OnlineRecord record{Domain, item, "setting-field", "SP", type};
            record.fields.append({{}, type, value});
            settings.samples.append(record);
            return int(settings.samples.size()) - 1;
        };
        entry.value = sample("LLN0$SP$P$setVal", "INTEGER", "0");
        entry.lower = sample("LLN0$CF$P$minVal", "INTEGER", "0");
        entry.upper = sample("LLN0$CF$P$maxVal", "INTEGER", "0");
        SettingFileRow file;
        SettingRow row{settings, entry, file};
        QCOMPARE(row.Observation(entry.value).value, QString("0"));
        auto bounds = row.Bounds();
        QVERIFY(bounds.lower.value.isNull() && bounds.upper.value.isNull());
        QCOMPARE(QByteArray(bounds.reason), QByteArray("range-order-unconfirmed"));
        QCOMPARE(row.Observation(entry.lower).value, QString("0"));
        QCOMPARE(row.Observation(entry.upper).value, QString("0"));
        const auto lower = entry.lower;
        entry.lower = OnlineSetting::Missing;
        bounds = row.Bounds();
        QVERIFY(bounds.lower.value.isNull());
        QCOMPARE(bounds.upper.value, QString("0"));
        file.lower = SettingFileField{"-1", 17, false};
        bounds = row.Bounds();
        QVERIFY(bounds.lower.value.isNull() && bounds.upper.value.isNull());
        QCOMPARE(QByteArray(bounds.reason), QByteArray("mixed-sources"));
        entry.lower = lower;
        bounds = row.Bounds();
        QVERIFY(bounds.lower.value.isNull() && bounds.upper.value.isNull());
        QCOMPARE(QByteArray(bounds.reason), QByteArray("limit-source-conflict"));
        file.lower.reset();
        settings.samples[entry.upper].fields.front().value = "10";
        bounds = row.Bounds();
        QCOMPARE(bounds.lower.value, QString("0"));
        QCOMPARE(bounds.upper.value, QString("10"));
        entry.value = sample("LLN0$SP$B$setVal", "BOOLEAN", "false");
        QCOMPARE(row.Observation(entry.value).value, QString("false"));
        QCOMPARE(QByteArray(row.Bounds().status), QByteArray("not-applicable"));
        entry.value = sample("LLN0$SP$S$setVal", "VISIBLE STRING", QStringLiteral(""));
        QVERIFY(!row.Observation(entry.value).value.isNull() && row.Observation(entry.value).value.isEmpty());
        QCOMPARE(QByteArray(row.Observation(entry.value).reason), QByteArray("empty-value"));
        QCOMPARE(SelectModelReadName("GGIO1$SP$Pickup$setVal", {}, QStringLiteral("启动电流"),
            "Online pickup", {}).text, QStringLiteral("启动电流"));
    }
};

QTEST_GUILESS_MAIN(ModelReadSclTest)
#include "ModelReadSclTest.moc"
