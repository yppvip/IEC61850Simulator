#include "IedSimWorkbenchSession.hpp"
#include "UiTaskJournal.hpp"

#include <QDir>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>
#include <QtConcurrentRun>
#include <utility>

namespace iec61850sim::iedsim {
namespace {
struct Loaded {
    CompileResult compiled;
    Scenario scene;
    std::optional<SceneRevision> token;
    QString error;
    MmsServiceStatus status;
};

bool SourceMatches(const Model& model, Scl::TaskControl* control)
{
    QFile file(model.snapshot->path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > Scl::Limits{}.fileBytes) return false;
    QCryptographicHash digest(QCryptographicHash::Sha256);
    qint64 total = 0;
    while (!file.atEnd()) {
        if (control->cancelled.load()) return false;
        const auto bytes = file.read(256 * 1024);
        if (bytes.isEmpty()) return false;
        total += bytes.size(); if (total > Scl::Limits{}.fileBytes) return false;
        digest.addData(bytes);
    }
    return digest.result().toHex() == model.identity.sha256;
}

QString WriteAudit(const QString& path, const MmsServiceStatus& status, const ModelIdentity& identity, Scl::TaskControl* control)
{
    QJsonArray entries;
    for (const auto& event : status.audit) {
        if (control->cancelled.load()) return QStringLiteral("cancelled");
        entries.append(QJsonObject{{"instance", event.revision.run.instance.toString(QUuid::WithoutBraces)},
            {"epoch", QString::number(event.revision.run.epoch)}, {"commit", QString::number(event.revision.commit)},
            {"utc", event.utc.toString(Qt::ISODateWithMs)}, {"action", event.action}, {"key", event.key}, {"reason", event.reason}});
    }
    const auto bytes = QJsonDocument(QJsonObject{{"schemaVersion", 1}, {"source", "IED_SIM_MMS"},
        {"sha256", QString::fromLatin1(identity.sha256)}, {"ied", identity.target.ied},
        {"accessPoint", identity.target.accessPoint}, {"serverPath", identity.target.serverPath},
        {"address", status.address}, {"port", status.port}, {"droppedAudit", QString::number(status.droppedAudit)},
        {"entries", entries}}).toJson();
    if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) return QStringLiteral("destination-exists");
    QTemporaryFile file(QFileInfo(path).absoluteDir().filePath(".iedsim-audit-XXXXXX"));
    if (!file.open() || file.write(bytes) != bytes.size() || !file.flush())
        return QStringLiteral("audit-export-failed");
    if (control->cancelled.load()) return QStringLiteral("cancelled");
    if (!file.rename(path)) return QStringLiteral("audit-export-failed");
    file.setAutoRemove(false);
    return {};
}
}

WorkbenchSession::WorkbenchSession(QObject* parent) : QObject(parent), m_service(new MmsService)
{
    if (!available()) m_status.state = MmsServiceState::Unavailable;
    m_service->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_service, &QObject::deleteLater);
    m_thread.start();
    connect(&m_scl, &SclAnalysisService::Changed, this, &WorkbenchSession::Parsed);
    connect(&m_watch, &QFileSystemWatcher::fileChanged, this, [this] {
        m_sourceChanged = true;
        m_checked = false;
        Notify();
    });
    m_poll.setInterval(200);
    connect(&m_poll, &QTimer::timeout, this, &WorkbenchSession::Refresh);
    m_poll.start();
    connect(&m_export, &QFutureWatcher<QString>::finished, this, [this] {
        m_exportControl.reset();
        Error(m_export.result().isEmpty() ? QStringLiteral("audit-exported") : m_export.result());
    });
}

WorkbenchSession::~WorkbenchSession() { Shutdown(); m_export.waitForFinished(); }

void WorkbenchSession::Notify()
{
    const QString state = m_stopping ? QStringLiteral("Stopping") : busy() ? QStringLiteral("Reading") : running() ? QStringLiteral("Running") :
        exporting() ? QStringLiteral("Reading") : m_status.state == MmsServiceState::Faulted ? QStringLiteral("Failed") : QStringLiteral("Stopped");
    ReportUiTask(this, QStringLiteral("IED SIM MMS"), state, (busy() || running() || exporting()) ? std::function<void()>([this] {
        if (busy() || running()) Stop(); else Cancel();
    }) : std::function<void()>());
    emit Changed();
}

void WorkbenchSession::Error(QString error) { m_message = std::move(error); Notify(); }

