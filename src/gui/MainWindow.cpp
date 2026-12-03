#include "MainWindow.hpp"
#include "SclAnalysisService.hpp"
#include "SimulationService.hpp"
#include "SimulationView.hpp"
#include "MonitoringView.hpp"
#include "ObservationView.hpp"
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

    m_profiles = new ConnectionProfileStore(this);
    m_monitoringService = new MonitoringService(this);
    m_sclService = new SclAnalysisService(this);
    m_simulationService = new SimulationService(this);
    m_observationService = new ObservationService(m_simulationService,m_monitoringService,this);
    m_observationFileBridge=new SclObservationBridge(m_sclService,m_observationService,m_observationService);
    CreateMenus();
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
    statusBar()->showMessage(QStringLiteral("就绪"));
}

MainWindow::~MainWindow()
{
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
    QMenu* fileMenu = menuBar()->addMenu(QStringLiteral("文件"));
    QAction* openAction = fileMenu->addAction(QStringLiteral("打开文件"));
    openAction->setShortcut(QKeySequence::Open);
    connect(openAction, &QAction::triggered, this, &MainWindow::OpenSclFile);
    m_reloadScl = fileMenu->addAction(QStringLiteral("重新加载 SCL"));
    m_reloadScl->setObjectName(QStringLiteral("ReloadScl"));
    connect(m_reloadScl, &QAction::triggered, m_sclService, &SclAnalysisService::Reload);
    m_cancelScl = fileMenu->addAction(QStringLiteral("取消 SCL 分析"));
    m_cancelScl->setObjectName(QStringLiteral("CancelScl"));
    connect(m_cancelScl, &QAction::triggered, m_sclService, &SclAnalysisService::Cancel);
    m_closeScl = fileMenu->addAction(QStringLiteral("关闭 SCL 文档"));
    m_closeScl->setObjectName("CloseScl");
    m_closeScl->setShortcut(QKeySequence::Close);
    connect(m_closeScl, &QAction::triggered, this, [this] {
        m_sclService->Close();
        ShowWorkspace(true);
    });
    auto* viewMenu = menuBar()->addMenu(QStringLiteral("视图"));
    auto* simulation = viewMenu->addAction(QStringLiteral("仿真工作区"));
    simulation->setObjectName("ShowSimulation");
    connect(simulation, &QAction::triggered, this, [this] { ShowWorkspace(false); });
    auto* analysis = viewMenu->addAction(QStringLiteral("SCL 分析工作台"));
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
    auto* reset = viewMenu->addAction(QStringLiteral("恢复当前模块默认布局"));
    reset->setObjectName("ResetDockLayout");
    connect(reset, &QAction::triggered, this, &MainWindow::ResetDockLayout);
    auto* help = menuBar()->addMenu(QStringLiteral("帮助"));
    auto* sclHelp = help->addAction(QStringLiteral("SCL 使用帮助"));
    sclHelp->setObjectName("SclHelp");
    sclHelp->setShortcut(QKeySequence::HelpContents);
    connect(sclHelp, &QAction::triggered, this, &MainWindow::ShowSclHelp);
}

void MainWindow::CreateToolBar()
{
    QToolBar* toolBar = addToolBar(QStringLiteral("主工具栏"));
    toolBar->setObjectName(QStringLiteral("MainToolBar"));

    QAction* newServerAction = toolBar->addAction(QStringLiteral("新建服务器"));
    connect(newServerAction, &QAction::triggered, this, &MainWindow::CreateServer);

    QAction* newClientAction = toolBar->addAction(QStringLiteral("新建客户端"));
    connect(newClientAction, &QAction::triggered, this, &MainWindow::CreateClient);
    auto* compatibility=menuBar()->actions().front()->menu()->addMenu(UiShellText("兼容占位入口"));
    compatibility->addAction(newServerAction); compatibility->addAction(newClientAction);
    toolBar->hide();
}

