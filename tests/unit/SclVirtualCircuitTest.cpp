#include "SclVirtualCircuitQuery.hpp"
#include "SclVirtualCircuitPresentation.hpp"
#include "SclConnections.hpp"

#include <QtTest>
#include <future>
#include <map>
#include <set>
#include <tuple>

using namespace Scl;
using namespace iec61850sim;

namespace {
const QByteArray Source = "iedName='P' ldInst='LD' lnClass='GGIO' lnInst='1' doName='Ind'";
const QByteArray Da = " daName='stVal'";
const QByteArray Control = " srcLDInst='LD' srcLNClass='LLN0' srcCBName='CB'";
const QByteArray Goose = " serviceType='GOOSE'";
const QByteArray Gse = "<GSEControl name='CB' type='GOOSE' datSet='D' appID='Demo' confRev='1'/>";
const QByteArray Sv = "<SampledValueControl name='SV' datSet='D' smvID='DemoSV' confRev='1'/>";
const QByteArray Member = "<FCDA ldInst='LD' lnClass='GGIO' lnInst='1' doName='Ind' daName='stVal' fc='ST'/>";
const QByteArray Fcd = "<FCDA ldInst='LD' lnClass='GGIO' lnInst='1' doName='Ind' fc='ST'/>";

QByteArray ExtRef(const QByteArray& attributes) { return "<ExtRef " + attributes + "/>"; }

QByteArray Receiver(int i, const QByteArray& refs)
{
    return "<IED name='R" + QByteArray::number(i) + "'><AccessPoint name='A'><Server><LDevice inst='R'>"
        "<LN0 lnClass='LLN0' inst='' lnType='Z'><Inputs>" + refs + "</Inputs></LN0>"
        "</LDevice></Server></AccessPoint></IED>";
}

QByteArray Xml(const QByteArray& members, const QByteArray& controls, const QByteArray& receivers,
    bool multipleFc = false, bool array = false, const QByteArray& extraAccess = {})
{
    QByteArray xml = "<SCL xmlns='http://www.iec.ch/61850/2003/SCL' version='2007' revision='B' release='4'>"
        "<IED name='P'><AccessPoint name='A'><Server><LDevice inst='LD'>"
        "<LN0 lnClass='LLN0' inst='' lnType='Z'><DataSet name='D'>" + members + "</DataSet>"
        + controls + "</LN0><LN lnClass='GGIO' inst='1' lnType='T'/>"
        "</LDevice></Server></AccessPoint>" + extraAccess + "</IED>" + receivers
        + "<DataTypeTemplates><LNodeType id='Z' lnClass='LLN0'/>"
        "<LNodeType id='T' lnClass='GGIO'><DO name='Ind' type='P' desc='Source description'";
    if (array) xml += " count='2'";
    xml += "/></LNodeType><DOType id='P' cdc='SPS'><DA name='stVal' bType='BOOLEAN' fc='ST'/>"
        "<DA name='q' bType='Quality' fc='ST'/>";
    if (multipleFc) xml += "<DA name='ctlModel' bType='INT32' fc='CF'/>";
    return xml + "</DOType></DataTypeTemplates></SCL>";
}

SclSnapshot Snapshot(Result parsed)
{
    if (!parsed.document) qFatal("Could not parse synthetic SCL");
    auto analysis = ReferenceResolver::analyze(parsed);
    SclBrowseIndex browse(*parsed.document, nullptr);
    browse.BuildScopes(analysis, nullptr);
    auto tasks = SclTaskIndex::Build(analysis, browse, nullptr);
    auto mms = MmsProjector::Build(analysis);
    auto mmsIndex = SclMmsIndex::Build(mms, analysis, nullptr);
    return {{}, std::move(analysis), std::move(browse), std::move(tasks), std::move(mms), std::move(mmsIndex)};
}

SclSnapshot Snapshot(const QByteArray& xml) { return Snapshot(Reader::readBytes(xml)); }

NodeId Named(const SclSnapshot& s, const char* kind, const char* name)
{
    const auto& doc = *s.analysis.document;
    for (NodeId id = 0; id < int(doc.nodes.size()); ++id)
        if (doc.nodes[id].isScl() && doc.nodes[id].name == QLatin1String(kind)
            && doc.attribute(id, QStringLiteral("name")) == QLatin1String(name)) return id;
    return NoNode;
}
}

class SclVirtualCircuitTest final : public QObject
{
    Q_OBJECT
private slots:
    void EvidenceAndCoverage();
    void FcdAndArray();
    void ScopeAndTrace();
    void StablePaginationAndBudget();
    void ScaledQuery();
    void PresentationAndExport();
    void CompatibilityAndRules();
    void ConcurrentExport();
    void LocalScd();
};

