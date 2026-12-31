#include "IedSimMmsService.hpp"
#include "../../iec61850/mms/MmsServerAdapter.hpp"

#include <QThread>
#include <QTimer>

namespace iec61850sim::iedsim {

MmsService::MmsService(QObject* parent)
    : QObject(parent),
      m_goose(m_runtime, {[] { return true; }, [](const QByteArray&) { return true; }}),
      m_sv([](const QByteArray&) { return true; }),
      m_adapter(std::make_unique<MmsServerAdapter>(m_runtime, m_status, [this] { return Clock(); })),
      m_timer(new QTimer(this))
{
    m_runtime.SetCommitObserver([this](const CommitResult& result, const CommitClock& clock) {
        m_goose.Committed(result, clock);
    });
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
    if (m_timer->isActive() || m_sv.active()) return QStringLiteral("stop-before-loading");
    const auto error = m_runtime.Load(std::move(model), scenario, task);
    if (error.isEmpty()) {
        m_status = {};
        m_status.state = Available() ? MmsServiceState::Stopped : MmsServiceState::Unavailable;
        m_status.port = scenario.loopbackPort;
        m_status.maxClients = scenario.maxClients;
        m_goose.Load();
        m_sv.Load(*m_runtime.model(), scenario);
    }
    return error;
}

QString MmsService::Start()
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (!Available()) return QStringLiteral("mms-server-unavailable");
    if (m_status.state == MmsServiceState::Running) return QStringLiteral("already-running");
    if (!m_runtime.model()) return QStringLiteral("model-required");
    auto audit = m_goose.active() || m_sv.active() ? m_status.audit : QVector<MmsAuditEvent>{};
    m_status = {};
    m_status.audit = std::move(audit);
    m_status.state = MmsServiceState::Starting;
    m_status.port = m_runtime.scenario().loopbackPort;
    m_status.maxClients = m_runtime.scenario().maxClients;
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
    if (m_status.state == MmsServiceState::Running) return {QStringLiteral("already-running"), {}};
    if (!m_runtime.model()) return {QStringLiteral("model-required"), {}};
    MmsServiceStatus inspection;
    inspection.port = m_runtime.scenario().loopbackPort;
    MmsServerAdapter probe(m_runtime, inspection, [this] { return Clock(); });
    return {probe.CheckStart(), inspection.errorKey};
}

void MmsService::Stop()
{
    Q_ASSERT(thread() == QThread::currentThread());
    for (const auto& state : m_goose.states())
        if (state.active) m_adapter->Audit("goose-preview-stop", state.plan.key, "all-stop");
    m_goose.StopAll();
    for (const auto& state : m_sv.states())
        if (state.active) m_adapter->Audit("sv-preview-stop", state.plan.key, "all-stop");
    m_sv.StopAll();
    StopMms();
    StopIfIdle();
}

void MmsService::StopMms()
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (m_status.state != MmsServiceState::Running) return;
    m_status.state = MmsServiceState::Stopping;
    m_adapter->Stop();
    StopIfIdle();
    m_status.state = m_status.releaseVerified ? MmsServiceState::Stopped : MmsServiceState::Faulted;
    if (!m_status.releaseVerified) m_status.error = QStringLiteral("release-unverified");
    m_adapter->Audit(QStringLiteral("stopped"), {}, m_status.error);
}

void MmsService::StopIfIdle()
{
    if (m_goose.active() || m_status.state == MmsServiceState::Running) return;
    m_timer->stop();
    m_runtime.Stop();
}

QString MmsService::CheckGoose(const QString& key, bool test, bool simulation)
{
    Q_ASSERT(thread() == QThread::currentThread());
    const auto error = m_goose.Check(key, test, simulation);
    m_adapter->Audit("goose-preview-check", key, error);
    return error;
}

QString MmsService::StartGoose(const QString& key, quint64 generation)
{
    Q_ASSERT(thread() == QThread::currentThread());
    const auto error = m_goose.Start(key, generation, Clock());
    if (m_goose.active() && !m_timer->isActive()) m_timer->start();
    StopIfIdle();
    m_adapter->Audit("goose-preview-start", key, error);
    return error;
}

void MmsService::StopGoose(const QString& key, quint64 generation)
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (!m_goose.Stop(key, generation)) return;
    StopIfIdle();
    m_adapter->Audit("goose-preview-stop", key);
}

