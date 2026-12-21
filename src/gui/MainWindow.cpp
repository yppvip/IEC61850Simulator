#include <QFile>
#include <QTextBrowser>
#include <QScrollBar>
#include <QPushButton>
#include <QEvent>
#include "UiText.hpp"
#include "MainWindow.hpp"
#include "SclAnalysisService.hpp"
#include "SimulationService.hpp"
#include "SimulationView.hpp"
#include "MonitoringView.hpp"
#include "ObservationView.hpp"
#include "SettingsView.hpp"
#include "UiCommandRegistry.hpp"
#include "UiTaskJournal.hpp"
#include "SclObservationCatalogue.hpp"
#include "SclWorkspace.hpp"
#include "AppSettings.hpp"
#include "ThemeManager.hpp"
#include "UiComponentGallery.hpp"
#include "UiIcons.hpp"
#include "UiLayoutStore.hpp"
#include "ResponsiveDockController.hpp"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDialog>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QIcon>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QKeySequence>
#include <QLoggingCategory>
#include <QSettings>
#include <QStatusBar>
#include <QStackedWidget>
#include <QToolBar>

#include <DockManager.h>
#include <DockWidget.h>

namespace
{
Q_LOGGING_CATEGORY(UiLog, "iec61850sim.ui")
constexpr int DockLayoutVersion = 2;
constexpr auto DockLayoutKey = "MainWindow/DockLayout";
constexpr auto DockVersionKey = "MainWindow/DockLayoutVersion";
constexpr auto DockDigestKey = "MainWindow/DockLayoutSha256";

QSettings LayoutSettings()
{
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope,
        QStringLiteral("IEC61850Simulator"), QStringLiteral("IEC61850Simulator"));
}

QByteArray LayoutDigest(const QByteArray& layout)
{
    return QCryptographicHash::hash(layout, QCryptographicHash::Sha256);
}

} // namespace

namespace iec61850sim
{
MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("IEC61850Simulator"));
    setWindowIcon(UiIcon("app"));
    resize(1280, 800);
    m_uiSettings=qApp->findChild<AppSettings*>();if(!m_uiSettings)m_uiSettings=new AppSettings(this);
    m_taskJournal=new UiTaskJournal(this);

    m_profiles = new ConnectionProfileStore(this);
    m_monitoringService = new MonitoringService(this);
    m_sclService = new SclAnalysisService(this);
    m_simulationService = new SimulationService(this);
    m_observationService = new ObservationService(m_simulationService,m_monitoringService,this);
    m_observationFileBridge=new SclObservationBridge(m_sclService,m_observationService,m_observationService);
    CreateMenus();
    m_commandsRegistry=new UiCommandRegistry(this);
    const auto appearanceTitle=[] {return QCoreApplication::translate("iec61850sim::UiShell","基础组件与外观");};
    auto* appearance=menuBar()->addAction(appearanceTitle());
    appearance->setObjectName("ShowUiFoundations");
    if(auto* theme=qApp->findChild<ThemeManager*>())
        connect(theme,&ThemeManager::Changed,this,[this,appearance,appearanceTitle]{setWindowIcon(UiIcon("app"));appearance->setText(appearanceTitle());});
    connect(appearance,&QAction::triggered,this,[this,appearanceTitle]{
        auto* dialog=new QDialog(this);dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(appearanceTitle());dialog->resize(1100,850);
        if(auto* theme=qApp->findChild<ThemeManager*>())
            connect(theme,&ThemeManager::Changed,dialog,[dialog,appearanceTitle]{dialog->setWindowTitle(appearanceTitle());});
        auto* settings=qApp->findChild<AppSettings*>();
        if(!settings) settings=new AppSettings(dialog);
        auto* layout=new QVBoxLayout(dialog);auto* scroll=new QScrollArea(dialog);scroll->setWidgetResizable(true);
        scroll->setWidget(new UiComponentGallery(*settings,scroll));layout->addWidget(scroll);dialog->show();
    });
    CreateToolBar();
    CreateDockLayout();
    RegisterCommands();
    TrackServices();
    m_defaultDockLayout = m_dockManager->saveState(DockLayoutVersion);
    RestoreDockLayout();
    auto settings = LayoutSettings();
    const auto last=settings.value("MainWindow/LastModule","Scl").toString();
    for(const auto& definition:ModuleRegistry()) if(last==definition.key) m_module=definition.id;
    SelectModule(m_module);
    QStringList fallbacks;
    for(auto* manager:findChildren<ads::CDockManager*>())
        if(!manager->property("LayoutFallback").toString().isEmpty()) fallbacks.append(manager->objectName());
    if(!fallbacks.isEmpty()) {
        m_layoutNotice->setText(UiShellText("布局已恢复默认，原设置已备份"));
        m_layoutNotice->setToolTip(fallbacks.join(", ")); m_layoutNotice->show();
    }
    if(auto* theme=qApp->findChild<ThemeManager*>()) connect(theme,&ThemeManager::Changed,this,&MainWindow::RetranslateShell);
    m_sclStatus = new QLabel(statusBar());
    m_sclStatus->setObjectName(QStringLiteral("SclStatus"));
    m_sclStatus->setTextFormat(Qt::PlainText);
    m_sclStatus->setFixedWidth(qMin(width() / 2, 640));
    statusBar()->addPermanentWidget(m_sclStatus);
    connect(m_sclService, &SclAnalysisService::Changed, this, &MainWindow::UpdateSclStatus);
    UpdateSclStatus();
    statusBar()->showMessage(UiText("就绪"));
}