void SclVirtualCircuitTest::EvidenceAndCoverage()
{
    const auto explicitInput = ExtRef(Source + Da + Goose + Control);
    const auto explicitSnapshot = Snapshot(Xml(Member, Gse, Receiver(1, explicitInput) + Receiver(2, explicitInput)));
    QCOMPARE(explicitSnapshot.tasks.memberLinks.size(), 2);
    for (const auto& input : explicitSnapshot.tasks.inputs) {
        QCOMPARE(input.state, SclVirtualState::Confirmed);
        QCOMPARE(input.matchedStream, explicitSnapshot.tasks.goose.front().control);
        QVERIFY(input.candidateSearchComplete);
    }
    auto missingService = Snapshot(Xml(Member, Gse, Receiver(1, ExtRef(Source + Da + Control))));
    QCOMPARE(missingService.tasks.inputs.front().state, SclVirtualState::UniqueCandidate);
    QCOMPARE(missingService.tasks.inputs.front().reason, SclVirtualReason::MissingService);
    QVERIFY(missingService.tasks.inputs.front().inferred);
    QCOMPARE(missingService.tasks.inputs.front().matchedStream, NoNode);
    QVERIFY(!missingService.tasks.memberLinks.front().bound);

    const auto repeated = Snapshot(Xml(Member + Member, Gse, Receiver(1, explicitInput)));
    QCOMPARE(repeated.tasks.inputs.front().state, SclVirtualState::Ambiguous);
    QCOMPARE(repeated.tasks.inputs.front().reason, SclVirtualReason::MultipleMembers);
    QCOMPARE(repeated.tasks.memberLinks.size(), 2);
    for (const auto& link : repeated.tasks.memberLinks) QVERIFY(!link.bound);
    SclVirtualRequest query;
    query.kind = SclVirtualPageKind::Relations;
    const auto repeatedRows = QuerySclVirtualCircuits(repeated, query);
    QCOMPARE(repeatedRows.totalMatches, 2);
    QCOMPARE(repeatedRows.relations[0].key.ordinal, 1);
    QCOMPARE(repeatedRows.relations[1].key.ordinal, 2);
    QVERIFY(repeatedRows.relations[0].key.member != repeatedRows.relations[1].key.member);
    QCOMPARE(repeatedRows.relations[0].output->confirmedInputs, 0);
    QCOMPARE(repeatedRows.relations[0].output->candidateInputs, 1);
    query.kind = SclVirtualPageKind::Issues;
    const auto repeatedIssues = QuerySclVirtualCircuits(repeated, query);
    QVERIFY(std::any_of(repeatedIssues.issues.begin(), repeatedIssues.issues.end(), [](const auto& issue) {
        return issue.rule == "VC007" && issue.key.ordinal == 2;
    }));
    const auto sharedDataSet = Snapshot(Xml(Member + Member, Gse + Sv, Receiver(1, explicitInput)));
    query.service = SclVirtualService::Sv;
    const auto svIssues = QuerySclVirtualCircuits(sharedDataSet, query);
    QVERIFY(std::any_of(svIssues.issues.begin(), svIssues.issues.end(), [&](const auto& issue) {
        return issue.rule == "VC007" && issue.key.control == sharedDataSet.tasks.sv.front().control;
    }));

    const auto twoServices = Snapshot(Xml(Member, Gse + Sv, Receiver(1, ExtRef(Source + Da))));
    QCOMPARE(twoServices.tasks.memberLinks.size(), 2);
    QCOMPARE(twoServices.tasks.inputs.front().reason, SclVirtualReason::MultipleControls);
    QCOMPARE(twoServices.tasks.inputs.front().state, SclVirtualState::Ambiguous);
    query.kind = SclVirtualPageKind::Inputs;
    query.service = SclVirtualService::Sv;
    QCOMPARE(QuerySclVirtualCircuits(twoServices, query).inputs.size(), 1);
    query.service = SclVirtualService::Goose;
    QCOMPARE(QuerySclVirtualCircuits(twoServices, query).inputs.size(), 1);

    auto wrong = Control; wrong.replace("srcCBName='CB'", "srcCBName='WRONG'");
    const auto wrongControl = Snapshot(Xml(Member, Gse, Receiver(1, ExtRef(Source + Da + Goose + wrong))));
    QCOMPARE(wrongControl.tasks.inputs.front().state, SclVirtualState::Missing);
    QVERIFY(wrongControl.tasks.memberLinks.empty());
    const auto wrongService = Snapshot(Xml(Member, Gse + Sv,
        Receiver(1, ExtRef(Source + Da + " serviceType='SMV'" + Control))));
    QCOMPARE(wrongService.tasks.inputs.front().state, SclVirtualState::Conflict);
    QVERIFY(wrongService.tasks.memberLinks.empty());
    query = {};
    query.kind = SclVirtualPageKind::Issues;
    const auto conflictIssues = QuerySclVirtualCircuits(wrongService, query);
    QVERIFY(std::any_of(conflictIssues.issues.begin(), conflictIssues.issues.end(), [](const auto& issue) {
        return issue.rule == "VC004" && issue.severity == SclVirtualSeverity::Error;
    }));
    query = {};
    query.kind = SclVirtualPageKind::Inputs;
    query.text = QStringLiteral("Source description");
    const auto describedInputs = QuerySclVirtualCircuits(explicitSnapshot, query);
    QCOMPARE(describedInputs.totalMatches, 2);
    QCOMPARE(describedInputs.inputs.front().sourceCdc, QStringLiteral("SPS"));
    QCOMPARE(describedInputs.inputs.front().sourceBasicType, QStringLiteral("BOOLEAN"));
    QCOMPARE(describedInputs.inputs.front().sourceShape, SclVirtualShape::Attribute);
    QVERIFY(describedInputs.inputs.front().sourceType != NoNode);
    QVERIFY(!describedInputs.inputs.front().receiverTypeKnown);

    auto gsse = Gse; gsse.replace("type='GOOSE'", "type='GSSE'");
    const auto other = Snapshot(Xml(Member, gsse, Receiver(1, explicitInput)));
    QVERIFY(other.tasks.goose.empty());
    QCOMPARE(other.tasks.unsupportedStreams.size(), 1);
    QVERIFY(other.tasks.memberLinks.empty());
    QCOMPARE(SummarizeSclVirtualCircuits(other).unsupportedOutputOccurrences, 1);
    auto unknownVersion = Xml(Member, Gse, Receiver(1, explicitInput));
    unknownVersion.replace(" version='2007' revision='B' release='4'", "");
    const auto version = Snapshot(unknownVersion);
    QCOMPARE(version.tasks.inputs.front().state, SclVirtualState::UniqueCandidate);
    QCOMPARE(version.tasks.inputs.front().reason, SclVirtualReason::UnconfirmedVersion);

    auto external = Source; external.replace("iedName='P'", "iedName='Outside'");
    auto partial = Source; partial.replace("ldInst='LD' ", "");
    const auto unresolved = Snapshot(Xml(Member, Gse, Receiver(1, ExtRef(external + Da)
        + ExtRef(partial + Da) + ExtRef("intAddr='Reserved'"))));
    QCOMPARE(unresolved.tasks.inputs[0].state, SclVirtualState::External);
    QCOMPARE(unresolved.tasks.inputs[1].state, SclVirtualState::Partial);
    QCOMPARE(unresolved.tasks.inputs[2].state, SclVirtualState::Unbound);
    query = {};
    query.kind = SclVirtualPageKind::Relations;
    const auto declarations = QuerySclVirtualCircuits(unresolved, query);
    QCOMPARE(declarations.unresolvedInputs, 3);
    QCOMPARE(declarations.totalMatches, 3);
    for (const auto& row : declarations.relations) QVERIFY(!row.output);
    query.kind = SclVirtualPageKind::Issues;
    const auto issues = QuerySclVirtualCircuits(unresolved, query);
    QCOMPARE(issues.ruleCoverage.size(), 11);
    QCOMPARE(issues.ruleCoverage[7].state, Coverage::NotImplemented);
    QVERIFY(std::any_of(issues.issues.begin(), issues.issues.end(), [](const auto& issue) {
        return issue.rule == "VC001" && issue.severity == SclVirtualSeverity::Unknown;
    }));
}

