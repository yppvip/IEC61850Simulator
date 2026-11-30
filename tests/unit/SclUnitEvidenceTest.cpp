#include "SclAnalysisService.hpp"
#include "SclUnitQuerySession.hpp"
#include "SclUnitPresentation.hpp"
#include "SclReferenceTrace.hpp"
#include <QtTest>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThreadPool>
#include <QCryptographicHash>
#include <algorithm>

using namespace Scl;
using namespace iec61850sim;
namespace {
QByteArray Fixture()
{
    QFile file(QStringLiteral(SCL_FIXTURE_DIR "/Task11Units.scd"));
    if (!file.open(QIODevice::ReadOnly)) qFatal("fixture unavailable");
    return file.readAll();
}
std::shared_ptr<const SclSnapshot> Snapshot(QByteArray bytes = Fixture())
{
    auto a = ReferenceResolver::analyze(Reader::readBytes(std::move(bytes)));
    if (!a.document) qFatal("invalid fixture");
    SclBrowseIndex b(*a.document,nullptr); b.BuildScopes(a,nullptr);
    auto t = SclTaskIndex::Build(a,b,nullptr); auto p = MmsProjector::Build(a);
    auto i = SclMmsIndex::Build(p,a,nullptr);
    return std::make_shared<const SclSnapshot>(SclSnapshot{{},std::move(a),std::move(b),std::move(t),std::move(p),std::move(i)});
}
NodeId Named(const SclSnapshot& s, const char* tag, const QString& name, const char* attr = "name")
{
    const auto& doc = *s.analysis.document;
    for (int n = 0; n < int(doc.nodes.size()); ++n)
        if (doc.nodes[n].isScl() && doc.nodes[n].name == QLatin1String(tag) && doc.attribute(n,QLatin1String(attr)) == name) return n;
    return NoNode;
}
SclUnitRequest Target(const SclSnapshot& s, const QString& object, const QString& field = {}, const QString& fc = "MX",
                      const QString& iedName = "UnitIED", const QString& device = {}, const QString& logicalNode = {})
{
    const auto ied = Named(s,"IED",iedName);
    SclUnitRequest request; auto& r = request.target;
    r.kind = SclMmsQueryKind::ObjectEvidence; r.scope.ied = ied; r.identityDocument = s.analysis.document;
    for (int n = 0; n < int(s.tasks.catalog.instances.size()); ++n) {
        const auto& instance = s.tasks.catalog.instances[n];
        if (s.browse.iedOwners[instance.logicalNode] != ied || s.tasks.catalog.definitions[instance.definition].path != object) continue;
        const auto& doc = *s.analysis.document;
        auto ld = doc.nodes[instance.logicalNode].parent;
        if (!device.isEmpty() && doc.attribute(ld,"inst") != device) continue;
        const auto lnName = doc.attribute(instance.logicalNode,"prefix") + doc.attribute(instance.logicalNode,"lnClass")
            + doc.attribute(instance.logicalNode,"inst");
        if (!logicalNode.isEmpty() && lnName != logicalNode) continue;
        r.key.kind = SclMmsRecordKind::Signal; r.key.node = instance.logicalNode; r.key.record = n; r.key.field = object;
        if (field.isEmpty()) return request;
        SclMmsRequest addresses; addresses.kind = SclMmsQueryKind::Addresses; addresses.signal = n; addresses.scope = r.scope;
        const auto result = QuerySclMms(s,addresses,nullptr);
        for (const auto& row : result.rows) if (row.key.field == field && row.fc == fc) { r.key = row.key; return request; }
    }
    qFatal("test target unavailable"); return {};
}
SclUnitEvidence One(std::shared_ptr<const SclSnapshot> s, const QString& object, const QString& field = {}, const QString& fc = "MX")
{
    auto result = QuerySclUnits(s,Target(*s,object,field,fc),nullptr);
    if (result.limited || result.rows.size() != 1) qFatal("unit query did not complete");
    return result.rows.front();
}
}