template<class Work, class Finish>
void WorkbenchSession::Run(Work work, Finish finish)
{
    if (!m_service || m_busy || m_stopping) return;
    m_busy = true;
    ++m_generation;
    if (m_queryControl) m_queryControl->cancelled.store(true);
    const auto control = m_control = std::make_shared<Scl::TaskControl>();
    auto* service = m_service;
    Notify();
    QMetaObject::invokeMethod(service, [this, service, control, work = std::move(work), finish = std::move(finish)]() mutable {
        auto value = work(*service, control.get());
        QMetaObject::invokeMethod(this, [this, finish = std::move(finish), value = std::move(value)]() mutable {
            m_control.reset();
            m_busy = false;
            finish(std::move(value));
            Notify();
            Refresh();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void WorkbenchSession::OpenScl(const QString& path)
{
    if (!canConfigure() || path.isEmpty()) return;
    m_openScene.reset();
    m_loading = true;
    m_checked = false;
    m_message = QStringLiteral("loading-scl");
    m_scl.Open(path);
}

void WorkbenchSession::OpenScene(const QString& path)
{
    if (!canConfigure() || path.isEmpty()) return;
    m_message = QStringLiteral("reading-scene");
    Run([path](MmsService&, Scl::TaskControl* control) { return ReadScenario(path, control); },
        [this](ReadSceneResult read) {
            if (m_stopping || !read.scenario) { m_message = read.error; return; }
            const auto source = QFileInfo(read.scenario->sourceFile).isRelative()
                ? QFileInfo(read.revision->path).absoluteDir().filePath(read.scenario->sourceFile) : read.scenario->sourceFile;
            m_openScene = std::move(read);
            m_checked = false;
            m_loading = true;
            m_message = QStringLiteral("loading-scene-source");
            m_scl.Open(source);
        });
}

void WorkbenchSession::Parsed()
{
    if (!m_loading) return;
    if (m_scl.state() == SclAnalysisService::State::Loading) { Notify(); return; }
    m_loading = false;
    if (m_scl.state() != SclAnalysisService::State::Ready) {
        m_openScene.reset();
        const auto& diagnostic = m_scl.failure().diagnostic;
        Error(m_scl.state() == SclAnalysisService::State::Cancelled ? QStringLiteral("cancelled") :
            diagnostic.detail + QStringLiteral(" · line %1:%2").arg(diagnostic.line).arg(diagnostic.column));
        return;
    }
    const auto snapshot = m_scl.snapshot();
    if (m_openScene) {
        auto read = std::exchange(m_openScene, {});
        const auto target = read->scenario->identity.target;
        CompileTarget(snapshot, target, std::move(read));
        return;
    }
    Run([snapshot](MmsService&, Scl::TaskControl* control) {
        try { return ListTargets(*snapshot, control); } catch (const Scl::TaskCancelled&) { return QVector<TargetChoice>{}; }
    }, [this, snapshot](QVector<TargetChoice> choices) {
        if (m_stopping || choices.isEmpty()) { m_message = QStringLiteral("no-target-or-cancelled"); return; }
        if (choices.size() > 1024) { m_message = QStringLiteral("target-list-budget"); return; }
        m_candidate = snapshot;
        m_targets = std::move(choices);
        m_diagnostics.clear();
        m_diagnosticSnapshot.reset();
        m_message = QStringLiteral("select-target");
    });
}

void WorkbenchSession::ChooseTarget(int index)
{
    if (!canConfigure() || !m_candidate || index < 0 || index >= m_targets.size()) return;
    if (m_targets[index].state != Scl::LinkState::Resolved || m_targets[index].target.serverPath.isEmpty()) {
        Error(QStringLiteral("server-unresolved-or-ambiguous")); return;
    }
    CompileTarget(m_candidate, m_targets[index].target, {});
}

void WorkbenchSession::CompileTarget(std::shared_ptr<const SclSnapshot> snapshot, Target target, std::optional<ReadSceneResult> saved)
{
    m_message = QStringLiteral("compiling-model");
    Run([snapshot, target, saved = std::move(saved)](MmsService& service, Scl::TaskControl* control) {
        Loaded out;
        out.compiled = Compile(snapshot, target, control);
        if (out.compiled.status != CompileResult::Status::Ready || !out.compiled.model) {
            out.error = out.compiled.reason.isEmpty() ? QStringLiteral("compile-rejected") : out.compiled.reason;
            return out;
        }
        if (saved) { out.scene = *saved->scenario; out.scene.sourceFile = snapshot->path; out.token = saved->revision; }
        else {
            out.scene.identity = out.compiled.model->identity;
            out.scene.sourceFile = snapshot->path;
            out.scene.name = target.ied + '/' + target.accessPoint;
        }
        out.error = service.Load(out.compiled.model, out.scene, control);
        out.status = service.Status();
        return out;
    }, [this](Loaded loaded) {
        if (loaded.compiled.model) { m_diagnostics = loaded.compiled.model->diagnostics; m_diagnosticSnapshot = loaded.compiled.model->snapshot; }
        else { m_diagnostics.clear(); m_diagnosticSnapshot.reset(); }
        m_message = loaded.error;
        if (loaded.error.isEmpty()) {
            if (loaded.token) { m_candidate.reset(); m_targets.clear(); }
            PublishModel(std::move(loaded.compiled.model), std::move(loaded.scene), loaded.token, std::move(loaded.status));
            m_message = QStringLiteral("model-loaded-stopped");
        }
    });
}

void WorkbenchSession::PublishModel(std::shared_ptr<const Model> model, Scenario scene,
    std::optional<SceneRevision> token, MmsServiceStatus status)
{
    const bool changed = m_model != model;
    m_model = std::move(model);
    m_scene = std::move(scene);
    m_sceneRevision = std::move(token);
    m_status = std::move(status);
    m_checked = false;
    m_preflight = {};
    m_result = {};
    m_page = {};
    m_fixedCursor = 0;
    if (changed) {
        if (!m_watch.files().isEmpty()) m_watch.removePaths(m_watch.files());
        m_sourceChanged = !m_watch.addPath(m_model->snapshot->path);
        m_query = {};
        ++m_queryGeneration;
    } else if (!m_query.group.isEmpty() && !m_scene.groups.contains(m_query.group)) {
        m_query.group.clear(); m_query.cursor = 0; ++m_queryGeneration;
    }
}

void WorkbenchSession::UpdateScenario(Scenario scene)
{
    if (!canConfigure() || !m_model) return;
    const auto model = m_model;
    m_message = QStringLiteral("applying-scenario");
    Run([model, scene](MmsService& service, Scl::TaskControl* control) {
        const auto error = service.Load(model, scene, control);
        return std::make_pair(error, service.Status());
    }, [this, model, scene](auto result) {
        m_message = result.first;
        if (result.first.isEmpty()) {
            PublishModel(model, scene, m_sceneRevision, std::move(result.second));
            m_message = QStringLiteral("scenario-applied-stopped");
        }
    });
}

void WorkbenchSession::SaveScene(const QString& path, bool replace)
{
    if (!canConfigure() || !m_model || path.isEmpty()) return;
    const auto model = m_model;
    const auto scene = m_scene;
    const auto expected = replace ? m_sceneRevision : std::optional<SceneRevision>{};
    if (replace && !expected) { Error(QStringLiteral("scene-revision-required")); return; }
    m_message = QStringLiteral("saving-scenario");
    Run([path, model, scene, expected](MmsService&, Scl::TaskControl* control) {
        return SaveScenario(path, scene, *model, expected, control);
    }, [this](ReadSceneResult result) {
        if (result.revision) m_sceneRevision = result.revision;
        m_message = result.error.isEmpty() ? QStringLiteral("scenario-saved") : result.error;
    });
}

void WorkbenchSession::CheckStart()
{
    if (busy() || mmsRunning() || !m_model || m_sourceChanged) return;
    m_checked = false;
    m_message = QStringLiteral("checking-preflight");
    const auto model = m_model;
    Run([model](MmsService& service, Scl::TaskControl* control) {
        if (!SourceMatches(*model, control)) return MmsPreflight{control->cancelled.load() ? QStringLiteral("cancelled") : QStringLiteral("source-changed"), model->snapshot->path};
        return service.CheckStart();
    }, [this](MmsPreflight checked) {
        m_preflight = checked;
        if (checked.error == "source-changed") m_sourceChanged = true;
        m_checked = checked.error.isEmpty() && !m_stopping && !m_sourceChanged;
        m_message = checked.error.isEmpty() ? QStringLiteral("preflight-ready") : checked.error + ' ' + checked.key;
    });
}

void WorkbenchSession::Start()
{
    if (busy() || mmsRunning() || !m_checked || m_sourceChanged) return;
    m_checked = false;
    m_message = QStringLiteral("starting-mms");
    const auto model = m_model;
    Run([model](MmsService& service, Scl::TaskControl* control) {
        const bool matches = SourceMatches(*model, control);
        const auto error = control->cancelled.load() ? QStringLiteral("cancelled") : !matches ? QStringLiteral("source-changed") : service.Start();
        return std::make_pair(error, service.Status());
    }, [this](auto result) {
        if (result.first == "source-changed") m_sourceChanged = true;
        m_status = std::move(result.second);
        m_message = result.first.isEmpty() ? QStringLiteral("started") : result.first;
        m_fixedCursor = 0;
    });
}

void WorkbenchSession::CheckGoose(const QString& key, bool test, bool simulation)
{
    if (busy() || !m_model || m_sourceChanged) return;
    const auto model = m_model;
    Run([model, key, test, simulation](MmsService& service, Scl::TaskControl* control) {
        const auto matches = SourceMatches(*model, control);
        const auto error = control->cancelled.load() ? QStringLiteral("cancelled") :
            !matches ? QStringLiteral("source-changed") : service.CheckGoose(key, test, simulation);
        return std::make_pair(error, service.Status());
    }, [this](auto result) {
        if (result.first == "source-changed") m_sourceChanged = true;
        m_status = std::move(result.second);
        m_message = result.first;
    });
}

void WorkbenchSession::StartGoose(const QString& key, quint64 generation)
{
    if (busy() || !m_model || m_sourceChanged) return;
    const auto model = m_model;
    Run([model, key, generation](MmsService& service, Scl::TaskControl* control) {
        const auto matches = SourceMatches(*model, control);
        const auto error = control->cancelled.load() ? QStringLiteral("cancelled") :
            !matches ? QStringLiteral("source-changed") : service.StartGoose(key, generation);
        return std::make_pair(error, service.Status());
    }, [this](auto result) {
        if (result.first == "source-changed") m_sourceChanged = true;
        m_status = std::move(result.second);
        m_message = result.first;
    });
}

void WorkbenchSession::StopGoose(const QString& key, quint64 generation)
{
    if (busy()) return;
    Run([key, generation](MmsService& service, Scl::TaskControl*) {
        service.StopGoose(key, generation);
        return service.Status();
    }, [this](MmsServiceStatus status) {
        m_status = std::move(status);
        m_message.clear();
    });
}

void WorkbenchSession::CheckSv(const QString& key)
{
    SvCommand(key, 0, 0);
}

void WorkbenchSession::StartSv(const QString& key, quint64 generation)
{
    if (generation) SvCommand(key, generation, 0);
}

void WorkbenchSession::AdvanceSv(const QString& key, quint64 generation, int count)
{
    if (generation && count > 0) SvCommand(key, generation, count);
}

void WorkbenchSession::SvCommand(const QString& key, quint64 generation, int count)
{
    if (busy() || !m_model || m_sourceChanged) return;
    const auto model = m_model;
    Run([model, key, generation, count](MmsService& service, Scl::TaskControl* control) {
        QString error;
        if (count) error = service.AdvanceSv(key, generation, count, control);
        else if (!SourceMatches(*model, control))
            error = control->cancelled.load() ? QStringLiteral("cancelled") : QStringLiteral("source-changed");
        else if (!generation) error = service.CheckSv(key);
        else error = service.StartSv(key, generation);
        return std::make_pair(error, service.Status());
    }, [this](auto result) {
        if (result.first == "source-changed") m_sourceChanged = true;
        m_status = std::move(result.second);
        m_message = result.first;
    });
}

void WorkbenchSession::StopSv(const QString& key, quint64 generation)
{
    if (busy()) return;
    Run([key, generation](MmsService& service, Scl::TaskControl*) {
        service.StopSv(key, generation);
        return service.Status();
    }, [this](MmsServiceStatus status) {
        m_status = std::move(status);
        m_message.clear();
    });
}

void WorkbenchSession::StopMms()
{
    if (busy() || !mmsRunning()) return;
    Run([](MmsService& service, Scl::TaskControl*) {
        service.StopMms();
        return service.Status();
    }, [this](MmsServiceStatus status) {
        m_status = std::move(status);
        m_message = m_status.error;
    });
}

void WorkbenchSession::Cancel()
{
    if (m_exportControl) m_exportControl->cancelled.store(true);
    if (m_control) m_control->cancelled.store(true);
    if (m_loading) m_scl.Cancel();
    m_checked = false;
    if (running() || m_busy) Stop();
}

void WorkbenchSession::Stop()
{
    if (!m_service || m_stopping) return;
    const bool cancelling = busy() && !running();
    m_stopping = true;
    m_message = QStringLiteral("stopping-mms");
    m_checked = false;
    ++m_generation;
    if (m_control) m_control->cancelled.store(true);
    if (m_exportControl) m_exportControl->cancelled.store(true);
    if (m_queryControl) m_queryControl->cancelled.store(true);
    if (m_loading) m_scl.Cancel();
    Notify();
    auto* service = m_service;
    QMetaObject::invokeMethod(service, [this, service, cancelling] {
        service->Stop();
        auto status = service->Status();
        QMetaObject::invokeMethod(this, [this, status = std::move(status), cancelling]() mutable {
            m_status = std::move(status);
            m_stopping = false;
            m_message = m_status.error.isEmpty() ? (cancelling ? QStringLiteral("cancelled") : QStringLiteral("stopped")) : m_status.error;
            Notify(); Refresh();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void WorkbenchSession::Shutdown()
{
    if (!m_service) return;
    m_stopping = true;
    m_poll.stop();
    if (m_control) m_control->cancelled.store(true);
    if (m_exportControl) m_exportControl->cancelled.store(true);
    if (m_queryControl) m_queryControl->cancelled.store(true);
    m_scl.Close();
    auto* service = m_service;
    QMetaObject::invokeMethod(service, [service] { service->Stop(); }, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
    m_service = nullptr;
}

void WorkbenchSession::SetQuery(Query query)
{
    m_query = std::move(query);
    ++m_queryGeneration;
    if (m_queryControl) m_queryControl->cancelled.store(true);
    m_page = {};
    Notify(); Refresh();
}

void WorkbenchSession::SetVisible(bool visible)
{
    m_visible = visible;
    if (!visible && m_queryControl) m_queryControl->cancelled.store(true);
    Refresh();
}

void WorkbenchSession::Refresh()
{
    if (!m_service || !m_model || busy() || m_refreshPending || (!m_visible && !running())) return;
    m_refreshPending = true;
    const auto control = m_queryControl = std::make_shared<Scl::TaskControl>();
    const auto generation = m_generation;
    const auto queryGeneration = m_queryGeneration;
    const auto query = m_query;
    const bool visible = m_visible;
    auto* service = m_service;
    QMetaObject::invokeMethod(service, [this, service, control, generation, queryGeneration, query, visible] {
        auto page = visible ? service->QueryValues(query, control.get()) : Page{};
        auto status = service->Status();
        QMetaObject::invokeMethod(this, [this, generation, queryGeneration, visible, page = std::move(page), status = std::move(status)]() mutable {
            m_refreshPending = false;
            m_queryControl.reset();
            if (busy()) return;
            if (m_generation != generation || m_queryGeneration != queryGeneration || m_visible != visible) {
                // A newer request arrived while the previous page was in flight.
                Refresh();
                return;
            }
            m_status = std::move(status);
            if (visible && page.error != "cancelled") m_page = std::move(page);
            Notify();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void WorkbenchSession::Submit(RuntimeIdentity run, QVector<Edit> edits)
{
    if (busy() || !runtimeRunning()) return;
    Run([run, edits = std::move(edits)](MmsService& service, Scl::TaskControl*) { return service.Submit(run, edits); },
        [this](CommitResult result) { m_result = std::move(result); m_message = m_result.error.isEmpty() ? QStringLiteral("commit-result") : m_result.error; });
}

void WorkbenchSession::Generate(RuntimeIdentity run, const QString& key, quint64 revision)
{
    if (busy() || !runtimeRunning()) return;
    Run([run, key, revision](MmsService& service, Scl::TaskControl*) {
        return service.Generate(run, key, revision);
    }, [this](CommitResult result) {
        m_result = std::move(result);
        m_message = m_result.error.isEmpty() ? QStringLiteral("commit-result") : m_result.error;
    });
}

void WorkbenchSession::ApplyFixed(RuntimeIdentity run)
{
    if (busy() || !runtimeRunning()) return;
    const int cursor = m_fixedCursor;
    Run([run, cursor](MmsService& service, Scl::TaskControl*) { return service.ApplyFixed(run, cursor, 200); },
        [this](FixedResult result) {
            m_fixedCursor = result.exhausted ? 0 : result.next;
            m_result = std::move(result.commit);
            m_message = m_result.error.isEmpty() ? QStringLiteral("fixed-result") : m_result.error;
        });
}

void WorkbenchSession::ExportAudit(const QString& path)
{
    if (!m_model || path.isEmpty() || exporting()) return;
    const auto status = m_status;
    const auto identity = m_model->identity;
    const auto control = m_exportControl = std::make_shared<Scl::TaskControl>();
    m_message = QStringLiteral("exporting-audit");
    m_export.setFuture(QtConcurrent::run([path, status, identity, control] { return WriteAudit(path, status, identity, control.get()); }));
    Notify();
}

} // namespace iec61850sim::iedsim