void SclVirtualCircuitTest::FcdAndArray()
{
    const auto fcdInput = ExtRef(Source + Goose + Control);
    const auto single = Snapshot(Xml(Fcd, Gse, Receiver(1, fcdInput)));
    QCOMPARE(single.tasks.inputs.front().state, SclVirtualState::Confirmed);
    const auto unknownFc = Snapshot(Xml(Fcd, Gse, Receiver(1, fcdInput), true));
    QCOMPARE(unknownFc.tasks.inputs.front().state, SclVirtualState::UniqueCandidate);
    QCOMPARE(unknownFc.tasks.inputs.front().reason, SclVirtualReason::UnknownSourceFc);
    auto cf = Fcd; cf.replace("fc='ST'", "fc='CF'");
    const auto two = Snapshot(Xml(Fcd + cf, Gse, Receiver(1, fcdInput), true));
    QCOMPARE(two.tasks.inputs.front().state, SclVirtualState::Ambiguous);
    QCOMPARE(two.tasks.memberLinks.size(), 2);
    QVERIFY(std::none_of(two.tasks.memberLinks.begin(), two.tasks.memberLinks.end(), [](const auto& link) { return link.bound; }));

    const auto aggregate = Snapshot(Xml(Fcd, Gse, Receiver(1, ExtRef(Source + Da + Goose + Control)), true));
    QCOMPARE(aggregate.tasks.inputs.front().state, SclVirtualState::CoverageCandidate);
    QVERIFY(aggregate.tasks.memberLinks.front().aggregate);
    SclVirtualRequest request;
    request.kind = SclVirtualPageKind::Relations;
    const auto rows = QuerySclVirtualCircuits(aggregate, request);
    QCOMPARE(rows.relations.front().input.sourceFc, QStringLiteral("ST"));
    QCOMPARE(rows.relations.front().output->fc, QStringLiteral("ST"));
    QCOMPARE(rows.relations.front().output->shape, SclVirtualShape::Object);
    QCOMPARE(rows.relations.front().output->cdc, QStringLiteral("SPS"));
    QVERIFY(!rows.relations.front().input.receiverTypeKnown);

    auto indexedMember = Member; indexedMember.replace("fc='ST'", "fc='ST' ix='1'");
    auto indexedSource = Source; indexedSource.replace("doName='Ind'", "doName='Ind(1)'");
    const auto indexed = Snapshot(Xml(indexedMember, Gse, Receiver(1, ExtRef(indexedSource + Da + Goose + Control)), false, true));
    QCOMPARE(indexed.tasks.inputs.front().state, SclVirtualState::Confirmed);
    const auto indexedRows = QuerySclVirtualCircuits(indexed, request);
    QCOMPARE(indexedRows.relations.front().output->arrayIndex, 1);
    QCOMPARE(indexedRows.relations.front().output->shape, SclVirtualShape::Indexed);
    indexedSource.replace("Ind(1)", "Ind(0)");
    const auto wrongIndex = Snapshot(Xml(indexedMember, Gse, Receiver(1, ExtRef(indexedSource + Da + Goose + Control)), false, true));
    QVERIFY(wrongIndex.tasks.memberLinks.empty());
    QCOMPARE(wrongIndex.tasks.inputs.front().state, SclVirtualState::Conflict);
    const auto whole = Snapshot(Xml(Fcd, Gse, Receiver(1, fcdInput), false, true));
    QVERIFY(whole.tasks.memberLinks.empty());
    QCOMPARE(whole.tasks.inputs.front().state, SclVirtualState::Unsupported);
    const auto unsupported = Snapshot(Xml(Member, Gse, Receiver(1, ExtRef(Source + Da + Goose + Control + " ix='1'"))));
    QCOMPARE(unsupported.tasks.inputs.front().reason, SclVirtualReason::UnsupportedAccess);
}

