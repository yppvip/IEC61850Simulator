#include "UiText.hpp"
#include "UiTaskJournal.hpp"
#include "MainWindow.hpp"
#include "SclWorkspace.hpp"
#include "SclAnalysisService.hpp"
#include "UiIcons.hpp"
#include "WorkbenchModule.hpp"
#include "ModelReadView.hpp"
#include "SimulationView.hpp"
#include "MonitoringView.hpp"
#include "ObservationView.hpp"
#include "SclObservationCatalogue.hpp"
#include <QShortcut>
#include "ResponsiveDockController.hpp"
#include "UiLayoutStore.hpp"
#include "AppSettings.hpp"
#include "SettingsView.hpp"
#include "UiCommandRegistry.hpp"
#include <DockManager.h>
#include <DockWidget.h>
#include <DockAreaWidget.h>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QKeyEvent>
#include <QListWidget>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QSet>
#include <QToolButton>
#include <QVBoxLayout>
namespace iec61850sim {
void MainWindow::CreateDockLayout()
{
    CreateShell();
    m_sclWorkspace = new SclWorkspace(m_workspacePages);
    connect(m_sclWorkspace,&SclWorkspace::OpenUnitCopy,m_sclService,&SclAnalysisService::Open);
    m_workspacePages->addWidget(m_sclWorkspace);
    m_contextPages->addWidget(m_sclWorkspace->TakeContextBar());
    for(const auto& definition:ModuleRegistry()) {
        if(definition.id==ModuleId::Scl) continue;
        const int index=int(definition.id);
        m_workspacePages->addWidget(new QWidget);
        auto* context=new QLabel(UiShellText("尚无活动对象 · 范围不适用"));
        context->setObjectName(QString::fromLatin1(definition.key)+"Context"); context->setTextFormat(Qt::PlainText);
        context->setWordWrap(true);context->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        m_contextPages->addWidget(context);
    }
}
void MainWindow::CreateShell()
{
    auto* root=new QWidget(this); root->setObjectName("WorkbenchShell"); setCentralWidget(root);
    auto* row=new QHBoxLayout(root); row->setContentsMargins(0,0,0,0); row->setSpacing(0);
    auto* rail=new QWidget(root); rail->setObjectName("ModuleRail"); rail->setFixedWidth(48);
    auto* railLayout=new QVBoxLayout(rail); railLayout->setContentsMargins(3,6,3,6); railLayout->setSpacing(4);
    for(const auto& definition:ModuleRegistry()) {
        auto* button=new QToolButton(rail); button->setObjectName("Rail"+QString::fromLatin1(definition.key));
        button->setIcon(UiIcon(definition.icon)); button->setIconSize({20,20}); button->setFixedSize(42,40);
        button->setCheckable(true); button->setAutoExclusive(true); button->setFocusPolicy(Qt::StrongFocus);
        button->setToolTip(UiShellText(definition.title)); button->setAccessibleName(UiShellText(definition.title));
        connect(button,&QToolButton::clicked,this,[this,id=definition.id]{SelectModule(id);});
        m_moduleButtons[int(definition.id)]=button; railLayout->addWidget(button);
    }
    railLayout->addStretch();
    for(const auto& entry:{QPair<const char*,const char*>{"日志诊断","module-diagnostics"},{"帮助","module-help"}}) {
        auto* button=new QToolButton(rail); button->setFixedSize(42,40); button->setIcon(UiIcon(entry.second)); button->setIconSize({20,20});
        const bool help=QString::fromUtf8(entry.first)==QStringLiteral("帮助");
        button->setObjectName(help ? "RailHelp" : "RailDiagnostics");
        button->setToolTip(UiShellText(entry.first)); button->setAccessibleName(UiShellText(entry.first));
        if(help) connect(button,&QToolButton::clicked,this,&MainWindow::ShowSclHelp);
        else connect(button,&QToolButton::clicked,this,&MainWindow::ShowDiagnostics);
        railLayout->addWidget(button);
    }
    row->addWidget(rail);
    auto* content=new QWidget(root); auto* column=new QVBoxLayout(content); column->setContentsMargins(0,0,0,0); column->setSpacing(0); row->addWidget(content,1);
    auto* title=new QWidget(content); title->setObjectName("ModuleTitleBand"); title->setMinimumHeight(32);
    auto* titleRow=new QHBoxLayout(title); titleRow->setContentsMargins(10,2,10,2);
    m_moduleTitle=new QLabel(title); m_moduleTitle->setObjectName("CurrentModuleTitle"); titleRow->addWidget(m_moduleTitle);
    m_documentTitle=new QLabel(title); m_documentTitle->setObjectName("CurrentDocumentTitle"); m_documentTitle->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    m_documentTitle->setTextFormat(Qt::PlainText); titleRow->addWidget(m_documentTitle,1);
    m_layoutNotice=new QLabel(title); m_layoutNotice->setObjectName("LayoutFallbackNotice"); m_layoutNotice->hide(); titleRow->addWidget(m_layoutNotice);
    column->addWidget(title);
    auto* context=new QWidget(content); context->setObjectName("ModuleContextBar"); context->setMinimumHeight(40);
    auto* contextRow=new QHBoxLayout(context); contextRow->setContentsMargins(6,2,6,2); contextRow->setSpacing(4);
    m_contextPages=new QStackedWidget(context); m_contextPages->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); contextRow->addWidget(m_contextPages,1);
    const auto action=[this,context,contextRow](const char* name,const char* text,auto callback) {
        auto* button=new QToolButton(context); button->setObjectName(name); button->setText(UiShellText(text));
        button->setAccessibleName(UiShellText(text)); connect(button,&QToolButton::clicked,this,callback); contextRow->addWidget(button);
    };
    action("ModuleNavigation","导航",[this]{if(m_module==ModuleId::Scl) m_sclWorkspace->OpenNavigation(); else m_modules[int(m_module)]->OpenNavigation();});
    action("ModuleInspector","详情",[this]{if(m_module==ModuleId::Scl) m_sclWorkspace->ToggleInspector(); else m_modules[int(m_module)]->ToggleInspector();});
    action("ReturnToMonitoring","返回数据监控",[this]{m_returnMonitoring->setProperty("ReturnPending",false);SelectModule(ModuleId::Monitoring);});
    m_returnMonitoring=context->findChild<QToolButton*>("ReturnToMonitoring");m_returnMonitoring->hide();
    action("ModuleTasks","任务",[this]{ShowTasks();}); action("ModuleCommands","命令",[this]{ShowCommands();});
    column->addWidget(context);
    auto* saveObservation=new QShortcut(QKeySequence::Save,this);saveObservation->setObjectName("SaveObservationShortcut");connect(saveObservation,&QShortcut::activated,this,[this]{if(m_module==ModuleId::Observation)if(auto* view=findChild<ObservationView*>())view->SaveCurrent();});
    m_dockManager=new ads::CDockManager(content); m_dockManager->setObjectName("ApplicationDockManager"); column->addWidget(m_dockManager,1);
    m_workspacePages=new QStackedWidget; m_workspacePages->setObjectName("ModuleHost");
    m_workspaceDock=new ads::CDockWidget(m_dockManager,UiText("工作区"));
    m_workspaceDock->setObjectName("ApplicationWorkspaceDock"); m_workspaceDock->setWidget(m_workspacePages,ads::CDockWidget::ForceNoScrollArea);
    m_dockManager->setCentralWidget(m_workspaceDock);
    m_workspaceDock->setFeature(ads::CDockWidget::DockWidgetMovable,false);
    m_workspaceDock->setFeature(ads::CDockWidget::DockWidgetFloatable,false);
}
void MainWindow::RestoreDockLayout()
{
    if(!UiLayoutStore::Restore(m_dockManager,"MainWindow",2,"DockLayout","DockLayoutVersion","DockLayoutSha256")
        || !m_workspaceDock->dockAreaWidget() || m_workspaceDock->isClosed()) {
        if(m_dockManager->property("LayoutFallback").toString().isEmpty()) {
            UiLayoutStore::Backup("MainWindow",UiText("必要面板缺失")); m_dockManager->setProperty("LayoutFallback",UiText("必要面板缺失"));
        }
        m_dockManager->restoreState(m_defaultDockLayout,2);
    }
}
void MainWindow::ResetDockLayout()
{
    if(m_module==ModuleId::Scl) m_sclWorkspace->ResetModuleLayout();
    else m_modules[int(m_module)]->ResetLayout();
    statusBar()->showMessage(UiShellText("已恢复当前模块默认布局"),5000);
}
void MainWindow::SelectModule(ModuleId id)
{
    if(m_module==ModuleId::Settings&&id!=m_module)if(auto* settings=findChild<SettingsView*>())if(!settings->CanLeave())return;
    if(id==ModuleId::Settings&&m_module!=id)m_settingsReturn=m_module;
    if(id!=ModuleId::Scl) EnsureModule(id);
    if(id!=ModuleId::Simulation&&id!=ModuleId::Observation)m_returnMonitoring->setProperty("ReturnPending",false);
    m_module=id; const int index=int(id);if(auto* shortcut=findChild<QShortcut*>("SaveObservationShortcut"))shortcut->setEnabled(id==ModuleId::Observation);if(auto* find=findChild<QAction*>("FindCurrent"))find->setEnabled(id==ModuleId::Scl||id==ModuleId::Simulation||id==ModuleId::Monitoring||id==ModuleId::Observation);if(auto* details=findChild<QAction*>("ToggleModuleInspector"))details->setEnabled(id!=ModuleId::Settings);
    m_workspacePages->setCurrentIndex(index); m_contextPages->setCurrentIndex(index);
    m_moduleButtons[index]->setChecked(true); RetranslateShell();
    m_returnMonitoring->setVisible((id==ModuleId::Simulation||id==ModuleId::Observation)&&m_returnMonitoring->property("ReturnPending").toBool());
}
WorkbenchModule* MainWindow::EnsureModule(ModuleId id)
{
    const int index=int(id);
    if(m_modules[index]) return m_modules[index];
    auto* reader=id==ModuleId::ModelRead ? new ModelReadView(nullptr,m_profiles) : nullptr;
    auto* simulation=id==ModuleId::Simulation ? new SimulationView(m_simulationService) : nullptr;
    auto* monitoring=id==ModuleId::Monitoring ? new MonitoringView(m_monitoringService,m_profiles) : nullptr;
    auto* observation=id==ModuleId::Observation ? new ObservationView(m_observationService,m_profiles) : nullptr;
    auto* settings=id==ModuleId::Settings ? new SettingsView(m_uiSettings,m_commandsRegistry) : nullptr;
    if(observation)connect(observation,&ObservationView::VisibilityChanged,m_observationFileBridge,&SclObservationBridge::SetEnabled);
    QWidget* center=reader?static_cast<QWidget*>(reader):simulation?static_cast<QWidget*>(simulation):monitoring?static_cast<QWidget*>(monitoring):observation?static_cast<QWidget*>(observation):settings;
    QWidget* navigation=reader?reader->Navigation():simulation?simulation->Navigation():monitoring?monitoring->Navigation():observation?observation->Navigation():nullptr;
    QWidget* inspector=reader?reader->Inspector():simulation?simulation->Inspector():monitoring?monitoring->Inspector():observation?observation->Inspector():nullptr;
    auto* module=new WorkbenchModule(ModuleRegistry()[index],m_workspacePages,center,navigation,inspector);
    if(reader){connect(reader->Service(),&ModelReadService::Changed,this,[this,reader]{const auto s=reader->Service()->Current();if(!s)return;const auto key="Task_"+s->id.toString();auto* owner=reader->Service()->findChild<QObject*>(key,Qt::FindDirectChildrenOnly);if(!owner){owner=new QObject(reader->Service());owner->setObjectName(key);}int done=0;for(const auto& step:s->steps)done+=step.state=="done";ReportUiTask(owner,"DEMO model read",ModelReadService::StateKey(s->state),reader->Service()->Active()?std::function<void()>([reader]{reader->Service()->Cancel();}):std::function<void()>(),s->steps.isEmpty()?-1:done*100/s->steps.size());QSet<QString> alive{key};for(const auto& previous:reader->Service()->History())alive.insert("Task_"+previous->id.toString());for(auto* item:reader->Service()->findChildren<QObject*>(Qt::FindDirectChildrenOnly))if(item->objectName().startsWith("Task_")&&!alive.contains(item->objectName()))delete item;});}
    if(settings)connect(settings,&SettingsView::LayoutPreset,this,&MainWindow::ApplyLayoutPreset);
    if(simulation) {
        simulation->SetSclContext(m_sclService->snapshot(),m_sclService->sourceChanged());
        connect(m_sclService,&SclAnalysisService::Changed,simulation,[this,simulation]{simulation->SetSclContext(m_sclService->snapshot(),m_sclService->sourceChanged());});
        connect(simulation,&SimulationView::ContextChanged,module,[module,simulation]{module->SetContextSummary(simulation->Context());});
        module->SetContextSummary(simulation->Context());
        m_serverList=simulation->Navigation();m_serverDock=module->Docks()->findDockWidget(UiText("服务器"));
    }
    if(reader) {
        const auto syncReader = [this, reader] {
            const auto snapshot = m_sclService->snapshot();
            reader->SetSclContext(snapshot, snapshot && (m_sclService->sourceChanged()
                || m_sclService->state() == SclAnalysisService::State::Loading));
        };
        syncReader();
        connect(m_sclService, &SclAnalysisService::Changed, reader, syncReader);
        connect(reader,&ModelReadView::OpenScl,this,&MainWindow::OpenSclFile);
        connect(reader,&ModelReadView::ContextChanged,module,[module,reader]{module->SetContextSummary(reader->Context());});
        module->SetContextSummary(reader->Context());
    }
    auto* placeholder=m_workspacePages->widget(index);
    m_workspacePages->removeWidget(placeholder); delete placeholder;
    m_workspacePages->insertWidget(index,module); m_modules[index]=module;
    connect(module,&WorkbenchModule::OpenScl,this,&MainWindow::OpenSclFile);
    connect(module,&WorkbenchModule::ContextChanged,this,&MainWindow::RetranslateShell);
    connect(module,&WorkbenchModule::Appearance,this,[this]{findChild<QAction*>("ShowUiFoundations")->trigger();});
    if(observation){connect(observation,&ObservationView::ContextChanged,module,[module,observation]{module->SetContextSummary(observation->Context());});connect(observation,&ObservationView::RequestInspector,module,&WorkbenchModule::OpenInspector);module->SetContextSummary(observation->Context());}
    if(monitoring) {
        monitoring->SetObservationService(m_observationService);
        m_clientList=monitoring->Navigation();m_clientDock=module->Docks()->findDockWidget(UiText("客户端"));
        module->SetContextSummary(monitoring->Context());
        connect(monitoring,&MonitoringView::ContextChanged,module,[module,monitoring]{module->SetContextSummary(monitoring->Context());});
        connect(monitoring,&MonitoringView::RequestInspector,module,&WorkbenchModule::OpenInspector);
        connect(monitoring,&MonitoringView::OpenSimulation,this,[this]{m_returnMonitoring->setProperty("ReturnPending",true);SelectModule(ModuleId::Simulation);});
        connect(monitoring,&MonitoringView::OpenObservation,this,[this](const QUuid& card){m_returnMonitoring->setProperty("ReturnPending",true);SelectModule(ModuleId::Observation);if(auto* view=findChild<ObservationView*>())view->RevealCard(card);});
    }
    if(module->Docks() && !module->Docks()->property("LayoutFallback").toString().isEmpty()) {
        m_layoutNotice->setText(UiShellText("布局已恢复默认，原设置已备份"));
        m_layoutNotice->setToolTip(m_layoutNotice->toolTip()+'\n'+module->Docks()->objectName()); m_layoutNotice->show();
    }
    return module;
}
void MainWindow::RetranslateShell()
{
    const auto message=statusBar()->currentMessage();const auto translated=UiHuman(message);if(message!=translated)statusBar()->showMessage(translated);
    for(const auto& definition:ModuleRegistry()) {
        const int index=int(definition.id); auto* button=m_moduleButtons[index];
        button->setIcon(UiIcon(definition.icon)); button->setToolTip(UiShellText(definition.title)); button->setAccessibleName(UiShellText(definition.title));
        m_moduleActions[index]->setText(UiShellText(definition.title));
        if(auto* label=qobject_cast<QLabel*>(m_contextPages->widget(index))) label->setText(m_modules[index] ? m_modules[index]->ContextSummary() : UiShellText("尚无活动对象 · 范围不适用"));
    }
    m_moduleTitle->setText(UiShellText(ModuleRegistry()[int(m_module)].title));
    for(const auto& entry:{QPair<const char*,const char*>{"ModuleNavigation","导航"},{"ModuleInspector","详情"},{"ModuleTasks","任务"},{"ModuleCommands","命令"},
        {"ReturnToMonitoring","返回数据监控"},{"RailHelp","帮助"},{"RailDiagnostics","日志诊断"}}) {
        auto* button=findChild<QToolButton*>(entry.first); if(!button) continue;
        button->setToolTip(UiShellText(entry.second)); button->setAccessibleName(UiShellText(entry.second));
        if(!QString::fromLatin1(entry.first).startsWith("Rail")) button->setText(UiShellText(entry.second));
    }
    const bool applicable=m_module!=ModuleId::Settings;
    findChild<QToolButton*>("ModuleInspector")->setEnabled(applicable);
    findChild<QToolButton*>("ModuleNavigation")->setEnabled(applicable);
    const auto snapshot=m_sclService->snapshot();
    m_documentTitle->setText(m_module==ModuleId::Scl ? (snapshot ? QFileInfo(snapshot->path).fileName() : UiShellText("未打开文件 · 离线查阅"))
        : UiShellText(m_module==ModuleId::Settings ? "本地界面设置" : "功能待接入 · 无在线数据"));
    if(m_module==ModuleId::Scl && snapshot) m_documentTitle->setText(m_documentTitle->text()+" · FILE"
        +(m_sclService->sourceChanged() ? " · "+UiShellText("源文件已变化") : QString()));
    if (m_module == ModuleId::ModelRead) {
        const auto* module = m_modules[int(m_module)];
        const auto* reader = module ? module->findChild<ModelReadView*>() : nullptr;
        const auto mode = reader && reader->ShowingConnection() ? UiShellText("实验网只读") : QStringLiteral("DEMO");
        m_documentTitle->setText(mode + " · " + UiShellText("模型读取"));
    }
    if(m_module==ModuleId::Monitoring)m_documentTitle->setText("DEMO · MON · "+UiShellText("数据监控"));
    if(m_module==ModuleId::Observation)m_documentTitle->setText("FILE / DEMO · "+UiShellText("观测台"));
    if(m_module==ModuleId::Simulation)m_documentTitle->setText("DEMO · SIM · "+UiShellText("IED 仿真"));
    if(m_layoutNotice->isVisible()) m_layoutNotice->setText(UiShellText("布局已恢复默认，原设置已备份"));
    m_documentTitle->setToolTip(snapshot && m_module==ModuleId::Scl ? snapshot->path : m_documentTitle->text());
}
namespace {
class CommandQuery final : public QLineEdit {
public:
    QListWidget* list=nullptr;
protected:
    void keyPressEvent(QKeyEvent* event) override {
        if(list && (event->key()==Qt::Key_Down || event->key()==Qt::Key_Up)) {
            const int direction=event->key()==Qt::Key_Down ? 1 : -1;
            for(int row=list->currentRow()+direction;row>=0 && row<list->count();row+=direction)
                if(!list->item(row)->isHidden()) {list->setCurrentRow(row); break;}
            event->accept(); return;
        }
        QLineEdit::keyPressEvent(event);
    }
};
QDialog* Panel(QWidget* parent,const char* name,const QString& title)
{
    auto* dialog=new QDialog(parent); dialog->setObjectName(name); dialog->setWindowTitle(title);
    dialog->setAttribute(Qt::WA_DeleteOnClose); dialog->resize(560,400); dialog->setMinimumSize(0,0);
    auto* layout=new QVBoxLayout(dialog);
    auto* close=new QPushButton(UiShellText("关闭"),dialog); close->setObjectName("ClosePanel");
    QObject::connect(close,&QPushButton::clicked,dialog,&QDialog::close); layout->addWidget(close,0,Qt::AlignRight);
    const QPointer<QWidget> focus=QApplication::focusWidget();
    QObject::connect(dialog,&QDialog::finished,parent,[focus]{if(focus && focus->isVisible()) focus->setFocus(Qt::ShortcutFocusReason);});
    return dialog;
}
}
}