MainWindow::~MainWindow()
{
    if(auto* simulation=findChild<SimulationView*>())simulation->ShutdownExperiment();
    // MDI focus changes during Dock teardown must not retranslate modules
    // whose derived members have already been destroyed.
    for(auto* module:m_modules)if(module)disconnect(module,nullptr,this,nullptr);
    m_modules.fill(nullptr);
    // Dock destruction callbacks use m_detailDocks. Destroy the manager while
    // derived-class members are still alive, before QObject deletes children.
    delete m_dockManager;
    delete m_observationService;
}

void MainWindow::CreateMenus()
{
    QMenu* fileMenu = menuBar()->addMenu(UiText("文件"));
    QAction* openAction = fileMenu->addAction(UiText("打开文件"));
    openAction->setObjectName("OpenScl");
    openAction->setShortcut(QKeySequence::Open);
    connect(openAction, &QAction::triggered, this, &MainWindow::OpenSclFile);
    m_reloadScl = fileMenu->addAction(UiText("重新加载 SCL"));
    m_reloadScl->setObjectName(QStringLiteral("ReloadScl"));
    connect(m_reloadScl, &QAction::triggered, m_sclService, &SclAnalysisService::Reload);
    m_cancelScl = fileMenu->addAction(UiText("取消 SCL 分析"));
    m_cancelScl->setObjectName(QStringLiteral("CancelScl"));
    connect(m_cancelScl, &QAction::triggered, m_sclService, &SclAnalysisService::Cancel);
    m_closeScl = fileMenu->addAction(UiText("关闭 SCL 文档"));
    m_closeScl->setObjectName("CloseScl");
    m_closeScl->setShortcut(QKeySequence("Ctrl+W"));
    connect(m_closeScl, &QAction::triggered, this, [this] {
        m_sclService->Close();
        ShowWorkspace(true);
    });
    auto* viewMenu = menuBar()->addMenu(UiText("视图"));
    auto* simulation = viewMenu->addAction(UiText("仿真工作区"));
    simulation->setObjectName("ShowSimulation");
    connect(simulation, &QAction::triggered, this, [this] { ShowWorkspace(false); });
    auto* analysis = viewMenu->addAction(UiText("SCL 分析工作台"));
    analysis->setObjectName("ShowSclWorkspace");
    connect(analysis, &QAction::triggered, this, [this] { ShowWorkspace(true); });
    viewMenu->addSeparator();
    viewMenu->addSeparator();
    for(const auto& definition:ModuleRegistry()) {
        const int index=int(definition.id);
        auto* action=viewMenu->addAction(UiShellText(definition.title));
        action->setObjectName("ShowModule"+QString::fromLatin1(definition.key));
        action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+%1").arg(index+1)));
        connect(action,&QAction::triggered,this,[this,id=definition.id]{SelectModule(id);});
        m_moduleActions[index]=action;
    }
    auto* commands=viewMenu->addAction(UiShellText("命令")); commands->setObjectName("ShowCommands");
    commands->setShortcut(QKeySequence("Ctrl+K")); connect(commands,&QAction::triggered,this,&MainWindow::ShowCommands);
    auto* tasks=viewMenu->addAction(UiShellText("任务")); tasks->setObjectName("ShowTasks");
    connect(tasks,&QAction::triggered,this,&MainWindow::ShowTasks);
    auto* diagnostics=viewMenu->addAction(UiShellText("日志诊断")); diagnostics->setObjectName("ShowDiagnostics");
    connect(diagnostics,&QAction::triggered,this,&MainWindow::ShowDiagnostics);
    auto* reset = viewMenu->addAction(UiText("恢复当前模块默认布局"));
    reset->setObjectName("ResetDockLayout");
    connect(reset, &QAction::triggered, this, &MainWindow::ResetDockLayout);
    auto* help = menuBar()->addMenu(UiText("帮助"));
    auto* sclHelp = help->addAction(UiText("SCL 使用帮助"));
    sclHelp->setObjectName("SclHelp");
    sclHelp->setShortcut(QKeySequence::HelpContents);
    connect(sclHelp, &QAction::triggered, this, &MainWindow::ShowSclHelp);
}