void MainWindow::ShowSclHelp()
{
    QMessageBox help(QMessageBox::Information, QStringLiteral("SCL 使用帮助"),
        QStringLiteral("左侧依次为 SCL、模型读取、IED 仿真、数据监控、观测台和设置。Ctrl+Alt+1…6 切换模块，Ctrl+K 打开命令。\n"
            "未接入模块显示空态；服务器/客户端兼容入口只创建占位。窄窗通过「导航」「详情」打开抽屉，Esc 收起。\n\n"
            "在「文件」中打开 ICD、SCD、CID 或 CCD。分析完成后进入工作台。\n\n"
            "从「概览」「信号查阅」「GOOSE」「SV」「文件检查」进入任务页。选择装置或切回整个工程。\n"
            "信号页可切换本机对象和外部输入。选中一行后，从文件依据列表打开对应原文。\n"
            "「收发关系」按方向、对端装置和发布流展开；成员表显示原始序号与接收内部地址，摘要显示 APPID/MAC/VLAN。\n"
            "在「关系图」中选择成员，拖动平移、Ctrl+滚轮缩放，双击节点看原文。虚线仅代表候选，不能证明现场已收到。\n"
            "「高级视图」保留工程树表和引用关系。顶部全局搜索始终搜索整个工程。\n"
            "默认左侧导航、中央业务页、右侧检查器；窄窗用「详情」打开抽屉，Esc 收起，可拖动标题栏调整或浮动。点「详情」收起详情，点「重置工作台布局」恢复。\n"
            "Ctrl+F 聚焦搜索，Enter 立即查询或打开选中的结果，Esc 取消搜索，Alt+左右方向键浏览历史。\n\n"
            "在「引用与使用方」中沿报告、数据集和 FCDA 追查对象。点「打开引用拓扑」在默认浏览器查看本地快照。\n"
            "浏览器中可用 Tab 和 Enter 操作关系列表及「以此为焦点」。重载后请从工作台重新打开拓扑。\n"
            "「文件检查」显示规则覆盖及执行状态，可导出全工程问题。完整 XSD 和工程点表完整性未执行。\n\n"
            "「文件 → 关闭 SCL 文档」释放当前分析会话。「视图」可切回仿真或恢复默认布局。\n"
            "SCL 分析支持离线运行。"), QMessageBox::Ok, this);
    help.setObjectName("SclHelpDialog");
    help.setTextFormat(Qt::PlainText);
    help.exec();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    QMainWindow::closeEvent(event);
    if (!event->isAccepted())
        return;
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
    const auto fileName = QFileDialog::getOpenFileName(this, QStringLiteral("打开 SCL 文件"), {},
        QStringLiteral("SCL 文件 (*.icd *.scd *.cid *.ccd *.ICD *.SCD *.CID *.CCD)"));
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
        text = QStringLiteral("SCL：未打开");
        break;
    case State::Loading: {
        QString stage;
        switch (m_sclService->stage())
        {
        case Scl::TaskStage::Reading: stage = QStringLiteral("读取文件"); break;
        case Scl::TaskStage::SourceIndex: stage = QStringLiteral("建立原文索引"); break;
        case Scl::TaskStage::Xml: stage = QStringLiteral("解析 XML"); break;
        case Scl::TaskStage::ReferenceIndex: stage = QStringLiteral("建立引用索引"); break;
        case Scl::TaskStage::Validation: stage = QStringLiteral("解析引用并校验"); break;
        case Scl::TaskStage::BrowseIndex: stage = QStringLiteral("建立浏览索引"); break;
        }
        text = QStringLiteral("SCL：%1 · %2").arg(stage, name);
        break;
    }
    case State::Ready:
        text = QStringLiteral("SCL：已分析 %1").arg(name);
        break;
    case State::Cancelled:
        text = QStringLiteral("SCL：已取消 %1").arg(name);
        break;
    case State::Failed: {
        const auto& failure = m_sclService->failure().diagnostic;
        text = QStringLiteral("SCL：%1 加载失败").arg(name);
        if (failure.line > 0)
            text += QStringLiteral("（第 %1 行）").arg(failure.line);
        detail += '\n' + failure.detail;
        text += QStringLiteral(" · %1").arg(failure.detail);
        break;
    }
    }
    if (snapshot && state != State::Ready)
    {
        text += QStringLiteral(" · 当前文档 %1").arg(QFileInfo(snapshot->path).fileName());
        detail += QStringLiteral("\n当前文档：%1").arg(snapshot->path);
    }
    if (m_sclService->sourceChanged())
        text += QStringLiteral(" · 当前文件已变化，请重新加载");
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
    const QString name = QStringLiteral("服务器 %1").arg(++m_serverCount);
    findChild<SimulationView*>()->CreateDemo(name);
    statusBar()->showMessage(QStringLiteral("DEMO · 已请求创建 %1，本地演示不启动协议服务。").arg(name));
}

void MainWindow::CreateClient()
{
    SelectModule(ModuleId::Monitoring);
    const QString name = QStringLiteral("客户端 %1").arg(++m_clientCount);
    findChild<MonitoringView*>()->CreateDemo(name);
    statusBar()->showMessage(QStringLiteral("DEMO · 已请求创建 %1，只读演示会话未启动网络。").arg(name));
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

    auto* detailLabel = new QLabel(QStringLiteral("%1\n\n名称：%2\n状态：占位 · 未运行\n\n变量和参数将在后续阶段接入。")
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
