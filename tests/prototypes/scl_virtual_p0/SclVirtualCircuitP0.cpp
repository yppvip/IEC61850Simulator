#include "SclAnalysisService.hpp"
#include "SclConnections.hpp"
#include "SclRelationGraph.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThreadPool>
#include <QTimer>
#include <algorithm>
#include <cstdio>
#include <set>
#include <stdexcept>
#include <windows.h>
#include <psapi.h>

using namespace Scl;
using namespace iec61850sim;

namespace {
double Milliseconds(const QElapsedTimer& timer)
{
    return timer.nsecsElapsed() / 1.0e6;
}

qint64 PeakWorkingSet()
{
    PROCESS_MEMORY_COUNTERS counters{};
    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))
        ? qint64(counters.PeakWorkingSetSize) : -1;
}

QString State(LinkState state)
{
    static const char* Names[] = {"Resolved", "Missing", "Ambiguous", "Unbound", "External",
        "Unsupported", "Blocked", "Partial"};
    return QString::fromLatin1(Names[int(state)]);
}

bool FcEvidence(const FcdaTrace& trace)
{
    return std::any_of(trace.steps.begin(), trace.steps.end(), [](const auto& step) {
        return step.field == FcdaField::Fc;
    });
}

SclSnapshot Build(Result parsed, QJsonObject& timing)
{
    if (!parsed.document)
        throw std::runtime_error("SCL Reader did not publish a document");
    QElapsedTimer timer;
    timer.start();
    auto analysis = ReferenceResolver::analyze(parsed);
    timing.insert("referencesMs", Milliseconds(timer));
    timer.restart();
    SclBrowseIndex browse(*parsed.document, nullptr);
    browse.BuildScopes(analysis, nullptr);
    timing.insert("browseMs", Milliseconds(timer));
    timer.restart();
    auto tasks = SclTaskIndex::Build(analysis, browse, nullptr);
    timing.insert("taskIndexMs", Milliseconds(timer));
    timer.restart();
    auto mms = MmsProjector::Build(analysis);
    auto mmsIndex = SclMmsIndex::Build(mms, analysis, nullptr);
    timing.insert("mmsProjectionAndIndexMs", Milliseconds(timer));
    return {{}, std::move(analysis), std::move(browse), std::move(tasks),
        std::move(mms), std::move(mmsIndex)};
}

struct ServiceCounts {
    int streams = 0, outputOccurrences = 0, endpoints = 0, streamsWithoutEndpoint = 0;
    int bound = 0, candidates = 0, candidateFcd = 0, candidateFcdFcEvidence = 0;
    std::set<std::pair<NodeId, NodeId>> outputsWithLinks;
    std::set<NodeId> inputsWithLinks;
    std::set<std::pair<NodeId, NodeId>> devicePairs;

    QJsonObject Json() const
    {
        return {{"streams", streams}, {"outputOccurrences", outputOccurrences},
            {"endpoints", endpoints}, {"streamsWithoutEndpoint", streamsWithoutEndpoint},
            {"bound", bound}, {"candidates", candidates}, {"candidateFcd", candidateFcd},
            {"candidateFcdFcEvidence", candidateFcdFcEvidence},
            {"outputsWithLinks", int(outputsWithLinks.size())},
            {"inputsWithLinks", int(inputsWithLinks.size())}, {"devicePairs", int(devicePairs.size())}};
    }
};

