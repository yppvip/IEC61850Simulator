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
    auto* saveObservation=new QShortcut(QKeySequence::Save,this);connect(saveObservation,&QShortcut::activated,this,[this]{if(m_module==ModuleId::Observation)if(auto* view=findChild<ObservationView*>())view->SaveCurrent();});
    m_dockManager=new ads::CDockManager(content); m_dockManager->setObjectName("ApplicationDockManager"); column->addWidget(m_dockManager,1);
    m_workspacePages=new QStackedWidget; m_workspacePages->setObjectName("ModuleHost");
    m_workspaceDock=new ads::CDockWidget(m_dockManager,QStringLiteral("工作区"));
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
            UiLayoutStore::Backup("MainWindow",QStringLiteral("必要面板缺失")); m_dockManager->setProperty("LayoutFallback",QStringLiteral("必要面板缺失"));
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
    if(id!=ModuleId::Scl) EnsureModule(id);
    if(id!=ModuleId::Simulation&&id!=ModuleId::Observation)m_returnMonitoring->setProperty("ReturnPending",false);
    m_module=id; const int index=int(id);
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
    if(observation)connect(observation,&ObservationView::VisibilityChanged,m_observationFileBridge,&SclObservationBridge::SetEnabled);
    QWidget* center=reader?static_cast<QWidget*>(reader):simulation?static_cast<QWidget*>(simulation):monitoring?static_cast<QWidget*>(monitoring):observation;
    QWidget* navigation=reader?reader->Navigation():simulation?simulation->Navigation():monitoring?monitoring->Navigation():observation?observation->Navigation():nullptr;
    QWidget* inspector=reader?reader->Inspector():simulation?simulation->Inspector():monitoring?monitoring->Inspector():observation?observation->Inspector():nullptr;
    auto* module=new WorkbenchModule(ModuleRegistry()[index],m_workspacePages,center,navigation,inspector);
    if(simulation) {
        simulation->SetSclContext(m_sclService->snapshot(),m_sclService->sourceChanged());
        connect(m_sclService,&SclAnalysisService::Changed,simulation,[this,simulation]{simulation->SetSclContext(m_sclService->snapshot(),m_sclService->sourceChanged());});
        connect(simulation,&SimulationView::ContextChanged,module,[module,simulation]{module->SetContextSummary(simulation->Context());});
        module->SetContextSummary(simulation->Context());
        m_serverList=simulation->Navigation();m_serverDock=module->Docks()->findDockWidget(QStringLiteral("服务器"));
    }
    if(reader) {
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
        m_clientList=monitoring->Navigation();m_clientDock=module->Docks()->findDockWidget(QStringLiteral("客户端"));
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
    if(m_module==ModuleId::ModelRead)m_documentTitle->setText("DEMO · "+UiShellText("模型读取"));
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
void MainWindow::ShowCommands()
{
    if(m_commands) {m_commands->raise();m_commands->activateWindow();return;}
    auto* dialog=Panel(this,"CommandPalette",UiShellText("命令")); m_commands=dialog;
    auto* layout=static_cast<QVBoxLayout*>(dialog->layout());
    auto* input=new CommandQuery; input->setObjectName("CommandQuery"); input->setPlaceholderText(UiShellText("搜索界面命令")); layout->insertWidget(0,input);
    auto* list=new QListWidget(dialog); list->setObjectName("CommandList"); layout->insertWidget(1,list);
    input->list=list;
    auto* empty=new QLabel(UiShellText("没有匹配的界面命令"),dialog); empty->hide(); layout->insertWidget(2,empty);
    for(const auto& definition:ModuleRegistry()) {
        auto* item=new QListWidgetItem(UiIcon(definition.icon),UiShellText(definition.title),list); item->setData(Qt::UserRole,int(definition.id));
    }
    auto* open=new QListWidgetItem(UiShellText("打开 SCL 文件"),list); open->setData(Qt::UserRole,6);
    auto* reset=new QListWidgetItem(UiShellText("恢复当前模块默认布局"),list); reset->setData(Qt::UserRole,7);
    connect(input,&QLineEdit::textChanged,list,[list,empty](const QString& text){
        bool found=false;
        for(int row=0;row<list->count();++row) list->item(row)->setHidden(!list->item(row)->text().contains(text,Qt::CaseInsensitive));
        for(int row=0;row<list->count();++row) if(!list->item(row)->isHidden()){list->setCurrentRow(row);found=true;break;}
        empty->setVisible(!found);
    });
    const auto execute=[this,dialog,list] {
        auto* item=list->currentItem(); if(!item || item->isHidden()) return;
        const int command=item->data(Qt::UserRole).toInt(); dialog->accept();
        if(command<6) SelectModule(ModuleId(command)); else if(command==6) OpenSclFile(); else ResetDockLayout();
    };
    connect(input,&QLineEdit::returnPressed,dialog,execute);
    connect(list,&QListWidget::itemActivated,dialog,[execute](QListWidgetItem*){execute();});
    list->setCurrentRow(0); dialog->show(); input->setFocus();
}
void MainWindow::ShowTasks()
{
    if(m_tasks) {m_tasks->raise();m_tasks->activateWindow();return;}
    auto* dialog=Panel(this,"TaskCenter",UiShellText("任务")); m_tasks=dialog;
    auto* layout=static_cast<QVBoxLayout*>(dialog->layout());
    auto* status=new QLabel(dialog); status->setObjectName("TaskStatus"); status->setWordWrap(true); status->setTextFormat(Qt::PlainText); layout->insertWidget(0,status);
    auto* cancel=new QPushButton(UiShellText("取消 SCL 分析"),dialog); cancel->setObjectName("TaskCancelScl"); layout->insertWidget(1,cancel);
    auto* note=new QLabel(UiShellText("此处显示当前 SCL 分析状态。更多后台任务将在后续阶段接入。"),dialog); note->setWordWrap(true); layout->insertWidget(2,note);
    const auto refresh=[this,status,cancel]{status->setText(m_sclStatus->text());cancel->setEnabled(m_cancelScl->isEnabled());};
    connect(m_sclService,&SclAnalysisService::Changed,dialog,refresh);
    connect(cancel,&QPushButton::clicked,m_sclService,&SclAnalysisService::Cancel); refresh(); dialog->show();
}
void MainWindow::ShowDiagnostics()
{
    if(m_diagnostics) {m_diagnostics->raise();m_diagnostics->activateWindow();return;}
    auto* dialog=Panel(this,"DiagnosticsPanel",UiShellText("日志诊断")); m_diagnostics=dialog;
    auto* label=new QLabel(UiShellText("应用日志沿用现有本地日志文件。诊断浏览器尚未接入；当前没有抓包、RTT 或协议统计。"),dialog);
    label->setWordWrap(true); label->setTextFormat(Qt::PlainText); static_cast<QVBoxLayout*>(dialog->layout())->insertWidget(0,label); dialog->show();
}
}