void SclVirtualCircuitTest::ScopeAndTrace()
{
    const auto explicitInput = ExtRef(Source + Da + Goose + Control + " intAddr='InputTerminal' desc='Receiver description'");
    const auto snapshot = Snapshot(Xml(Member, Gse, Receiver(1, explicitInput) + Receiver(2, explicitInput),
        false, false, "<AccessPoint name='Alias'><ServerAt apName='A'/></AccessPoint>"));
    QCOMPARE(snapshot.tasks.memberLinks.size(), 2);
    const auto summary = SummarizeSclVirtualCircuits(snapshot);
    QCOMPARE(summary.declaredInputs, 2);
    QCOMPARE(summary.outputOccurrences, 1);
    QCOMPARE(summary.confirmedRelations, 2);

    SclVirtualRequest request;
    request.kind = SclVirtualPageKind::Outputs;
    request.focus.ied = Named(snapshot, "IED", "P");
    request.focus.accessPoint = Named(snapshot, "AccessPoint", "Alias");
    request.generation = 42;
    const auto output = QuerySclVirtualCircuits(snapshot, request);
    QVERIFY(output.validScope);
    QCOMPARE(output.request.generation, quint64(42));
    QCOMPARE(output.sha256, snapshot.analysis.sha256);
    QCOMPARE(output.outputs.size(), 1);
    QCOMPARE(output.outputs.front().confirmedInputs, 2);
    QVERIFY(output.outputs.front().publisher.accessPoints.contains(request.focus.accessPoint));
    request.focus = {};
    request.key = output.outputs.front().key;
    request.kind = SclVirtualPageKind::Relations;
    const auto forward = QuerySclVirtualCircuits(snapshot, request);
    QCOMPARE(forward.totalMatches, 2);
    for (const auto& edge : forward.relations)
    {
        SclVirtualRequest reverse;
        reverse.kind = SclVirtualPageKind::Relations;
        reverse.key.input = edge.key.input;
        const auto links = QuerySclVirtualCircuits(snapshot, reverse);
        QCOMPARE(links.relations.size(), 1);
        QCOMPARE(links.relations.front().key.member, edge.key.member);
        QCOMPARE(links.relations.front().key.control, edge.key.control);
        QCOMPARE(links.relations.front().key.ordinal, edge.key.ordinal);
        QVERIFY(snapshot.tasks.linksByOutput.contains({edge.key.control, edge.key.member}));
        QVERIFY(snapshot.tasks.linksByInput.contains(edge.key.input));
        QVERIFY(snapshot.tasks.linksBySender.contains(edge.output->publisher.ied));
        QVERIFY(snapshot.tasks.linksByReceiver.contains(edge.input.receiver.ied));
    }
    request.receiver.ied = Named(snapshot, "IED", "R1");
    request.text = QStringLiteral("Receiver description");
    QCOMPARE(QuerySclVirtualCircuits(snapshot, request).totalMatches, 1);

    request.kind = SclVirtualPageKind::Devices;
    QCOMPARE(QuerySclVirtualCircuits(snapshot, request).devices.size(), 1);
    request.sender.ied = request.receiver.ied;
    QCOMPARE(QuerySclVirtualCircuits(snapshot, request).totalMatches, 0);
    request.sender.logicalNode = int(snapshot.analysis.document->nodes.size()) + 1;
    QVERIFY(!QuerySclVirtualCircuits(snapshot, request).validScope);

    const auto ambiguous = Snapshot(Xml(Member, Gse, Receiver(1, explicitInput), false, false,
        "<AccessPoint name='B'><Server><LDevice inst='LD'><LN lnClass='GGIO' inst='1' lnType='T'/>"
        "</LDevice></Server></AccessPoint>"));
    QCOMPARE(ambiguous.tasks.inputs.front().state, SclVirtualState::Ambiguous);
    QVERIFY(ambiguous.tasks.memberLinks.empty());
}

void SclVirtualCircuitTest::StablePaginationAndBudget()
{
    QByteArray receivers;
    for (int i = 0; i < 513; ++i) receivers += Receiver(i, ExtRef(Source + Da + Goose + Control));
    const auto snapshot = Snapshot(Xml(Member, Gse, receivers));
    const auto legacy = QuerySclConnections(snapshot, NoNode, {}, {}, nullptr);
    QCOMPARE(legacy.rows.size(), 512);
    QCOMPARE(legacy.totalRows, 513);
    QCOMPARE(legacy.nextOffset, 512);
    const auto last = QuerySclConnectionsPage(snapshot, NoNode, {}, {}, 512, 200, nullptr);
    QCOMPARE(last.totalRows, 513);
    QCOMPARE(last.rows.size(), 1);
    QVERIFY(!last.coverageLimited);

    SclVirtualRequest request;
    request.kind = SclVirtualPageKind::Relations;
    request.pageSize = 200;
    std::set<NodeId> inputs;
    do {
        const auto page = QuerySclVirtualCircuits(snapshot, request);
        QCOMPARE(page.totalMatches, 513);
        QVERIFY(page.totalKnown());
        for (const auto& row : page.relations) QVERIFY(inputs.insert(row.key.input).second);
        request.offset = page.nextOffset;
    } while (request.offset >= 0);
    QCOMPARE(inputs.size(), 513);
    request.offset = 400;
    request.kind = SclVirtualPageKind::Devices;
    const auto devices = QuerySclVirtualCircuits(snapshot, request);
    QCOMPARE(devices.totalMatches, 513);
    QCOMPARE(devices.devices.size(), 113);
    QCOMPARE(devices.devices.front().confirmedRelations, 1);
    request.offset = 0;
    request.workLimit = 1;
    const auto limited = QuerySclVirtualCircuits(snapshot, request);
    QVERIFY(limited.workLimited);
    QVERIFY(!limited.totalKnown());
    TaskControl cancelled;
    cancelled.cancelled = true;
    QVERIFY_EXCEPTION_THROWN(QuerySclVirtualCircuits(snapshot, request, &cancelled), TaskCancelled);

    QByteArray members, refs;
    for (int i = 0; i < 400; ++i) { members += Member; refs += ExtRef(Source + Da); }
    const auto budget = Snapshot(Xml(members, Gse, Receiver(1, refs)));
    QVERIFY(budget.tasks.relationsLimited);
    QCOMPARE(budget.tasks.inputs.size(), 400);
    QVERIFY(budget.tasks.memberLinks.size() <= size_t(SclTaskIndex::RelationLimit));
    QVERIFY(std::none_of(budget.tasks.memberLinks.begin(), budget.tasks.memberLinks.end(), [](const auto& link) { return link.bound; }));
    QVERIFY(std::any_of(budget.tasks.inputs.begin(), budget.tasks.inputs.end(), [](const auto& input) {
        return input.state == SclVirtualState::Limited && !input.candidateSearchComplete;
    }));
    request = {};
    const auto budgetPage = QuerySclVirtualCircuits(budget, request);
    QVERIFY(budgetPage.coverageLimited);
    QVERIFY(!budgetPage.totalKnown());
}