QJsonObject Summarize(const SclSnapshot& snapshot, bool details = false)
{
    const auto& doc = *snapshot.analysis.document;
    const auto& tasks = snapshot.tasks;
    ServiceCounts goose, sv;
    const auto addStreams = [&](const auto& streams, ServiceCounts& counts) {
        for (const auto& stream : streams) {
            ++counts.streams;
            if (stream.dataSet != NoNode)
                counts.outputOccurrences += snapshot.browse.dataSetMembers.value(stream.dataSet).count;
            counts.endpoints += int(stream.endpoints.size());
            counts.streamsWithoutEndpoint += stream.endpoints.empty();
        }
    };
    addStreams(tasks.goose, goose);
    addStreams(tasks.sv, sv);

    bool reverseConsistent = true;
    std::vector<int> byControlCount(tasks.memberLinks.size()), byInputCount(tasks.memberLinks.size());
    for (auto it = tasks.linksByControl.cbegin(); it != tasks.linksByControl.cend(); ++it)
        for (int index : it.value()) {
            reverseConsistent &= tasks.memberLinks.at(index).control == it.key();
            ++byControlCount.at(index);
        }
    for (auto it = tasks.linksByInput.cbegin(); it != tasks.linksByInput.cend(); ++it)
        for (int index : it.value()) {
            reverseConsistent &= tasks.inputs.at(tasks.memberLinks.at(index).input).node == it.key();
            ++byInputCount.at(index);
        }
    int bound = 0, aggregate = 0, inconsistentFc = 0;
    for (int i = 0; i < int(tasks.memberLinks.size()); ++i) {
        const auto& link = tasks.memberLinks.at(i);
        const auto& input = tasks.inputs.at(link.input);
        const auto& member = snapshot.analysis.references.at(link.memberReference);
        const auto& source = snapshot.analysis.references.at(input.dataReference);
        auto& counts = doc.nodes.at(link.control).name == "GSEControl" ? goose : sv;
        link.bound ? ++counts.bound : ++counts.candidates;
        bound += link.bound;
        aggregate += link.aggregate;
        counts.outputsWithLinks.emplace(link.control, member.source);
        counts.inputsWithLinks.insert(input.node);
        counts.devicePairs.emplace(snapshot.browse.iedOwners.at(link.control),
            snapshot.browse.iedOwners.at(input.node));
        const auto declaredFc = doc.attribute(member.source, QStringLiteral("fc"));
        const auto sourceFc = source.mmsItem.section('$', 1, 1);
        if (!sourceFc.isEmpty() && sourceFc != declaredFc)
            ++inconsistentFc;
        if (!link.bound && doc.attribute(member.source, QStringLiteral("daName")).isEmpty()
            && doc.attribute(input.node, QStringLiteral("daName")).isEmpty()) {
            ++counts.candidateFcd;
            counts.candidateFcdFcEvidence += FcEvidence(snapshot.analysis.fcdaTraces.value(member.source));
        }
        reverseConsistent &= byControlCount[i] == 1 && byInputCount[i] == 1;
    }

    int missingService = 0, missingSourceControl = 0, inferred = 0, uniqueMember = 0;
    int multiMember = 0, noMember = 0, fcdWithoutSourceFc = 0;
    QJsonObject dataStates, controlStates;
    QJsonArray inputDetails;
    for (const auto& input : tasks.inputs) {
        missingService += doc.attribute(input.node, QStringLiteral("serviceType")).isEmpty();
        missingSourceControl += doc.attribute(input.node, QStringLiteral("srcCBName")).isEmpty();
        inferred += input.inferred;
        const auto links = tasks.linksByInput.value(input.node);
        uniqueMember += links.size() == 1;
        multiMember += links.size() > 1;
        noMember += links.empty();
        const auto stateOf = [&](int ref) {
            return ref < 0 ? QStringLiteral("Absent") : State(snapshot.analysis.references.at(ref).state);
        };
        const auto dataState = stateOf(input.dataReference);
        const auto controlState = stateOf(input.controlReference);
        dataStates[dataState] = dataStates.value(dataState).toInt() + 1;
        controlStates[controlState] = controlStates.value(controlState).toInt() + 1;
        if (doc.attribute(input.node, QStringLiteral("daName")).isEmpty()
            && doc.attribute(input.node, QStringLiteral("fc")).isEmpty()
            && !FcEvidence(snapshot.analysis.extRefTraces.value(input.node)))
            ++fcdWithoutSourceFc;
        if (details) {
            QJsonArray members;
            for (const int index : links) {
                const auto& link = tasks.memberLinks.at(index);
                const auto& ref = snapshot.analysis.references.at(link.memberReference);
                members.append(QJsonObject{{"ordinal", ref.memberOrdinal}, {"bound", link.bound},
                    {"aggregate", link.aggregate}, {"fc", doc.attribute(ref.source, QStringLiteral("fc"))},
                    {"control", doc.attribute(link.control, QStringLiteral("name"))}});
            }
            inputDetails.append(QJsonObject{{"dataState", dataState}, {"controlState", controlState},
                {"inferred", input.inferred}, {"members", members}});
        }
    }

    QElapsedTimer timer;
    timer.start();
    const auto rows = QuerySclConnections(snapshot, NoNode, {}, {}, nullptr);
    QJsonObject result{{"sha256", QString::fromLatin1(snapshot.analysis.sha256)},
        {"ieds", int(snapshot.browse.ieds.size())}, {"inputs", int(tasks.inputs.size())},
        {"signalInstances", int(tasks.catalog.instances.size())}, {"dataStates", dataStates},
        {"controlStates", controlStates}, {"missingService", missingService},
        {"missingSourceControl", missingSourceControl}, {"inferredInputs", inferred},
        {"fcdWithoutSourceFc", fcdWithoutSourceFc}, {"uniqueMemberInputs", uniqueMember},
        {"multipleMemberInputs", multiMember}, {"noMemberInputs", noMember},
        {"links", int(tasks.memberLinks.size())}, {"bound", bound}, {"aggregate", aggregate},
        {"inconsistentFc", inconsistentFc}, {"reverseConsistent", reverseConsistent},
        {"relationsLimited", tasks.relationsLimited}, {"goose", goose.Json()}, {"sv", sv.Json()},
        {"connectionRows", int(rows.rows.size())}, {"connectionRowsLimited", rows.limited},
        {"queryMs", Milliseconds(timer)}};
    int rowBound = 0, rowCandidate = 0, noReceiver = 0;
    for (const auto& row : rows.rows) {
        rowBound += row.bound;
        rowCandidate += row.candidates;
        noReceiver += row.receiver == NoNode;
    }
    result.insert("rowBound", rowBound);
    result.insert("rowCandidate", rowCandidate);
    result.insert("rowsWithoutReceiver", noReceiver);
    if (details)
        result.insert("inputDetails", inputDetails);
    return result;
}