QString MmsService::CheckSv(const QString& key)
{
    Q_ASSERT(thread() == QThread::currentThread());
    const auto error = m_sv.Check(key);
    m_adapter->Audit("sv-preview-check", key, error);
    return error;
}

QString MmsService::StartSv(const QString& key, quint64 generation)
{
    Q_ASSERT(thread() == QThread::currentThread());
    const auto error = m_sv.Start(key, generation);
    m_adapter->Audit("sv-preview-start", key, error);
    return error;
}

QString MmsService::AdvanceSv(const QString& key, quint64 generation, int count, Scl::TaskControl* task)
{
    Q_ASSERT(thread() == QThread::currentThread());
    const auto error = m_sv.Advance(key, generation, count, task);
    m_adapter->Audit("sv-preview-step", key, error.isEmpty() ? QString::number(count) : error);
    return error;
}

void MmsService::StopSv(const QString& key, quint64 generation)
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (m_sv.Stop(key, generation)) m_adapter->Audit("sv-preview-stop", key);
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
    if (m_status.state == MmsServiceState::Running) validator = [this](SlotId slot, const Value& value) { return m_adapter->Validate(slot, value); };
    auto result = m_runtime.Submit(identity, edits, Clock(), validator);
    if (m_status.state == MmsServiceState::Running) m_adapter->Apply(result);
    if (!m_status.error.isEmpty() && m_status.state == MmsServiceState::Running) {
        result.error = m_status.error;
        StopMms();
        m_status.state = MmsServiceState::Faulted;
    }
    return result;
}

CommitResult MmsService::Generate(RuntimeIdentity run, const QString& key, quint64 revision)
{
    Q_ASSERT(thread() == QThread::currentThread());
    Runtime::ValueValidator validator;
    if (m_status.state == MmsServiceState::Running)
        validator = [this](SlotId slot, const Value& value) { return m_adapter->Validate(slot, value); };
    auto result = m_runtime.Generate(run, key, revision, Clock(), validator);
    if (m_status.state == MmsServiceState::Running) {
        m_adapter->Apply(result);
        if (!m_status.error.isEmpty()) {
            result.error = m_status.error;
            StopMms();
            m_status.state = MmsServiceState::Faulted;
        }
    }
    m_adapter->Audit("generator-step", key, result.error.isEmpty() ? result.items.value(0).error : result.error);
    return result;
}

FixedResult MmsService::ApplyFixed(RuntimeIdentity identity, int cursor, int limit)
{
    Q_ASSERT(thread() == QThread::currentThread());
    Runtime::ValueValidator validator;
    if (m_status.state == MmsServiceState::Running) validator = [this](SlotId slot, const Value& value) { return m_adapter->Validate(slot, value); };
    auto result = m_runtime.ApplyFixed(identity, cursor, limit, Clock(), validator);
    if (m_status.state == MmsServiceState::Running) m_adapter->Apply(result.commit);
    if (!m_status.error.isEmpty() && m_status.state == MmsServiceState::Running) {
        result.commit.error = m_status.error;
        StopMms();
        m_status.state = MmsServiceState::Faulted;
    }
    return result;
}

MmsServiceStatus MmsService::Status() const
{
    Q_ASSERT(thread() == QThread::currentThread());
    auto status = m_status;
    status.revision = m_runtime.revision();
    if (m_runtime.model()) {
        for (const auto& key : m_runtime.scenario().favorites) {
            if (status.observedFavorites.size() == 200) break;
            const auto slot = m_runtime.model()->slotsByKey.value(key, NoSlot);
            if (const auto* record = m_runtime.Record(slot)) status.observedFavorites.append(Row{slot, *record});
        }
    }
    status.sv = m_sv.states();
    status.svActive = m_sv.active();
    status.svLimited = m_sv.limited();
    status.goose = m_goose.states();
    status.gooseActive = m_goose.active();
    status.gooseLimited = m_goose.limited();
    return status;
}

void MmsService::Pump()
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (m_status.state == MmsServiceState::Running) {
        m_adapter->Pump();
        if (!m_status.error.isEmpty()) {
            StopMms();
            m_status.state = MmsServiceState::Faulted;
        }
    }
    m_goose.Pump(Clock());
    StopIfIdle();
}

} // namespace iec61850sim::iedsim
