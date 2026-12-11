#include "ModelReadConnectionService.hpp"

#ifdef IEC61850_ENABLE_MODEL_READ_ONLINE
#include "../../iec61850/mms/MmsAssociation.hpp"
#include <QHostAddress>
#include <QNetworkInterface>
#include <QtConcurrentRun>
#endif

namespace iec61850sim {

bool ModelReadEndpoint::operator==(const ModelReadEndpoint& other) const
{
    return interfaceIndex == other.interfaceIndex && source == other.source
        && target == other.target && port == other.port && timeoutMs == other.timeoutMs;
}

ModelReadConnectionService::ModelReadConnectionService(QObject* parent) : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcher<ModelReadConnectionEvidence>::finished, this, [this] {
        auto result = m_watcher.result();
        m_finishedMs = m_elapsed.elapsed();
        if (m_cancel->load()) {
            result.state = ModelReadConnectState::Canceled;
            result.errorCode = 0;
            if (result.model && (result.model->status != OnlineStatus::Canceled
                    || result.model->settings.status != OnlineStatus::Canceled)) {
                auto partial = std::make_shared<ModelReadOnlineResult>(*result.model);
                partial->status = OnlineStatus::Canceled;
                partial->settings.status = OnlineStatus::Canceled;
                result.model = std::move(partial);
            }
        }
        m_current = std::move(result);
        if (m_current.readModel && m_current.model)
            m_lastRead = m_current;
        m_cancel.reset();
        emit Changed();
    });
}

ModelReadConnectionService::~ModelReadConnectionService()
{
    if (m_cancel) {
        m_cancel->store(true);
        m_watcher.waitForFinished();
    }
}

bool ModelReadConnectionService::Available()
{
#ifdef IEC61850_ENABLE_MODEL_READ_ONLINE
    return true;
#else
    return false;
#endif
}

QVector<ModelReadInterface> ModelReadConnectionService::Interfaces()
{
    QVector<ModelReadInterface> result;
#ifdef IEC61850_ENABLE_MODEL_READ_ONLINE
    for (const auto& interface : QNetworkInterface::allInterfaces()) {
        if (!interface.flags().testFlag(QNetworkInterface::IsUp))
            continue;
        for (const auto& address : interface.addressEntries()) {
            if (address.ip().protocol() == QAbstractSocket::IPv4Protocol)
                result.append(ModelReadInterface{interface.index(), interface.humanReadableName(), address.ip().toString()});
        }
    }
#endif
    return result;
}

bool ModelReadConnectionService::Valid(const ModelReadEndpoint& endpoint)
{
#ifdef IEC61850_ENABLE_MODEL_READ_ONLINE
    const QHostAddress source(endpoint.source), target(endpoint.target);
    const auto address = target.toIPv4Address();
    return endpoint.interfaceIndex > 0 && source.protocol() == QAbstractSocket::IPv4Protocol
        && target.protocol() == QAbstractSocket::IPv4Protocol && target.toString() == endpoint.target
        && address >= 0x01000000u && address < 0xe0000000u && !target.isBroadcast()
        && source.isLoopback() == target.isLoopback()
        && endpoint.port >= 1 && endpoint.port <= 65535
        && endpoint.timeoutMs >= 100 && endpoint.timeoutMs <= 60000;
#else
    Q_UNUSED(endpoint);
    return false;
#endif
}

bool ModelReadConnectionService::Start(const ModelReadEndpoint& endpoint)
{
    return Start(endpoint, false, {});
}

bool ModelReadConnectionService::ReadModel(const ModelReadEndpoint& endpoint, const OnlineReadLimits& limits)
{
    if (limits.records <= 0 || limits.requests <= 0 || limits.pages <= 0 || limits.depth <= 0 || limits.valueBytes <= 0
        || limits.totalTimeoutMs <= 0)
        return false;
    return Start(endpoint, true, limits);
}

bool ModelReadConnectionService::Start(const ModelReadEndpoint& endpoint, bool readModel, const OnlineReadLimits& limits)
{
    if (Active() || !Valid(endpoint))
        return false;
#ifdef IEC61850_ENABLE_MODEL_READ_ONLINE
    const auto token = std::make_shared<std::atomic_bool>(false);
    m_cancel = token;
    m_current = {};
    m_current.endpoint = endpoint;
    m_current.id = QUuid::createUuid();
    m_current.readModel = readModel;
    m_current.startedUtc = QDateTime::currentDateTimeUtc();
    m_elapsed.start();
    m_watcher.setFuture(QtConcurrent::run([this, token, limits, evidence = m_current] {
        return RunMmsAssociation(evidence, *token, limits, [this, token](const ModelReadConnectionEvidence& progress) {
            QMetaObject::invokeMethod(this, [this, token, progress] {
                if (m_cancel != token || m_current.id != progress.id || token->load())
                    return;
                m_current = progress;
                emit Changed();
            }, Qt::QueuedConnection);
        });
    }));
    emit Changed();
    return true;
#else
    Q_UNUSED(readModel);
    Q_UNUSED(limits);
    return false;
#endif
}

void ModelReadConnectionService::Cancel()
{
    if (m_cancel && !m_cancel->exchange(true)) {
        m_current.state = ModelReadConnectState::Canceling;
        emit Changed();
    }
}

} // namespace iec61850sim
