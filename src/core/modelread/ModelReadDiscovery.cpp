#include "ModelReadDiscovery.hpp"

#ifdef IEC61850_ENABLE_MODEL_READ_ONLINE
#include "../../iec61850/mms/MmsAssociation.hpp"
#include <QElapsedTimer>
#include <QNetworkInterface>
#include <QtConcurrentRun>
#endif

namespace iec61850sim {

ModelReadDiscovery::ModelReadDiscovery(QObject* parent) : QObject(parent)
{
    connect(&m_worker, &QFutureWatcher<Completion>::finished, this, [this] {
        auto done = m_worker.result();
        m_results = std::move(done.targets);
        m_limited = done.limited;
        m_canceled = m_cancel && m_cancel->load();
        m_cancel.reset();
        emit Changed();
    });
}

ModelReadDiscovery::~ModelReadDiscovery()
{
    if (m_cancel) {
        m_cancel->store(true);
        m_worker.waitForFinished();
    }
}

QVector<DiscoveryTarget> ModelReadDiscovery::Preview(const ModelReadEndpoint& source,
    const QString& low, const QString& high)
{
#ifdef IEC61850_ENABLE_MODEL_READ_ONLINE
    const auto canonical = [](const QString& address) {
        const QHostAddress parsed(address);
        return parsed.protocol() == QAbstractSocket::IPv4Protocol && parsed.toString() == address
            ? parsed.toIPv4Address() : quint32(0);
    };
    const auto first = canonical(low);
    const auto last = canonical(high.isEmpty() ? low : high);
    if (!first || last < first || quint64(last) - first + 1 > MaxTargets)
        return {};
    const QHostAddress local(source.source);
    const auto adapter = QNetworkInterface::interfaceFromIndex(source.interfaceIndex);
    if (!adapter.flags().testFlag(QNetworkInterface::IsUp))
        return {};
    int prefix = -1;
    for (const auto& address : adapter.addressEntries()) {
        if (address.ip() == local)
            prefix = address.prefixLength();
    }
    if (prefix < 1 || prefix > 32
        || !QHostAddress(first).isInSubnet(local, prefix) || !QHostAddress(last).isInSubnet(local, prefix))
        return {};
    if (prefix < 31) {
        const auto hostMask = (quint32(1) << (32 - prefix)) - 1;
        if (!(first & hostMask) || (last & hostMask) == hostMask)
            return {};
    }
    QVector<DiscoveryTarget> targets;
    for (auto address = quint64(first); address <= last; ++address) {
        auto endpoint = source;
        endpoint.target = QHostAddress(quint32(address)).toString();
        endpoint.timeoutMs = qMin(source.timeoutMs, 2000);
        if (!ModelReadConnectionService::Valid(endpoint))
            return {};
        targets.append({endpoint, {}});
    }
    return targets;
#else
    Q_UNUSED(source);
    Q_UNUSED(low);
    Q_UNUSED(high);
    return {};
#endif
}

bool ModelReadDiscovery::Start(const ModelReadEndpoint& source, const QString& low, const QString& high)
{
#ifdef IEC61850_ENABLE_MODEL_READ_ONLINE
    if (Active())
        return false;
    auto targets = Preview(source, low, high);
    if (targets.isEmpty())
        return false;
    m_results = targets;
    m_limited = false;
    m_canceled = false;
    const auto canceled = std::make_shared<std::atomic_bool>(false);
    m_cancel = canceled;
    m_worker.setFuture(QtConcurrent::run([this, canceled, targets = std::move(targets)]() mutable {
        QElapsedTimer clock;
        clock.start();
        bool limited = false;
        for (int index = 0; index < targets.size() && !canceled->load(); ++index) {
            const auto remaining = 60000 - clock.elapsed();
            if (remaining < 300) {
                limited = true;
                break;
            }
            auto& target = targets[index];
            ModelReadConnectionEvidence attempt;
            attempt.id = QUuid::createUuid();
            attempt.endpoint = target.endpoint;
            attempt.endpoint.timeoutMs = int(qMin<qint64>(attempt.endpoint.timeoutMs, remaining / 3));
            attempt.startedUtc = QDateTime::currentDateTimeUtc();
            target.evidence = RunMmsAssociation(attempt, *canceled, {}, [](const auto&) {}, true);
            QMetaObject::invokeMethod(this, [this, canceled, index, evidence = target.evidence] {
                if (m_cancel != canceled)
                    return;
                m_results[index].evidence = evidence;
                emit Changed();
            }, Qt::QueuedConnection);
        }
        return Completion{std::move(targets), limited};
    }));
    emit Changed();
    return true;
#else
    Q_UNUSED(source);
    Q_UNUSED(low);
    Q_UNUSED(high);
    return false;
#endif
}

void ModelReadDiscovery::Cancel()
{
    if (m_cancel)
        m_cancel->store(true);
}

} // namespace iec61850sim
