#include "modelread/ModelReadSclComparison.hpp"
#include "modelread/ModelReadSettingsScl.hpp"

#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>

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
};

QTEST_GUILESS_MAIN(ModelReadSclTest)
#include "ModelReadSclTest.moc"