void MainWindow::CreateToolBar()
{
    QToolBar* toolBar = addToolBar(UiText("主工具栏"));
    toolBar->setObjectName(QStringLiteral("MainToolBar"));

    QAction* newServerAction = toolBar->addAction(UiText("新建服务器"));
    newServerAction->setObjectName("CreateSimulation");
    connect(newServerAction, &QAction::triggered, this, &MainWindow::CreateServer);

    QAction* newClientAction = toolBar->addAction(UiText("新建客户端"));
    newClientAction->setObjectName("CreateMonitoring");
    connect(newClientAction, &QAction::triggered, this, &MainWindow::CreateClient);
    auto* compatibility=menuBar()->actions().front()->menu()->addMenu(UiShellText("兼容占位入口"));
    compatibility->addAction(newServerAction); compatibility->addAction(newClientAction);
    toolBar->hide();
}

void MainWindow::ShowSclHelp()
{
    class HelpDialog final:public QDialog {
    public:
        QTextBrowser* text;QString language;
        HelpDialog(QWidget* parent):QDialog(parent){setObjectName("SclHelpDialog");resize(800,600);setMinimumSize(0,0);auto* layout=new QVBoxLayout(this);text=new QTextBrowser; text->setObjectName("ApplicationHelp");text->setProperty("UiRawContent",true);layout->addWidget(text,1);auto* close=new QPushButton(UiText("关闭"));close->setObjectName("HelpClose");layout->addWidget(close,0,Qt::AlignRight);connect(close,&QPushButton::clicked,this,&QDialog::accept);Refresh();}
        void Refresh(){setWindowTitle(UiText("SCL 使用帮助"));const auto current=qApp->property("UiLanguage").toString();if(current==language&&!text->toPlainText().isEmpty())return;language=current;QFile file(current=="en"?":/ui/Help_en.txt":":/ui/Help_zh.txt");if(file.open(QIODevice::ReadOnly)){const int scroll=text->verticalScrollBar()->value();text->setPlainText(QString::fromUtf8(file.readAll()));text->verticalScrollBar()->setValue(scroll);}}
    protected:void changeEvent(QEvent* e)override{QDialog::changeEvent(e);if(e->type()==QEvent::LanguageChange)Refresh();}
    } help(this);
    help.exec();
}
void MainWindow::closeEvent(QCloseEvent* event)
{
    if(auto* settings=findChild<SettingsView*>())if(!settings->CanLeave()){event->ignore();return;}
    QMainWindow::closeEvent(event);
    if (!event->isAccepted())
        return;
    if(auto* simulation=findChild<SimulationView*>())simulation->ShutdownExperiment();
    m_sclService->Close();
    for(auto* module:m_modules) if(module && module->Responsive()) module->Responsive()->Normalize();
    for (const auto& dock : m_detailDocks.values())
        if (dock)
            dock->deleteDockWidget();
    m_detailDocks.clear();
    for(auto* module:m_modules) if(module) module->SaveLayout();
    m_sclWorkspace->SaveModuleLayout();

    auto settings = LayoutSettings();
    settings.setValue("MainWindow/LastModule",QString::fromLatin1(ModuleRegistry()[int(m_module)].key));
    const auto layout = m_dockManager->saveState(DockLayoutVersion);
    settings.setValue(DockLayoutKey, layout);
    settings.setValue(DockVersionKey, DockLayoutVersion);
    settings.setValue(DockDigestKey, LayoutDigest(layout));
    settings.sync();
    if (settings.status() == QSettings::NoError)
    {
        qInfo(UiLog) << "已保存 ADS 停靠布局。";
    }
    else
    {
        qWarning(UiLog) << "无法保存 ADS 停靠布局。";
    }
}

void MainWindow::OpenSclFile()
{
    const auto fileName = QFileDialog::getOpenFileName(this, UiText("打开 SCL 文件"), {},
        UiText("SCL 文件 (*.icd *.scd *.cid *.ccd *.ICD *.SCD *.CID *.CCD)"));
    m_sclService->Open(fileName);
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    if (m_sclStatus)
        m_sclStatus->setFixedWidth(qMin(width() / 2, 640));
}