void SclVirtualCircuitTest::ScaledQuery()
{
    QByteArray xml = "<SCL xmlns='http://www.iec.ch/61850/2003/SCL' version='2007' revision='B' release='4'>";
    QByteArray refs;
    for (int p = 0; p < 48; ++p)
    {
        const auto publisher = "P" + QByteArray::number(p);
        xml += "<IED name='" + publisher + "'><AccessPoint name='A'><Server><LDevice inst='LD'>"
            "<LN0 lnClass='LLN0' inst='' lnType='Z'><DataSet name='D'>";
        for (int j = 1; j <= 37; ++j)
        {
            auto member = Member;
            member.replace("lnInst='1'", "lnInst='" + QByteArray::number(j) + "'");
            xml += member;
        }
        xml += "</DataSet>";
        for (int c = 0; c < 10; ++c)
        {
            const auto name = "CB" + QByteArray::number(c);
            auto control = Gse;
            control.replace("name='CB'", "name='" + name + "'");
            xml += control;
            for (int j = 0; j < 4; ++j)
            {
                auto source = Source;
                source.replace("iedName='P'", "iedName='" + publisher + "'");
                source.replace("lnInst='1'", "lnInst='" + QByteArray::number((c * 4 + j) % 37 + 1) + "'");
                auto sourceControl = Control;
                sourceControl.replace("srcCBName='CB'", "srcCBName='" + name + "'");
                refs += ExtRef(source + Da + Goose + sourceControl);
            }
        }
        xml += "</LN0>";
        for (int j = 1; j <= 37; ++j)
            xml += "<LN lnClass='GGIO' inst='" + QByteArray::number(j) + "' lnType='T'/>";
        xml += "</LDevice></Server></AccessPoint></IED>";
    }
    xml += Receiver(1, refs);
    xml += "<DataTypeTemplates><LNodeType id='Z' lnClass='LLN0'/>"
        "<LNodeType id='T' lnClass='GGIO'><DO name='Ind' type='P'/></LNodeType>"
        "<DOType id='P' cdc='SPS'><DA name='stVal' bType='BOOLEAN' fc='ST'/></DOType></DataTypeTemplates></SCL>";
    QElapsedTimer timer;
    timer.start();
    const auto snapshot = Snapshot(xml);
    qInfo() << "10x synthetic snapshot ms" << timer.elapsed();
    const auto summary = SummarizeSclVirtualCircuits(snapshot);
    QCOMPARE(summary.gooseStreams, 480);
    QCOMPARE(summary.outputOccurrences, 17760);
    QCOMPARE(summary.confirmedInputs, 1920);
    QCOMPARE(summary.confirmedRelations, 1920);

    const auto measure = [&](SclVirtualRequest request, int total, const char* label) {
        std::vector<qint64> times;
        for (int i = 0; i < 20; ++i)
        {
            request.offset = qMin(i * 100, total - 1);
            timer.restart();
            const auto result = QuerySclVirtualCircuits(snapshot, request);
            times.push_back(timer.nsecsElapsed());
            QCOMPARE(result.totalMatches, total);
            QVERIFY(result.totalKnown());
        }
        std::sort(times.begin(), times.end());
        qInfo() << label << "P95 ms" << times[18] / 1000000.0;
    };
    SclVirtualRequest request;
    request.kind = SclVirtualPageKind::Outputs;
    request.service = SclVirtualService::Goose;
    measure(request, 17760, "output pagination");
    request.kind = SclVirtualPageKind::Relations;
    measure(request, 1920, "relation pagination");
    request.kind = SclVirtualPageKind::Inputs;
    measure(request, 1920, "input pagination");
    request.kind = SclVirtualPageKind::Devices;
    measure(request, 48, "device aggregation");
}

void SclVirtualCircuitTest::PresentationAndExport()
{
    QByteArray receivers;
    for(int i=0;i<105;++i) receivers+=Receiver(i,ExtRef(Source+Da+Goose+Control+" intAddr='=SUM(1,2)'"));
    const auto snapshot=Snapshot(Xml(Member,Gse+Sv,receivers));
    SclVirtualRequest request;request.kind=SclVirtualPageKind::Outputs;
    const auto outputs=QuerySclVirtualCircuits(snapshot,request);QCOMPARE(outputs.totalMatches,2);
    const auto signal=SclVirtualSignalForMember(snapshot,outputs.outputs.front().key.member);QVERIFY(signal);
    request.signal=signal;const auto same=QuerySclVirtualCircuits(snapshot,request);QCOMPARE(same.totalMatches,2);
    request.signal->fc="MX";QCOMPARE(QuerySclVirtualCircuits(snapshot,request).totalMatches,0);
    request={};request.kind=SclVirtualPageKind::Devices;request.focus.ied=Named(snapshot,"IED","P");request.pageSize=200;
    const auto devices=QuerySclVirtualCircuits(snapshot,request);QCOMPARE(devices.totalMatches,105);
    const auto graph=BuildSclVirtualGraph(snapshot,devices);QCOMPARE(graph.nodes.size(),64);QCOMPARE(graph.drawnRows,63);QCOMPARE(graph.edges.size(),63);
    QVERIFY(std::all_of(graph.edges.begin(),graph.edges.end(),[](const auto& edge){return edge.confirmed;}));
    request={};request.kind=SclVirtualPageKind::Inputs;request.pageSize=30;
    const auto page=QuerySclVirtualCircuits(snapshot,request);QCOMPARE(page.totalMatches,105);
    request.inputGroup=SclVirtualInputGroup::Candidates;QCOMPARE(QuerySclVirtualCircuits(snapshot,request).totalMatches,0);
    request.inputGroup=SclVirtualInputGroup::Confirmed;QCOMPARE(QuerySclVirtualCircuits(snapshot,request).totalMatches,105);
    request.inputGroup.reset();
    const auto presentation=PresentSclVirtualRow(snapshot,page,0);QCOMPARE(presentation.cells.size(),SclVirtualColumns(request.kind).size());
    QTemporaryDir temp;QVERIFY(temp.isValid());const auto path=temp.filePath("all.csv");
    QVERIFY(ExportSclVirtualCsv(snapshot,page,path,true).isEmpty());QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();file.close();
    QCOMPARE(bytes.count("\r\n"),106);QVERIFY(bytes.contains("'=SUM(1,2)"));QVERIFY(bytes.contains(snapshot.analysis.sha256));
    QVERIFY(bytes.contains("keyInputPath"));QVERIFY(!ExportSclVirtualCsv(snapshot,page,path,true).isEmpty());
    QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),bytes);file.close();
    request.workLimit=1;const auto partial=QuerySclVirtualCircuits(snapshot,request);QVERIFY(!partial.totalKnown());
    const auto partialPath=temp.filePath("partial.csv");QVERIFY(!ExportSclVirtualCsv(snapshot,partial,partialPath,true).isEmpty());
    QVERIFY(!QFileInfo::exists(partialPath));QVERIFY(ExportSclVirtualCsv(snapshot,partial,partialPath,false).isEmpty());
    TaskControl cancelled;cancelled.cancelled=true;const auto cancelPath=temp.filePath("cancelled.csv");
    QVERIFY(!ExportSclVirtualCsv(snapshot,page,cancelPath,true,&cancelled).isEmpty());QVERIFY(!QFileInfo::exists(cancelPath));
    QCOMPARE(QDir(temp.path()).entryList(QDir::Files|QDir::Hidden).size(),2);
}

