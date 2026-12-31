#include "AppSettings.hpp"
#include "ObservationService.hpp"
#include <QDateTime>
#include <QFile>
#include <QLocale>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopedValueRollback>
#include <cmath>
#include <algorithm>
namespace iec61850sim {
namespace {
bool Fail(QString* error,const char* text){if(error)*error=QString::fromLatin1(text);return false;}
bool CardType(const QString& t){return QStringList{"numeric","trend","status","table"}.contains(t);}
QJsonArray Rect(QRect r){return {r.x(),r.y(),r.width(),r.height()};}
bool ReadRect(QJsonValue v,QRect& r){const auto a=v.toArray();if(a.size()!=4)return false;for(const auto n:a)if(!n.isDouble()||!std::isfinite(n.toDouble())||n.toDouble()!=n.toInt(-999999)||qAbs(n.toInt())>32768)return false;r={a[0].toInt(),a[1].toInt(),a[2].toInt(),a[3].toInt()};return r.width()>=120&&r.height()>=80&&r.x()>=0&&r.y()>=0;}
}
ObservationService::ObservationService(SimulationService* simulation,MonitoringService* monitoring,QObject* parent):QObject(parent),m_canvases(CanvasCount),m_simulation(simulation),m_monitoring(monitoring){
    setObjectName("ObservationService");m_timer.setInterval(250);connect(&m_timer,&QTimer::timeout,this,[this]{if(!m_controlled)Collect();});
    connect(simulation,&SimulationService::Changed,this,&ObservationService::SyncSources);connect(monitoring,&MonitoringService::Changed,this,&ObservationService::SyncSources);SyncSources();m_timer.start();
}
ObservationService::~ObservationService(){disconnect(m_simulation,nullptr,this,nullptr);disconnect(m_monitoring,nullptr,this,nullptr);for(const auto& source:m_simulation->Instances())if(source->bindingCount)m_simulation->SetBindings(source->id,0);}
QString ObservationService::Identity(const ObservationBinding& b){return b.source.toString()+'|'+b.kind+'|'+b.fingerprint+'|'+b.key;}
ObservationBinding ObservationService::Binding(const ObservationVariable& v) const{return {v.source,v.kind,v.fingerprint,v.ied,v.key,true};}
const ObservationCard* ObservationService::Card(const QUuid& id) const{for(const auto& canvas:m_canvases)for(const auto& card:canvas.cards)if(card.id==id)return &card;return nullptr;}
ObservationCard* ObservationService::Card(const QUuid& id){return const_cast<ObservationCard*>(static_cast<const ObservationService*>(this)->Card(id));}
bool ObservationService::Available(const ObservationBinding& b) const{
    if(!b.active)return false;
    if (b.kind == "LAB") {
        if (m_lab.id != b.source || m_lab.fingerprint != b.fingerprint) return false;
        for (const auto& variable : m_labVariables)
            if (variable.key == b.key && variable.ied == b.ied) return true;
        return false;
    }
    if(b.kind=="SIM"){const auto s=m_simulation->Find(b.source);if(!s||s->seed.fingerprint!=b.fingerprint||s->seed.ied!=b.ied)return false;for(const auto& f:s->seed.fields)if(f.key==b.key)return true;}
    if(b.kind=="MON"){const auto s=m_monitoring->Find(b.source);const int row=MonitoringService::RowForKey(b.key);return s&&s->fingerprint==b.fingerprint&&row>=0&&b.ied==(row<1024?"DEMO_IED_A":"DEMO_IED_B");}
    if(b.kind=="FILE"&&b.source==m_file.id&&b.fingerprint==m_file.fingerprint)for(const auto& v:m_fileVariables)if(v.key==b.key&&v.ied==b.ied)return true;
    return false;
}
SimulationField ObservationService::EditableField(const ObservationBinding& b) const{
    SimulationField result;result.key=b.key;if(!Available(b)||b.kind!="SIM")return result;const auto s=m_simulation->Find(b.source);
    if(s->state!=SimulationState::Stopped&&s->state!=SimulationState::Running)return result;
    for(const auto& f:s->seed.fields)if(f.key==b.key)return f;return result;
}
SimulationCommitResult ObservationService::Write(const ObservationBinding& b,const SimulationCommit& command){
    if(!Available(b)||b.kind!="SIM"||command.key!=b.key||!EditableField(b).spec.writable)return {command.key,false,"observation-read-only-or-unbound",{}};
    return m_simulation->Commit(b.source,command);
}
int ObservationService::ReferenceCount(const ObservationBinding& b) const{int count=0;for(const auto& c:m_canvases)for(const auto& card:c.cards)for(const auto& binding:card.bindings)if(binding.active&&Identity(binding)==Identity(b))++count;return count;}
int ObservationService::UniqueCount(int canvas) const{if(canvas<0||canvas>=CanvasCount)return 0;QSet<QString> keys;for(const auto& card:m_canvases[canvas].cards)for(const auto& b:card.bindings)keys.insert(Identity(b));return keys.size();}
bool ObservationService::CheckBindings(int canvas,const QVector<ObservationBinding>& bindings,const QUuid& replacing,QString* error) const{
    if(canvas<0||canvas>=CanvasCount||bindings.isEmpty()||bindings.size()>BindingLimit)return Fail(error,"binding-budget-or-empty");QSet<QString> unique,local;
    for(const auto& card:m_canvases[canvas].cards)if(card.id!=replacing)for(const auto& b:card.bindings)unique.insert(Identity(b));
    for(const auto& b:bindings){if(b.source.isNull()||b.key.isEmpty()||b.key.size()>2048||b.fingerprint.isEmpty()||b.fingerprint.size()>128||b.ied.size()>256||!QStringList{"FILE","SIM","MON","LAB"}.contains(b.kind))return Fail(error,"invalid-binding");const auto key=Identity(b);if(local.contains(key))return Fail(error,"duplicate-binding");local.insert(key);unique.insert(key);if(b.active&&!Available(b))return Fail(error,"source-unavailable-or-changed");}
    return unique.size()<=VariableLimit?true:Fail(error,"canvas-unique-variable-budget-1000");
}
QUuid ObservationService::AddCard(int canvas,const QString& type,const QVector<ObservationBinding>& bindings,QString* error){
    if(canvas<0||canvas>=CanvasCount||!CardType(type)){Fail(error,"invalid-canvas-or-type");return {};}
    if(m_canvases[canvas].cards.size()>=CardLimit){Fail(error,"canvas-card-budget-32");return {};}
    if(!CheckBindings(canvas,bindings,{},error))return {};ObservationCard card;card.type=type;card.bindings=bindings;const int offset=m_canvases[canvas].cards.size()%8*20;card.geometry.translate(offset,offset);card.freeGeometry=card.geometry;m_canvases[canvas].cards.append(card);UpdateBindings();emit StructureChanged();return card.id;
}
bool ObservationService::RemoveCard(const QUuid& id){for(auto& c:m_canvases)for(int i=0;i<c.cards.size();++i)if(c.cards[i].id==id){c.cards.removeAt(i);UpdateBindings();emit StructureChanged();return true;}return false;}
bool ObservationService::AddBinding(const QUuid& id,const ObservationBinding& b,QString* error){for(int i=0;i<CanvasCount;++i)if(auto* card=Card(id)){if(!std::any_of(m_canvases[i].cards.cbegin(),m_canvases[i].cards.cend(),[&](const auto& c){return c.id==id;}))continue;auto next=card->bindings;next.append(b);if(!CheckBindings(i,next,id,error))return false;card->bindings=next;UpdateBindings();emit StructureChanged();return true;}return Fail(error,"card-missing");}
bool ObservationService::RemoveBinding(const QUuid& id,int row){auto* c=Card(id);if(!c||row<0||row>=c->bindings.size())return false;if(c->bindings.size()==1)return RemoveCard(id);c->bindings.removeAt(row);UpdateBindings();emit StructureChanged();return true;}
bool ObservationService::Rebind(const QUuid& id,int row,const ObservationBinding& b,QString* error){for(int canvas=0;canvas<CanvasCount;++canvas)for(auto& c:m_canvases[canvas].cards)if(c.id==id){if(row<0||row>=c.bindings.size())return Fail(error,"binding-missing");auto next=c.bindings;next[row]=b;if(!CheckBindings(canvas,next,id,error))return false;c.bindings=next;UpdateBindings();emit StructureChanged();return true;}return Fail(error,"card-missing");}
bool ObservationService::SetGeometry(const QUuid& id,QRect r){auto* c=Card(id);if(!c||r.width()<120||r.height()<80||r.width()>32768||r.height()>32768||r.x()<0||r.y()<0||r.x()>32768||r.y()>32768)return false;c->geometry=r;return true;}
bool ObservationService::Raise(const QUuid& id){for(auto& canvas:m_canvases)for(int i=0;i<canvas.cards.size();++i)if(canvas.cards[i].id==id){canvas.cards.append(canvas.cards.takeAt(i));return true;}return false;}
bool ObservationService::CreateDemoSources(const ConnectionProfile& profile,QString* error){bool sim=false,mon=false;for(const auto& s:m_sources){sim=sim||(s.kind=="SIM"&&s.fingerprint=="self-authored-demo-v1");mon=mon||s.kind=="MON";}if((!sim&&m_simulation->Instances().size()>=8)||(!mon&&m_monitoring->Sessions().size()>=8))return Fail(error,"demo-source-budget-8");if(!sim&&m_simulation->Create("Observation DEMO SIM",SimulationService::DemoSeed()).isNull())return Fail(error,"demo-simulation-create-failed");if(!mon&&m_monitoring->Create("Observation DEMO MON",profile).isNull())return Fail(error,"demo-monitor-create-failed");return true;}
bool ObservationService::StartDemoSource(const QUuid& id){for(const auto& s:m_sources)if(s.id==id){if(s.kind=="SIM")return m_simulation->Start(id);if(s.kind=="MON")return m_monitoring->Start(id);}return false;}
bool ObservationService::SetMode(int index,const QString& mode){if(index<0||index>=CanvasCount||!QStringList{"free","grid"}.contains(mode))return false;auto& c=m_canvases[index];if(c.mode==mode)return true;for(auto& card:c.cards){if(mode=="grid")card.freeGeometry=card.geometry;else card.geometry=card.freeGeometry;}c.mode=mode;emit StructureChanged();return true;}
bool ObservationService::ConfigureCard(const QUuid& id,int precision,double threshold,int sampleMs,const QString& off,const QString& on){auto* c=Card(id);if(!c||precision<0||precision>12||!std::isfinite(threshold)||sampleMs<250||sampleMs>60000||off.size()>64||on.size()>64)return false;c->precision=precision;c->threshold=threshold;c->sampleMs=sampleMs;c->falseLabel=off;c->trueLabel=on;emit StructureChanged();return true;}
bool ObservationService::SetPaused(int index,bool paused,bool latest){if(index<0||index>=CanvasCount)return false;auto& c=m_canvases[index];c.paused=paused;if(!paused)c.follow=latest;if(c.follow&&!paused)c.cursorMs=Now();emit StructureChanged();return true;}
bool ObservationService::SetCursor(int index,qint64 cursor,int tolerance){if(index<0||index>=CanvasCount||cursor<0||cursor>4102444800000LL||tolerance<0||tolerance>86400000)return false;auto& c=m_canvases[index];c.cursorMs=cursor;c.toleranceMs=tolerance;c.follow=false;emit StructureChanged();return true;}
qint64 ObservationService::Now() const{return m_controlled?m_clock:QDateTime::currentMSecsSinceEpoch();}
bool ObservationService::SetDemoClock(bool controlled,qint64 epoch){if(epoch<0||epoch>4102444800000LL)return false;if(m_controlled!=controlled||(controlled&&m_clock!=epoch)){m_cache.clear();m_byVariable.clear();m_cacheBytes=0;m_tick=0;}m_controlled=controlled;m_clock=epoch;for(auto& c:m_canvases)if(c.follow)c.cursorMs=Now();emit StructureChanged();return true;}
bool ObservationService::AdvanceDemoClock(int delta){if(!m_controlled||delta<1||delta>60000||m_clock+delta>4102444800000LL)return false;m_clock+=delta;Collect();return true;}
bool ObservationService::SetDemoScenario(int offset,bool disorder,bool missing,const QUuid& source){if(qAbs(qint64(offset))>60000)return false;if(!source.isNull()){bool demo=false;for(const auto& s:m_sources)if(s.id==source&&s.kind!="FILE")demo=true;if(!demo)return false;m_scenarios[source]={offset,disorder,missing};}else{m_offset=offset;m_disorder=disorder;m_missing=missing;m_scenarios.clear();}return true;}
void ObservationService::SyncSources(){
    if(m_syncing)return;QScopedValueRollback<bool> guard(m_syncing,true);QVector<ObservationSource> sources;QString key;
    for(const auto& s:m_simulation->Instances()){sources.append({s->id,"SIM",s->name,s->seed.fingerprint});key+=s->id.toString()+s->seed.fingerprint;}
    for(const auto& s:m_monitoring->Sessions()){sources.append({s->id,"MON",s->name,s->fingerprint});key+=s->id.toString()+s->fingerprint;}
    if (!m_lab.id.isNull()) {
        sources.append(m_lab);
        key += m_lab.id.toString() + m_lab.fingerprint;
    }
    if(!m_file.id.isNull()){sources.append(m_file);key+=m_file.id.toString()+m_file.fingerprint;}m_sources=sources;for(const auto& id:m_scenarios.keys()){bool found=false;for(const auto& s:m_sources)found=found||s.id==id;if(!found)m_scenarios.remove(id);}
    if(m_registryInvalidated||key!=m_registryKey){m_registryInvalidated=false;m_registryKey=key;m_catalogue.clear();for(const auto& s:m_simulation->Instances())for(const auto& f:s->seed.fields)m_catalogue.append({s->id,"SIM",s->seed.fingerprint,s->seed.ied,f.key,f.description,f.unit});for(const auto& s:m_monitoring->Sessions())for(int row=0;row<MonitoringService::CatalogueSize;++row){const auto v=MonitoringService::Signal(s,row);m_catalogue.append({s->id,"MON",s->fingerprint,v.ied,v.key,v.description,v.unit});}m_catalogue+=m_fileVariables;m_catalogue+=m_labVariables;++m_catalogueRevision;ReconcileCache();emit StructureChanged();}
    UpdateBindings();
}
void ObservationService::UpdateBindings(){
    const bool was=m_syncing;m_syncing=true;
    for(const auto& s:m_simulation->Instances()){int count=0;for(const auto& canvas:m_canvases)for(const auto& card:canvas.cards){bool hit=false;for(const auto& b:card.bindings)hit=hit||(b.active&&b.kind=="SIM"&&b.source==s->id&&Available(b));if(hit)++count;}if(s->bindingCount!=count)m_simulation->SetBindings(s->id,count);}
    m_syncing=was;ReconcileCache();
}
void ObservationService::SetFileSource(const QString& fingerprint,const QString& name,QVector<ObservationVariable> variables){
    if(fingerprint.isEmpty()){m_file={};m_fileVariables.clear();}else{if(fingerprint!=m_file.fingerprint)m_file.id=QUuid::createUuid();m_file.kind="FILE";m_file.fingerprint=fingerprint;m_file.name=name.left(256);variables.resize(qMin(1000,int(variables.size())));for(auto& v:variables){v.kind="FILE";v.source=m_file.id;v.fingerprint=fingerprint;}m_fileVariables=std::move(variables);}m_registryInvalidated=true;SyncSources();
}
void ObservationService::SetLabSource(ObservationSource source, QVector<ObservationVariable> variables,
                                      QHash<QString, ObservationPoint> points, bool running)
{
    const bool changed = source.id != m_lab.id || source.fingerprint != m_lab.fingerprint ||
                         source.name != m_lab.name || variables.size() != m_labVariables.size();
    m_labRunning = running;
    m_labPoints = std::move(points);
    if (!changed) return;
    m_lab = std::move(source);
    m_labVariables = std::move(variables);
    m_registryInvalidated = true;
    SyncSources();
}

void ObservationService::Collect(){
    ++m_tick;QHash<QString,ObservationBinding> variables;QHash<QString,int> intervals;for(const auto& c:m_canvases)for(const auto& card:c.cards)for(const auto& b:card.bindings)if(Available(b)&&b.kind!="FILE"){const auto key=Identity(b);variables.insert(key,b);intervals[key]=qMin(intervals.value(key,60000),card.sampleMs);}
    const auto now=Now();for(auto it=variables.cbegin();it!=variables.cend();++it){const auto& b=it.value();const auto existing=m_byVariable.value(it.key());if(!existing.isEmpty()&&now-m_cache[existing.last()].point.receivedMs<intervals.value(it.key()))continue;ObservationPoint p;p.sequence=++m_sequence;p.receivedMs=now;
        bool live=false;
        if (b.kind == "LAB") {
            const auto point = m_labPoints.constFind(b.key);
            if (point == m_labPoints.cend()) continue;
            p = *point;
            p.sequence = m_sequence;
            p.receivedMs = now;
            live = m_labRunning;
        } else if(b.kind=="SIM"){const auto s=m_simulation->Find(b.source);for(const auto& f:s->seed.fields)if(f.key==b.key){if(!f.initialized)break;p.value=f.value;p.unit=f.unit;p.quality=f.quality;p.sourceMs=f.timestampUtc.toMSecsSinceEpoch();p.hasSourceTime=f.timestampUtc.isValid();live=s->state==SimulationState::Running;break;}}
        else {const auto s=m_monitoring->Find(b.source);const auto f=MonitoringService::Signal(s,MonitoringService::RowForKey(b.key));p.value=f.value;p.unit=f.unit;p.quality=f.quality;p.sourceMs=f.sourceUtc.toMSecsSinceEpoch();p.hasSourceTime=f.sourceUtc.isValid();live=s->state==MonitoringState::Connected;}
        if(p.value.isEmpty())continue;
        if(!live){if(!m_byVariable.value(it.key()).isEmpty())continue;p.gap=false;}
        p.originalHasSourceTime=p.hasSourceTime;p.originalSourceMs=p.sourceMs;p.originalReceivedMs=QDateTime::currentMSecsSinceEpoch();p.timeBasis=p.hasSourceTime?"source-utc":"receive-utc";
        if (b.kind == "LAB") {
            Push(it.key(), p);
            continue;
        }
        const auto scenario=m_scenarios.value(b.source,{m_offset,m_disorder,m_missing});
        if(m_controlled){p.sourceMs=now+scenario.offset-(scenario.disorder&&m_tick%4==0?750:0);p.hasSourceTime=true;p.timeBasis="observer-demo-clock";}
        else if(scenario.offset||scenario.disorder){p.sourceMs=(p.hasSourceTime?p.sourceMs:now)+scenario.offset-(scenario.disorder&&m_tick%4==0?750:0);p.hasSourceTime=true;p.timeBasis="observer-demo-offset";}
        p.gap=scenario.missing&&m_tick%5==0;if(p.gap)p.value.clear();Push(it.key(),p);
    }
    for(auto& c:m_canvases)if(!c.paused&&c.follow)c.cursorMs=now;emit SamplesChanged();
}
void ObservationService::Evict(quint64 id){auto it=m_cache.find(id);if(it==m_cache.end())return;const auto key=it->identity;m_cacheBytes-=it->bytes;m_cache.erase(it);auto rows=m_byVariable.find(key);if(rows!=m_byVariable.end()){rows->removeOne(id);if(rows->isEmpty())m_byVariable.erase(rows);}++m_dropped;}
void ObservationService::Push(const QString& key,ObservationPoint p){const qint64 bytes=512+2*(key.size()+p.value.size()+p.unit.size()+p.quality.size());if(bytes>CacheLimit)return;while(m_byVariable.value(key).size()>=PointLimit)Evict(m_byVariable.value(key).first());while(m_cacheBytes+bytes>CacheLimit&&!m_cache.isEmpty())Evict(m_cache.firstKey());m_cache.insert(p.sequence,{key,p,bytes});m_byVariable[key].append(p.sequence);m_cacheBytes+=bytes;}
void ObservationService::ReconcileCache(){QSet<QString> wanted;for(const auto& c:m_canvases)for(const auto& card:c.cards)for(const auto& b:card.bindings)if(Available(b))wanted.insert(Identity(b));const auto keys=m_byVariable.keys();for(const auto& key:keys)if(!wanted.contains(key)){const auto ids=m_byVariable.value(key);for(const auto id:ids)Evict(id);}}
int ObservationService::CachedPoints(const ObservationBinding& b) const{return m_byVariable.value(Identity(b)).size();}
ObservationSlice ObservationService::Slice(const ObservationBinding& b,qint64 cursor,qint64 tolerance) const{ObservationSlice result;if(!Available(b)){result.status=b.active?"source-unavailable-or-changed":"awaiting-explicit-rebind";return result;}result.status=b.kind=="FILE"?"file-config-no-runtime-value":"no-sample-at-cursor";if(b.kind=="MON"&&m_monitoring->Find(b.source)->tick==0)result.status="uninitialized";if(b.kind=="SIM")for(const auto& f:m_simulation->Find(b.source)->seed.fields)if(f.key==b.key&&!f.initialized)result.status="uninitialized";qint64 best=-1;quint64 sequence=0;for(const auto id:m_byVariable.value(Identity(b))){const auto& p=m_cache[id].point;const auto t=Effective(p);if(t<=cursor&&(t>best||(t==best&&p.sequence>sequence))){best=t;sequence=p.sequence;result.point=p;}}
    if(best<0||tolerance<0||cursor-best>tolerance||result.point.gap)return result;result.found=true;result.status="sample";if(b.kind=="LAB"&&!m_labRunning)result.status="STALE";if(b.kind=="SIM"&&m_simulation->Find(b.source)->state!=SimulationState::Running)result.status="STALE";if(b.kind=="MON"&&m_monitoring->Find(b.source)->state!=MonitoringState::Connected)result.status="STALE";return result;
}
QVector<ObservationPoint> ObservationService::History(const ObservationBinding& b,qint64 from,qint64 to) const{QVector<ObservationPoint> rows;if(!Available(b))return rows;for(const auto id:m_byVariable.value(Identity(b))){const auto p=m_cache[id].point;const auto t=Effective(p);if(t>=from&&t<=to)rows.append(p);}std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return Effective(a)==Effective(b)?a.sequence<b.sequence:Effective(a)<Effective(b);});return rows;}
QUuid ObservationService::AcceptDraft(const QUuid& id,QString* error){for(const auto& d:m_monitoring->Drafts())if(d.id==id){if(d.state!="PendingCanvas"){Fail(error,"draft-not-pending");return {};}const auto s=m_monitoring->Find(d.session);if(!s||s->fingerprint!=d.fingerprint||s->profile.id!=d.profile){Fail(error,"draft-source-unavailable");return {};}const auto card=AddCard(d.canvas,d.card,{{d.session,"MON",d.fingerprint,d.ied,d.key,true}},error);if(card.isNull())return {};if(!m_monitoring->CompleteDraft(id,card)){RemoveCard(card);Fail(error,"draft-transition-failed");return {};}return card;}Fail(error,"draft-missing");return {};}
QByteArray ObservationService::SaveScene() const{QJsonArray canvases;for(const auto& c:m_canvases){QJsonArray cards;for(const auto& card:c.cards){QJsonArray bindings;for(const auto& b:card.bindings)bindings.append(QJsonObject{{"source",b.source.toString()},{"kind",b.kind},{"fingerprint",b.fingerprint},{"ied",b.ied},{"key",b.key}});cards.append(QJsonObject{{"id",card.id.toString()},{"type",card.type},{"geometry",Rect(card.geometry)},{"freeGeometry",Rect(card.freeGeometry)},{"precision",card.precision},{"threshold",card.threshold},{"sampleMs",card.sampleMs},{"falseLabel",card.falseLabel},{"trueLabel",card.trueLabel},{"bindings",bindings}});}canvases.append(QJsonObject{{"mode",c.mode},{"toleranceMs",double(c.toleranceMs)},{"cards",cards}});}return QJsonDocument(QJsonObject{{"schemaVersion",1},{"format","IEC61850Simulator.observation"},{"valuesSaved",false},{"connectionsStarted",false},{"displayOffset",DisplayOffsetMetadata()},{"locale",DisplayLocale()},{"canvases",canvases}}).toJson(QJsonDocument::Indented);}
bool ObservationService::LoadScene(const QByteArray& bytes,QString* error){
    if(bytes.size()>SceneLimit)return Fail(error,"scene-byte-budget-2MiB");QJsonParseError parse;const auto doc=QJsonDocument::fromJson(bytes,&parse);const auto root=doc.object();if(parse.error!=QJsonParseError::NoError||!doc.isObject()||root["schemaVersion"]!=1||root["format"]!="IEC61850Simulator.observation"||root["valuesSaved"]!=false||root["connectionsStarted"]!=false)return Fail(error,"scene-invalid-or-unsupported-version");const auto data=root["canvases"].toArray();if(data.size()!=CanvasCount)return Fail(error,"scene-six-canvases-required");QVector<ObservationCanvas> next;QSet<QUuid> ids;
    for(const auto& entry:data){const auto object=entry.toObject();ObservationCanvas canvas;canvas.mode=object["mode"].toString();const double tolerance=object["toleranceMs"].toDouble(-1);if(!QStringList{"free","grid"}.contains(canvas.mode)||!std::isfinite(tolerance)||tolerance<0||tolerance>86400000||std::floor(tolerance)!=tolerance||!object["cards"].isArray())return Fail(error,"scene-invalid-canvas");canvas.toleranceMs=qint64(tolerance);const auto cards=object["cards"].toArray();if(cards.size()>CardLimit)return Fail(error,"canvas-card-budget-32");QSet<QString> unique;
        for(const auto& value:cards){const auto o=value.toObject();ObservationCard card;card.id=QUuid(o["id"].toString());card.type=o["type"].toString();const double precision=o["precision"].toDouble(-1),sample=o["sampleMs"].toDouble(-1);card.threshold=o["threshold"].toDouble(qQNaN());card.falseLabel=o["falseLabel"].toString();card.trueLabel=o["trueLabel"].toString();if(card.id.isNull()||ids.contains(card.id)||!CardType(card.type)||!ReadRect(o["geometry"],card.geometry)||!ReadRect(o["freeGeometry"],card.freeGeometry)||precision<0||precision>12||std::floor(precision)!=precision||sample<250||sample>60000||std::floor(sample)!=sample||!std::isfinite(card.threshold)||card.falseLabel.size()>64||card.trueLabel.size()>64)return Fail(error,"scene-invalid-card");ids.insert(card.id);card.precision=int(precision);card.sampleMs=int(sample);const auto bindings=o["bindings"].toArray();if(bindings.isEmpty()||bindings.size()>BindingLimit)return Fail(error,"binding-budget-or-empty");QSet<QString> local;
            for(const auto& value:bindings){const auto b=value.toObject();ObservationBinding binding{QUuid(b["source"].toString()),b["kind"].toString(),b["fingerprint"].toString(),b["ied"].toString(),b["key"].toString(),false};const auto key=Identity(binding);if(binding.source.isNull()||!QStringList{"FILE","SIM","MON","LAB"}.contains(binding.kind)||binding.fingerprint.isEmpty()||binding.fingerprint.size()>128||binding.ied.size()>256||binding.key.isEmpty()||binding.key.size()>2048||local.contains(key))return Fail(error,"scene-invalid-binding");local.insert(key);unique.insert(key);card.bindings.append(binding);}canvas.cards.append(card);
        }if(unique.size()>VariableLimit)return Fail(error,"canvas-unique-variable-budget-1000");next.append(canvas);
    }
    m_canvases=next;m_cache.clear();m_byVariable.clear();m_cacheBytes=0;m_controlled=false;m_offset=0;m_disorder=m_missing=false;m_scenarios.clear();UpdateBindings();emit SceneRestored();emit StructureChanged();return true;
}
bool ObservationService::SaveFile(const QString& path,QString* error) const{if(!path.endsWith(".observation.json",Qt::CaseInsensitive))return Fail(error,"scene-extension-required");QSaveFile file(path);file.setDirectWriteFallback(false);const auto bytes=SaveScene();if(bytes.size()>SceneLimit)return Fail(error,"scene-byte-budget-2MiB");if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())return Fail(error,"scene-atomic-save-failed");return true;}
bool ObservationService::LoadFile(const QString& path,QString* error){QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>SceneLimit)return Fail(error,"scene-read-or-byte-budget");return LoadScene(file.read(SceneLimit+1),error);}
}