void MainWindow::UpdateSclStatus()
{
    using State = SclAnalysisService::State;
    const auto state = m_sclService->state();
    if(state==State::Loading || state==State::Idle || m_sclService->sourceChanged()) m_sclWorkspace->CloseUnitEdit();
    const auto requested = m_sclService->requestedPath();
    const auto snapshot = m_sclService->snapshot();
    const auto name = QFileInfo(requested).fileName();
    QString text;
    QString detail = requested;
    switch (state)
    {
    case State::Idle:
        text = UiText("SCL：未打开");
        break;
    case State::Loading: {
        QString stage;
        switch (m_sclService->stage())
        {
        case Scl::TaskStage::Reading: stage = UiText("读取文件"); break;
        case Scl::TaskStage::SourceIndex: stage = UiText("建立原文索引"); break;
        case Scl::TaskStage::Xml: stage = UiText("解析 XML"); break;
        case Scl::TaskStage::ReferenceIndex: stage = UiText("建立引用索引"); break;
        case Scl::TaskStage::Validation: stage = UiText("解析引用并校验"); break;
        case Scl::TaskStage::BrowseIndex: stage = UiText("建立浏览索引"); break;
        }
        text = QStringLiteral("SCL：%1 · %2").arg(stage, name);
        break;
    }
    case State::Ready:
        text = UiText("SCL：已分析 %1").arg(name);
        break;
    case State::Cancelled:
        text = UiText("SCL：已取消 %1").arg(name);
        break;
    case State::Failed: {
        const auto& failure = m_sclService->failure().diagnostic;
        text = UiText("SCL：%1 加载失败").arg(name);
        if (failure.line > 0)
            text += UiText("（第 %1 行）").arg(failure.line);
        detail += '\n' + failure.detail;
        text += QStringLiteral(" · %1").arg(failure.detail);
        break;
    }
    }
    if (snapshot && state != State::Ready)
    {
        text += UiText(" · 当前文档 %1").arg(QFileInfo(snapshot->path).fileName());
        detail += UiText("\n当前文档：%1").arg(snapshot->path);
    }
    if (m_sclService->sourceChanged())
        text += UiText(" · 当前文件已变化，请重新加载");
    m_sclStatus->setText(text);
    RetranslateShell();
    m_sclStatus->setToolTip(QStringLiteral("<qt>%1</qt>")
        .arg((detail + '\n' + text).toHtmlEscaped().replace('\n', QStringLiteral("<br>"))));
    m_reloadScl->setEnabled(!requested.isEmpty());
    m_cancelScl->setEnabled(state == State::Loading);
    m_closeScl->setEnabled(state != State::Idle);
    if (m_sclWorkspace->UpdateSession(snapshot, m_sclService->failure())
        || (!snapshot && state == State::Failed && m_sclService->failure().source))
        ShowWorkspace(true);
}

void MainWindow::ShowWorkspace(bool analysis)
{
    SelectModule(analysis ? ModuleId::Scl : ModuleId::Simulation);
}

void MainWindow::CreateServer()
{
    SelectModule(ModuleId::Simulation);
    const QString name = UiText("服务器 %1").arg(++m_serverCount);
    findChild<SimulationView*>()->CreateDemo(name);
    statusBar()->showMessage(UiText("DEMO · 已请求创建 %1，本地演示不启动协议服务。").arg(name));
}

void MainWindow::CreateClient()
{
    SelectModule(ModuleId::Monitoring);
    const QString name = UiText("客户端 %1").arg(++m_clientCount);
    findChild<MonitoringView*>()->CreateDemo(name);
    statusBar()->showMessage(UiText("DEMO · 已请求创建 %1，只读演示会话未启动网络。").arg(name));
}

void MainWindow::ShowDetail(const QString& identifier, const QString& title, const QString& type)
{
    const auto module=identifier.startsWith("server-") ? ModuleId::Simulation : ModuleId::Monitoring;
    SelectModule(module);
    auto* host=m_modules[int(module)];
    host->Responsive()->Normalize();
    if (const QPointer<ads::CDockWidget> existingDock = m_detailDocks.value(identifier); !existingDock.isNull())
    {
        existingDock->toggleView(true);
        existingDock->raise();
        host->Responsive()->Update();
        return;
    }

    auto* detailLabel = new QLabel(UiText("%1\n\n名称：%2\n状态：占位 · 未运行\n\n变量和参数将在后续阶段接入。")
                                       .arg(type, title));
    detailLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    detailLabel->setMargin(16);

    auto* detailDock = new ads::CDockWidget(host->Docks(), title);
    detailDock->setWidget(detailLabel);
    detailDock->setFeature(ads::CDockWidget::DockWidgetDeleteOnClose, true);
    host->Docks()->addDockWidget(ads::CenterDockWidgetArea, detailDock, host->Center()->dockAreaWidget());
    host->Responsive()->Update();
    m_detailDocks.insert(identifier, detailDock);
    connect(detailDock, &QObject::destroyed, this, [this, identifier]() {
        m_detailDocks.remove(identifier);
    });
}
} // namespace iec61850sim
