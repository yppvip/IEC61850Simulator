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
        if (m_cancel->load()) {
            result.state = ModelReadConnectState::Canceled;
            result.errorCode = 0;
        }
        m_current = std::move(result);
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
    if (Active() || !Valid(endpoint))
        return false;
#ifdef IEC61850_ENABLE_MODEL_READ_ONLINE
    const auto token = std::make_shared<std::atomic_bool>(false);
    m_cancel = token;
    m_current = {};
    m_current.endpoint = endpoint;
    m_current.startedUtc = QDateTime::currentDateTimeUtc();
    m_watcher.setFuture(QtConcurrent::run([this, token, evidence = m_current] {
        return RunMmsAssociation(evidence, *token, [this, token](const ModelReadConnectionEvidence& progress) {
            QMetaObject::invokeMethod(this, [this, token, progress] {
                if (m_cancel != token || token->load())
                    return;
                m_current = progress;
                emit Changed();
            }, Qt::QueuedConnection);
        });
    }));
    emit Changed();
    return true;
#else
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
