#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QObject>
#include <QVector>
#include <QUuid>

#include <atomic>
#include <memory>

#include "ModelReadOnlineResult.hpp"

namespace iec61850sim {

class MmsReadTask;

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
    TcpRefused, TcpTimeout, TcpFailed, MmsTimeout, MmsFailed, Canceled, ReadingModel
};

struct ModelReadConnectionEvidence {
    ModelReadEndpoint endpoint;
    QUuid id;
    bool readModel = false;
    bool fullRead = false;
    QString domainScope;
    ModelReadConnectState state = ModelReadConnectState::TestingTcp;
    QDateTime startedUtc, finishedUtc;
    qint64 tcpMs = -1;
    qint64 mmsMs = -1;
    int errorCode = 0;
    bool directoryConfirmed = false;
    std::shared_ptr<const ModelReadOnlineResult> model;
    ModelReadProgress progress;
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
    const ModelReadConnectionEvidence& LastRead() const { return m_lastRead; }
    bool HasResult() const { return m_current.startedUtc.isValid(); }
    bool Active() const { return bool(m_cancel); }
    qint64 ElapsedMs() const { return Active() ? m_elapsed.elapsed() : m_finishedMs; }
    bool Start(const ModelReadEndpoint& endpoint);
    bool ReadModel(const ModelReadEndpoint& endpoint, const OnlineReadLimits& limits = {});
    bool ReadFull(const ModelReadEndpoint& endpoint, const QString& domain = {}, const OnlineReadLimits& limits = {});
    bool CanContinue(const ModelReadEndpoint& endpoint) const;
    bool ContinueRead(const ModelReadEndpoint& endpoint);
    void InvalidateContinuation(const ModelReadEndpoint& endpoint, const QString& domain);
    void Cancel();
    static QByteArray ReadingReport(const ModelReadConnectionEvidence& evidence);
    static QString ExportReadingReport(const ModelReadConnectionEvidence& evidence, const QString& path);
    static QString ExportCollectionReport(const ModelReadConnectionEvidence& evidence, const QString& path);
    static QString ExportCategoryCsv(const ModelReadConnectionEvidence& evidence, OnlineCategory category,
        const QString& path);

signals:
    void Changed();

private:
    bool Start(const ModelReadEndpoint& endpoint, bool readModel, const OnlineReadLimits& limits,
        std::shared_ptr<MmsReadTask> task = {}, bool continuing = false, const QString& domain = {});
    QFutureWatcher<ModelReadConnectionEvidence> m_watcher;
    std::shared_ptr<std::atomic_bool> m_cancel;
    ModelReadConnectionEvidence m_current;
    ModelReadConnectionEvidence m_lastRead;
    std::shared_ptr<MmsReadTask> m_task;
    OnlineReadLimits m_taskLimits;
    QElapsedTimer m_elapsed;
    qint64 m_finishedMs = 0;
};

} // namespace iec61850sim