void SclVirtualCircuitTest::CompatibilityAndRules()
{
    const auto explicitGoose = ExtRef(Source + Da + Goose + Control);
    auto svControl = Control;
    svControl.replace("srcCBName='CB'", "srcCBName='SV'");
    const auto explicitSv = ExtRef(Source + Da + " serviceType='SMV'" + svControl);
    auto xml = Xml(Member, Gse + Sv, Receiver(1, explicitGoose + explicitSv));
    xml.replace("</LN0><LN", "<Inputs>" + explicitGoose + "</Inputs></LN0><LN");
    const QByteArray endpoints = "<Communication>"
        "<SubNetwork name='N1'><ConnectedAP iedName='P' apName='A'>"
        "<GSE ldInst='LD' cbName='CB'><Address><P type='APPID'>0001</P></Address></GSE>"
        "<SMV ldInst='LD' cbName='SV'><Address><P type='APPID'>4001</P></Address></SMV>"
        "</ConnectedAP></SubNetwork><SubNetwork name='N2'><ConnectedAP iedName='P' apName='A'>"
        "<GSE ldInst='LD' cbName='CB'><Address><P type='APPID'>0002</P></Address></GSE>"
        "</ConnectedAP></SubNetwork></Communication>";
    xml.replace("<IED name='P'>", endpoints + "<IED name='P'>");
    xml.replace("<Inputs>", "<Inputs><Private type='vendor'><v:ExtRef xmlns:v='urn:synthetic-vendor' intAddr='ignored'/></Private>");
    const auto snapshot = Snapshot(xml);
    const auto summary = SummarizeSclVirtualCircuits(snapshot);
    QCOMPARE(summary.declaredInputs, 3);
    QCOMPARE(summary.confirmedInputs, 3);
    QCOMPARE(summary.outputOccurrences, 2);
    QCOMPARE(summary.confirmedRelations, 3);
    SclVirtualRequest request;
    request.kind = SclVirtualPageKind::Outputs;
    const auto outputs = QuerySclVirtualCircuits(snapshot, request);
    QCOMPARE(outputs.totalMatches, 2);
    QCOMPARE(outputs.outputs[0].endpointCount, 2);
    QCOMPARE(outputs.outputs[1].endpointCount, 1);
    QCOMPARE(outputs.outputs[0].confirmedInputs, 2);
    QCOMPARE(outputs.outputs[1].confirmedInputs, 1);
    request.kind = SclVirtualPageKind::Relations;
    request.focus.ied = Named(snapshot, "IED", "P");
    request.direction = SclVirtualDirection::Outgoing;
    QCOMPARE(QuerySclVirtualCircuits(snapshot, request).totalMatches, 3);
    request.includeSelf = false;
    QCOMPARE(QuerySclVirtualCircuits(snapshot, request).totalMatches, 2);
    request.direction = SclVirtualDirection::Incoming;
    QCOMPARE(QuerySclVirtualCircuits(snapshot, request).totalMatches, 0);
    request.includeSelf = true;
    QCOMPARE(QuerySclVirtualCircuits(snapshot, request).totalMatches, 1);

    auto prefixed = QString::fromUtf8(xml);
    prefixed.replace("xmlns='http://www.iec.ch/61850/2003/SCL'", "xmlns:s='http://www.iec.ch/61850/2003/SCL'");
    prefixed.replace(QRegularExpression(QStringLiteral(R"((</?)([A-Z][A-Za-z0-9]*)(?=[\s>/]))")), QStringLiteral("\\1s:\\2"));
    const auto prefixedSnapshot = Snapshot(prefixed.toUtf8());
    QCOMPARE(SummarizeSclVirtualCircuits(prefixedSnapshot).confirmedRelations, 3);

    const auto cyclic = Snapshot(Xml(Member, Gse, Receiver(1, explicitGoose), false, false,
        "<AccessPoint name='CycleA'><ServerAt apName='CycleB'/></AccessPoint>"
        "<AccessPoint name='CycleB'><ServerAt apName='CycleA'/></AccessPoint>"));
    QCOMPARE(SummarizeSclVirtualCircuits(cyclic).confirmedRelations, 0);
    QVERIFY(cyclic.tasks.memberLinks.empty());
    QCOMPARE(cyclic.tasks.inputs.front().state, SclVirtualState::Unsupported);
    QVERIFY(!cyclic.tasks.inputs.front().candidateSearchComplete);
    QCOMPARE(cyclic.analysis.references[cyclic.tasks.inputs.front().dataReference].state, LinkState::Blocked);
    request = {};
    request.kind = SclVirtualPageKind::Outputs;
    request.focus.ied = Named(cyclic, "IED", "P");
    request.focus.accessPoint = Named(cyclic, "AccessPoint", "CycleA");
    QCOMPARE(QuerySclVirtualCircuits(cyclic, request).totalMatches, 0);
    QVERIFY(std::any_of(cyclic.mms.servers.begin(), cyclic.mms.servers.end(), [&](const auto& server) {
        return server.accessPoint == request.focus.accessPoint && server.model.target() == NoNode;
    }));

    QTemporaryDir files;
    QVERIFY(files.isValid());
    for (const auto* suffix : {"scd", "icd", "cid", "ccd", "ssd", "iid", "sed"}) {
        QFile source(files.filePath(QStringLiteral("synthetic.") + QLatin1String(suffix)));
        QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write(xml), xml.size());
        source.close();
        const auto loaded = Snapshot(Reader::readFile(source.fileName()));
        QCOMPARE(SummarizeSclVirtualCircuits(loaded).confirmedRelations, 3);
    }
    request = {};
    request.kind = SclVirtualPageKind::Issues;
    const auto clean = QuerySclVirtualCircuits(snapshot, request);
    QVERIFY(clean.totalKnown());
    QVERIFY(clean.issues.empty());
    QCOMPARE(clean.ruleCoverage[7].state, Coverage::NotImplemented);
    QCOMPARE(clean.ruleCoverage[10].state, Coverage::NotImplemented);

    auto external = Source; external.replace("iedName='P'", "iedName='Outside'");
    auto missingMember = Member; missingMember.replace("doName='Ind'", "doName='Missing'");
    auto candidateControl = Control; candidateControl.replace("srcCBName='CB'", "srcCBName='Clean'");
    auto broken = Xml(Member + Member + missingMember, Gse +
        "<GSEControl name='MissingDataSet' type='GOOSE' datSet='Missing'/>"
        "<GSEControl name='Clean' type='GOOSE' datSet='Clean'/>",
        Receiver(1, ExtRef(external + Da) + ExtRef(Source + Da + Control + " intAddr='repeat'") +
            ExtRef(Source + Da + " serviceType='SMV'" + Control + " intAddr='repeat'") +
            ExtRef(Source + Da + candidateControl) + ExtRef("intAddr='reserved'")));
    broken.replace("</DataSet>", "</DataSet><DataSet name='Clean'>" + Member + "</DataSet>");
    broken.replace("release='4'", "release='3'");
    const auto invalid = Snapshot(broken);
    const auto findings = QuerySclVirtualCircuits(invalid, request);
    QVERIFY(findings.totalKnown());
    const QSet<QString> expected{"VC001", "VC002", "VC003", "VC004", "VC005", "VC006", "VC007", "VC009", "VC010"};
    QSet<QString> observed;
    for (const auto& finding : findings.issues) {
        observed.insert(finding.rule);
        QVERIFY(finding.node != NoNode);
        QVERIFY(finding.line > 0);
        QVERIFY(!finding.impact.isEmpty() && !finding.suggestion.isEmpty());
    }
    QCOMPARE(observed, expected);
    for (const auto& coverage : findings.ruleCoverage) {
        if (expected.contains(coverage.id)) QCOMPARE(coverage.state, Coverage::Executed);
        else QCOMPARE(coverage.state, Coverage::NotImplemented);
    }
    request.workLimit = 1;
    const auto limited = QuerySclVirtualCircuits(invalid, request);
    QVERIFY(limited.workLimited && !limited.totalKnown());
    for (const auto& coverage : limited.ruleCoverage)
        if (expected.contains(coverage.id)) QVERIFY(coverage.limited > 0);
}

