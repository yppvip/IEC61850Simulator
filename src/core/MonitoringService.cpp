#include "AppSettings.hpp"
#include "MonitoringService.hpp"
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QLocale>
#include <algorithm>
namespace iec61850sim {
MonitoringService::MonitoringService(QObject* parent):QObject(parent) {setObjectName("MonitoringService");m_timer.setInterval(250);connect(&m_timer,&QTimer::timeout,this,&MonitoringService::Tick);}
QString MonitoringService::StateKey(MonitoringState state){static const char* keys[]={"Idle","Connecting","Connected","Reconnecting","Disconnected","Faulted"};return keys[int(state)];}
MonitoringSnapshot MonitoringService::Find(const QUuid& id) const {for(const auto& s:m_sessions)if(s->id==id)return s;return {};}
MonitoringSnapshot MonitoringService::DisplaySnapshot(const QUuid& id) const {return m_frozen.value(id,Find(id));}
void MonitoringService::Store(MonitoringSession value){for(auto& s:m_sessions)if(s->id==value.id){s=std::make_shared<const MonitoringSession>(std::move(value));return;}}
void MonitoringService::Log(const QUuid& id,const QString& action,const QString& detail){m_events.append({++m_sequence,id,QDateTime::currentDateTimeUtc(),action,detail});if(m_events.size()>5000){m_events.removeFirst();++m_dropped;}}
QUuid MonitoringService::Create(const QString& name,const ConnectionProfile& profile) {
    if(m_sessions.size()>=8||name.trimmed().isEmpty()||name.size()>128||profile.id.isNull()||profile.host.trimmed().isEmpty()||profile.host.size()>253||profile.name.trimmed().isEmpty()||profile.name.size()>128||profile.port<1||profile.port>65535||profile.timeoutMs<100||profile.timeoutMs>60000)return {};
    MonitoringSession s;s.id=QUuid::createUuid();s.name=name.trimmed();s.profile=profile;s.transitionUtc=QDateTime::currentDateTimeUtc();
    for(int i=0;i<3;++i){MonitoringReport r;r.definition="DEMO_IED_A/AP1/Server/LD0/LLN0.RCB"+QString::number(i);r.dataSet="DEMO_DS"+QString::number(i);s.reports.append(r);}
    s.streams={{"GOOSE","DEMO_appID","good",1000},{"SV","DEMO_smvID","good",2000}};
    m_sessions.append(std::make_shared<const MonitoringSession>(s));Log(s.id,"demo-session-created",profile.id.toString());emit Changed();return s.id;
}
bool MonitoringService::Remove(const QUuid& id) {
    const auto s=Find(id);if(!s||s->state==MonitoringState::Connected||s->state==MonitoringState::Connecting||s->state==MonitoringState::Reconnecting)return false;
    for(int i=0;i<m_sessions.size();++i)if(m_sessions[i]->id==id){m_sessions.removeAt(i);break;}
    m_frozen.remove(id);for(auto& d:m_drafts)if(d.session==id)d.state="SourceUnavailable";Log(id,"demo-session-removed");emit Changed();return true;
}
bool MonitoringService::Start(const QUuid& id) {
    const auto s=Find(id);if(!s||s->state==MonitoringState::Connected||s->state==MonitoringState::Connecting||s->state==MonitoringState::Reconnecting)return false;
    auto n=*s;n.state=MonitoringState::Connecting;n.reason="demo-connecting-no-network";n.transitionUtc=QDateTime::currentDateTimeUtc();n.reconnectAttempts=0;Store(n);Log(id,n.reason);m_timer.start();emit Changed();return true;
}
bool MonitoringService::Disconnect(const QUuid& id) {
    const auto s=Find(id);if(!s)return false;auto n=*s;n.state=MonitoringState::Disconnected;n.reason="demo-user-disconnected-values-retained";n.transitionUtc=QDateTime::currentDateTimeUtc();Store(n);Log(id,n.reason);emit Changed();return true;
}
bool MonitoringService::Reconnect(const QUuid& id) {
    const auto s=Find(id);if(!s||(s->state!=MonitoringState::Disconnected&&s->state!=MonitoringState::Faulted))return false;
    auto n=*s;n.state=MonitoringState::Reconnecting;n.reconnectAttempts=0;n.reason="demo-reconnecting";n.transitionUtc=QDateTime::currentDateTimeUtc();Store(n);Log(id,n.reason);m_timer.start();emit Changed();return true;
}
bool MonitoringService::SetScenario(const QUuid& id,bool reject,bool succeeds){const auto s=Find(id);if(!s)return false;auto n=*s;n.rejectStart=reject;n.reconnectSucceeds=succeeds;Store(n);emit Changed();return true;}
bool MonitoringService::SetFrozen(const QUuid& id,bool frozen) {
    const auto s=Find(id);if(!s)return false;if(s->frozen==frozen)return true;auto n=*s;
    if(frozen){m_frozen[id]=s;n.frozenFrames.clear();n.frozenDropped=0;n.resumeMerged=n.resumeDropped=n.resumeDelivered=0;}
    else {n.resumeDelivered=n.frozenFrames.isEmpty()?0:CatalogueSize;n.resumeMerged=n.frozenFrames.size()>1?(n.frozenFrames.size()-1)*CatalogueSize:0;n.resumeDropped=n.frozenDropped;n.frozenFrames.clear();m_frozen.remove(id);}
    n.frozen=frozen;Store(n);Log(id,frozen?"demo-view-frozen-source-continues":"demo-view-resumed-latest",QString("merged=%1;dropped=%2").arg(n.resumeMerged).arg(n.resumeDropped));emit Changed();return true;
}
bool MonitoringService::Subscribe(const QUuid& id,int report,bool enabled,bool rejected) {
    const auto s=Find(id);if(!s||report<0||report>=s->reports.size()||s->state!=MonitoringState::Connected)return false;auto n=*s;auto& r=n.reports[report];
    r.subscribed=enabled&&!rejected;r.subscription=enabled?(rejected?"DEMO rejected":"DEMO subscribed"):"DEMO unsubscribed";Store(n);Log(id,"demo-report-policy",r.definition+";"+r.subscription);emit Changed();return true;
}
bool MonitoringService::Overflow(const QUuid& id) {
    const auto s=Find(id);if(!s||s->state!=MonitoringState::Connected)return false;auto n=*s;
    for(int i=0;i<32;++i){n.reportBuffer.append({n.tick,n.receivedUtc});if(n.reportBuffer.size()>16){n.reportBuffer.removeFirst();++n.reportDropped;}}
    Store(n);Log(id,"demo-report-buffer-overflow",QString::number(n.reportDropped));emit Changed();return true;
}
bool MonitoringService::StreamOutage(const QUuid& id,int stream,bool outage){const auto s=Find(id);if(!s||stream<0||stream>=s->streams.size())return false;auto n=*s;n.streams[stream].outage=outage;Store(n);Log(id,outage?"demo-stream-outage":"demo-stream-resumed",n.streams[stream].kind);emit Changed();return true;}
bool MonitoringService::RequestWrite(const QUuid& id,const QString& key,const QString&) {if(!Find(id))return false;Log(id,"monitor-write-denied-read-only",key);emit Changed();return false;}
QString MonitoringService::SignalKey(int row) {
    if(row<0||row>=CatalogueSize)return {};return QString(row<CatalogueSize/2?"DEMO_IED_A":"DEMO_IED_B")+"/AP1/Server/LD0/LLN0.DEMO"+QString::number(row%(CatalogueSize/2)).rightJustified(4,'0')+".value[ST]";
}
int MonitoringService::RowForKey(const QString& key) {if(key.size()>160)return -1;const auto match=key.indexOf(".DEMO");if(match<0)return -1;bool ok=false;int row=key.mid(match+5,4).toInt(&ok);if(!ok||row<0||row>=CatalogueSize/2)return -1;if(key.startsWith("DEMO_IED_B/"))row+=CatalogueSize/2;return SignalKey(row)==key?row:-1;}
MonitoringSignal MonitoringService::Signal(const MonitoringSnapshot& s,int row) {
    MonitoringSignal v;if(!s||row<0||row>=CatalogueSize)return v;v.row=row;v.key=SignalKey(row);v.ied=row<CatalogueSize/2?"DEMO_IED_A":"DEMO_IED_B";v.reference=v.key.mid(v.key.indexOf("/LD0/")+1);v.description="Self-authored DEMO signal "+QString::number(row);v.bType=row%3==0?"BOOLEAN":"FLOAT64";v.unit=row%3==0?QString():"demo unit";
    v.quality=row%13==0?"questionable":"good";v.sourceUtc=s->receivedUtc.addMSecs(-5);v.receivedUtc=s->receivedUtc;
    if(s->tick){v.value=row%3==0?((s->tick+row)%2?"true":"false"):QString::number((row%1000)+double(s->tick%100)/10,'f',1);v.change="DEMO tick "+QString::number(s->tick);for(int i=7;i>=0;--i){if(s->tick<=quint64(i))continue;v.trend.append(row%3==0?double((s->tick-i+row)%2):(row%1000)+double((s->tick-i)%100)/10);}}
    return v;
}
QUuid MonitoringService::AddDraft(const QUuid& id,const QString& key,int canvas,const QString& card) {
    const auto s=Find(id);const int row=RowForKey(key);if(!s||row<0||canvas<0||canvas>=6||!QStringList{"numeric","trend","status","table"}.contains(card)||m_drafts.size()>=64)return {};
    ObservationDraft d;d.id=QUuid::createUuid();d.session=id;d.profile=s->profile.id;d.fingerprint=s->fingerprint;d.ied=Signal(s,row).ied;d.key=key;d.canvas=canvas;d.card=card;d.createdUtc=QDateTime::currentDateTimeUtc();m_drafts.append(d);Log(id,"observation-draft-pending-canvas",d.id.toString()+";"+key);emit Changed();return d.id;
}
bool MonitoringService::CompleteDraft(const QUuid& id,const QUuid& card){if(card.isNull())return false;for(auto& d:m_drafts)if(d.id==id&&d.state=="PendingCanvas"&&Find(d.session)){d.targetCard=card;d.state="Bound";Log(d.session,"observation-card-created",card.toString());emit Changed();return true;}return false;}
void MonitoringService::Tick() {
    bool active=false;for(int i=0;i<m_sessions.size();++i){auto n=*m_sessions[i];bool changed=false;
        if(n.state==MonitoringState::Connecting){n.state=n.rejectStart?MonitoringState::Faulted:MonitoringState::Connected;n.reason=n.rejectStart?"demo-initial-rejected":"demo-connected-no-network";n.transitionUtc=QDateTime::currentDateTimeUtc();Log(n.id,n.reason);changed=true;}
        else if(n.state==MonitoringState::Reconnecting){++n.reconnectAttempts;++n.reconnectTotal;Log(n.id,"demo-reconnect-attempt",QString::number(n.reconnectAttempts));if(n.reconnectSucceeds||n.reconnectAttempts==3){n.state=n.reconnectSucceeds?MonitoringState::Connected:MonitoringState::Faulted;n.reason=n.reconnectSucceeds?"demo-reconnected":"demo-reconnect-exhausted";n.transitionUtc=QDateTime::currentDateTimeUtc();Log(n.id,n.reason);}changed=true;}
        if(n.state==MonitoringState::Connected){++n.tick;n.receivedUpdates+=CatalogueSize;n.receivedUtc=QDateTime::currentDateTimeUtc();changed=true;
            if(n.frozen){n.frozenFrames.append({n.tick,n.receivedUtc});if(n.frozenFrames.size()>4){n.frozenFrames.removeFirst();n.frozenDropped+=CatalogueSize;}}
            for(auto& r:n.reports)if(r.subscribed){++r.notifications;r.lastUtc=n.receivedUtc;n.reportBuffer.append({n.tick,n.receivedUtc});if(n.reportBuffer.size()>16){n.reportBuffer.removeFirst();++n.reportDropped;}}
            for(auto& stream:n.streams){if(stream.outage)++stream.lost;else {++stream.sequence;stream.lastUtc=n.receivedUtc;}}
            if(n.tick%4==0)Log(n.id,"demo-sample-batch",QString::number(CatalogueSize));
        }
        active=active||n.state==MonitoringState::Connecting||n.state==MonitoringState::Reconnecting||n.state==MonitoringState::Connected;
        if(changed){m_sessions[i]=std::make_shared<const MonitoringSession>(n);emit SamplesChanged(n.id);}
    }if(!active)m_timer.stop();emit Changed();
}
QVector<MonitoringEvent> MonitoringService::Events(const QUuid& id,const QString& filter,int page,int count) const {
    QVector<MonitoringEvent> rows;if(page<0||count<1||count>200)return rows;qint64 skip=qint64(page)*count;
    for(auto i=m_events.crbegin();i!=m_events.crend();++i){if(!id.isNull()&&i->session!=id)continue;if(!filter.isEmpty()&&!(i->action+' '+i->detail).contains(filter,Qt::CaseInsensitive))continue;if(skip-->0)continue;rows.append(*i);if(rows.size()==count)break;}return rows;
}
QByteArray MonitoringService::Export(const QUuid& id) const {
    QJsonArray events,drafts;for(int page=0;page<50;++page){const auto rows=Events(id,{},page);for(const auto& e:rows)events.append(QJsonObject{{"sequence",qint64(e.sequence)},{"session",e.session.toString()},{"utc",e.utc.toString(Qt::ISODateWithMs)},{"source","DEMO_MONITOR"},{"action",e.action},{"detail",e.detail}});if(rows.size()<100)break;}
    for(const auto& d:m_drafts)if(id.isNull()||d.session==id)drafts.append(QJsonObject{{"id",d.id.toString()},{"session",d.session.toString()},{"profile",d.profile.toString()},{"source",d.source},{"fingerprint",d.fingerprint},{"ied",d.ied},{"key",d.key},{"canvas",d.canvas},{"card",d.card},{"state",d.state},{"targetCard",d.targetCard.toString()},{"createdUtc",d.createdUtc.toString(Qt::ISODateWithMs)}});
    return QJsonDocument(QJsonObject{{"schemaVersion",1},{"source","DEMO_MONITOR"},{"networkUsed",false},{"cardsCreated",std::any_of(m_drafts.cbegin(),m_drafts.cend(),[&](const auto& d){return (id.isNull()||id==d.session)&&!d.targetCard.isNull();})},{"locale",DisplayLocale()},{"displayOffset",DisplayOffsetMetadata()},{"droppedEvents",qint64(m_dropped)},{"events",events},{"drafts",drafts}}).toJson(QJsonDocument::Indented);
}
}
