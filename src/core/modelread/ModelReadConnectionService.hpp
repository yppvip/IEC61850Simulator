#pragma once

#include <QDateTime>
#include <QFutureWatcher>
#include <QObject>
#include <QVector>

#include <atomic>
#include <memory>

namespace iec61850sim {

struct ModelReadInterface {
    int index = 0;
    QString name;
    QString ipv4;
};

struct ModelReadEndpoint {
    int interfaceIndex = 0;
    QString source;
    QString target;
    int port = 102;
    int timeoutMs = 2000;
    bool operator==(const ModelReadEndpoint& other) const;
};

enum class ModelReadConnectState {
    TestingTcp, TestingMms, Canceling, ConnectedAndClosed, InvalidRoute,
    TcpRefused, TcpTimeout, TcpFailed, MmsTimeout, MmsFailed, Canceled
};

struct ModelReadConnectionEvidence {
    ModelReadEndpoint endpoint;
    ModelReadConnectState state = ModelReadConnectState::TestingTcp;
    QDateTime startedUtc, finishedUtc;
    qint64 tcpMs = -1;
    qint64 mmsMs = -1;
    int errorCode = 0;
};

class ModelReadConnectionService final : public QObject {
    Q_OBJECT
public:
    explicit ModelReadConnectionService(QObject* parent = nullptr);
    ~ModelReadConnectionService() override;
    static bool Available();
    static QVector<ModelReadInterface> Interfaces();
    static bool Valid(const ModelReadEndpoint& endpoint);
    const ModelReadConnectionEvidence& Current() const { return m_current; }
    bool HasResult() const { return m_current.startedUtc.isValid(); }
    bool Active() const { return bool(m_cancel); }
    bool Start(const ModelReadEndpoint& endpoint);
    void Cancel();

signals:
    void Changed();

private:
    QFutureWatcher<ModelReadConnectionEvidence> m_watcher;
    std::shared_ptr<std::atomic_bool> m_cancel;
    ModelReadConnectionEvidence m_current;
};

} // namespace iec61850sim