void SclVirtualCircuitTest::ConcurrentExport()
{
    const auto snapshot = Snapshot(Xml(Member, Gse, Receiver(1, ExtRef(Source + Da + Goose + Control +
        QStringLiteral(" intAddr='＠公式' desc='说明, &quot;原值&quot;&#10;二行'").toUtf8()))));
    SclVirtualRequest request;
    const auto page = QuerySclVirtualCircuits(snapshot, request);
    QCOMPARE(page.totalMatches, 1);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath("race.csv");
    const auto exportFile = [&] { return ExportSclVirtualCsv(snapshot, page, path, true); };
    auto first = std::async(std::launch::async, exportFile);
    auto second = std::async(std::launch::async, exportFile);
    QCOMPARE(int(first.get().isEmpty()) + int(second.get().isEmpty()), 1);
    QFile exported(path);
    QVERIFY(exported.open(QIODevice::ReadOnly));
    const auto bytes = exported.readAll();
    QVERIFY(bytes.contains(QStringLiteral("'＠公式").toUtf8()));
    QVERIFY(bytes.contains(QStringLiteral("\"说明, \"\"原值\"\"\n二行\"").toUtf8()));
    QCOMPARE(QDir(directory.path()).entryList(QDir::Files | QDir::Hidden), QStringList{"race.csv"});
    const auto other = Snapshot(Xml(Member, Gse, Receiver(2, ExtRef(Source + Da))));
    const auto stalePath = directory.filePath("stale.csv");
    QVERIFY(!ExportSclVirtualCsv(other, page, stalePath, false).isEmpty());
    QVERIFY(!QFileInfo::exists(stalePath));
}

