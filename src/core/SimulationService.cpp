#include "AppSettings.hpp"
#include "SimulationService.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QSignalBlocker>
namespace iec61850sim {
SimulationService::SimulationService(QObject* parent):QObject(parent) {
    setObjectName("SimulationService");m_timer.setInterval(250);connect(&m_timer,&QTimer::timeout,this,&SimulationService::Tick);
}
QString SimulationService::StateKey(SimulationState s){static const char* keys[]={"Stopped","Starting","Running","Stopping","Faulted"};return keys[int(s)];}
SimulationSeed SimulationService::DemoSeed() {
    SimulationSeed seed;seed.fingerprint="self-authored-demo-v1";seed.ied="DEMO_IED";
    const auto field=[&seed](const char* key,const char* type,const char* value,const char* description){
        SimulationField f;f.key=key;f.description=description;f.spec.bType=type;f.spec.writable=QString(type)!="UNKNOWN";
        f.value=value;f.initialized=f.spec.writable;f.quality=f.initialized?"good":"unknown";
        if(f.initialized)f.timestampUtc=QDateTime::currentDateTimeUtc();seed.fields.append(f);
    };
    field("DEMO_BOOL","BOOLEAN","true","Boolean demo");seed.fields.last().forced=true;
    field("DEMO_MODE","ENUM","1","0 off / 1 on / 2 test");seed.fields.last().spec.enumValues={"0","1","2"};
    field("DEMO_COUNTER","INT32","2147483647","INT32 boundary demo");
    field("DEMO_VALUE","FLOAT32","100","Float precision / soft threshold demo");seed.fields.last().unit="demo unit";seed.fields.last().spec.softMaximum=120;
    field("DEMO_QUALITY","QUALITY_DTO","{\"validity\":\"good\",\"test\":false,\"operatorBlocked\":false,\"oscillatory\":false}","Supported quality DTO subset");
    field("DEMO_TIME","TIMESTAMP_DTO","2026-11-30T06:26:01.890Z","UTC millisecond timestamp DTO");
    field("DEMO_UNKNOWN","UNKNOWN","","Unknown type; not initialized; read only");return seed;
}
SimulationSnapshot SimulationService::Find(const QUuid& id) const {for(const auto& instance:m_instances)if(instance->id==id)return instance;return {};}
void SimulationService::Store(SimulationInstance value) {
    for(auto& instance:m_instances)if(instance->id==value.id){instance=std::make_shared<const SimulationInstance>(std::move(value));return;}
}
void SimulationService::Log(const QUuid& id,const QString& action,const QString& key,const QString& detail) {
    m_events.append({QDateTime::currentDateTimeUtc(),id,action,key,detail});
    if(m_events.size()>5000){m_events.removeFirst();++m_droppedEvents;}
}
QUuid SimulationService::Create(const QString& name,const SimulationSeed& seed) {
    if(m_instances.size()>=8 || name.trimmed().isEmpty() || name.size()>128 || seed.fields.size()>200)return {};
    QSet<QString> keys;
    for(const auto& field:seed.fields) {
        if(field.key.isEmpty()||field.key.size()>2048||keys.contains(field.key))return {};
        keys.insert(field.key);
        if(field.initialized&&!ValidateTypedValue(field.spec,field.value).valid)return {};
    }
    SimulationInstance instance;instance.id=QUuid::createUuid();instance.name=name.trimmed();instance.seed=seed;if(seed.fingerprint=="self-authored-demo-v1"){instance.valueSource=UiOption("simulation.valueSource")=="scan"?SimulationValueSource::Scan:SimulationValueSource::Manual;instance.acceptClientWrites=UiOption("simulation.allowRequests").toBool();for(auto& field:instance.seed.fields)if(field.initialized){field.quality=UiOption("simulation.quality").toString();if(UiOption("simulation.valueSource")=="scan"&&field.spec.bType=="FLOAT32")field.lastSource="scan";}}
    instance.sv.identifier="DEMO_SV";instance.sv.mac="01-0C-CD-04-00-01";
    m_instances.append(std::make_shared<const SimulationInstance>(instance));Log(instance.id,"created",{},seed.source);emit Changed();return instance.id;
}
QUuid SimulationService::Duplicate(const QUuid& id) {
    const auto original=Find(id);if(!original||m_instances.size()>=8)return {};
    auto copy=*original;copy.id=QUuid::createUuid();copy.name=original->name.left(120)+" copy";copy.state=SimulationState::Stopped;
    copy.bindingCount=0;copy.restartRequested=false;copy.acceptClientWrites=false;copy.gooseCount=copy.svCount=0;copy.replayIndex=0;
    for(auto& field:copy.seed.fields)field.revision=1;
    m_instances.append(std::make_shared<const SimulationInstance>(copy));Log(copy.id,"duplicated",{},id.toString());emit Changed();return copy.id;
}
bool SimulationService::Remove(const QUuid& id,int confirmedBindings) {
    const auto current=Find(id);if(!current || current->state!=SimulationState::Stopped || (current->bindingCount>0&&confirmedBindings!=current->bindingCount))return false;
    for(int i=0;i<m_instances.size();++i)if(m_instances[i]->id==id){m_instances.removeAt(i);break;}
    m_replayClocks.remove(id);Log(id,"removed");emit Changed();return true;
}
bool SimulationService::Start(const QUuid& id) {
    const auto current=Find(id);if(!current||(current->state!=SimulationState::Stopped&&current->state!=SimulationState::Faulted))return false;
    auto next=*current;next.state=SimulationState::Starting;next.replayIndex=0;Store(next);Log(id,"starting-demo-no-socket");m_timer.start();emit Changed();return true;
}
bool SimulationService::Stop(const QUuid& id,int confirmedBindings) {
    const auto current=Find(id);if(!current || (current->bindingCount>0&&confirmedBindings!=current->bindingCount))return false;
    if(current->state==SimulationState::Stopped)return true;
    auto next=*current;next.state=SimulationState::Stopping;next.restartRequested=false;Store(next);
    Log(id,"stopping-values-retained",{},QString::number(current->bindingCount));m_timer.start();emit Changed();return true;
}
bool SimulationService::Restart(const QUuid& id,int confirmedBindings) {
    if(!Stop(id,confirmedBindings))return false;auto next=*Find(id);next.state=SimulationState::Stopping;next.restartRequested=true;
    Store(next);m_timer.start();Log(id,"restart-requested");emit Changed();return true;
}
bool SimulationService::SetFaultScenario(const QUuid& id,bool conflict) {
    const auto current=Find(id);if(!current||current->state==SimulationState::Running||current->state==SimulationState::Starting||current->state==SimulationState::Stopping)return false;
    auto next=*current;next.portConflict=conflict;Store(next);emit Changed();return true;
}
bool SimulationService::SetBindings(const QUuid& id,int count){const auto s=Find(id);if(!s||count<0||count>192)return false;auto n=*s;n.bindingCount=count;Store(n);emit Changed();return true;}
bool SimulationService::SetClientWrites(const QUuid& id,bool enabled){const auto s=Find(id);if(!s)return false;auto n=*s;n.acceptClientWrites=enabled;Store(n);Log(id,"client-write-policy",{},enabled?"DEMO allow":"DEMO deny");emit Changed();return true;}
bool SimulationService::SetSource(const QUuid& id,SimulationValueSource source) {
    const auto current=Find(id);if(!current || (source==SimulationValueSource::Replay&&current->replay.isEmpty()))return false;
    auto next=*current;next.valueSource=source;next.replayIndex=0;Store(next);m_replayClocks[id].start();Log(id,"value-source",{},QString::number(int(source)));emit Changed();return true;
}
bool SimulationService::SetForce(const QUuid& id,const QString& key,bool forced) {
    const auto current=Find(id);if(!current)return false;auto next=*current;
    for(auto& field:next.seed.fields)if(field.key==key&&field.spec.writable){field.forced=forced;++field.revision;Store(next);Log(id,forced?"forced":"unforced",key);emit Changed();return true;}return false;
}
SimulationCommitResult SimulationService::Commit(const QUuid& id,const SimulationCommit& command,bool clientRequest) {
    SimulationCommitResult result{command.key,false,"instance-or-field-missing",{}};const auto current=Find(id);
    if(!current)return result;
    const auto reject=[&](const QString& reason){result.reason=reason;Log(id,clientRequest?"client-rejected":"edit-rejected",command.key,reason);emit Changed();return result;};
    if(clientRequest&&(!current->acceptClientWrites||current->state!=SimulationState::Running))return reject("demo-client-write-denied");
    if(current->state!=SimulationState::Stopped&&current->state!=SimulationState::Running)return reject("lifecycle-busy-or-faulted");
    auto next=*current;
    for(auto& field:next.seed.fields)if(field.key==command.key) {
        if(field.revision!=command.expectedRevision)return reject("stale-field-revision");
        if(field.forced&&(!command.overrideForced||clientRequest))return reject("forced-manual-confirmation-required");
        const auto validation=ValidateTypedValue(field.spec,command.draft);result.actual=validation.normalized;
        if(!validation.valid)return reject(validation.reason);
        if(validation.softExceeded&&!command.confirmSoft)return reject("soft-threshold-confirmation-required");
        if(validation.precisionChanged&&!command.confirmPrecision)return reject("precision-confirmation-required");
        field.value=validation.normalized;field.initialized=true;++field.revision;field.timestampUtc=QDateTime::currentDateTimeUtc();
        field.lastSource=clientRequest?"DEMO simulated client":"DEMO manual";
        if(field.quality=="unknown")field.quality="good";
        Store(next);Log(id,clientRequest?"client-applied":field.forced?"manual-overrode-force":"manual-applied",field.key,field.value);
        if(validation.softExceeded)Log(id,"soft-threshold-confirmed",field.key,field.value);
        if(validation.precisionChanged)Log(id,"precision-confirmed",field.key,field.value);
        result.applied=true;result.reason="applied";emit ValuesChanged(id);emit Changed();return result;
    }
    return reject("instance-or-field-missing");
}
QVector<SimulationCommitResult> SimulationService::CommitBatch(const QUuid& id,const QVector<SimulationCommit>& commands) {
    if(commands.size()>200)return {{{},false,"batch-budget-exceeded",{}}};
    QVector<SimulationCommitResult> results;QSet<QString> seen;
    {const QSignalBlocker block(this);for(const auto& command:commands){
        if(seen.contains(command.key))results.append({command.key,false,"duplicate-batch-key",{}});
        else {seen.insert(command.key);results.append(Commit(id,command));}
    }}
    emit ValuesChanged(id);emit Changed();return results;
}
bool SimulationService::ConfigureStream(const QUuid& id,bool sv,const SimulationStreamConfig& config,QString* error) {
    if(error)error->clear();const auto current=Find(id);
    const auto mac=config.mac.split(QRegularExpression("[:-]"));bool macOk=mac.size()==6;
    for(const auto& part:mac)macOk=macOk&&QRegularExpression("^[0-9A-Fa-f]{2}$").match(part).hasMatch();
    if(macOk)macOk=(mac[0].toInt(nullptr,16)&1)!=0;
    if(!current || config.identifier.trimmed().isEmpty() || config.identifier.size()>128 || config.dataSet.trimmed().isEmpty() || config.dataSet.size()>128
        || config.controlBlock.trimmed().isEmpty() || config.controlBlock.size()>128
        || !QStringList{"good","questionable","invalid","reserved"}.contains(config.quality)
        || !macOk||config.appId<0||config.appId>65535||config.vlan<0||config.vlan>4094||config.priority<0||config.priority>7
        ||config.periodMs<1||config.periodMs>10000||config.sampleRate<1||config.sampleRate>100000||config.channels<1||config.channels>256) {
        if(error)*error="invalid-demo-stream-configuration";return false;
    }
    auto next=*current;if(sv)next.sv=config;else next.goose=config;Store(next);Log(id,sv?"sv-configured-no-frames":"goose-configured-no-frames");emit Changed();return true;
}
bool SimulationService::LoadReplay(const QUuid& id,const QByteArray& bytes,QString* error) {
    if(error)error->clear();const auto current=Find(id);if(!current||bytes.size()>65536){if(error)*error="replay-budget-or-instance";return false;}
    const auto json=QJsonDocument::fromJson(bytes);const auto root=json.object();const auto points=root["points"].toArray();
    if(!json.isObject()||root["schemaVersion"].toInt()!=1||root["source"].toString()!="DEMO"||points.isEmpty()||points.size()>1000){if(error)*error="invalid-demo-replay";return false;}
    QVector<SimulationReplayPoint> replay;int previous=-1;
    for(const auto& point:points) {
        const auto p=point.toObject();const auto offset=p["offsetMs"];
        if(!offset.isDouble()||offset.toDouble()!=offset.toInt(-1)||offset.toInt()<0||offset.toInt()>600000||offset.toInt()<previous||!p["value"].isString()){if(error)*error="invalid-replay-point";return false;}
        bool found=false;for(const auto& field:current->seed.fields)if(field.key==p["key"].toString()) {
            const auto v=ValidateTypedValue(field.spec,p["value"].toString());
            if(!v.valid||v.softExceeded||v.precisionChanged){if(error)*error="replay-needs-valid-normalized-values-within-thresholds";return false;}
            replay.append({offset.toInt(),field.key,v.normalized});found=true;break;
        }
        if(!found){if(error)*error="unknown-replay-field";return false;}previous=offset.toInt();
    }
    auto next=*current;next.replay=replay;next.replayIndex=0;Store(next);m_replayClocks[id].start();Log(id,"replay-loaded",{},QString::number(replay.size()));emit Changed();return true;
}
void SimulationService::Tick() {
    ++m_ticks;bool anyActive=false,changed=false;const auto previousEvents=m_events.size();const auto previousDropped=m_droppedEvents;
    for(int index=0;index<m_instances.size();++index) {
        auto next=*m_instances[index];bool instanceChanged=false;
        if(next.state==SimulationState::Starting) {
            next.state=next.portConflict?SimulationState::Faulted:SimulationState::Running;
            Log(next.id,next.portConflict?"fault-simulated-port-conflict-no-bind":"running-demo-no-socket");m_replayClocks[next.id].start();instanceChanged=true;
        } else if(next.state==SimulationState::Stopping) {
            next.state=next.restartRequested?SimulationState::Starting:SimulationState::Stopped;next.restartRequested=false;
            Log(next.id,next.state==SimulationState::Stopped?"stopped-values-stale-retained":"restart-starting");instanceChanged=true;
        } else if(next.state==SimulationState::Running) {
            if(next.goose.enabled){++next.gooseCount;instanceChanged=true;}if(next.sv.enabled){++next.svCount;instanceChanged=true;}
            if((next.goose.enabled||next.sv.enabled)&&m_ticks%4==0)Log(next.id,"demo-counter-tick-no-frames",{},QString("GOOSE=%1;SV=%2").arg(next.gooseCount).arg(next.svCount));
            const auto apply=[&](SimulationField& f,const QString& value,const QString& source) {
                if(f.forced){Log(next.id,"source-skipped-forced",f.key,source);return;}
                const auto v=ValidateTypedValue(f.spec,value);if(!v.valid||v.precisionChanged||v.softExceeded){Log(next.id,"source-rejected",f.key,v.reason);return;}
                f.value=v.normalized;f.initialized=true;++f.revision;f.timestampUtc=QDateTime::currentDateTimeUtc();f.lastSource=source;
                if(f.quality=="unknown")f.quality="good";instanceChanged=true;
            };
            if(next.valueSource==SimulationValueSource::Scan)for(auto& field:next.seed.fields) {
                if(!field.spec.writable)continue;
                if(field.spec.bType=="BOOLEAN")apply(field,m_ticks%2?"true":"false","DEMO scan");
                else if(field.spec.bType=="ENUM"&&!field.spec.enumValues.isEmpty())apply(field,field.spec.enumValues[m_ticks%field.spec.enumValues.size()],"DEMO scan");
                else if(field.spec.bType.startsWith("INT")||field.spec.bType.startsWith("UINT")||field.spec.bType.startsWith("FLOAT"))apply(field,QString::number(m_ticks%100),"DEMO scan");
            }
            if(next.valueSource==SimulationValueSource::Replay) {
                int delivered=0;while(next.replayIndex<next.replay.size()&&next.replay[next.replayIndex].offsetMs<=m_replayClocks[next.id].elapsed()&&delivered<200) {
                    const auto point=next.replay[next.replayIndex++];for(auto& field:next.seed.fields)if(field.key==point.key)apply(field,point.value,"DEMO replay");++delivered;instanceChanged=true;
                }
                if(next.replayIndex==next.replay.size()){next.valueSource=SimulationValueSource::Manual;Log(next.id,"replay-complete");instanceChanged=true;}
            }
        }
        anyActive=anyActive||next.state==SimulationState::Running||next.state==SimulationState::Starting||next.state==SimulationState::Stopping;
        if(instanceChanged){m_instances[index]=std::make_shared<const SimulationInstance>(next);changed=true;emit ValuesChanged(next.id);}
    }
    if(!anyActive)m_timer.stop();if(changed||previousEvents!=m_events.size()||previousDropped!=m_droppedEvents)emit Changed();
}
QVector<SimulationEvent> SimulationService::Events(const QUuid& id,const QString& filter,int page,int pageSize) const {
    QVector<SimulationEvent> result;if(page<0||pageSize<1||pageSize>200)return result;
    const qint64 offset=qint64(page)*pageSize;int seen=0;
    for(auto it=m_events.crbegin();it!=m_events.crend();++it) {
        if(!id.isNull()&&it->instance!=id)continue;
        if(!filter.isEmpty()&&!(it->action+' '+it->key+' '+it->detail).contains(filter,Qt::CaseInsensitive))continue;
        if(seen++<offset)continue;result.append(*it);if(result.size()==pageSize)break;
    }return result;
}
QByteArray SimulationService::ExportEvents(const QUuid& id,const QString& filter) const {
    QJsonArray events;for(int page=0;page<50;++page){const auto rows=Events(id,filter,page,100);for(const auto& event:rows)events.append(QJsonObject{{"utc",event.utc.toString(Qt::ISODateWithMs)},{"instance",event.instance.toString()},{"source","DEMO"},{"action",event.action},{"key",event.key},{"detail",event.detail}});if(rows.size()<100)break;}
    return QJsonDocument(QJsonObject{{"schemaVersion",1},{"source","DEMO"},{"networkUsed",false},{"droppedEvents",qint64(m_droppedEvents)},{"displayOffset",DisplayOffsetMetadata()},{"locale",DisplayLocale()},{"events",events}}).toJson(QJsonDocument::Indented);
}
}
