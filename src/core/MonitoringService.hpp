#pragma once
#include "ConnectionProfile.hpp"
#include <QObject>
#include <QDateTime>
#include <QTimer>
#include <QVector>
#include <QHash>
#include <memory>
namespace iec61850sim {
enum class MonitoringState {Idle,Connecting,Connected,Reconnecting,Disconnected,Faulted};
struct MonitoringFrame {quint64 tick=0;QDateTime receivedUtc;};
struct MonitoringReport {
    QString definition,dataSet,trigger="dchg / qchg",subscription="DEMO not subscribed";
    bool subscribed=false;quint64 notifications=0;QDateTime lastUtc;
};
struct MonitoringStream {
    QString kind,identifier,quality="good";int appId=0;quint64 sequence=0,lost=0;bool outage=false;QDateTime lastUtc;
};
struct MonitoringSession {
    QUuid id;QString name;ConnectionProfile profile;
    MonitoringState state=MonitoringState::Idle;
    QString reason="demo-idle",fingerprint="self-authored-monitor-v1";
    quint64 tick=0,receivedUpdates=0;QDateTime receivedUtc,transitionUtc;
    bool frozen=false,rejectStart=false,reconnectSucceeds=true;
    int reconnectAttempts=0,reconnectTotal=0;
    quint64 frozenDropped=0,resumeMerged=0,resumeDropped=0,resumeDelivered=0,reportDropped=0;
    QVector<MonitoringFrame> frozenFrames,reportBuffer;
    QVector<MonitoringReport> reports;
    QVector<MonitoringStream> streams;
};
using MonitoringSnapshot=std::shared_ptr<const MonitoringSession>;
struct MonitoringSignal {
    int row=-1;QString key,ied,reference,description,bType,value,unit,quality,change;
    QDateTime sourceUtc,receivedUtc;QVector<double> trend;
};
struct MonitoringEvent {quint64 sequence=0;QUuid session;QDateTime utc;QString action,detail;};
struct ObservationDraft {
    QUuid id,session,profile,targetCard;QString source="DEMO_MONITOR",fingerprint,ied,key,card,state="PendingCanvas";
    int canvas=0;QDateTime createdUtc;
};
// Procedural frozen catalogue: full finite directory; no device, socket or write capability.
class MonitoringService final:public QObject {
    Q_OBJECT
public:
    static constexpr int CatalogueSize=2048;
    explicit MonitoringService(QObject* parent=nullptr);
    const QVector<MonitoringSnapshot>& Sessions() const {return m_sessions;}
    MonitoringSnapshot Find(const QUuid&) const;
    MonitoringSnapshot DisplaySnapshot(const QUuid&) const;
    QUuid Create(const QString&,const ConnectionProfile&);
    bool Remove(const QUuid&);
    bool Start(const QUuid&);
    bool Disconnect(const QUuid&);
    bool Reconnect(const QUuid&);
    bool SetScenario(const QUuid&,bool rejectStart,bool reconnectSucceeds);
    bool SetFrozen(const QUuid&,bool);
    bool Subscribe(const QUuid&,int report,bool enabled,bool rejected=false);
    bool Overflow(const QUuid&);
    bool StreamOutage(const QUuid&,int stream,bool);
    bool RequestWrite(const QUuid&,const QString&,const QString&);
    QUuid AddDraft(const QUuid&,const QString& key,int canvas,const QString& card);
    const QVector<ObservationDraft>& Drafts() const {return m_drafts;}
    QVector<MonitoringEvent> Events(const QUuid&,const QString& filter,int page,int count=100) const;
    quint64 DroppedEvents() const {return m_dropped;}
    QVector<MonitoringEvent> EventSnapshot() const {return m_events;}
    QByteArray Export(const QUuid&) const;
    static QString StateKey(MonitoringState);
    static QString SignalKey(int row);
    static int RowForKey(const QString&);
    static MonitoringSignal Signal(const MonitoringSnapshot&,int row);
signals:
    void Changed();
    void SamplesChanged(const QUuid&);
private:
    friend class ObservationService;
    bool CompleteDraft(const QUuid& draft,const QUuid& card);
    void Tick();
    void Store(MonitoringSession);
    void Log(const QUuid&,const QString&,const QString& detail={});
    QVector<MonitoringSnapshot> m_sessions;
    QHash<QUuid,MonitoringSnapshot> m_frozen;
    QVector<MonitoringEvent> m_events;
    QVector<ObservationDraft> m_drafts;
    QTimer m_timer;
    quint64 m_sequence=0,m_dropped=0;
};
}
