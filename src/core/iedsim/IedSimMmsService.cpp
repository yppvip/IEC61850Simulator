#include "IedSimMmsService.hpp"
#include "../../iec61850/mms/MmsServerAdapter.hpp"

#include <QThread>
#include <QTimer>

namespace iec61850sim::iedsim {

MmsService::MmsService(QObject* parent)
    : QObject(parent), m_adapter(std::make_unique<MmsServerAdapter>(m_runtime, m_status, [this] { return Clock(); })),
      m_timer(new QTimer(this))
{
    m_clock.start();
    m_timer->setInterval(5);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &MmsService::Pump);
    if (!Available()) m_status.state = MmsServiceState::Unavailable;
}

MmsService::~MmsService() { Stop(); }
bool MmsService::Available() { return MmsServerAdapter::Available(); }

CommitClock MmsService::Clock() const
{
    return {QDateTime::currentDateTimeUtc(), m_clock.elapsed()};
}

QString MmsService::Load(std::shared_ptr<const Model> model, const Scenario& scenario, Scl::TaskControl* task)
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (m_timer->isActive()) return QStringLiteral("stop-before-loading");
    const auto error = m_runtime.Load(std::move(model), scenario, task);
    if (error.isEmpty()) {
        m_status = {};
        m_status.state = Available() ? MmsServiceState::Stopped : MmsServiceState::Unavailable;
        m_status.port = scenario.loopbackPort;
        m_status.maxClients = scenario.maxClients;
    }
    return error;
}

QString MmsService::Start()
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (!Available()) return QStringLiteral("mms-server-unavailable");
    if (m_timer->isActive()) return QStringLiteral("already-running");
    if (!m_runtime.model()) return QStringLiteral("model-required");
    m_status = {};
    m_status.state = MmsServiceState::Starting;
    m_status.port = m_runtime.scenario().loopbackPort;
    const auto error = m_adapter->Start();
    if (!error.isEmpty()) {
        m_adapter->Stop();
        m_status.state = MmsServiceState::Faulted;
        m_status.error = error;
        m_adapter->Audit(QStringLiteral("start-failed"), m_status.errorKey, error);
        return error;
    }
    m_runtime.Start();
    m_status.state = MmsServiceState::Running;
    m_adapter->Audit(QStringLiteral("started"));
    m_timer->start();
    return {};
}

MmsPreflight MmsService::CheckStart()
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (!Available()) return {QStringLiteral("mms-server-unavailable"), {}};
    if (m_runtime.running()) return {QStringLiteral("already-running"), {}};
    if (!m_runtime.model()) return {QStringLiteral("model-required"), {}};
    MmsServiceStatus inspection;
    inspection.port = m_runtime.scenario().loopbackPort;
    MmsServerAdapter probe(m_runtime, inspection, [this] { return Clock(); });
    return {probe.CheckStart(), inspection.errorKey};
}

void MmsService::Stop()
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (m_status.state != MmsServiceState::Running) return;
    m_status.state = MmsServiceState::Stopping;
    m_timer->stop();
    m_runtime.Stop();
    m_adapter->Stop();
    m_status.state = m_status.releaseVerified ? MmsServiceState::Stopped : MmsServiceState::Faulted;
    if (!m_status.releaseVerified) m_status.error = QStringLiteral("release-unverified");
    m_adapter->Audit(QStringLiteral("stopped"), {}, m_status.error);
}

Page MmsService::QueryValues(const Query& query, Scl::TaskControl* task) const
{
    Q_ASSERT(thread() == QThread::currentThread());
    return m_runtime.QueryValues(query, task);
}

CommitResult MmsService::Submit(RuntimeIdentity identity, const QVector<Edit>& edits)
{
    Q_ASSERT(thread() == QThread::currentThread());
    Runtime::ValueValidator validator;
    if (m_runtime.running()) validator = [this](SlotId slot, const Value& value) { return m_adapter->Validate(slot, value); };
    auto result = m_runtime.Submit(identity, edits, Clock(), validator);
    if (m_runtime.running()) m_adapter->Apply(result);
    if (!m_status.error.isEmpty() && m_runtime.running()) {
        result.error = m_status.error;
        Stop();
        m_status.state = MmsServiceState::Faulted;
    }
    return result;
}

FixedResult MmsService::ApplyFixed(RuntimeIdentity identity, int cursor, int limit)
{
    Q_ASSERT(thread() == QThread::currentThread());
    auto result = m_runtime.ApplyFixed(identity, cursor, limit, Clock(),
        [this](SlotId slot, const Value& value) { return m_adapter->Validate(slot, value); });
    if (m_runtime.running()) m_adapter->Apply(result.commit);
    if (!m_status.error.isEmpty() && m_runtime.running()) {
        result.commit.error = m_status.error;
        Stop();
        m_status.state = MmsServiceState::Faulted;
    }
    return result;
}

MmsServiceStatus MmsService::Status() const
{
    Q_ASSERT(thread() == QThread::currentThread());
    auto status = m_status;
    status.revision = m_runtime.revision();
    return status;
}

void MmsService::Pump()
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (m_status.state == MmsServiceState::Running) {
        m_adapter->Pump();
        if (!m_status.error.isEmpty()) {
            Stop();
            m_status.state = MmsServiceState::Faulted;
        }
    }
}

} // namespace iec61850sim::iedsim