class SclUnitEvidenceTest : public QObject {
    Q_OBJECT
private slots:
    void PresentationCopyAndSourceIdentity()
    {
        const auto s = Snapshot();
        auto query = QuerySclUnits(s,Target(*s,"PhV.phsA","cVal.mag.f"),nullptr);
        QVERIFY(query.presentation); QCOMPARE(query.presentation->summary,QStringLiteral("kV"));
        const auto& p = *query.presentation;
        QCOMPARE(p.references.size(),size_t(4));
        const auto stalePresentation = PresentSclUnits(*Snapshot(),query.rows,false,{},nullptr);
        QVERIFY(stalePresentation->limited && stalePresentation->references.empty() && stalePresentation->fields.empty());
        QVERIFY(stalePresentation->summary != p.summary);
        for (const auto& ref : p.references) {
            if (ref.kind == SclReferenceValueKind::UnitSiRaw || ref.kind == SclReferenceValueKind::UnitMultiplierRaw)
                QCOMPARE(ref.origin,MmsValueState::Explicit);
            const auto trace = TraceSclUnit(*s,ref,nullptr);
            QVERIFY(!trace.limited); QCOMPARE(trace.node.value,ref.value);
            QVERIFY(!trace.children.empty());
            bool anchored = false;
            for (const auto& child : trace.children) if (child.source != NoNode) {
                QCOMPARE(child.location.line,s->analysis.document->nodes[child.source].source.line);
                QVERIFY(child.location.line > 0); anchored = true;
            }
            QVERIFY(anchored);
            SclReferenceRequest r; r.anchor = SclReferenceAnchor::Field; r.prepared = p.references;
            for (const auto& field : p.fields) if (field.key == ref.unitField) r.field = field;
            const auto values = CollectSclReferences(*s,r,nullptr,true);
            QCOMPARE(values.entries.size(),size_t(1)); QCOMPARE(values.entries.front().kind,ref.kind);
            QCOMPARE(values.entries.front().value,ref.value);
            auto stale = Snapshot(); QVERIFY(TraceSclUnit(*stale,ref,nullptr).limited);
            auto forged = ref; forged.value += "changed"; QVERIFY(TraceSclUnit(*s,forged,nullptr).limited);
        }
        auto empty = QuerySclUnits(s,Target(*s,"Dimensionless","mag.f"),nullptr);
        int emptyRaw = 0;
        for (const auto& ref : empty.presentation->references) if (ref.value.isEmpty()) {
            ++emptyRaw;
            SclReferenceRequest r; r.anchor = SclReferenceAnchor::Field; r.prepared = empty.presentation->references;
            for (const auto& field : empty.presentation->fields) if (field.key == ref.unitField) r.field = field;
            const auto values = CollectSclReferences(*s,r,nullptr,true);
            QCOMPARE(values.entries.size(),size_t(1)); QCOMPARE(values.entries.front().kind,ref.kind);
        }
        QCOMPARE(emptyRaw,2); // Two empty strings retain different SIUnit / multiplier provenance.
        auto defaults = QuerySclUnits(s,Target(*s,"NoDataSet","mag.f"),nullptr);
        QVERIFY(std::none_of(defaults.presentation->references.begin(),defaults.presentation->references.end(),
            [](const auto& ref) { return ref.kind == SclReferenceValueKind::UnitMultiplierRaw; }));
        auto limited = Target(*s,"PhV.phsA"); limited.workLimit = 1;
        QCOMPARE(QuerySclUnits(s,limited,nullptr).presentation->summary,QStringLiteral("单位查询受限"));
        auto angle = QuerySclUnits(s,Target(*s,"PhV.phsA","cVal.ang.f"),nullptr);
        QVERIFY(angle.presentation->summary != "kV");
        auto aggregate = QuerySclUnits(s,Target(*s,"PhV"),nullptr);
        QVERIFY(aggregate.rows.size() > 1); QCOMPARE(aggregate.presentation->summary,QStringLiteral("多个单位语境"));
    }
    void InstanceTemplateAndDefaults()
    {
        const auto s = Snapshot(); const auto u = One(s,"PhV.phsA","cVal.mag.f");
        QCOMPARE(u.combined,QStringLiteral("kV")); QCOMPARE(u.formula,QStringLiteral("10^3 × (V)"));
        QCOMPARE(u.state,SclUnitState::Compatible); QCOMPARE(u.siUnit.raw,QStringLiteral("29"));
        QCOMPARE(u.siUnit.origin,SclUnitOrigin::Instance); QVERIFY(u.siUnit.ordinalCompatibility);
        QCOMPARE(u.multiplier.exponent,std::optional<int>(3)); QCOMPARE(u.unitFc,QStringLiteral("CF"));
        QCOMPARE(u.multiplier.factor,QStringLiteral("1000"));
        QCOMPARE(u.valueFc,QStringLiteral("MX")); QCOMPARE(u.siUnit.importState,SclUnitImport::DeclaredTrue); QVERIFY(!u.writable);
        QVERIFY(u.siUnit.value.location.line > 0); QCOMPARE(u.siUnit.value.precision,SclEvidencePrecision::OpeningTag);
        QVERIFY(!u.siUnit.typeLinks.isEmpty()); QCOMPARE(u.siUnit.candidates.size(),1);
        QCOMPARE(u.applications.size(),1); QVERIFY(u.applications.front().usesObjectUnits);
        const auto object = One(s,"PhV.phsA"); QCOMPARE(object.applications.size(),4); QVERIFY(object.applicationsComplete);
        QCOMPARE(std::count_if(object.applications.begin(),object.applications.end(),[](const auto& a) { return !a.usesObjectUnits; }),2);
        auto current = One(s,"Current","mag.f"); QCOMPARE(current.combined,QStringLiteral("mA"));
        QCOMPARE(current.state,SclUnitState::Resolved); QVERIFY(!current.relatedScaling.isEmpty());
        auto missing = One(s,"NoDataSet","mag.f"); QCOMPARE(missing.siUnit.origin,SclUnitOrigin::Template);
        QCOMPARE(missing.multiplier.origin,SclUnitOrigin::RuleDefault); QVERIFY(!missing.multiplier.rawPresent);
        QCOMPARE(missing.multiplier.value.node,NoNode); QCOMPARE(missing.combined,QStringLiteral("V"));
        QVERIFY(!missing.multiplier.candidates.isEmpty());
        QCOMPARE(One(s,"Settings","setMag.f","SP").kind,UnitValueKind::Setting);
    }
    void MissingEmptyInvalidAndNoSilentFallback()
    {
        auto s = Snapshot(); auto u = One(s,"Dimensionless","mag.f");
        QCOMPARE(u.siUnit.origin,SclUnitOrigin::Instance); QVERIFY(u.siUnit.rawPresent && u.siUnit.raw.isEmpty());
        QCOMPARE(u.siUnit.ordinal,std::optional<int>(1)); QCOMPARE(u.combined,QStringLiteral("1（无量纲）"));
        u = One(s,"Bad","mag.f"); QCOMPARE(u.siUnit.state,SclUnitState::Invalid); QVERIFY(u.combined.isEmpty());
        auto xml = Fixture(); xml.replace("<Val>V</Val></BDA>","</BDA>");
        u = One(Snapshot(xml),"NoDataSet","mag.f"); QCOMPARE(u.siUnit.state,SclUnitState::Missing);
        QVERIFY(!u.siUnit.rawPresent && u.combined.isEmpty());
        xml = Fixture(); xml.replace("<Val>not-a-unit</Val>","<Val sGroup='1'>V</Val>");
        u = One(Snapshot(xml),"Bad","mag.f"); QCOMPARE(u.siUnit.state,SclUnitState::Blocked);
        xml = Fixture(); xml.replace("<Val>not-a-unit</Val>","<Val>V</Val><Val>A</Val>");
        QCOMPARE(One(Snapshot(xml),"Bad","mag.f").siUnit.state,SclUnitState::Ambiguous);
        const auto repeated = One(Snapshot(xml),"Bad","mag.f"); QCOMPARE(repeated.siUnit.unresolvedSources.size(),2);
    }
    void EnumConflictsAndTypes()
    {
        auto xml = Fixture(); xml.replace("<EnumVal ord=\"29\">V</EnumVal>","<EnumVal ord='29'>V</EnumVal><EnumVal ord='77'>29</EnumVal>");
        auto u = One(Snapshot(xml),"PhV.phsA","cVal.mag.f");
        QCOMPARE(u.siUnit.state,SclUnitState::Ambiguous); QCOMPARE(u.siUnit.candidates.size(),2); QVERIFY(u.combined.isEmpty());
        xml = Fixture(); xml.replace("<EnumVal ord=\"29\">V</EnumVal>","<EnumVal ord='29'>V</EnumVal><EnumVal ord='29'>custom</EnumVal>");
        QCOMPARE(One(Snapshot(xml),"PhV.phsA","cVal.mag.f").siUnit.state,SclUnitState::Ambiguous);
        xml = Fixture(); xml.replace("<EnumType id=\"UnitNames\">","<EnumType id='UnitNames'/><EnumType id=\"UnitNames\">");
        QCOMPARE(One(Snapshot(xml),"PhV.phsA","cVal.mag.f").siUnit.state,SclUnitState::Ambiguous);
        xml = Fixture(); xml.replace("type=\"UnitNames\"","type=\"MissingEnum\"");
        QCOMPARE(One(Snapshot(xml),"PhV.phsA","cVal.mag.f").siUnit.state,SclUnitState::Blocked);
        xml = Fixture(); xml.replace("<EnumVal ord=\"3\">k</EnumVal>","<EnumVal ord='3'>wrongPrefix</EnumVal>");
        QCOMPARE(One(Snapshot(xml),"PhV.phsA","cVal.mag.f").multiplier.state,SclUnitState::Unsupported);
    }
    void AngleMetadataAndUnknownVersion()
    {
        auto s = Snapshot(); auto angle = One(s,"PhV.phsA","cVal.ang.f");
        QCOMPARE(angle.combined,QStringLiteral("deg")); QCOMPARE(angle.rule,QStringLiteral("unit-0.1/UNIT005"));
        QCOMPARE(angle.siUnit.raw,QStringLiteral("29")); // Parent amplitude evidence is retained, not applied.
        QCOMPARE(One(s,"PhaseNoUnits","cVal.ang.f").combined,QStringLiteral("deg"));
        QCOMPARE(One(s,"PhV.phsA","q").state,SclUnitState::NotApplicable);
        QCOMPARE(One(s,"PhV.phsA","units.SIUnit","CF").kind,UnitValueKind::Configuration);
        auto xml = Fixture(); xml.replace(" version=\"2007\" revision=\"B\" release=\"4\"",""); s = Snapshot(xml);
        angle = One(s,"PhV.phsA","cVal.ang.f"); QVERIFY(angle.combined.isEmpty());
        QCOMPARE(angle.state,SclUnitState::Unsupported);
        // A retained parent SIUnit is evidence, never an angle display fallback.
        xml.replace("<Val>3</Val>",""); s = Snapshot(xml);
        const auto unknownAngle = QuerySclUnits(s,Target(*s,"PhV.phsA","cVal.ang.f"),nullptr);
        QCOMPARE(unknownAngle.rows.front().siUnit.literal,QStringLiteral("V"));
        QCOMPARE(unknownAngle.rows.front().multiplier.state,SclUnitState::Missing);
        QCOMPARE(unknownAngle.presentation->summary,QStringLiteral("相角单位待确认"));
        QCOMPARE(QuerySclUnits(s,Target(*s,"PhV.phsA","cVal.mag.f"),nullptr).presentation->summary,
            QStringLiteral("V · 倍率未确认"));
        QCOMPARE(QuerySclUnits(s,Target(*s,"PhV.phsA","q"),nullptr).presentation->summary,
            QStringLiteral("不采用对象幅值单位"));
        xml = Fixture(); xml.replace(" version=\"2007\" revision=\"B\" release=\"4\"",""); s = Snapshot(xml);
        auto missing = One(s,"NoDataSet","mag.f"); QCOMPARE(missing.multiplier.state,SclUnitState::Missing);
        QVERIFY(missing.combined.isEmpty());
        const auto explicitPair = One(s,"PhV.phsA","cVal.mag.f"); QCOMPARE(explicitPair.combined,QStringLiteral("kV"));
        QCOMPARE(explicitPair.state,SclUnitState::Compatible); QCOMPARE(explicitPair.siUnit.importState,SclUnitImport::Unknown);
    }
    void CompositeScopeTemplateAndMembers()
    {
        const auto s = Snapshot(); auto r = Target(*s,"PhV");
        auto result = QuerySclUnits(s,r,nullptr); QVERIFY(!result.limited); QCOMPARE(result.rows.size(),size_t(2));
        QCOMPARE(result.rows[0].objectPath,QStringLiteral("PhV.phsA")); QCOMPARE(result.rows[0].combined,QStringLiteral("kV"));
        QCOMPARE(result.rows[1].objectPath,QStringLiteral("PhV.phsB")); QCOMPARE(result.rows[1].siUnit.origin,SclUnitOrigin::Template);
        r.pageSize = 1; r.offset = 1; result = QuerySclUnits(s,r,nullptr); QCOMPARE(result.total,2); QCOMPARE(result.rows.size(),size_t(1));
        QCOMPARE(result.rows[0].objectPath,QStringLiteral("PhV.phsB"));
        r = Target(*s,"PhV.phsA","cVal.mag.f"); r.target.scope.ied = Named(*s,"IED","OtherIED");
        QVERIFY(QuerySclUnits(s,r,nullptr).rows.empty());
        r = {}; r.target.kind = SclMmsQueryKind::NodeEvidence; r.target.identityDocument = s->analysis.document;
        r.target.target = Named(*s,"DO","Current"); result = QuerySclUnits(s,r,nullptr);
        QCOMPARE(result.rows.size(),size_t(1)); QVERIFY(result.rows[0].templateOnly); QCOMPARE(result.rows[0].logicalNode,NoNode);
        QCOMPARE(result.rows[0].siUnit.origin,SclUnitOrigin::Template);
        const auto ds = Named(*s,"DataSet","LeafDs");
        SclMmsRequest members; members.kind = SclMmsQueryKind::Members; members.target = ds;
        auto listed = QuerySclMms(*s,members,nullptr); QCOMPARE(listed.rows.size(),size_t(3));
        for (int i = 0; i < 2; ++i) {
            r = {}; r.target.kind = SclMmsQueryKind::ObjectEvidence; r.target.key = listed.rows[i].key;
            r.target.identityDocument = s->analysis.document;
            result = QuerySclUnits(s,r,nullptr); QCOMPARE(result.rows.size(),size_t(1));
            QCOMPARE(result.rows[0].sourceMember,listed.rows[i].key.node); QCOMPARE(result.rows[0].memberOrdinal,i+1);
            QCOMPARE(result.rows[0].combined,QStringLiteral("kV"));
        }
        r.target.report = Named(*s,"ReportControl","ReportB");
        result = QuerySclUnits(s,r,nullptr); QCOMPARE(result.rows[0].parentReport,r.target.report);
        QCOMPARE(result.rows[0].sourceReportState,LinkState::Resolved);
        r.target.key.parentReport = Named(*s,"ReportControl","ReportA");
        result = QuerySclUnits(s,r,nullptr); QCOMPARE(result.rows[0].sourceReportState,LinkState::Ambiguous);
        QCOMPARE(result.rows[0].parentReport,NoNode);
        r.target.key.parentReport = NoNode; r.target.report = NoNode;
        r.target.key = listed.rows[2].key; result = QuerySclUnits(s,r,nullptr);
        QCOMPARE(result.rows[0].arrayIndex,2); QCOMPARE(result.rows[0].combined,QStringLiteral("A"));
        auto malformed = Fixture(); malformed.replace("<DOI name=\"Array\" ix=\"2\">","<DOI name='Array' ix='+2'>");
        const auto invalid = Snapshot(malformed); r.target.identityDocument = invalid->analysis.document;
        auto invalidRequest = members; invalidRequest.target = Named(*invalid,"DataSet","LeafDs");
        const auto invalidMembers = QuerySclMms(*invalid,invalidRequest,nullptr); r.target.key = invalidMembers.rows[2].key;
        const auto blocked = QuerySclUnits(invalid,r,nullptr); QCOMPARE(blocked.rows.size(),size_t(1));
        QCOMPARE(blocked.rows[0].siUnit.state,SclUnitState::Blocked); QVERIFY(blocked.rows[0].combined.isEmpty());
        QVERIFY(One(s,"Array").combined.isEmpty());
    }
    void ExactCompositionAndPermissions()
    {
        QCOMPARE(ComposeUnit(QString::fromUtf8("m²"),3),QStringLiteral("10^3 × (m²)"));
        QCOMPARE(ComposeUnit("kg",3),QStringLiteral("10^3 × (kg)"));
        QCOMPARE(ComposeUnit("dBm",3),QStringLiteral("10^3 × (dBm)"));
        QCOMPARE(ComposeUnit("",-2),QStringLiteral("10^-2 × (1)"));
        auto xml = Fixture(); xml.replace("valKind=\"RO\" valImport=\"true\"","valKind='Set' valImport='false'");
        const auto u = One(Snapshot(xml),"PhV.phsA","cVal.mag.f");
        QCOMPARE(u.siUnit.importState,SclUnitImport::Conflict); QVERIFY(!u.writable);
        QVERIFY(!u.siUnit.permissionSources.empty());
        QCOMPARE(UnitMultiplierFactor(-6),QStringLiteral("0.000001"));
        QCOMPARE(UnitMultiplierFactor(0),QStringLiteral("1"));
    }
    void ActualTypeNamespacesAndUnsupportedUnits()
    {
        auto xml = Fixture(); xml.replace("<EnumVal ord=\"29\">V</EnumVal>","<EnumVal ord='29'>A</EnumVal>");
        xml.replace("<EnumVal ord=\"5\">A</EnumVal>","<EnumVal ord='5'>unrelated</EnumVal>");
        const auto changed = One(Snapshot(xml),"PhV.phsA","cVal.mag.f");
        QCOMPARE(changed.siUnit.literal,QStringLiteral("A")); QCOMPARE(changed.combined,QStringLiteral("kA"));
        xml = Fixture(); xml.replace("UnitNames","DifferentUnitEnum"); xml.replace("UnitCfg","DifferentStructure");
        QCOMPARE(One(Snapshot(xml),"PhV.phsA","cVal.mag.f").combined,QStringLiteral("kV"));
        xml = Fixture(); xml.replace("<Val>A</Val>","<Val>custom</Val>");
        xml.replace("<EnumVal ord=\"5\">A</EnumVal>","<EnumVal ord='5'>custom</EnumVal>");
        auto u = One(Snapshot(xml),"Current","mag.f"); QCOMPARE(u.state,SclUnitState::Unsupported);
        QCOMPARE(u.siUnit.literal,QStringLiteral("custom")); QVERIFY(u.combined.isEmpty());
        xml = Fixture(); xml.replace("<Val>not-a-unit</Val>","<Val xmlns='urn:foreign'>A</Val>");
        u = One(Snapshot(xml),"Bad","mag.f"); QCOMPARE(u.siUnit.origin,SclUnitOrigin::Template);
        QCOMPARE(u.siUnit.literal,QStringLiteral("V"));
        xml = Fixture(); xml.replace("<Val>not-a-unit</Val>","<Val><Text xmlns='urn:foreign'>V</Text></Val>");
        QCOMPARE(One(Snapshot(xml),"Bad","mag.f").siUnit.state,SclUnitState::Unsupported);
        xml = Fixture(); xml.replace("<Val>A</Val>","");
        QCOMPARE(One(Snapshot(xml),"Current","mag.f").siUnit.origin,SclUnitOrigin::Template);
    }
    void ArrayGroupFcAndScopeBoundaries()
    {
        auto xml = Fixture(); xml.replace("<SDI name=\"units\"><DAI name=\"SIUnit\"><Val>A</Val>",
            "<SDI name='units' ix='0'><DAI name=\"SIUnit\"><Val>A</Val>");
        QCOMPARE(One(Snapshot(xml),"Current","mag.f").siUnit.state,SclUnitState::Blocked);
        xml = Fixture(); xml.replace("<DAI name=\"SIUnit\"><Val>A</Val>","<DAI name='SIUnit' sGroup='1'><Val>A</Val>");
        QCOMPARE(One(Snapshot(xml),"Current","mag.f").siUnit.state,SclUnitState::Blocked);
        xml = Fixture(); xml.replace("<DA name=\"units\" fc=\"CF\"", "<DA name='units' fc='SP' bType='Struct' type='UnitCfg'/><DA name=\"units\" fc=\"CF\"");
        QCOMPARE(One(Snapshot(xml),"Current","mag.f").state,SclUnitState::Ambiguous);
        const auto s = Snapshot(); auto r = Target(*s,"PhV.phsA","cVal.mag.f");
        r.target.scope.accessPoint = Named(*s,"AccessPoint","AP2");
        QVERIFY(QuerySclUnits(s,r,nullptr).rows.empty());
        r = {}; r.target.kind = SclMmsQueryKind::NodeEvidence;
        r.target.identityDocument = s->analysis.document; r.target.target = Named(*s,"LN","1","inst");
        r.target.scope.ied = Named(*s,"IED","UnitIED");
        const auto ln = QuerySclUnits(s,r,nullptr); QVERIFY(!ln.limited); QVERIFY(ln.rows.size() >= 8);
        r.target.scope.ied = Named(*s,"IED","OtherIED"); QVERIFY(QuerySclUnits(s,r,nullptr).rows.empty());
    }
    void PageCandidateAndWorkCeilings()
    {
        auto xml = Fixture(); QByteArray objects;
        for (int i = 0; i < 210; ++i) objects += "<DO name='Extra" + QByteArray::number(i) + "' type='Magnitude'/>";
        xml.replace("<DO name=\"PhV\"",objects + "<DO name=\"PhV\"");
        auto s = Snapshot(xml); SclUnitRequest r;
        r.target.kind = SclMmsQueryKind::NodeEvidence; r.target.target = Named(*s,"LN","1","inst");
        r.target.identityDocument = s->analysis.document; r.pageSize = 10000;
        auto page = QuerySclUnits(s,r,nullptr); QVERIFY(!page.limited); QCOMPARE(page.rows.size(),size_t(200)); QVERIFY(page.hasMore);
        r.offset = 200; page = QuerySclUnits(s,r,nullptr); QVERIFY(!page.rows.empty()); QVERIFY(!page.hasMore);
        r.offset = 0; r.workLimit = 300; page = QuerySclUnits(s,r,nullptr);
        QVERIFY(page.limited); QVERIFY(page.workUsed <= 300); QVERIFY(page.hasMore);
        xml = Fixture(); QByteArray values;
        for (int i = 0; i < 70; ++i) values += "<EnumVal ord='29'>V</EnumVal>";
        xml.replace("<EnumVal ord=\"29\">V</EnumVal>",values);
        auto u = One(Snapshot(xml),"PhV.phsA","cVal.mag.f");
        QCOMPARE(u.siUnit.state,SclUnitState::Ambiguous); QCOMPARE(u.siUnit.candidates.size(),64); QVERIFY(u.siUnit.candidatesLimited);
    }
    void IndependentSessionsAndDeletion()
    {
        const auto s = Snapshot(); SclUnitQuerySession a,b;
        const SclMmsScope scope{Named(*s,"IED","UnitIED")};
        a.SetContext(s,scope); b.SetContext(s,scope);
        a.Query(Target(*s,"Current","mag.f")); b.Query(Target(*s,"Bad","mag.f")); a.Cancel();
        QTRY_VERIFY(b.result()); QVERIFY(!a.result()); QCOMPARE(b.result()->rows.front().state,SclUnitState::Invalid);
        auto* ephemeral = new SclUnitQuerySession; ephemeral->SetContext(s,scope);
        QPointer<SclUnitQuerySession> guard(ephemeral);
        connect(ephemeral,&SclUnitQuerySession::Ready,ephemeral,[ephemeral] { delete ephemeral; });
        ephemeral->Query(Target(*s,"PhV.phsA","cVal.mag.f")); QTRY_VERIFY(guard.isNull());
    }
    void EncodingAndSourceAnchors()
    {
        auto bytes = Fixture(); bytes.replace("\n","\r\n"); bytes.prepend("\xef\xbb\xbf");
        auto s = Snapshot(bytes); const auto u = One(s,"PhV.phsA","cVal.mag.f");
        const auto tag = s->analysis.source->openingTag(u.siUnit.value.location);
        QCOMPARE(tag,QStringLiteral("<Val>")); QCOMPARE(u.sha256,s->analysis.sha256);
        auto text = QString::fromUtf8(Fixture()); text.replace("encoding=\"UTF-8\"","encoding=\"UTF-16\"");
        QByteArray utf16("\xff\xfe",2);
        for (const auto c : text) { utf16.append(char(c.unicode() & 255)); utf16.append(char(c.unicode() >> 8)); }
        s = Snapshot(utf16); const auto v = One(s,"Current","mag.f"); QCOMPARE(v.combined,QStringLiteral("mA"));
        QCOMPARE(s->analysis.source->openingTag(v.siUnit.value.location),QStringLiteral("<Val>"));
    }
    void IdentityBudgetAndCancel()
    {
        const auto s = Snapshot(); auto r = Target(*s,"PhV.phsA","cVal.mag.f");
        r.target.identityDocument = Snapshot()->analysis.document;
        auto result = QuerySclUnits(s,r,nullptr); QVERIFY(result.limited && result.rows.empty());
        r.target.identityDocument = s->analysis.document; r.workLimit = 1;
        result = QuerySclUnits(s,r,nullptr); QVERIFY(result.limited && result.rows.empty()); QVERIFY(result.workUsed <= 1);
        TaskControl control; control.cancelled = true;
        QVERIFY_EXCEPTION_THROWN(QuerySclUnits(s,r,&control),TaskCancelled);
    }
    void LatestScopeHideAndClose()
    {
        auto s = Snapshot(); std::weak_ptr<const SclSnapshot> weak = s;
        SclUnitQuerySession session; session.SetContext(s,{Named(*s,"IED","UnitIED")});
        QSignalSpy ready(&session,&SclUnitQuerySession::Ready);
        session.Query(Target(*s,"PhV"));
        session.Query(Target(*s,"Bad","mag.f"));
        auto last = session.Query(Target(*s,"Current","mag.f"));
        QTRY_VERIFY(session.result() && session.result()->requestId == last);
        QCOMPARE(session.result()->rows.front().combined,QStringLiteral("mA")); QCOMPARE(ready.size(),1);
        session.Query(Target(*s,"PhV")); session.Cancel(); QTest::qWait(40); QVERIFY(!session.result());
        session.SetContext(s,{Named(*s,"IED","OtherIED")});
        session.Query(Target(*s,"Current","mag.f")); QTRY_VERIFY(session.result()); QVERIFY(session.result()->rows.empty());
        session.SetContext({}); s.reset();
        QTRY_VERIFY_WITH_TIMEOUT(weak.expired(),5000); QVERIFY(!session.result());
    }
    void LocalReportedUnits()
    {
        if(!QCoreApplication::arguments().contains("LocalReportedUnits")) QSKIP("Explicit local read-only reported-unit acceptance");
        const auto path=qEnvironmentVariable("IEC61850_LOCAL_SCL"); QVERIFY(!path.isEmpty());
        QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly)); const auto bytes=file.readAll(); file.close();
        const auto s=Snapshot(bytes);
        if(path.endsWith(".icd",Qt::CaseInsensitive)) {
            auto angle=QuerySclUnits(s,Target(*s,"PhV.phsA","cVal.ang.f","MX","TEMPLATE","PROT","MMXU1"),nullptr);
            QVERIFY(!angle.limited); QCOMPARE(angle.rows.size(),size_t(1));
            QCOMPARE(angle.rows.front().kind,UnitValueKind::Angle);
            QCOMPARE(angle.presentation->summary,QStringLiteral("相角单位待确认"));
            QCOMPARE(angle.rows.front().siUnit.raw,QStringLiteral("V"));
            QCOMPARE(QuerySclUnits(s,Target(*s,"PhV.phsA","cVal.mag.f","MX","TEMPLATE","PROT","MMXU1"),nullptr).presentation->summary,
                QStringLiteral("V · 倍率未确认"));
        } else {
            auto missing=QuerySclUnits(s,Target(*s,"VRtg","setMag.f","SP","PL2201B","PROT","TVTR1"),nullptr);
            QVERIFY(!missing.limited); QCOMPARE(missing.rows.size(),size_t(1));
            QVERIFY(!missing.rows.front().siUnit.rawPresent && !missing.rows.front().multiplier.rawPresent);
            QVERIFY(missing.rows.front().siUnit.instance.node!=NoNode && missing.rows.front().multiplier.instance.node!=NoNode);
            QVERIFY(!missing.presentation->editTargets.empty());
        }
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),bytes);
        qInfo().noquote()<<"Local read-only reported-unit check passed; SHA256="<<QString::fromLatin1(s->analysis.sha256);
    }
    void LocalUnits()
    {
        if (!QCoreApplication::arguments().contains("LocalUnits")) QSKIP("Explicit local read-only acceptance only");
        const auto path = qEnvironmentVariable("IEC61850_LOCAL_SCL"); QVERIFY(!path.isEmpty());
        SclAnalysisService service; service.Open(path);
        QTRY_COMPARE_WITH_TIMEOUT(service.state(),SclAnalysisService::State::Ready,90000);
        auto s = service.snapshot(); auto r = Target(*s,"LinLenKm",{},"MX","PL2201A","PROT","RFLO1");
        SclUnitQuerySession session; session.SetContext(s,r.target.scope);
        session.Query(r); QTRY_VERIFY_WITH_TIMEOUT(session.result(),15000);
        const auto& result = *session.result(); QVERIFY(!result.limited); QCOMPARE(result.rows.size(),size_t(1));
        qInfo().noquote() << QJsonDocument(QJsonObject{{"state",int(result.rows.front().state)},
            {"siState",int(result.rows.front().siUnit.state)},{"workerUs",result.workerUs},{"workUsed",result.workUsed}}).toJson(QJsonDocument::Compact);
        QCOMPARE(result.rows.front().siUnit.raw,QStringLiteral("m")); QCOMPARE(result.rows.front().multiplier.raw,QStringLiteral("3"));
        QCOMPARE(result.rows.front().combined,QStringLiteral("km")); QVERIFY(!result.rows.front().versionConfirmed);
        QVERIFY(!result.rows.front().writable); QVERIFY(result.workUsed <= 100000); QVERIFY(result.workerUs < 500000);
        QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256).toHex(),s->analysis.sha256);
        qInfo().noquote() << QJsonDocument(QJsonObject{{"sha256",QString::fromLatin1(s->analysis.sha256)},
            {"workerUs",result.workerUs},{"workUsed",result.workUsed},{"rows",int(result.rows.size())}}).toJson(QJsonDocument::Compact);
    }
};
QTEST_GUILESS_MAIN(SclUnitEvidenceTest)
#include "SclUnitEvidenceTest.moc"