// Synthetic snippets deliberately isolate configuration relationships and exercise
// the production Reader and ReferenceResolver, without a second XML parser.
const QByteArray Source = "iedName='P' ldInst='LD' lnClass='GGIO' lnInst='1' doName='Ind'";
const QByteArray Da = " daName='stVal'";
const QByteArray Control = " srcLDInst='LD' srcLNClass='LLN0' srcCBName='CB'";
const QByteArray Goose = " serviceType='GOOSE'";
const QByteArray Gse = "<GSEControl name='CB' type='GOOSE' datSet='D' appID='Demo' confRev='1'/>";
const QByteArray Sv = "<SampledValueControl name='SV' datSet='D' smvID='DemoSV' confRev='1'/>";
const QByteArray Member = "<FCDA ldInst='LD' lnClass='GGIO' lnInst='1' doName='Ind' daName='stVal' fc='ST'/>";
const QByteArray Fcd = "<FCDA ldInst='LD' lnClass='GGIO' lnInst='1' doName='Ind' fc='ST'/>";

QByteArray ExtRef(const QByteArray& attributes)
{
    return "<ExtRef " + attributes + "/>";
}

QByteArray Receiver(int i, const QByteArray& refs)
{
    return "<IED name='R" + QByteArray::number(i) + "'><AccessPoint name='A'><Server><LDevice inst='R'>"
        "<LN0 lnClass='LLN0' inst='' lnType='Z'><Inputs>" + refs + "</Inputs></LN0>"
        "</LDevice></Server></AccessPoint></IED>";
}

QByteArray Synthetic(const QByteArray& members, const QByteArray& controls,
                     const QByteArray& receivers, bool duplicateServer = false, bool array = false)
{
    QByteArray xml = "<SCL xmlns='http://www.iec.ch/61850/2003/SCL' version='2007' revision='B' release='4'>"
        "<IED name='P'><AccessPoint name='A'><Server><LDevice inst='LD'>"
        "<LN0 lnClass='LLN0' inst='' lnType='Z'><DataSet name='D'>" + members + "</DataSet>"
        + controls + "</LN0><LN lnClass='GGIO' inst='1' lnType='T'/>"
        "</LDevice></Server></AccessPoint>";
    if (duplicateServer)
        xml += "<AccessPoint name='B'><Server><LDevice inst='LD'><LN lnClass='GGIO' inst='1' lnType='T'/>"
            "</LDevice></Server></AccessPoint>";
    xml += "</IED>" + receivers + "<DataTypeTemplates><LNodeType id='Z' lnClass='LLN0'/>"
        "<LNodeType id='T' lnClass='GGIO'><DO name='Ind' type='P'";
    if (array)
        xml += " count='2'";
    xml += "/></LNodeType><DOType id='P' cdc='SPS'><DA name='stVal' bType='BOOLEAN' fc='ST'/>"
        "<DA name='q' bType='Quality' fc='ST'/><DA name='ctlModel' bType='INT32' fc='CF'/>"
        "</DOType></DataTypeTemplates></SCL>";
    return xml;
}

