#pragma once
#include "SimulationService.hpp"
#include "MonitoringService.hpp"
#include <QMap>
#include <QRect>
#include <QSet>
namespace iec61850sim {
struct ObservationSource {QUuid id;QString kind,name,fingerprint;};
struct ObservationVariable {QUuid source;QString kind,fingerprint,ied,key,description,unit;};
struct ObservationBinding {QUuid source;QString kind,fingerprint,ied,key;bool active=true;};
struct ObservationCard {
    QUuid id=QUuid::createUuid();QString type="numeric";QRect geometry{16,16,420,300},freeGeometry=geometry;
    QVector<ObservationBinding> bindings;int precision=3,sampleMs=250;double threshold=120;QString falseLabel="OFF",trueLabel="ON";
};
struct ObservationCanvas {QString mode="free";bool paused=false,follow=true;qint64 cursorMs=0,toleranceMs=1000;QVector<ObservationCard> cards;};
struct ObservationPoint {quint64 sequence=0;qint64 sourceMs=0,receivedMs=0,originalSourceMs=0,originalReceivedMs=0;bool hasSourceTime=false,originalHasSourceTime=false,gap=false;QString value,unit,quality,timeBasis="receive-utc";};
struct ObservationSlice {bool found=false;QString status="unbound";ObservationPoint point;};
// All writes pass through the registered, current process owned SimulationService.
// Scene restoration never authorizes a source, starts it, or restores samples.
class ObservationService final:public QObject {
    Q_OBJECT
public:
    static constexpr int CanvasCount=6,CardLimit=32,BindingLimit=200,VariableLimit=1000,PointLimit=1200;
    static constexpr qint64 CacheLimit=64*1024*1024,SceneLimit=2*1024*1024;
    explicit ObservationService(SimulationService*,MonitoringService*,QObject* parent=nullptr);
    ~ObservationService() override;
    const QVector<ObservationCanvas>& Canvases() const{return m_canvases;}
    const QVector<ObservationSource>& Sources() const{return m_sources;}
    const QVector<ObservationVariable>& Catalogue() const{return m_catalogue;}
    quint64 CatalogueRevision() const{return m_catalogueRevision;}
    ObservationCard* Card(const QUuid&);const ObservationCard* Card(const QUuid&) const;
    QUuid AddCard(int,const QString&,const QVector<ObservationBinding>&,QString* error=nullptr);
    bool RemoveCard(const QUuid&);
    bool AddBinding(const QUuid&,const ObservationBinding&,QString* error=nullptr);
    bool RemoveBinding(const QUuid&,int);
    bool Rebind(const QUuid&,int,const ObservationBinding&,QString* error=nullptr);
    ObservationBinding Binding(const ObservationVariable&) const;
    bool Available(const ObservationBinding&) const;
    SimulationField EditableField(const ObservationBinding&) const;
    SimulationCommitResult Write(const ObservationBinding&,const SimulationCommit&);
    int ReferenceCount(const ObservationBinding&) const;
    int UniqueCount(int) const;
    bool SetGeometry(const QUuid&,QRect);
    bool Raise(const QUuid&);
    bool CreateDemoSources(const ConnectionProfile&,QString* error=nullptr);
    bool StartDemoSource(const QUuid&);
    bool SetMode(int,const QString&);
    bool ConfigureCard(const QUuid&,int precision,double threshold,int sampleMs,const QString& off,const QString& on);
    bool SetPaused(int,bool,bool resumeLatest=true);
    bool SetCursor(int,qint64,int toleranceMs);
    qint64 Now() const;
    bool SetDemoClock(bool controlled,qint64 epochMs=1796000000000LL);
    bool AdvanceDemoClock(int deltaMs);
    bool SetDemoScenario(int offsetMs,bool disorder,bool missing,const QUuid& source={});
    ObservationSlice Slice(const ObservationBinding&,qint64 cursorMs,qint64 toleranceMs) const;
    QVector<ObservationPoint> History(const ObservationBinding&,qint64 fromMs,qint64 toMs) const;
    qint64 CacheBytes() const{return m_cacheBytes;}
    quint64 DroppedPoints() const{return m_dropped;}
    int CachedPoints(const ObservationBinding&) const;
    bool ControlledClock() const{return m_controlled;}
    void SetLabSource(ObservationSource source, QVector<ObservationVariable> variables,
                      QHash<QString, ObservationPoint> points, bool running);
    void SetFileSource(const QString& fingerprint,const QString& name,QVector<ObservationVariable>);
    QUuid AcceptDraft(const QUuid&,QString* error=nullptr);
    QByteArray SaveScene() const;
    bool LoadScene(const QByteArray&,QString* error=nullptr);
    bool SaveFile(const QString&,QString* error=nullptr) const;
    bool LoadFile(const QString&,QString* error=nullptr);
signals:
    void StructureChanged();void SamplesChanged();void SceneRestored();
private:
    void SyncSources();void UpdateBindings();void Collect();
    void ReconcileCache();void Push(const QString&,ObservationPoint);void Evict(quint64);
    bool CheckBindings(int,const QVector<ObservationBinding>&,const QUuid& replacing,QString*) const;
    static QString Identity(const ObservationBinding&);
    static qint64 Effective(const ObservationPoint& p){return p.hasSourceTime?p.sourceMs:p.receivedMs;}
    QVector<ObservationCanvas> m_canvases;
    QVector<ObservationSource> m_sources;
    QVector<ObservationVariable> m_catalogue,m_fileVariables;
    ObservationSource m_file, m_lab;
    QVector<ObservationVariable> m_labVariables;
    QHash<QString, ObservationPoint> m_labPoints;
    bool m_labRunning = false;
    SimulationService* m_simulation;MonitoringService* m_monitoring;
    QTimer m_timer;bool m_syncing=false,m_controlled=false;
    qint64 m_clock=1796000000000LL,m_cacheBytes=0;int m_offset=0;bool m_disorder=false,m_missing=false;
    quint64 m_catalogueRevision=0,m_sequence=0,m_dropped=0,m_tick=0;
    struct Cached {QString identity;ObservationPoint point;qint64 bytes=0;};
    QMap<quint64,Cached> m_cache;QHash<QString,QVector<quint64>> m_byVariable;
    QString m_registryKey;bool m_registryInvalidated=true;
    struct DemoScenario {int offset=0;bool disorder=false,missing=false;};
    QHash<QUuid,DemoScenario> m_scenarios;
};
}
