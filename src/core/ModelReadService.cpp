#include "AppSettings.hpp"
#include "ModelReadService.hpp"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QTimeZone>

static void InitializeModelReadResources() {
    static const bool initialized=[] {Q_INIT_RESOURCE(ModelRead);return true;}();
    (void)initialized;
}
namespace iec61850sim {
namespace {
QVector<ModelReadNode> Nodes(int step) {
    switch(step) {
    case 0: return {{"DEMO_IED",{},"IED","Frozen synthetic catalogue / not input device",0}};
    case 1: return {{"DEMO_IED/LD0","DEMO_IED","LD","LD0",1}};
    case 2: return {{"DEMO_IED/LD0/LLN0","DEMO_IED/LD0","LN","LLN0",2},
                    {"DEMO_IED/LD0/GGIO1","DEMO_IED/LD0","LN","GGIO1",2}};
    case 3: return {{"DEMO_ST","DEMO_IED","LNodeType","GGIO / SPS",3}};
    case 4: return {{"DEMO_IED/LD0/LLN0/Events","DEMO_IED/LD0/LLN0","DataSet","GGIO1.Ind1 [ST]",4}};
    case 5: return {{"DEMO_IED/LD0/LLN0/DemoReport","DEMO_IED/LD0/LLN0","ReportControl","Events / DEMO_RPT",5}};
    default:return {{"DEMO_Communication","DEMO_IED","Communication","Not acquired; no network used",6}};
    }
}
bool WriteNew(const QString& path,const QByteArray& bytes,QString* error) {
    if(error) error->clear();
    QFile file(path);
    if(!file.open(QIODevice::WriteOnly|QIODevice::NewOnly)) { if(error)*error=file.errorString(); return false; }
    if(file.write(bytes)!=bytes.size() || !file.flush()) {
        if(error)*error=file.errorString(); file.close(); file.remove(); return false;
    }
    file.close(); return true;
}
}
ModelReadService::ModelReadService(QObject* parent):QObject(parent) {
    setObjectName("ModelReadService"); InitializeModelReadResources();
    m_timer.setInterval(180); connect(&m_timer,&QTimer::timeout,this,&ModelReadService::Tick);
    m_current=std::make_shared<const ModelReadSession>();
}
QString ModelReadService::StateKey(ModelReadState state) {
    static const char* keys[]={"Idle","Connecting","Reading","Paused","Cancelling","Canceled","Failed","Partial","Completed","Disconnected"};
    return QString::fromLatin1(keys[int(state)]);
}
bool ModelReadService::Active() const {
    const auto state=m_current->state;
    return state==ModelReadState::Connecting || state==ModelReadState::Reading || state==ModelReadState::Paused
        || state==ModelReadState::Cancelling || state==ModelReadState::Completed;
}
void ModelReadService::Publish(ModelReadSession next) {
    m_current=std::make_shared<const ModelReadSession>(std::move(next)); emit Changed();
}
bool ModelReadService::Start(const ConnectionProfile& profile,ModelReadScenario scenario,const QString& comparisonFile) {
    if(Active() || profile.id.isNull() || profile.name.trimmed().isEmpty() || profile.name.size()>128
        || profile.host.trimmed().isEmpty() || profile.host.size()>253 || profile.port<1 || profile.port>65535
        || profile.timeoutMs<100 || profile.timeoutMs>60000) return false;
    if(!comparisonFile.isEmpty()) {
        const QFileInfo info(comparisonFile);
        if(!info.isFile() || !info.isReadable() || !QStringList{"icd","scd","cid","ccd"}.contains(info.suffix().toLower())) return false;
    }
    ModelReadSession next; next.id=QUuid::createUuid(); next.profile=profile; next.scenario=scenario;
    next.comparisonFile=comparisonFile; next.startedUtc=QDateTime::currentDateTimeUtc(); next.state=ModelReadState::Connecting;
    next.reason="demo-connecting-no-network";
    for(const auto* key:{"directory","logical-devices","logical-nodes","types","datasets","reports","communications"}) next.steps.push_back({QString::fromLatin1(key)});
    m_stepClock.start(); Publish(std::move(next)); m_timer.start(); return true;
}
void ModelReadService::Pause() {
    if(m_current->state!=ModelReadState::Reading) return;
    auto next=*m_current; for(auto& step:next.steps)if(step.state=="running")step.elapsedMs+=m_stepClock.elapsed();
    next.state=ModelReadState::Paused; next.reason="demo-paused"; m_timer.stop(); Publish(std::move(next));
}
void ModelReadService::Resume() {
    if(m_current->state!=ModelReadState::Paused) return;
    auto next=*m_current; next.state=ModelReadState::Reading; next.reason="demo-reading";
    m_stepClock.restart(); Publish(std::move(next)); m_timer.start();
}
void ModelReadService::Cancel() {
    if(!Active() || m_current->state==ModelReadState::Completed || m_current->state==ModelReadState::Cancelling) return;
    auto next=*m_current; next.state=ModelReadState::Cancelling; next.reason="demo-cancelling";
    Publish(std::move(next)); m_timer.start();
}
bool ModelReadService::Retry() {
    if(Active() || m_current->id.isNull()) return false;
    return Start(m_current->profile,m_current->scenario,m_current->comparisonFile);
}
void ModelReadService::Finish(ModelReadSession next,ModelReadState state,const QString& reason) {
    m_timer.stop(); next.state=state; next.reason=reason; next.connected=false; next.finishedUtc=QDateTime::currentDateTimeUtc();
    for(auto& step:next.steps) if(step.state=="running") {step.state="not-acquired";step.reason=reason;}
    m_current=std::make_shared<const ModelReadSession>(std::move(next));
    m_history.prepend(m_current); if(m_history.size()>8)m_history.removeLast();
    // History and current result are published together before notification.
    emit Changed();
}
void ModelReadService::Tick() {
    auto next=*m_current;
    if(next.state==ModelReadState::Cancelling) {Finish(std::move(next),ModelReadState::Canceled,"demo-canceled-partial-retained");return;}
    if(next.state==ModelReadState::Completed) {Finish(std::move(next),ModelReadState::Disconnected,"demo-completed-disconnected");return;}
    if(next.state==ModelReadState::Connecting) {
        if(next.scenario==ModelReadScenario::Rejected || next.scenario==ModelReadScenario::Timeout) {
            next.steps[0].state="not-acquired";
            const auto reason=next.scenario==ModelReadScenario::Rejected ? "demo-rejected" : "demo-timeout";
            Finish(std::move(next),ModelReadState::Failed,reason);return;
        }
        next.state=ModelReadState::Reading; next.connected=true; next.reason="demo-reading"; next.steps[0].state="running";
        m_stepClock.restart(); Publish(std::move(next)); return;
    }
    if(next.state!=ModelReadState::Reading) return;
    int index=0; while(index<next.steps.size() && next.steps[index].state=="done")++index;
    if(index>=next.steps.size()) return;
    auto& step=next.steps[index]; step.state="done";step.reason="demo-scripted-evidence";
    step.elapsedMs+=m_stepClock.elapsed(); next.nodes+=Nodes(index);
    if(next.scenario==ModelReadScenario::Partial && index==3) {
        for(int i=4;i<next.steps.size();++i) {next.steps[i].state="not-acquired";next.steps[i].reason="demo-partial-script";}
        Finish(std::move(next),ModelReadState::Partial,"demo-partial-no-scl-publication");return;
    }
    if(index+1<next.steps.size()) next.steps[index+1].state="running";
    else {
        next.complete=true; next.state=ModelReadState::Completed; next.reason="demo-complete-disconnecting";
        if(next.scenario==ModelReadScenario::Difference) next.differences={
            {"DEMO_IED/LD0/GGIO1.Ind2","added",{},"DEMO new signal"},
            {"DEMO_IED/LD0/GGIO1.Ind0","missing","DEMO old signal",{}},
            {"DEMO_RPT.desc","field-different","DEMO before","DEMO after"},
            {"DEMO_Communication","incomparable","Not acquired","Not acquired"}};
    }
    m_stepClock.restart(); Publish(std::move(next));
}
QByteArray ModelReadService::Fixture() {
    InitializeModelReadResources(); QFile file(":/demo/ModelReadSample.icd"); if(!file.open(QIODevice::ReadOnly))return {};return file.readAll();
}
QByteArray ModelReadService::FixtureSha256() { return QCryptographicHash::hash(Fixture(),QCryptographicHash::Sha256).toHex(); }
ModelReadPreview ModelReadService::Preview(const ModelReadResult& result,const ModelReadExportOptions& options) {
    ModelReadPreview preview;
    if(!result || !result->complete) {preview.reason="demo-incomplete-no-icd";return preview;}
    if(options.edition!="2007/B/4" || options.namespaceUri!="http://www.iec.ch/61850/2003/SCL"
        || !options.structure || !options.dataSets || !options.reports) {preview.reason="demo-option-combination-not-reviewed";return preview;}
    preview.bytes=Fixture(); preview.sha256=FixtureSha256();
    // Frozen repository fixture, never generated from the supplied address or catalogue.
    if(preview.sha256!="55824251e4e55f663364c0713c6e83e69ef629310ebc77d6de8a9c8310cdac64") {preview.bytes.clear();preview.reason="demo-fixture-integrity-failed";return preview;}
    preview.nodes=preview.bytes.count('<')-preview.bytes.count("</")-preview.bytes.count("<?");
    preview.allowed=true; preview.reason="demo-frozen-sample-not-device-readback"; return preview;
}
QByteArray ModelReadService::Report(const ModelReadResult& result) {
    if(!result || result->id.isNull()) return {};
    QJsonArray steps,nodes,diffs;
    for(const auto& step:result->steps)steps.append(QJsonObject{{"key",step.key},{"state",step.state},{"elapsedMs",step.elapsedMs},{"reason",step.reason}});
    for(const auto& node:result->nodes)nodes.append(QJsonObject{{"key",node.key},{"parent",node.parent},{"kind",node.kind},{"value",node.value},{"step",node.step},{"source","DEMO"}});
    for(const auto& diff:result->differences)diffs.append(QJsonObject{{"key",diff.key},{"kind",diff.kind},{"before",diff.before},{"after",diff.after},{"source","DEMO-scripted-not-file-comparison"}});
    return QJsonDocument(QJsonObject{{"schemaVersion",1},{"source","DEMO"},{"networkUsed",false},{"sclSnapshotPublished",false},
        {"sessionId",result->id.toString(QUuid::WithoutBraces)},{"profileId",result->profile.id.toString(QUuid::WithoutBraces)},
        {"inputHostNotConnected",result->profile.host},{"inputPortNotConnected",result->profile.port},{"configuredTimeoutMs",result->profile.timeoutMs},
        {"comparisonFileReferenceOnly",result->comparisonFile},{"comparisonAlgorithm","not-implemented-scripted-differences-only"},
        {"state",StateKey(result->state)},{"scenario",int(result->scenario)},{"complete",result->complete},{"completenessMeaning","demo-script-only-not-real-project"},{"reason",result->reason},
        {"startedUtc",result->startedUtc.toString(Qt::ISODateWithMs)},{"finishedUtc",result->finishedUtc.toString(Qt::ISODateWithMs)},
        {"locale",DisplayLocale()},{"displayOffset",DisplayOffsetMetadata()},{"steps",steps},{"nodes",nodes},{"differences",diffs}}).toJson(QJsonDocument::Indented);
}
bool ModelReadService::ExportSample(const ModelReadResult& result,const ModelReadExportOptions& options,const QString& path,QString* error) {
    const auto preview=Preview(result,options);
    if(!preview.allowed){if(error)*error=preview.reason;return false;}
    if(QFileInfo(path).suffix().toLower()!="icd"){if(error)*error="demo-icd-extension-required";return false;}
    return WriteNew(path,preview.bytes,error);
}
bool ModelReadService::ExportReport(const ModelReadResult& result,const QString& path,QString* error) {
    const auto report=Report(result);if(report.isEmpty()){if(error)*error="demo-no-result";return false;}
    return WriteNew(path,report,error);
}
}
