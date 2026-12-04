#pragma once

#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include "WorkbenchModule.hpp"
#include <array>

class QListWidget;
class QLabel;
class QAction;
class QStackedWidget;
class QToolButton;
class QDialog;

namespace ads
{
class CDockManager;
class CDockWidget;
}

namespace iec61850sim
{
class SclAnalysisService;
class SimulationService;
class MonitoringService;
class ObservationService;
class SclObservationBridge;
class ConnectionProfileStore;
class UiCommandRegistry;
class SettingsView;
class AppSettings;
class UiTaskJournal;
class SclWorkspace;
class MainWindow final : public QMainWindow
{
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void CreateMenus();
    void CreateToolBar();
    void CreateDockLayout();
    void CreateShell();
    void SelectModule(ModuleId);
    WorkbenchModule* EnsureModule(ModuleId);
    void RetranslateShell();
    void ShowCommands();
    void ShowTasks();
    void ShowDiagnostics();
    void RegisterCommands();
    void ApplyLayoutPreset(const QString&);
    void TrackServices();
    void RestoreDockLayout();
    void ResetDockLayout();
    void ShowSclHelp();
    void OpenSclFile();
    void UpdateSclStatus();
    void ShowWorkspace(bool analysis);
    void CreateServer();
    void CreateClient();
    void ShowDetail(const QString& identifier, const QString& title, const QString& type);

    ads::CDockManager* m_dockManager = nullptr;
    ads::CDockWidget* m_workspaceDock = nullptr;
    ads::CDockWidget* m_serverDock = nullptr;
    ads::CDockWidget* m_clientDock = nullptr;
    QListWidget* m_serverList = nullptr;
    QListWidget* m_clientList = nullptr;
    SclAnalysisService* m_sclService = nullptr;
    SimulationService* m_simulationService = nullptr;
    MonitoringService* m_monitoringService = nullptr;
    ObservationService* m_observationService = nullptr;
    SclObservationBridge* m_observationFileBridge = nullptr;
    ConnectionProfileStore* m_profiles = nullptr;
    UiCommandRegistry* m_commandsRegistry=nullptr;
    AppSettings* m_uiSettings=nullptr;
    UiTaskJournal* m_taskJournal=nullptr;
    ModuleId m_settingsReturn=ModuleId::Scl;
    QToolButton* m_returnMonitoring = nullptr;
    SclWorkspace* m_sclWorkspace = nullptr;
    QStackedWidget* m_workspacePages = nullptr;
    QStackedWidget* m_contextPages = nullptr;
    QLabel* m_moduleTitle = nullptr;
    QLabel* m_documentTitle = nullptr;
    QLabel* m_layoutNotice = nullptr;
    std::array<WorkbenchModule*,6> m_modules{};
    std::array<QToolButton*,6> m_moduleButtons{};
    std::array<QAction*,6> m_moduleActions{};
    ModuleId m_module = ModuleId::Scl;
    QPointer<QDialog> m_commands;
    QPointer<QDialog> m_tasks;
    QPointer<QDialog> m_diagnostics;
    QLabel* m_sclStatus = nullptr;
    QAction* m_reloadScl = nullptr;
    QAction* m_cancelScl = nullptr;
    QAction* m_closeScl = nullptr;
    QByteArray m_defaultDockLayout;
    QHash<QString, QPointer<ads::CDockWidget>> m_detailDocks;
    int m_serverCount = 0;
    int m_clientCount = 0;
};
} // namespace iec61850sim