void SclVirtualCircuitTest::LocalScd()
{
    const auto path = qEnvironmentVariable("IEC61850_RELATION_SCL");
    if (path.isEmpty()) QSKIP("Explicit local read-only SCD acceptance requires IEC61850_RELATION_SCL");
    const auto snapshot = Snapshot(Reader::readFile(path));
    const auto summary = SummarizeSclVirtualCircuits(snapshot);
    QCOMPARE(summary.ieds, 24);
    QCOMPARE(summary.declaredInputs, 190);
    QCOMPARE(summary.gooseStreams, 36);
    QCOMPARE(summary.svStreams, 11);
    QCOMPARE(summary.outputOccurrences, 1759);
    QCOMPARE(summary.confirmedRelations, 0);
    QCOMPARE(summary.candidateRelations, 190);
    QVERIFY(summary.relationsComplete);

    SclVirtualRequest request;
    request.kind = SclVirtualPageKind::Relations;
    request.pageSize = 200;
    const auto page = QuerySclVirtualCircuits(snapshot, request);
    QCOMPARE(page.totalMatches, 190);
    int goose = 0, sv = 0, representative = 0;
    SclVirtualKey svKey;
    std::map<std::tuple<NodeId, NodeId, int>, std::set<NodeId>> byMember;
    for (const auto& row : page.relations)
    {
        QCOMPARE(row.state, SclVirtualState::UniqueCandidate);
        QVERIFY(row.output);
        byMember[{row.key.control, row.key.member, row.key.ordinal}].insert(row.key.input);
        if (qEnvironmentVariableIsSet("IEC61850_VIRTUAL_TRACE_EVIDENCE"))
            qInfo().noquote() << "virtual trace" << row.input.receiver.line << row.output->memberLine
                << row.output->publisher.line << row.key.ordinal
                << (row.output->service == SclVirtualService::Goose ? "GOOSE" : "SV") << row.output->fc;
        if (row.output->service == SclVirtualService::Goose) ++goose;
        else if (row.output->service == SclVirtualService::Sv) { ++sv; QVERIFY(row.input.sourceFc.isEmpty()); }
        if (row.input.receiver.line == 9429)
        {
            QCOMPARE(row.output->memberLine, 14281);
            QCOMPARE(row.key.ordinal, 5);
            QCOMPARE(row.output->fc, QStringLiteral("ST"));
            QCOMPARE(row.input.sourceFc, QStringLiteral("ST"));
            ++representative;
        }
        if (row.input.receiver.line == 10663 || row.input.receiver.line == 117328)
        {
            QCOMPARE(row.output->memberLine, 11853);
            QCOMPARE(row.key.ordinal, 1);
            QCOMPARE(row.output->fc, QStringLiteral("MX"));
            if (svKey.control == NoNode) svKey = row.key;
            else QCOMPARE(row.key.control, svKey.control);
            ++representative;
        }
    }
    QCOMPARE(goose, 67);
    QCOMPARE(sv, 123);
    QCOMPARE(representative, 3);
    int fanout = 0;
    for (const auto& [key, inputs] : byMember) {
        if (inputs.size() > 1) ++fanout;
        SclVirtualRequest outgoing;
        outgoing.kind = SclVirtualPageKind::Relations;
        outgoing.key = {std::get<0>(key), std::get<1>(key), NoNode, std::get<2>(key)};
        const auto matched = QuerySclVirtualCircuits(snapshot, outgoing);
        QCOMPARE(matched.totalMatches, int(inputs.size()));
        QVERIFY(matched.totalKnown());
        for (const auto& relation : matched.relations) {
            QVERIFY(inputs.count(relation.key.input));
            SclVirtualRequest incoming;
            incoming.kind = SclVirtualPageKind::Relations;
            incoming.key.input = relation.key.input;
            const auto reversed = QuerySclVirtualCircuits(snapshot, incoming);
            QCOMPARE(reversed.totalMatches, 1);
            QCOMPARE(reversed.relations.front().key.control, relation.key.control);
            QCOMPARE(reversed.relations.front().key.member, relation.key.member);
            QCOMPARE(reversed.relations.front().key.ordinal, relation.key.ordinal);
        }
    }
    QCOMPARE(byMember.size(), 144);
    QCOMPARE(fanout, 29);
    SclVirtualRequest reverse;
    reverse.kind = SclVirtualPageKind::Relations;
    reverse.key.control = svKey.control;
    reverse.key.member = svKey.member;
    reverse.key.ordinal = svKey.ordinal;
    const auto forward = QuerySclVirtualCircuits(snapshot, reverse);
    QVERIFY(forward.totalMatches >= 2);
    for (const auto& relation : forward.relations)
    {
        SclVirtualRequest back;
        back.kind = SclVirtualPageKind::Relations;
        back.key.input = relation.key.input;
        const auto inputRows = QuerySclVirtualCircuits(snapshot, back);
        QCOMPARE(inputRows.totalMatches, 1);
        QCOMPARE(inputRows.relations.front().key.member, svKey.member);
        QCOMPARE(inputRows.relations.front().key.control, svKey.control);
    }
    request.kind = SclVirtualPageKind::Devices;
    QCOMPARE(QuerySclVirtualCircuits(snapshot, request).totalMatches, 42);
    request.kind = SclVirtualPageKind::Issues;
    request.workLimit = 200000;
    request.pageSize = 200;
    std::set<int> missingEndpointLines;
    do {
        const auto issues = QuerySclVirtualCircuits(snapshot, request);
        QVERIFY(issues.totalKnown());
        for (const auto& issue : issues.issues) if (issue.rule == "VC006") {
            missingEndpointLines.insert(issue.line);
            if (qEnvironmentVariableIsSet("IEC61850_VIRTUAL_TRACE_EVIDENCE"))
                qInfo().noquote() << "virtual missing endpoint" << issue.line;
        }
        request.offset = issues.nextOffset;
    } while (request.offset >= 0);
    QVERIFY(missingEndpointLines == (std::set<int>{131329,134135,136941,139747,191776}));

    QElapsedTimer timer;
    for (const auto kind : {SclVirtualPageKind::Inputs, SclVirtualPageKind::Outputs,
        SclVirtualPageKind::Relations, SclVirtualPageKind::Devices, SclVirtualPageKind::Issues})
    {
        std::vector<qint64> times;
        request = {};
        request.kind = kind;
        for (int i = 0; i < 30; ++i)
        {
            timer.start();
            const auto result = QuerySclVirtualCircuits(snapshot, request);
            times.push_back(timer.nsecsElapsed());
            QVERIFY(result.totalKnown());
        }
        std::sort(times.begin(), times.end());
        qInfo() << "local query kind" << int(kind) << "P95 ms" << times[28] / 1000000.0;
    }
}

QTEST_GUILESS_MAIN(SclVirtualCircuitTest)
#include "SclVirtualCircuitTest.moc"
