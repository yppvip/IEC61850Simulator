#pragma once
#include "TypedValue.hpp"
#include <QObject>
#include <QTimer>
#include <QElapsedTimer>
#include <QDateTime>
#include <QVector>
#include <QUuid>
#include <QHash>
#include <memory>
namespace iec61850sim {
enum class SimulationState { Stopped,Starting,Running,Stopping,Faulted };
enum class SimulationValueSource { Manual,Scan,Replay };
struct SimulationField {
    QString key,description,unit,value;
    TypedValueSpec spec;
    bool initialized=false,forced=false;
    QString quality="unknown",lastSource="DEMO";
    QDateTime timestampUtc;
    quint64 revision=1;
};
struct SimulationSeed {
    QString source="DEMO fixture v1",fingerprint,ied,limitation;
    QVector<SimulationField> fields;
    bool limited=false;
};
struct SimulationStreamConfig {
    QString identifier="DEMO_APP",mac="01-0C-CD-01-00-01",dataSet="DEMO_DS";
    QString controlBlock="DEMO_CB",quality="good";
    int appId=1000,vlan=0,priority=4,periodMs=100,sampleRate=4000,channels=4;
    bool enabled=false;
};
struct SimulationReplayPoint {int offsetMs=0;QString key,value;};
struct SimulationInstance {
    QUuid id;
    QString name;
    SimulationSeed seed;
    SimulationState state=SimulationState::Stopped;
    SimulationValueSource valueSource=SimulationValueSource::Manual;
    bool acceptClientWrites=false,portConflict=false,restartRequested=false;
    int configuredPort=102,bindingCount=0,replayIndex=0;
    SimulationStreamConfig goose,sv;
    quint64 gooseCount=0,svCount=0;
    QVector<SimulationReplayPoint> replay;
};
using SimulationSnapshot=std::shared_ptr<const SimulationInstance>;
struct SimulationCommit {
    QString key,draft;
    quint64 expectedRevision=0;
    bool confirmSoft=false,confirmPrecision=false,overrideForced=false;
};
struct SimulationCommitResult {QString key;bool applied=false;QString reason,actual;};
struct SimulationEvent {QDateTime utc;QUuid instance;QString action,key,detail;};
class SimulationService final:public QObject {
    Q_OBJECT
public:
    explicit SimulationService(QObject* parent=nullptr);
    static SimulationSeed DemoSeed();
    static QString StateKey(SimulationState);
    const QVector<SimulationSnapshot>& Instances() const {return m_instances;}
    QVector<SimulationEvent> EventSnapshot() const {return m_events;}
    SimulationSnapshot Find(const QUuid&) const;
    QUuid Create(const QString&,const SimulationSeed&);
    QUuid Duplicate(const QUuid&);
    bool Remove(const QUuid&,int confirmedBindings=-1);
    bool Start(const QUuid&);
    bool Stop(const QUuid&,int confirmedBindings=-1);
    bool Restart(const QUuid&,int confirmedBindings=-1);
    bool SetFaultScenario(const QUuid&,bool);
    bool SetBindings(const QUuid&,int);
    bool SetClientWrites(const QUuid&,bool);
    bool SetSource(const QUuid&,SimulationValueSource);
    bool SetForce(const QUuid&,const QString&,bool);
    bool ConfigureStream(const QUuid&,bool sv,const SimulationStreamConfig&,QString* error);
    bool LoadReplay(const QUuid&,const QByteArray&,QString* error);
    SimulationCommitResult Commit(const QUuid&,const SimulationCommit&,bool clientRequest=false);
    QVector<SimulationCommitResult> CommitBatch(const QUuid&,const QVector<SimulationCommit>&);
    QVector<SimulationEvent> Events(const QUuid&,const QString& filter,int page,int pageSize=100) const;
    quint64 DroppedEvents() const {return m_droppedEvents;}
    QByteArray ExportEvents(const QUuid&,const QString& filter) const;
signals:
    void Changed();
    void ValuesChanged(const QUuid&);
private:
    void Tick();
    void Store(SimulationInstance);
    void Log(const QUuid&,const QString&,const QString& key={},const QString& detail={});
    QVector<SimulationSnapshot> m_instances;
    QVector<SimulationEvent> m_events;
    QTimer m_timer;
    QHash<QUuid,QElapsedTimer> m_replayClocks;
    quint64 m_ticks=0,m_droppedEvents=0;
};
}