QJsonObject SyntheticCases()
{
    QJsonArray cases;
    bool allObserved = true;
    const auto add = [&](const char* name, const QByteArray& xml, int expectedLinks,
                         int expectedBound, int expectedRows = -1, bool expectLimited = false,
                         bool details = true) {
        QJsonObject timing;
        const auto snapshot = Build(Reader::readBytes(xml), timing);
        auto result = Summarize(snapshot, details);
        const auto actualLinks = result.value("links").toInt();
        const auto actualBound = result.value("bound").toInt();
        const auto actualRows = result.value("connectionRows").toInt();
        const bool observationMatches = (expectedLinks < 0 || actualLinks == expectedLinks)
            && (expectedBound < 0 || actualBound == expectedBound)
            && (expectedRows < 0 || actualRows == expectedRows)
            && result.value("connectionRowsLimited").toBool() == expectLimited
            && result.value("reverseConsistent").toBool();
        allObserved &= observationMatches;
        result.insert("case", QString::fromLatin1(name));
        result.insert("expectedOldLinks", expectedLinks);
        result.insert("expectedOldBound", expectedBound);
        result.insert("observationMatches", observationMatches);
        result.insert("timingMs", timing);
        cases.append(result);
    };

    const auto explicitInput = ExtRef(Source + Da + Goose + Control);
    add("explicitFanout", Synthetic(Member, Gse, Receiver(1, explicitInput) + Receiver(2, explicitInput)), 2, 2);
    add("missingServiceWithControl", Synthetic(Member, Gse, Receiver(1, ExtRef(Source + Da + Control))), 1, 1);
    add("duplicateMemberWithControl", Synthetic(Member + Member, Gse, Receiver(1, explicitInput)), 2, 2);
    add("twoServiceCandidates", Synthetic(Member, Gse + Sv, Receiver(1, ExtRef(Source + Da))), 2, 0);
    auto cfMember = Fcd;
    cfMember.replace("fc='ST'", "fc='CF'");
    add("fcdNoSourceFcWithTwoFcs", Synthetic(Fcd + cfMember, Gse, Receiver(1, ExtRef(Source + Goose + Control))), 2, 2);
    add("explicitControlFcdCoversDa", Synthetic(Fcd, Gse, Receiver(1, explicitInput)), 0, 0);
    add("legacyFcdCoversDa", Synthetic(Fcd, Gse, Receiver(1, ExtRef(Source + Da))), 1, 0);
    auto wrongControl = Control;
    wrongControl.replace("srcCBName='CB'", "srcCBName='WRONG'");
    add("explicitWrongControl", Synthetic(Member, Gse, Receiver(1, ExtRef(Source + Da + Goose + wrongControl))), 0, 0);
    add("explicitWrongService", Synthetic(Member, Gse + Sv,
        Receiver(1, ExtRef(Source + Da + " serviceType='SMV'" + Control))), 0, 0);
    auto gsse = Gse;
    gsse.replace("type='GOOSE'", "type='GSSE'");
    add("gsseControlClassifiedGoose", Synthetic(Member, gsse, Receiver(1, explicitInput)), 1, 1);
    auto externalSource = Source;
    externalSource.replace("iedName='P'", "iedName='Outside'");
    auto partialSource = Source;
    partialSource.replace("ldInst='LD' ", "");
    add("externalPartialAndUnbound", Synthetic(Member, Gse, Receiver(1, ExtRef(externalSource + Da)
        + ExtRef(partialSource + Da) + ExtRef("intAddr='ReservedInput'"))), 0, 0);
    add("duplicateServerSource", Synthetic(Member, Gse, Receiver(1, explicitInput), true), 0, 0);
    auto arrayMember = Member;
    arrayMember.replace("doName='Ind'", "doName='Ind(1)'");
    auto arrayInput = explicitInput;
    arrayInput.replace("doName='Ind'", "doName='Ind(1)'");
    add("indexedMember", Synthetic(arrayMember, Gse, Receiver(1, arrayInput), false, true), 0, 0);

    QByteArray receivers;
    for (int i = 0; i < 513; ++i)
        receivers += Receiver(i, explicitInput);
    add("connectionRowLimit", Synthetic(Member, Gse, receivers), 513, 513, 512, true, false);
    QByteArray manyMembers, manyInputs;
    for (int i = 0; i < 400; ++i) {
        manyMembers += Member;
        manyInputs += ExtRef(Source + Da);
    }
    add("relationBudget", Synthetic(manyMembers, Gse, Receiver(1, manyInputs)), -1, 0, -1, true, false);
    return {{"cases", cases}, {"allObservationsMatch", allObserved}};
}

