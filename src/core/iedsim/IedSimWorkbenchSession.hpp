#pragma once

#include "IedSimMmsService.hpp"
#include <QThread>
#include <QTimer>
#include <QFileSystemWatcher>
#include <QFutureWatcher>

namespace iec61850sim::iedsim {

// UI-thread facade. All mutable Runtime/stack access is serialized on one
// owner thread; the UI receives immutable model and bounded result DTOs.
class WorkbenchSession final : public QObject {
    Q_OBJECT
public:
    explicit WorkbenchSession(QObject* parent = nullptr);
    ~WorkbenchSession() override;
    bool available() const { return MmsService::Available(); }
    bool busy() const { return m_busy || m_loading || m_stopping; }
    bool loadingScl() const { return m_loading; }
    Scl::TaskStage sclStage() const { return m_scl.stage(); }
    bool mmsRunning() const { return m_status.state == MmsServiceState::Running; }
    bool runtimeRunning() const { return mmsRunning() || m_status.gooseActive; }
    bool running() const { return runtimeRunning() || m_status.svActive; }
    bool canConfigure() const { return !busy() && !running(); }
    bool checked() const { return m_checked; }
    bool exporting() const { return bool(m_exportControl); }
    const auto& preflight() const { return m_preflight; }
    bool sourceChanged() const { return m_sourceChanged; }
    const auto& model() const { return m_model; }
    const auto& candidate() const { return m_candidate; }
    const auto& targets() const { return m_targets; }
    const auto& diagnostics() const { return m_diagnostics; }
    const auto& diagnosticSnapshot() const { return m_diagnosticSnapshot; }
    const auto& scenario() const { return m_scene; }
    const auto& sceneRevision() const { return m_sceneRevision; }
    const auto& status() const { return m_status; }
    const auto& page() const { return m_page; }
    const auto& result() const { return m_result; }
    const auto& message() const { return m_message; }
    int fixedCursor() const { return m_fixedCursor; }

    void OpenScl(const QString&);
    void OpenScene(const QString&);
    void ChooseTarget(int index);
    void UpdateScenario(Scenario);
    void SaveScene(const QString&, bool replace);
    void CheckStart();
    void Start();
    void Stop();
    void StopMms();
    void CheckGoose(const QString& key, bool test, bool simulation);
    void StartGoose(const QString& key, quint64 generation);
    void StopGoose(const QString& key, quint64 generation);
    void CheckSv(const QString& key);
    void StartSv(const QString& key, quint64 generation);
    void AdvanceSv(const QString& key, quint64 generation, int count);
    void StopSv(const QString& key, quint64 generation);
    void Cancel();
    void Shutdown();
    void SetQuery(Query);
    void SetVisible(bool);
    void Submit(RuntimeIdentity, QVector<Edit>);
    void Generate(RuntimeIdentity, const QString& key, quint64 revision);
    void ApplyFixed(RuntimeIdentity);
    void ExportAudit(const QString&);

signals:
    void Changed();

private:
    template<class Work, class Finish> void Run(Work work, Finish finish);
    void SvCommand(const QString& key, quint64 generation, int count);
    void Parsed();
    void CompileTarget(std::shared_ptr<const SclSnapshot>, Target, std::optional<ReadSceneResult>);
    void Refresh();
    void PublishModel(std::shared_ptr<const Model>, Scenario, std::optional<SceneRevision>, MmsServiceStatus);
    void Notify();
    void Error(QString);

    QThread m_thread;
    MmsService* m_service = nullptr;
    SclAnalysisService m_scl{nullptr, SclAnalysisService::InputProfile::Simulation};
    QFileSystemWatcher m_watch;
    QTimer m_poll;
    QFutureWatcher<QString> m_export;
    std::shared_ptr<Scl::TaskControl> m_control, m_queryControl, m_exportControl;
    bool m_busy = false, m_loading = false, m_stopping = false, m_visible = false;
    bool m_checked = false, m_sourceChanged = false, m_refreshPending = false;
    quint64 m_generation = 0, m_queryGeneration = 0;
    std::shared_ptr<const SclSnapshot> m_candidate;
    QVector<TargetChoice> m_targets;
    QVector<Diagnostic> m_diagnostics;
    std::shared_ptr<const SclSnapshot> m_diagnosticSnapshot;
    std::optional<ReadSceneResult> m_openScene;
    std::shared_ptr<const Model> m_model;
    Scenario m_scene;
    std::optional<SceneRevision> m_sceneRevision;
    MmsServiceStatus m_status;
    MmsPreflight m_preflight;
    Page m_page;
    Query m_query;
    CommitResult m_result;
    QString m_message;
    int m_fixedCursor = 0;
};

} // namespace iec61850sim::iedsim
