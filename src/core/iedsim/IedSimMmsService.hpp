#pragma once

#include "IedSimRuntime.hpp"
#include <QElapsedTimer>
#include <QObject>
#include <memory>

class QTimer;

namespace iec61850sim::iedsim {

enum class MmsServiceState { Stopped, Starting, Running, Stopping, Faulted, Unavailable };

struct MmsReportState {
    QString key;
    bool permitted = false, reserved = false, enabled = false;
    quint64 created = 0, gi = 0;
    bool buffered = false;
    quint64 overflow = 0, purged = 0;
    QString owner;
};

struct MmsAuditEvent {
    ViewRevision revision;
    QDateTime utc;
    QString action, key, reason;
};

struct MmsServiceStatus {
    MmsServiceState state = MmsServiceState::Stopped;
    ViewRevision revision;
    QString address, error, errorKey, client;
    quint16 port = 0;
    bool listenerVerified = false, releaseVerified = false;
    int connections = 0;
    int maxClients = 1;
    quint64 readCallbacks = 0, acceptedWrites = 0, rejectedCallbacks = 0, rateRejectedWrites = 0, droppedAudit = 0;
    QVector<MmsReportState> reports;
    QVector<MmsAuditEvent> audit;
};

struct MmsPreflight {
    QString error, key;
};

class MmsServerAdapter;

// Construct/move to an owner worker thread before use. Invoke all methods in
// that thread. The timer, runtime, stack and callbacks are confined to it.
// The UI may request bounded DTOs through queued calls in T4.3.
class MmsService final : public QObject {
    Q_OBJECT
public:
    explicit MmsService(QObject* parent = nullptr);
    ~MmsService() override;
    static bool Available();
    QString Load(std::shared_ptr<const Model>, const Scenario&, Scl::TaskControl* = nullptr);
    MmsPreflight CheckStart();
    QString Start();
    void Stop();
    Page QueryValues(const Query&, Scl::TaskControl* = nullptr) const;
    CommitResult Submit(RuntimeIdentity, const QVector<Edit>&);
    FixedResult ApplyFixed(RuntimeIdentity, int cursor, int limit);
    MmsServiceStatus Status() const;

private:
    CommitClock Clock() const;
    void Pump();
    Runtime m_runtime;
    QElapsedTimer m_clock;
    MmsServiceStatus m_status;
    std::unique_ptr<MmsServerAdapter> m_adapter;
    QTimer* m_timer;
};

} // namespace iec61850sim::iedsim
