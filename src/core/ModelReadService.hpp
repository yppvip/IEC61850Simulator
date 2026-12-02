#pragma once
#include "ConnectionProfile.hpp"
#include <QObject>
#include <QTimer>
#include <QDateTime>
#include <QElapsedTimer>
#include <QVector>
#include <memory>

namespace iec61850sim {
enum class ModelReadState { Idle,Connecting,Reading,Paused,Cancelling,Canceled,Failed,Partial,Completed,Disconnected };
enum class ModelReadScenario { Success,Rejected,Timeout,Partial,Difference };
struct ModelReadStep { QString key; QString state="pending"; qint64 elapsedMs=0; QString reason; };
struct ModelReadNode { QString key,parent,kind,value; int step=0; };
struct ModelReadDiff { QString key,kind,before,after; };
struct ModelReadSession {
    QUuid id;
    ConnectionProfile profile;
    ModelReadState state=ModelReadState::Idle;
    ModelReadScenario scenario=ModelReadScenario::Success;
    QString comparisonFile,reason;
    QDateTime startedUtc,finishedUtc;
    QVector<ModelReadStep> steps;
    QVector<ModelReadNode> nodes;
    QVector<ModelReadDiff> differences;
    bool complete=false;
    bool connected=false; // Local DEMO session only, never a network connection.
};
using ModelReadResult=std::shared_ptr<const ModelReadSession>;
struct ModelReadExportOptions {
    QString edition="2007/B/4";
    QString namespaceUri="http://www.iec.ch/61850/2003/SCL";
    bool structure=true,dataSets=true,reports=true;
};
struct ModelReadPreview { bool allowed=false; QString reason; QByteArray bytes,sha256; int nodes=0; };

// Deliberately Qt Core only. No sockets, Redis, SclSnapshot or protocol adapter.
class ModelReadService final : public QObject {
    Q_OBJECT
public:
    explicit ModelReadService(QObject* parent=nullptr);
    ModelReadResult Current() const { return m_current; }
    const QVector<ModelReadResult>& History() const { return m_history; }
    bool Active() const;
    bool Start(const ConnectionProfile&,ModelReadScenario,const QString& comparisonFile={});
    void Pause();
    void Resume();
    void Cancel();
    bool Retry();
    static QString StateKey(ModelReadState);
    static QByteArray Fixture();
    static QByteArray FixtureSha256();
    static ModelReadPreview Preview(const ModelReadResult&,const ModelReadExportOptions&);
    static QByteArray Report(const ModelReadResult&);
    static bool ExportSample(const ModelReadResult&,const ModelReadExportOptions&,const QString& path,QString* error);
    static bool ExportReport(const ModelReadResult&,const QString& path,QString* error);
signals:
    void Changed();
private:
    void Tick();
    void Publish(ModelReadSession);
    void Finish(ModelReadSession,ModelReadState,const QString& reason);
    QTimer m_timer;
    ModelReadResult m_current;
    QVector<ModelReadResult> m_history;
    QElapsedTimer m_stepClock;
};
}