namespace iec61850sim {
void MainWindow::RegisterCommands(){
    const QList<QPair<QString,QString>> actions={{"open","OpenScl"},{"close","CloseScl"},{"reload","ReloadScl"},{"cancel-analysis","CancelScl"},{"commands","ShowCommands"},{"tasks","ShowTasks"},{"diagnostics","ShowDiagnostics"},{"reset-layout","ResetDockLayout"},{"help","SclHelp"},{"create-simulation","CreateSimulation"},{"create-monitoring","CreateMonitoring"}};
    for(const auto& pair:actions)if(auto* action=findChild<QAction*>(pair.second))m_commandsRegistry->Register(pair.first,action);
    for(const auto& definition:ModuleRegistry())m_commandsRegistry->Register("module-"+QString::fromLatin1(definition.key),m_moduleActions[int(definition.id)],UiShellText(definition.title));
    const QList<QPair<QString,QString>> shortcuts={{"save-scene","SaveObservationShortcut"},{"scl-back","SclBackShortcut"},{"scl-forward","SclForwardShortcut"}};
    for(const auto& pair:shortcuts)if(auto* shortcut=findChild<QShortcut*>(pair.second))m_commandsRegistry->Register(pair.first,shortcut,pair.first);
    auto* legacyFind=findChild<QShortcut*>("SclFindShortcut");if(legacyFind)legacyFind->setKey({});
    auto* find=new QAction(UiText("搜索"),this);find->setObjectName("FindCurrent");find->setShortcut(QKeySequence("Ctrl+F"));addAction(find);connect(find,&QAction::triggered,this,[this,legacyFind]{if(m_module==ModuleId::Scl){if(legacyFind)emit legacyFind->activated();return;}const auto name=m_module==ModuleId::Observation?"ObsSearch":m_module==ModuleId::Monitoring?"MonFilter":m_module==ModuleId::Simulation?"SimFilter":"";if(auto* input=findChild<QLineEdit*>(name)){input->setFocus();input->selectAll();}});m_commandsRegistry->Register("find",find);
    auto* projectFind=new QAction(UiText("全工程搜索"),this);projectFind->setObjectName("FindProject");projectFind->setShortcut(QKeySequence("Ctrl+Shift+F"));addAction(projectFind);connect(projectFind,&QAction::triggered,this,[this,legacyFind]{SelectModule(ModuleId::Scl);if(m_module==ModuleId::Scl&&legacyFind)emit legacyFind->activated();});m_commandsRegistry->Register("find-project",projectFind);
    auto* details=new QAction(UiShellText("详情"),this);details->setObjectName("ToggleModuleInspector");details->setShortcut(QKeySequence("Ctrl+D"));addAction(details);connect(details,&QAction::triggered,this,[this]{if(m_module==ModuleId::Scl)m_sclWorkspace->ToggleInspector();else if(auto* module=m_modules[int(m_module)])module->ToggleInspector();});m_commandsRegistry->Register("inspector",details);m_commandsRegistry->FinishRegistration();
}
void MainWindow::ApplyLayoutPreset(const QString& preset){
    const auto target=m_settingsReturn;SelectModule(target);if(m_module!=target)return;ResetDockLayout();
    ads::CDockManager* docks=target==ModuleId::Scl?m_sclWorkspace->findChild<ads::CDockManager*>():m_modules[int(target)]->Docks();
    if(docks){auto list=docks->dockWidgetsMap();ads::CDockWidget *nav=nullptr,*center=nullptr,*inspector=nullptr;for(auto* dock:list){const auto key=dock->objectName();if(key.contains("Navigation")||key=="SclTreeDock"||key=="服务器"||key=="客户端")nav=dock;if(key.contains("Center")||key=="SclTableDock")center=dock;if(key.contains("Inspector")||key=="SclInspectorDock")inspector=dock;}if(nav&&center&&inspector){const int n=preset=="analysis"?320:preset=="demo"?220:280;const int i=preset=="debug"?480:preset=="demo"?280:360;ResponsiveDockController::DefaultColumns(nav,center,inspector,n,800,i);}}
    statusBar()->showMessage(UiShellText("已恢复当前模块默认布局")+" / "+preset,5000);
}
}
