#include "SclEditSession.hpp"
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QSemaphore>
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QtConcurrentRun>
#include <QtTest>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
using namespace iec61850sim;
using namespace Scl;
namespace {
QByteArray Fixture() { QFile file(QStringLiteral(SCL_FIXTURE_DIR "/Task11Units.scd")); if(!file.open(QIODevice::ReadOnly)) qFatal("fixture missing"); return file.readAll(); }
QByteArray MissingFixture() { QFile file(QStringLiteral(SCL_FIXTURE_DIR "/Task11UnitsMissingValues.scd")); if(!file.open(QIODevice::ReadOnly)) qFatal("missing-value fixture missing"); return file.readAll(); }
QByteArray Read(const QString& path) { QFile file(path); if(!file.open(QIODevice::ReadOnly)) return {}; return file.readAll(); }
bool Write(const QString& path,const QByteArray& bytes) { QFile file(path); return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size(); }
std::shared_ptr<const SclSnapshot> Snapshot(const QByteArray& bytes=Fixture(),const QString& path={}) { return BuildSclEditSnapshot(bytes,path); }
SclUnitEditCommand Command(const SclSnapshot& s,const QString& path="PhV.phsA") {
    SclUnitEditCommand c; c.identityDocument=s.analysis.document; c.sha256=s.analysis.sha256;
    c.target.identityDocument=s.analysis.document; c.target.kind=SclMmsQueryKind::ObjectEvidence;
    const auto& d=*s.analysis.document;
    for(int i=0;i<int(s.tasks.catalog.instances.size());++i) {
        const auto& instance=s.tasks.catalog.instances[i]; const auto ln=instance.logicalNode;
        if(s.tasks.catalog.definitions[instance.definition].path!=path || d.attribute(d.nodes[ln].parent,"inst")!="LD0") continue;
        auto ied=ln; while(ied!=NoNode && d.nodes[ied].name!="IED") ied=d.nodes[ied].parent;
        if(ied==NoNode || d.attribute(ied,"name")!="UnitIED") continue;
        c.target.key.kind=SclMmsRecordKind::Signal; c.target.key.node=ln; c.target.key.record=i; c.target.key.field=path;
        auto server=d.nodes[d.nodes[ln].parent].parent; auto ap=d.nodes[server].parent;
        c.target.scope={ied,ap,server}; c.siLiteral="A"; c.multiplierLiteral="m";
        c.reason="合成单位纠错"; c.basis="自建样本工程约束，非真实设备许可"; return c;
    }
    qFatal("synthetic target missing"); return c;
}
SclEditDeviceConstraints Caps(const SclSnapshot& s,const SclUnitEditCommand& c) {
    return {s.analysis.document,s.analysis.sha256,c.target.scope,"self-authored-fixture constraints v1",{"V","A",""},{"k","m",""}};
}
QString Reasons(const SclEditPreview& p) { return p.blockers.join(" | "); }
std::shared_ptr<SclEditLease> Lease() { return std::make_shared<SclEditLease>(); }
struct Project {
    QTemporaryDir folder;
    QString source, destination, record;
    std::shared_ptr<const SclSnapshot> snapshot;
    SclUnitEditCommand command;
    SclEditDeviceConstraints caps;
    Project(QByteArray bytes=Fixture()) {
        source=folder.filePath("source.scd"); QDir().mkpath(folder.filePath("exports"));
        destination=folder.filePath("exports/copy.scd"); record=folder.filePath("exports/change.json");
        if(!Write(source,bytes)) qFatal("write fixture failed");
        snapshot=Snapshot(bytes,source); command=Command(*snapshot); caps=Caps(*snapshot,command);
    }
    SclEditPreview Preview(int budget=100000) const { return BuildSclUnitEdit(snapshot,command,caps,7,nullptr,budget); }
};
}
class SclUnitEditPrototypeTest:public QObject {
    Q_OBJECT
private slots:
    void MissingValTransaction_data() {
        QTest::addColumn<bool>("paired"); QTest::addColumn<bool>("prefix"); QTest::addColumn<bool>("empty");
        QTest::newRow("self-closing")<<false<<false<<false;
        QTest::newRow("paired-whitespace")<<true<<false<<false;
        QTest::newRow("prefixed-bom-crlf")<<true<<true<<false;
        QTest::newRow("explicit-empty-literals")<<false<<false<<true;
    }
    void MissingValTransaction() {
        QFETCH(bool,paired); QFETCH(bool,prefix); QFETCH(bool,empty);
        auto bytes=MissingFixture();
        if(paired) {
            bytes.replace("name=\"SIUnit\" valKind=\"RO\" valImport=\"true\"/>","name=\"SIUnit\" valKind=\"RO\" valImport=\"true\"> \n  </DAI>");
            bytes.replace("name=\"multiplier\" valKind=\"RO\" valImport=\"true\"/>","name=\"multiplier\" valKind=\"RO\" valImport=\"true\">\n </DAI>");
        }
        if(prefix) {
            bytes.replace("xmlns=\"http://www.iec.ch/61850/2003/SCL\"","xmlns=\"http://www.iec.ch/61850/2003/SCL\" xmlns:s=\"http://www.iec.ch/61850/2003/SCL\"");
            bytes.replace("<DAI ","<s:DAI "); bytes.replace("</DAI>","</s:DAI>");
            bytes.replace("\n","\r\n"); bytes.prepend("\xef\xbb\xbf");
        }
        Project p(bytes); if(empty) { p.command.siLiteral=""; p.command.multiplierLiteral=""; }
        const auto preview=p.Preview(); QVERIFY2(preview.validated,qPrintable(Reasons(preview)));
        QCOMPARE(preview.patches.size(),size_t(2)); QCOMPARE(preview.impact.insertionParents.size(),2); QVERIFY(preview.impact.changedValues.isEmpty());
        QVERIFY(!preview.before->siUnit.rawPresent); QVERIFY(!preview.before->multiplier.rawPresent);
        QVERIFY(preview.after->siUnit.rawPresent && preview.after->multiplier.rawPresent);
        QCOMPARE(preview.after->siUnit.origin,SclUnitOrigin::Instance);
        QCOMPARE(preview.after->combined,empty ? QStringLiteral("1（无量纲）") : QStringLiteral("mA"));
        QCOMPARE(preview.proposal.value("operations").toObject().value("SIUnit").toString(),QStringLiteral("insertVal"));
        // Independent expected bytes: preserve whitespace, quotes, namespace,
        // BOM and all non-target declarations, without using patch offsets.
        auto expected=bytes; const QByteArray val=prefix ? "s:Val" : "Val", dai=prefix ? "s:DAI" : "DAI";
        for(const auto& field:{QByteArray("SIUnit"),QByteArray("multiplier")}) {
            const QByteArray literal=empty ? QByteArray() : field=="SIUnit" ? QByteArray("A") : QByteArray("m");
            const auto declaration="name=\""+field+"\" valKind=\"RO\" valImport=\"true\"";
            const auto whitespace=field=="SIUnit" ? QByteArray(" \n  ") : QByteArray("\n ");
            auto ws=whitespace; if(prefix) ws.replace("\n","\r\n");
            expected.replace(declaration+(paired ? '>'+ws+"</"+dai+'>' : QByteArray("/>")),
                declaration+'>'+(paired ? ws : QByteArray())+'<'+val+'>'+literal+"</"+val+"></"+dai+'>');
        }
        QCOMPARE(preview.draft->analysis.source->bytes(),expected);
        QCOMPARE(preview.draft->analysis.document->nodes.size(),p.snapshot->analysis.document->nodes.size()+2);
        QCOMPARE(preview.after->objectType,preview.before->objectType+2);
        // Later LN IDs move: checking raw NodeId equality across snapshots would be wrong.
        QVERIFY(preview.before->siUnit.value.node==NoNode && preview.after->siUnit.value.node!=NoNode);
        auto saved=ExportSclUnitEdit(p.snapshot,preview,p.caps,Lease(),p.destination,p.record);
        QVERIFY2(saved.sclWritten && saved.recordWritten,qPrintable(saved.error)); QCOMPARE(Read(p.destination),expected); QCOMPARE(Read(p.source),bytes);
        auto imported=ImportSclUnitProposal(*p.snapshot,preview.proposal);
        QVERIFY(BuildSclUnitEdit(p.snapshot,imported,p.caps,8,nullptr).validated);
        SclEditSession session; session.SetContext(p.snapshot,p.caps); QVERIFY(session.Apply(p.command)); QTRY_VERIFY(session.preview());
        QVERIFY(session.Undo()); QTRY_VERIFY(session.preview() && !session.preview()->changed);
        QVERIFY(session.Redo()); QTRY_VERIFY(session.preview() && session.preview()->validated);
    }
    void MissingValRestrictionsAndMixedTransaction() {
        auto mixed=Fixture(); mixed.replace("<Val>3</Val>",""); Project p(mixed);
        auto preview=p.Preview(); QVERIFY2(preview.validated,qPrintable(Reasons(preview)));
        QCOMPARE(preview.impact.insertionParents.size(),1); QCOMPARE(preview.impact.changedValues.size(),1);
        auto inherited=Fixture(); inherited.replace("<Val>29</Val>",""); Project q(inherited);
        const auto overridden=q.Preview(); QVERIFY2(overridden.validated,qPrintable(Reasons(overridden)));
        QCOMPARE(overridden.before->siUnit.origin,SclUnitOrigin::Template); QCOMPARE(overridden.after->siUnit.origin,SclUnitOrigin::Instance);
        QVERIFY(overridden.draft->analysis.source->bytes().contains("<BDA name=\"SIUnit\" bType=\"Enum\" type=\"UnitNames\" valImport=\"true\"><Val>V</Val></BDA>"));
        for(const auto& replacement:QList<QByteArray>{"<DAI name=\"SIUnit\" valImport=\"false\"/>",
            "<DAI name=\"SIUnit\" valImport=\"true\"><!-- retained --></DAI>",
            "<DAI name=\"SIUnit\" valImport=\"true\">&#32;</DAI>",
            "<DAI name=\"SIUnit\" valImport=\"true\"><![CDATA[ ]]></DAI>",
            "<DAI name=\"SIUnit\" valImport=\"true\"><Private type=\"opaque\"/></DAI>",
            "<DAI name=\"SIUnit\" valImport=\"true\" ix=\"0\"/>",""}) {
            auto bytes=MissingFixture(); bytes.replace("<DAI name=\"SIUnit\" valKind=\"RO\" valImport=\"true\"/>",replacement);
            Project rejected(bytes); const auto blocked=rejected.Preview(); QVERIFY2(!blocked.validated,qPrintable(QString::fromUtf8(replacement)));
            QVERIFY(!ExportSclUnitEdit(rejected.snapshot,blocked,rejected.caps,Lease(),rejected.destination,rejected.record).sclWritten);
            QCOMPARE(Read(rejected.source),bytes);
        }
    }
    void ByteFaithfulDoubleFieldTransaction_data() {
        QTest::addColumn<bool>("bom"); QTest::addColumn<bool>("crlf"); QTest::addColumn<bool>("prefix");
        QTest::newRow("utf8")<<false<<false<<false;
        QTest::newRow("bom-crlf-prefix")<<true<<true<<true;
    }
    void ByteFaithfulDoubleFieldTransaction() {
        QFETCH(bool,bom); QFETCH(bool,crlf); QFETCH(bool,prefix);
        auto bytes=Fixture();
        bytes.replace("<Header id=\"Task11UnitsSynthetic\"/>","<!-- 保留中文与属性顺序 -->\n<Private type='opaque'><x:a xmlns:x='urn:vendor'>untouched</x:a></Private><Header id=\"Task11UnitsSynthetic\"/>");
        if(prefix) { bytes.replace("xmlns=\"http://www.iec.ch/61850/2003/SCL\"","xmlns=\"http://www.iec.ch/61850/2003/SCL\" xmlns:s='http://www.iec.ch/61850/2003/SCL'");
            bytes.replace("<Val>29</Val>","<s:Val\n >29</s:Val>"); }
        if(crlf) bytes.replace("\n","\r\n"); if(bom) bytes.prepend("\xef\xbb\xbf");
        Project project(bytes); const auto preview=project.Preview();
        QVERIFY2(preview.validated,qPrintable(Reasons(preview))); QCOMPARE(preview.patches.size(),size_t(2));
        QCOMPARE(preview.after->combined,QStringLiteral("mA")); QCOMPARE(preview.before->combined,QStringLiteral("kV"));
        QCOMPARE(preview.impact.members.size(),3); QCOMPARE(preview.impact.controls.size(),2); QVERIFY(preview.impact.complete);
        // An independent expected file includes all original bytes, comments, BOM,
        // newlines, Private and attributes; only the two literal strings differ.
        auto expected=bytes; expected.replace(prefix ? QByteArray(" >29</s:Val>") : QByteArray("<Val>29</Val>"),
            prefix ? QByteArray(" >A</s:Val>") : QByteArray("<Val>A</Val>"));
        expected.replace("<Val>3</Val>","<Val>m</Val>");
        QCOMPARE(preview.draft->analysis.source->bytes(),expected);
        QCOMPARE(project.snapshot->analysis.source->bytes(),bytes);
        auto result=ExportSclUnitEdit(project.snapshot,preview,project.caps,Lease(),project.destination,project.record);
        QVERIFY2(result.sclWritten && result.recordWritten,qPrintable(result.error)); QCOMPARE(Read(project.destination),expected);
        QCOMPARE(Read(project.source),bytes);
        auto reopened=Snapshot(Read(project.destination)); QVERIFY(reopened->analysis.document!=project.snapshot->analysis.document);
        QVERIFY(QJsonDocument::fromJson(Read(project.record)).object().value("outputSha256").toString().toLatin1()==reopened->analysis.sha256);
        const auto record=QJsonDocument::fromJson(Read(project.record)).object();
        const auto oldSi=record.value("oldExplanation").toObject().value("SIUnit").toObject();
        QCOMPARE(oldSi.value("raw").toString(),QStringLiteral("29")); QCOMPARE(oldSi.value("literal").toString(),QStringLiteral("V"));
        QCOMPARE(oldSi.value("origin").toString(),QStringLiteral("Instance"));
        const auto newMultiplier=record.value("candidateExplanation").toObject().value("multiplier").toObject();
        QCOMPARE(newMultiplier.value("literal").toString(),QStringLiteral("m")); QCOMPARE(newMultiplier.value("exponent").toInt(),-3);
        QCOMPARE(newMultiplier.value("factor").toString(),QStringLiteral("0.001"));
        QVERIFY(record.value("coverage").toObject().value("XML").toString().startsWith(QStringLiteral("通过")));
        QCOMPARE(record.value("coverage").toObject().value("fullXsd").toString(),QStringLiteral("未执行"));
    }
    void PermissionsAndUnsupportedSyntax_data() {
        QTest::addColumn<QByteArray>("from"); QTest::addColumn<QByteArray>("to");
        QTest::newRow("unknown-version")<<QByteArray("release=\"4\"")<<QByteArray("release='3'");
        QTest::newRow("denied")<<QByteArray("valKind=\"RO\" valImport=\"true\"")<<QByteArray("valKind='Set' valImport='false'");
        QTest::newRow("unspecified-import")<<QByteArray(" valImport=\"true\"")<<QByteArray();
        QTest::newRow("invalid-import")<<QByteArray("valImport=\"true\"")<<QByteArray("valImport='perhaps'");
        QTest::newRow("unknown-valkind")<<QByteArray("valKind=\"RO\"")<<QByteArray("valKind='unknown'");
        QTest::newRow("unknown-unit-attribute")<<QByteArray("valKind=\"RO\"")<<QByteArray("valKind='RO' manufacturerFlag='locked'");
        QTest::newRow("unknown-val-attribute")<<QByteArray("<Val>29</Val>")<<QByteArray("<Val vendor='protected'>29</Val>");
        QTest::newRow("units-array")<<QByteArray("name=\"units\" fc=\"CF\"")<<QByteArray("name='units' count='2' fc='CF'");
        QTest::newRow("bda-array")<<QByteArray("name=\"SIUnit\" bType=\"Enum\"")<<QByteArray("name='SIUnit' count='2' bType='Enum'");
        QTest::newRow("unsupported-cdc")<<QByteArray("id=\"Phase\" cdc=\"CMV\"")<<QByteArray("id='Phase' cdc='Unknown'");
        QTest::newRow("missing-dai")<<QByteArray("<DAI name=\"SIUnit\" valKind=\"RO\" valImport=\"true\"><Val>29</Val></DAI>")<<QByteArray();
        QTest::newRow("self-closing")<<QByteArray("<Val>29</Val>")<<QByteArray("<Val/>");
        QTest::newRow("cdata")<<QByteArray("<Val>29</Val>")<<QByteArray("<Val><![CDATA[29]]></Val>");
        QTest::newRow("entity")<<QByteArray("<Val>29</Val>")<<QByteArray("<Val>&#50;9</Val>");
        QTest::newRow("comment")<<QByteArray("<Val>29</Val>")<<QByteArray("<Val>2<!-- preserve -->9</Val>");
        QTest::newRow("child")<<QByteArray("<Val>29</Val>")<<QByteArray("<Val>29<x xmlns='urn:x'/></Val>");
        QTest::newRow("multiple")<<QByteArray("<Val>29</Val>")<<QByteArray("<Val>29</Val><Val>V</Val>");
        QTest::newRow("setting-group")<<QByteArray("<Val>29</Val>")<<QByteArray("<Val sGroup='1'>29</Val>");
        QTest::newRow("signature")<<QByteArray("<Header id=\"Task11UnitsSynthetic\"/>")<<QByteArray("<Signature xmlns='http://www.w3.org/2000/09/xmldsig#'/>");
        QTest::newRow("affected-private")<<QByteArray("<DOI name=\"PhV\">")<<QByteArray("<DOI name='PhV'><Private type='unknown'/>");
        QTest::newRow("affected-extension")<<QByteArray("<DOI name=\"PhV\">")<<QByteArray("<DOI name='PhV'><x:a xmlns:x='urn:unknown'/>");
        QTest::newRow("affected-extension-attribute")<<QByteArray("<DOI name=\"PhV\">")<<QByteArray("<DOI name='PhV' xmlns:x='urn:unknown' x:protected='true'>");
    }
    void PermissionsAndUnsupportedSyntax() {
        QFETCH(QByteArray,from); QFETCH(QByteArray,to); auto bytes=Fixture(); bytes.replace(from,to);
        Project project(bytes); auto preview=project.Preview(); QVERIFY2(!preview.validated,qPrintable(Reasons(preview)));
        QVERIFY(!preview.blockers.isEmpty()); QVERIFY(!preview.proposal.value("changes").toObject().isEmpty());
        QCOMPARE(preview.proposal.value("coverage").toObject().value("XML").toString(),QStringLiteral("未执行"));
        const auto result=ExportSclUnitEdit(project.snapshot,preview,project.caps,Lease(),project.destination,project.record);
        QVERIFY(!result.sclWritten && !result.recordWritten); QVERIFY(!QFile::exists(project.destination)); QCOMPARE(Read(project.source),bytes);
        QString error; QVERIFY(SaveSclUnitProposal(project.folder.filePath("proposal.json"),preview.proposal,error));
    }
    void EncodingAndPatchConflicts() {
        auto text=QString::fromUtf8(Fixture()); text.replace("UTF-8","UTF-16"); QByteArray utf16("\xff\xfe",2);
        for(auto c:text) { utf16.append(char(c.unicode()&255)); utf16.append(char(c.unicode()>>8)); }
        Project project(utf16); QVERIFY(!project.Preview().validated);
        auto plain=Snapshot(); auto command=Command(*plain);
        auto p=BuildSclUnitEdit(plain,command,Caps(*plain,command),1,nullptr); QVERIFY2(p.validated,qPrintable(Reasons(p)));
        auto patches=p.patches; patches[1]=patches[0];
        QVERIFY_EXCEPTION_THROWN(ApplySourcePatches(*plain->analysis.source,plain->analysis.sha256,patches),std::runtime_error);
        patches=p.patches; patches[0].expected="wrong";
        QVERIFY_EXCEPTION_THROWN(ApplySourcePatches(*plain->analysis.source,plain->analysis.sha256,patches),std::runtime_error);
        QVERIFY_EXCEPTION_THROWN(ApplySourcePatches(*plain->analysis.source,"bad sha",p.patches),std::runtime_error);
        TaskControl cancelled; cancelled.cancelled=true;
        QVERIFY_EXCEPTION_THROWN(BuildSclUnitEdit(plain,command,Caps(*plain,command),1,&cancelled),TaskCancelled);
        auto dtd=Fixture(); dtd.replace("<SCL ","<!DOCTYPE SCL [<!ENTITY x 'A'>]><SCL ");
        QVERIFY_EXCEPTION_THROWN(Snapshot(dtd),std::runtime_error);
    }
    void DeviceScopeOptionsIdentityAndNoop() {
        Project p; auto caps=p.caps; caps.evidence.clear(); QVERIFY(!BuildSclUnitEdit(p.snapshot,p.command,caps,1,nullptr).validated);
        caps=p.caps; caps.scope.accessPoint=NoNode; QVERIFY(!BuildSclUnitEdit(p.snapshot,p.command,caps,1,nullptr).validated);
        caps=p.caps; caps.siLiterals={"V"}; QVERIFY(!BuildSclUnitEdit(p.snapshot,p.command,caps,1,nullptr).validated);
        auto c=p.command; c.siLiteral="29"; QVERIFY(!BuildSclUnitEdit(p.snapshot,c,p.caps,1,nullptr).validated); // Output uses literal, not ord compatibility.
        c.siLiteral="A</Val><Val>V"; QVERIFY(!BuildSclUnitEdit(p.snapshot,c,p.caps,1,nullptr).validated);
        c=p.command; c.identityDocument=Snapshot()->analysis.document; QVERIFY(!BuildSclUnitEdit(p.snapshot,c,p.caps,1,nullptr).validated);
        c=p.command; c.sha256="stale"; QVERIFY(!BuildSclUnitEdit(p.snapshot,c,p.caps,1,nullptr).validated);
        c=p.command; c.reason.clear(); QVERIFY(!BuildSclUnitEdit(p.snapshot,c,p.caps,1,nullptr).validated);
        c=p.command; c.siLiteral.reset(); c.multiplierLiteral=QStringLiteral("");
        auto empty=BuildSclUnitEdit(p.snapshot,c,p.caps,1,nullptr); QVERIFY2(empty.validated,qPrintable(Reasons(empty)));
        QCOMPARE(empty.after->combined,QStringLiteral("V")); QVERIFY(empty.after->multiplier.rawPresent);
        c=p.command; c.multiplierLiteral.reset();
        auto first=BuildSclUnitEdit(p.snapshot,c,p.caps,1,nullptr); QVERIFY(first.validated);
        auto unchanged=Snapshot(first.draft->analysis.source->bytes()); c=Command(*unchanged); c.multiplierLiteral.reset();
        auto noop=BuildSclUnitEdit(unchanged,c,Caps(*unchanged,c),2,nullptr); QVERIFY(!noop.validated && !noop.changed);
        auto array=Command(*p.snapshot,"Array"); QVERIFY(!BuildSclUnitEdit(p.snapshot,array,Caps(*p.snapshot,array),1,nullptr).validated);
    }
    void ImpactBudgetsAndUnresolvedMembers() {
        Project p; auto limited=p.Preview(100); QVERIFY(!limited.validated); QVERIFY(limited.impact.workUsed<=100);
        auto bytes=Fixture(); bytes.replace("<DataSet name=\"ObjectDs\">","<DataSet name='ObjectDs'><FCDA ldInst='LD0' lnClass='MMXU' lnInst='1' doName='PhV.phsA' daName='unknown' fc='MX'/>");
        Project unknown(bytes); auto blocked=unknown.Preview(); QVERIFY(!blocked.validated); QVERIFY(!blocked.impact.complete);
        bytes=Fixture(); QByteArray extra;
        for(int i=0;i<210;++i) extra+="<FCDA ldInst='LD0' lnClass='MMXU' lnInst='1' doName='PhV.phsA' fc='MX'/>";
        bytes.replace("<DataSet name=\"ObjectDs\">","<DataSet name='ObjectDs'>"+extra);
        Project huge(bytes); blocked=huge.Preview(); QVERIFY(!blocked.validated && !blocked.impact.complete);
    }
    void ExportConflictAliasRaceAndIoFailures() {
        for(int scenario=0;scenario<10;++scenario) {
            Project p; auto preview=p.Preview(); QVERIFY2(preview.validated,qPrintable(Reasons(preview)));
            auto destination=p.destination; auto record=p.record; auto lease=Lease(); SclEditIoProbe io;
            if(scenario==0) {
                const auto mtime=QFileInfo(p.source).lastModified(); const auto size=QFileInfo(p.source).size();
                auto changed=Read(p.source); changed.replace("Synthetic","Synthetix"); QVERIFY(Write(p.source,changed));
                QFile file(p.source); QVERIFY(file.open(QIODevice::ReadWrite)); QVERIFY(file.setFileTime(mtime,QFileDevice::FileModificationTime)); file.close();
                QCOMPARE(QFileInfo(p.source).size(),size); QCOMPARE(QFileInfo(p.source).lastModified(),mtime);
            }
            if(scenario==1) { QVERIFY(Write(destination,"existing")); }
            if(scenario==2) destination=p.source.toUpper();
            if(scenario==3) destination=p.folder.filePath("exports/missing/copy.scd");
            if(scenario==4) io.proceed=[](auto stage) { return stage!=SclEditIoProbe::BeforeStageWrite; };
            if(scenario==5) io.proceed=[](auto stage) { return stage!=SclEditIoProbe::AfterStageWrite; };
            if(scenario==6) io.proceed=[&](auto stage) { if(stage==SclEditIoProbe::BeforePublish) { QMutexLocker guard(&lease->mutex); lease->cancelled=true; } return true; };
            if(scenario==7) io.proceed=[&](auto stage) { if(stage==SclEditIoProbe::AfterDestinationCheck) Write(destination,"racing target"); return true; };
            if(scenario==8) io.proceed=[](auto stage) { return stage!=SclEditIoProbe::BeforeRecord; };
            if(scenario==9) io.proceed=[](auto stage) { return stage!=SclEditIoProbe::DuringStageWrite; };
            const auto result=ExportSclUnitEdit(p.snapshot,preview,p.caps,lease,destination,record,nullptr,io);
            if(scenario==8) { QVERIFY(result.sclWritten && !result.recordWritten); QCOMPARE(Read(destination),preview.draft->analysis.source->bytes()); }
            else QVERIFY2(!result.sclWritten && !result.recordWritten,qPrintable(result.error));
            QVERIFY(!result.error.isEmpty());
            if(scenario==1) QCOMPARE(Read(destination),QByteArray("existing"));
            if(scenario==7) QCOMPARE(Read(destination),QByteArray("racing target"));
            QCOMPARE(QDir(p.folder.filePath("exports")).entryList({"*.stage"},QDir::Files|QDir::Hidden).size(),0);
        }
        Project p; const auto preview=p.Preview();
        auto forged=preview; forged.command.siLiteral="Hz"; // A public DTO cannot grant permission or reuse an old candidate.
        QVERIFY(!ExportSclUnitEdit(p.snapshot,forged,p.caps,Lease(),p.destination,p.record).sclWritten);
        QString error; QVERIFY(SaveSclUnitProposal(p.folder.filePath("proposal.json"),preview.proposal,error));
        QVERIFY(!SaveSclUnitProposal(p.folder.filePath("proposal.json"),preview.proposal,error));
        QVERIFY(!SaveSclUnitProposal(p.folder.filePath("proposal.scd"),preview.proposal,error));
    }
    void NativeAliasesAndSourceWriteLease() {
#ifdef Q_OS_WIN
        Project p; const auto preview=p.Preview(); QVERIFY(preview.validated);
        auto link=p.folder.filePath("exports/hardlink.scd");
        QVERIFY(CreateHardLinkW(reinterpret_cast<LPCWSTR>(link.utf16()),reinterpret_cast<LPCWSTR>(p.source.utf16()),nullptr));
        QVERIFY(!ExportSclUnitEdit(p.snapshot,preview,p.caps,Lease(),link,p.record).sclWritten);
        QCOMPARE(Read(p.source),p.snapshot->analysis.source->bytes());
        auto symbolic=p.folder.filePath("exports/symbolic.scd");
        const bool symlink=CreateSymbolicLinkW(reinterpret_cast<LPCWSTR>(symbolic.utf16()),reinterpret_cast<LPCWSTR>(p.source.utf16()),2)!=0;
        if(symlink) {
            QVERIFY(!ExportSclUnitEdit(p.snapshot,preview,p.caps,Lease(),symbolic,p.record).sclWritten);
            auto dangling=p.folder.filePath("exports/dangling.scd"), missing=p.folder.filePath("absent.scd");
            QVERIFY(CreateSymbolicLinkW(reinterpret_cast<LPCWSTR>(dangling.utf16()),reinterpret_cast<LPCWSTR>(missing.utf16()),2));
            QVERIFY(!ExportSclUnitEdit(p.snapshot,preview,p.caps,Lease(),dangling,p.record).sclWritten);
        } else qInfo()<<"Symbolic-link creation privilege unavailable; atomic no-replace publication remains enforced";
        bool attempted=false, wrote=false;
        SclEditIoProbe io; io.proceed=[&](auto stage) { if(stage==SclEditIoProbe::BeforePublish) { attempted=true; wrote=Write(p.source,"external writer"); } return true; };
        auto result=ExportSclUnitEdit(p.snapshot,preview,p.caps,Lease(),p.destination,p.record,nullptr,io);
        QVERIFY(attempted && !wrote); QVERIFY(result.sclWritten && result.recordWritten); QCOMPARE(Read(p.source),p.snapshot->analysis.source->bytes());
        qInfo()<<"Native aliases: hardlink=true, symlink="<<symlink<<"; source write lease enforced";
#else
        QSKIP("Atomic publisher prototype is Windows-only");
#endif
    }
    void DirectoryReparseAliasDenied() {
#ifdef Q_OS_WIN
        Project p; const auto preview=p.Preview(); QVERIFY(preview.validated);
        const auto junction=p.folder.filePath("alias");
        QProcess process; auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("SCL_TEST_JUNCTION",QDir::toNativeSeparators(junction));
        environment.insert("SCL_TEST_TARGET",QDir::toNativeSeparators(p.folder.filePath("exports")));
        process.setProcessEnvironment(environment);
        process.start("C:/Windows/System32/WindowsPowerShell/v1.0/powershell.exe",{"-NoProfile","-NonInteractive","-Command",
            "$ErrorActionPreference='Stop'; New-Item -ItemType Junction -Path $env:SCL_TEST_JUNCTION -Target $env:SCL_TEST_TARGET | Out-Null"});
        QVERIFY(process.waitForFinished(10000)); QCOMPARE(process.exitCode(),0);
        const auto cleanup=qScopeGuard([&] { RemoveDirectoryW(reinterpret_cast<LPCWSTR>(junction.utf16())); });
        const auto result=ExportSclUnitEdit(p.snapshot,preview,p.caps,Lease(),junction+"/alias.scd",p.record);
        QVERIFY(!result.sclWritten); QVERIFY(result.error.contains(QStringLiteral("重解析")));
        QVERIFY(!QFile::exists(p.folder.filePath("exports/alias.scd")));
#else
        QSKIP("Windows reparse-point prototype");
#endif
    }
    void ProposalImportRebindsAndRejectsStaleOrTamperedTargets() {
        Project p; auto preview=p.Preview(); auto proposal=preview.proposal;
        auto snapshot=Snapshot(Read(p.source),p.source);
        auto imported=ImportSclUnitProposal(*snapshot,proposal); QVERIFY(imported.identityDocument==snapshot->analysis.document);
        QVERIFY_EXCEPTION_THROWN(ImportSclUnitProposal(*snapshot,proposal,nullptr,1),std::runtime_error);
        TaskControl cancelled; cancelled.cancelled=true;
        QVERIFY_EXCEPTION_THROWN(ImportSclUnitProposal(*snapshot,proposal,&cancelled),TaskCancelled);
        QVERIFY(imported.identityDocument!=p.command.identityDocument);
        auto rechecked=BuildSclUnitEdit(snapshot,imported,Caps(*snapshot,imported),10,nullptr); QVERIFY(rechecked.validated);
        auto changed=Fixture(); changed.replace("Synthetic","Synthetix"); auto other=Snapshot(changed);
        QVERIFY_EXCEPTION_THROWN(ImportSclUnitProposal(*other,proposal),std::runtime_error);
        auto target=proposal.value("target").toObject(); target.insert("object","Current"); proposal.insert("target",target);
        QVERIFY_EXCEPTION_THROWN(ImportSclUnitProposal(*snapshot,proposal),std::runtime_error);
        proposal=preview.proposal; auto changes=proposal.value("changes").toObject(); changes.insert("valImport",true); proposal.insert("changes",changes);
        QVERIFY_EXCEPTION_THROWN(ImportSclUnitProposal(*snapshot,proposal),std::runtime_error);
    }
    void RevisionUndoRedoReplacementCloseAndConcurrentExport() {
        Project p; SclEditSession session; session.SetContext(p.snapshot,p.caps);
        auto oversized=p.command; oversized.reason=QString(4097,'x'); QVERIFY(!session.Apply(oversized));
        auto wrongContext=p.command; wrongContext.target.identityDocument=Snapshot()->analysis.document; QVERIFY(!session.Apply(wrongContext));
        QSignalSpy ready(&session,&SclEditSession::Ready); QVERIFY(session.Apply(p.command));
        QTRY_VERIFY(session.preview()); QVERIFY2(session.preview()->validated,qPrintable(Reasons(*session.preview())));
        QCOMPARE(session.preview()->after->combined,QStringLiteral("mA"));
        QVERIFY(session.Undo()); QTRY_VERIFY(session.preview()); QVERIFY(!session.preview()->changed); QVERIFY(!session.Export(p.destination,p.record));
        QVERIFY(session.Redo()); QTRY_VERIFY(session.preview() && session.preview()->validated);
        auto c=p.command; c.siLiteral="V"; c.multiplierLiteral.reset(); QVERIFY(session.Apply(c));
        QTRY_VERIFY(session.preview()); QCOMPARE(session.preview()->after->combined,QStringLiteral("mV"));
        QVERIFY(session.Undo()); QTRY_VERIFY(session.preview()); QCOMPARE(session.preview()->after->combined,QStringLiteral("mA"));
        QSignalSpy exported(&session,&SclEditSession::Exported); QVERIFY(session.Export(p.destination,p.record));
        QTRY_COMPARE(exported.size(),1); QVERIFY(session.exportResult().sclWritten && session.exportResult().recordWritten);
        QVERIFY(session.Redo()); session.Cancel(); QTest::qWait(30); QVERIFY(!session.preview());
        // Saturate the pool to make stale queued deliveries deterministic.
        auto* pool=QThreadPool::globalInstance(); const auto previous=pool->maxThreadCount(); pool->waitForDone(); pool->setMaxThreadCount(1);
        QSemaphore gate,started; auto blocker=QtConcurrent::run([&] { started.release(); gate.acquire(); }); started.acquire();
        const auto releaseOnFailure=qScopeGuard([&] { gate.release(); pool->waitForDone(); pool->setMaxThreadCount(previous); });
        QVERIFY(session.Apply(c)); const auto oldRevision=session.revision();
        c.siLiteral="A"; QVERIFY(session.Apply(c)); QVERIFY(session.revision()>oldRevision);
        gate.release(); blocker.waitForFinished();
        QTRY_VERIFY(session.preview()); QCOMPARE(session.preview()->revision,session.revision()); QCOMPARE(session.preview()->after->combined,QStringLiteral("mA"));
        pool->waitForDone(); pool->setMaxThreadCount(previous);
        // Editing while an export is queued cancels its lease before publication.
        pool->setMaxThreadCount(1); auto hold=QtConcurrent::run([&] { started.release(); gate.acquire(); }); started.acquire();
        const auto late=p.folder.filePath("exports/late.scd"); QVERIFY(session.Export(late,p.folder.filePath("exports/late.json")));
        c.siLiteral="V"; QVERIFY(session.Apply(c)); gate.release(); hold.waitForFinished();
        QTRY_VERIFY(session.preview() && session.preview()->validated); QCOMPARE(session.preview()->after->combined,QStringLiteral("mV"));
        QVERIFY(!QFile::exists(late)); pool->waitForDone(); pool->setMaxThreadCount(previous);
        auto s=Snapshot(); auto command=Command(*s); auto caps=Caps(*s,command); std::weak_ptr<const SclSnapshot> weak=s;
        session.SetContext(s,caps); QVERIFY(session.Apply(command)); session.SetContext({}); s.reset();
        QTRY_VERIFY_WITH_TIMEOUT(weak.expired(),5000); QVERIFY(!session.preview());
    }
    void ProductionPreparationAndProposalRevision() {
        Project p; auto initial=p.Preview(); QVERIFY(initial.before);
        const auto target=PrepareSclUnitEditTarget(p.snapshot,*initial.before,nullptr);
        QVERIFY2(target.error.isEmpty(),qPrintable(target.error)); QCOMPARE(target.command.target.key,p.command.target.key);
        QVERIFY(target.siOptions.contains("A")); QVERIFY(target.multiplierOptions.contains("m"));
#ifdef IEC61850_ENABLE_SCL_UNIT_EXPORT
        QVERIFY(target.constraints.document==p.snapshot->analysis.document);
#else
        QVERIFY(!target.constraints.document);
#endif
        auto forged=*initial.before; forged.document=Snapshot()->analysis.document;
        QVERIFY(!PrepareSclUnitEditTarget(p.snapshot,forged,nullptr).error.isEmpty());
        auto array=*initial.before; array.arrayIndex=1;
        const auto readonly=PrepareSclUnitEditTarget(p.snapshot,array,nullptr); QVERIFY(readonly.error.isEmpty());
        QVERIFY(!readonly.command.proposalOnlyReason.isEmpty());
        auto suggestion=readonly.command; suggestion.siLiteral="A"; suggestion.reason="只读建议"; suggestion.basis="非导入许可";
        const auto blocked=BuildSclUnitEdit(p.snapshot,suggestion,p.caps,1,nullptr);
        QVERIFY(!blocked.validated); QVERIFY(!blocked.proposal.value("readOnlyContext").toString().isEmpty());
        QVERIFY_EXCEPTION_THROWN(ImportSclUnitProposal(*p.snapshot,blocked.proposal),std::runtime_error);
        TaskControl cancelled; cancelled.cancelled=true;
        QVERIFY_EXCEPTION_THROWN(PrepareSclUnitEditTarget(p.snapshot,*initial.before,&cancelled),TaskCancelled);
        auto changed=Fixture(); changed.replace("Synthetic","Synthetix"); auto other=Snapshot(changed);
        const auto before=BuildSclUnitEdit(other,Command(*other),{},1,nullptr).before; QVERIFY(before);
        QVERIFY(!PrepareSclUnitEditTarget(other,*before,nullptr).constraints.document);
        SclEditSession session; session.SetContext(p.snapshot,p.caps); QVERIFY(session.Apply(p.command)); QTRY_VERIFY(session.preview());
        // Full-form commands retain undo but do not silently merge fields from the last form.
        auto replacement=p.command; replacement.siLiteral.reset(); replacement.multiplierLiteral="m";
        QVERIFY(session.Apply(replacement,true)); QTRY_VERIFY(session.preview());
        QCOMPARE(session.preview()->after->combined,QStringLiteral("mV")); QCOMPARE(session.preview()->patches.size(),size_t(1));
        QVERIFY(session.Undo()); QTRY_VERIFY(session.preview()); QCOMPARE(session.preview()->after->combined,QStringLiteral("mA"));
        auto* pool=QThreadPool::globalInstance(); pool->waitForDone(); const auto maximum=pool->maxThreadCount(); pool->setMaxThreadCount(1);
        QSemaphore gate,started; auto blocker=QtConcurrent::run([&] { started.release(); gate.acquire(); }); started.acquire();
        const auto cleanup=qScopeGuard([&] { gate.release(); pool->waitForDone(); pool->setMaxThreadCount(maximum); });
        const auto stale=p.folder.filePath("exports/stale-proposal.json");
        QVERIFY(session.SaveProposal(stale)); QVERIFY(session.Apply(replacement,true));
        gate.release(); blocker.waitForFinished(); QTRY_VERIFY(session.preview()); QVERIFY(!QFile::exists(stale));
        const auto fresh=p.folder.filePath("exports/current-proposal.json");
        QSignalSpy saved(&session,&SclEditSession::ProposalSaved); QVERIFY(session.SaveProposal(fresh)); QTRY_COMPARE(saved.size(),1);
        QVERIFY(saved.front().front().toString().isEmpty());
        QCOMPARE(QJsonDocument::fromJson(Read(fresh)).object().value("revision").toString(),QString::number(session.revision()));
    }
    void LocalMissingValProposalOnly() {
        if(!QCoreApplication::arguments().contains("LocalMissingValProposalOnly")) QSKIP("Explicit reported SCD read-only check");
        const auto path=qEnvironmentVariable("IEC61850_LOCAL_SCL"); QVERIFY(!path.isEmpty()); const auto bytes=Read(path);
        auto s=Snapshot(bytes,path); const auto& d=*s->analysis.document; SclUnitEditCommand c;
        c.identityDocument=s->analysis.document; c.sha256=s->analysis.sha256; c.target.identityDocument=s->analysis.document;
        c.target.kind=SclMmsQueryKind::ObjectEvidence; int matches=0;
        for(int i=0;i<int(s->tasks.catalog.instances.size());++i) {
            const auto ln=s->tasks.catalog.instances[i].logicalNode;
            if(s->tasks.catalog.definitions[s->tasks.catalog.instances[i].definition].path!="VRtg"
                || d.attribute(ln,"lnClass")!="TVTR" || d.attribute(ln,"inst")!="1" || d.attribute(d.nodes[ln].parent,"inst")!="PROT") continue;
            const auto server=d.nodes[d.nodes[ln].parent].parent, ap=d.nodes[server].parent, ied=d.nodes[ap].parent;
            if(d.attribute(ied,"name")!="PL2201B") continue;
            c.target.key.kind=SclMmsRecordKind::Signal; c.target.key.record=i; c.target.key.node=ln; c.target.key.field="VRtg";
            c.target.scope={ied,ap,server}; ++matches;
        }
        QCOMPARE(matches,1); c.siLiteral="V"; c.multiplierLiteral="k"; c.reason="只验证缺值提案，不是工程纠错指令"; c.basis="没有设备写入许可";
        const auto preview=BuildSclUnitEdit(s,c,{},1,nullptr);
        QVERIFY(!preview.validated && !preview.draft); QVERIFY(preview.before && !preview.before->siUnit.rawPresent);
        QCOMPARE(preview.impact.insertionParents.size(),2);
        QCOMPARE(preview.proposal.value("operations").toObject().value("SIUnit").toString(),QStringLiteral("insertVal"));
        QVERIFY(preview.blockers.join(' ').contains(QStringLiteral("设备工程约束")));
        QTemporaryDir output; QString error;
        QVERIFY(SaveSclUnitProposal(output.filePath("proposal.json"),preview.proposal,error));
        QVERIFY(!ExportSclUnitEdit(s,preview,{},Lease(),output.filePath("copy.scd"),output.filePath("record.json")).sclWritten);
        QVERIFY(!QFile::exists(output.filePath("copy.scd"))); QCOMPARE(Read(path),bytes);
        qInfo().noquote()<<"Missing-Val proposal only; source unchanged, SHA256="<<QString::fromLatin1(s->analysis.sha256);
    }
    void LocalProposalOnly() {
        if(!QCoreApplication::arguments().contains("LocalProposalOnly")) QSKIP("Explicit local read-only acceptance");
        const auto path=qEnvironmentVariable("IEC61850_LOCAL_SCL"); QVERIFY(!path.isEmpty()); const auto bytes=Read(path); QVERIFY(!bytes.isEmpty());
        auto s=Snapshot(bytes,path); SclUnitEditCommand c; c.identityDocument=s->analysis.document; c.sha256=s->analysis.sha256;
        const auto& d=*s->analysis.document; int matches=0;
        for(int i=0;i<int(s->tasks.catalog.instances.size());++i) {
            const auto n=s->tasks.catalog.instances[i].logicalNode;
            if(s->tasks.catalog.definitions[s->tasks.catalog.instances[i].definition].path!="LinLenKm"
                || d.attribute(n,"lnClass")!="RFLO" || d.attribute(n,"inst")!="1" || d.attribute(d.nodes[n].parent,"inst")!="PROT") continue;
            auto ied=n; while(ied!=NoNode && d.nodes[ied].name!="IED") ied=d.nodes[ied].parent;
            if(d.attribute(ied,"name")!="PL2201A") continue;
            c.target.kind=SclMmsQueryKind::ObjectEvidence; c.target.identityDocument=s->analysis.document;
            c.target.key.kind=SclMmsRecordKind::Signal; c.target.key.node=n; c.target.key.record=i; c.target.key.field="LinLenKm"; ++matches;
        }
        QCOMPARE(matches,1); c.siLiteral="m"; c.multiplierLiteral="k"; c.reason="本地禁止写入验收"; c.basis="非工程纠错依据";
        const auto preview=BuildSclUnitEdit(s,c,{},1,nullptr); QVERIFY(!preview.validated); QVERIFY(!preview.blockers.isEmpty());
        QTemporaryDir output; QString error;
        QVERIFY(SaveSclUnitProposal(output.filePath("proposal.json"),preview.proposal,error));
        const auto result=ExportSclUnitEdit(s,preview,{},Lease(),output.filePath("copy.scd"),output.filePath("record.json"));
        QVERIFY(!result.sclWritten); QVERIFY(!QFile::exists(output.filePath("copy.scd"))); QCOMPARE(Read(path),bytes);
        qInfo().noquote()<<QJsonDocument(QJsonObject{{"sha256",QString::fromLatin1(s->analysis.sha256)},
            {"proposalSaved",true},{"sclWritten",result.sclWritten},{"blockers",preview.blockers.size()},
            {"impactComplete",preview.impact.complete}}).toJson(QJsonDocument::Compact);
    }
};
QTEST_GUILESS_MAIN(SclUnitEditPrototypeTest)
#include "SclUnitEditPrototypeTest.moc"