double Percentile(std::vector<double> values, int percent)
{
    std::sort(values.begin(), values.end());
    return values.at((values.size() * percent + 99) / 100 - 1);
}

QJsonObject QueryTiming(const SclSnapshot& snapshot)
{
    const auto initial = QuerySclConnections(snapshot, NoNode, {}, {}, nullptr);
    const auto mapped = std::find_if(initial.rows.begin(), initial.rows.end(), [](const auto& row) {
        return !row.links.empty();
    });
    if (mapped == initial.rows.end())
        return {};
    std::vector<double> queryTimes, detailTimes, graphTimes;
    for (int i = 0; i < 30; ++i) {
        QElapsedTimer timer;
        timer.start();
        const auto rows = QuerySclConnections(snapshot, i % 2 ? mapped->receiver : mapped->sender,
            mapped->service, {}, nullptr);
        queryTimes.push_back(Milliseconds(timer));
        timer.restart();
        const auto detail = DescribeSclConnection(snapshot, *mapped, 0, true, nullptr);
        detailTimes.push_back(Milliseconds(timer));
        if (rows.rows.empty() || detail.members.empty())
            throw std::runtime_error("Mapped sample was not found through query/description");
        timer.restart();
        const auto graph = ProjectSclRelation(snapshot, *mapped, detail.members.front(), 1, nullptr);
        graphTimes.push_back(Milliseconds(timer));
        if (graph.nodes.empty())
            throw std::runtime_error("Mapped sample did not generate a graph");
    }
    return {{"samples", 30}, {"queryP50Ms", Percentile(queryTimes, 50)},
        {"queryP95Ms", Percentile(queryTimes, 95)}, {"detailP50Ms", Percentile(detailTimes, 50)},
        {"detailP95Ms", Percentile(detailTimes, 95)}, {"graphP50Ms", Percentile(graphTimes, 50)},
        {"graphP95Ms", Percentile(graphTimes, 95)}};
}

QJsonObject FileProbe(const QString& path, bool staged)
{
    QElapsedTimer timer;
    timer.start();
    if (staged) {
        auto parsed = Reader::readFile(path);
        QJsonObject timing{{"readerMs", Milliseconds(timer)}};
        const auto snapshot = Build(std::move(parsed), timing);
        timing.insert("totalMs", Milliseconds(timer));
        const auto peak = PeakWorkingSet();
        return {{"mode", "staged"}, {"timingMs", timing}, {"peakWorkingSetBytes", peak},
            {"snapshot", Summarize(snapshot)}};
    }

    SclAnalysisService service;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&service, &SclAnalysisService::Changed, &loop, [&] {
        if (service.state() != SclAnalysisService::State::Loading)
            loop.quit();
    });
    timeout.start(30000);
    service.Open(path);
    if (service.state() == SclAnalysisService::State::Loading)
        loop.exec();
    if (service.state() != SclAnalysisService::State::Ready || !service.snapshot()) {
        service.Cancel();
        QThreadPool::globalInstance()->waitForDone();
        throw std::runtime_error("SclAnalysisService did not become Ready");
    }
    const auto readyMs = Milliseconds(timer);
    const auto peak = PeakWorkingSet();
    const auto snapshot = service.snapshot();
    auto result = QJsonObject{{"mode", "service"}, {"readyMs", readyMs}, {"peakWorkingSetBytes", peak},
        {"snapshot", Summarize(*snapshot)}, {"queryTiming", QueryTiming(*snapshot)}};
    service.Close();
    result.insert("closed", service.state() == SclAnalysisService::State::Idle && !service.snapshot());
    return result;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    try {
        QJsonObject result;
        int status = 0;
        if (args.size() == 2 && args[1] == "--synthetic") {
            result = SyntheticCases();
            status = result.value("allObservationsMatch").toBool() ? 0 : 1;
        } else if (args.size() == 3 && (args[1] == "--file" || args[1] == "--staged")) {
            result = FileProbe(args[2], args[1] == "--staged");
        } else {
            std::fputs("Usage: SclVirtualCircuitP0 --synthetic | --file <SCL> | --staged <SCL>\n", stderr);
            return 2;
        }
        const auto output = QJsonDocument(result).toJson();
        std::fwrite(output.constData(), 1, size_t(output.size()), stdout);
        return status;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
