#include "UiText.hpp"
#include "WorkbenchModule.hpp"
#include "ResponsiveDockController.hpp"
#include "UiLayoutStore.hpp"
#include "UiComponents.hpp"
#include <DockManager.h>
#include <DockWidget.h>
#include <DockAreaWidget.h>
#include <QCoreApplication>
#include <QEvent>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
namespace iec61850sim {
QString UiShellText(const char* text) { return QCoreApplication::translate("iec61850sim::UiShell",text); }
const std::array<ModuleDefinition,6>& ModuleRegistry()
{
    static const std::array<ModuleDefinition,6> registry={{
        {ModuleId::Scl,"Scl","SCL 分析","module-scl-analysis","工程导航","打开文件，离线查阅工程、信号与引用依据。"},
        {ModuleId::ModelRead,"ModelRead","模型读取","module-model-read","模型读取导航","通过已知地址读取装置模型。"},
        {ModuleId::Simulation,"Simulation","IED 仿真","module-ied-sim","服务器","本地 DEMO 仿真实例和 MMS 回环实验工作台。"},
        {ModuleId::Monitoring,"Monitoring","数据监控","module-monitor","客户端","只读 DEMO 长会话与合成目录、订阅、流及事件；真实设备连接未接入。"},
        {ModuleId::Observation,"Observation","观测台","module-observe","变量库","六画布与四类卡片；FILE 只读，本地 DEMO 源需显式载入和启动。"},
        {ModuleId::Settings,"Settings","设置","module-settings","设置分类","外观与语言可立即设置；其他设置尚未接入。"}
    }};
    return registry;
}
WorkbenchModule::WorkbenchModule(const ModuleDefinition& definition,QWidget* parent,
    QWidget* centerContent,QWidget* navigationContent,QWidget* inspectorContent)
    :QWidget(parent),m_definition(definition)
{
    setObjectName(QString::fromLatin1(definition.key)+"Module");
    auto* outer=new QVBoxLayout(this); outer->setContentsMargins(0,0,0,0);
    const auto empty=[this](const char* title,const char* description) {
        auto* panel=new QWidget; auto* layout=new QVBoxLayout(panel);
        auto* heading=new QLabel(UiShellText(title)); heading->setObjectName("ModuleEmptyTitle");
        auto font=heading->font(); font.setPixelSize(20); heading->setFont(font);
        auto* text=new QLabel(UiShellText(description)); text->setWordWrap(true); text->setTextFormat(Qt::PlainText);
        text->setProperty("role","secondary"); text->setObjectName("ModuleEmptyDescription");
        layout->addStretch(); layout->addWidget(heading); layout->addWidget(text);
        auto* action=new QPushButton(UiShellText("打开 SCL 文件")); action->setObjectName("ModuleOpenScl");
        connect(action,&QPushButton::clicked,this,&WorkbenchModule::OpenScl);
        layout->addWidget(action,0,Qt::AlignLeft); layout->addStretch();
        layout->setContentsMargins(24,16,24,16); return panel;
    };
    if(definition.id==ModuleId::Settings) {
        if(centerContent){outer->addWidget(centerContent);return;}
        auto* row=new QHBoxLayout; outer->addLayout(row);
        auto* categories=new QListWidget; categories->setObjectName("SettingsCategories");
        categories->addItems({UiShellText("外观与语言"),UiShellText("布局")}); categories->setMaximumWidth(280);
        categories->setCurrentRow(0);
        categories->item(1)->setFlags(categories->item(1)->flags() & ~Qt::ItemIsEnabled);
        categories->item(1)->setToolTip(UiShellText("完整布局设置尚未接入。可通过视图菜单恢复当前模块布局。"));
        row->addWidget(categories);
        auto* page=empty(definition.title,definition.description); row->addWidget(page,1);
        auto* button=page->findChild<QPushButton*>(); button->setText(UiShellText("外观与语言"));
        disconnect(button,nullptr,this,nullptr); connect(button,&QPushButton::clicked,this,&WorkbenchModule::Appearance);
        auto* note=new QLabel(UiShellText("设置仅作用于本地界面。布局重置仅作用于当前模块。"));
        note->setObjectName("SettingsExplanation"); note->setWordWrap(true); note->setMaximumWidth(280); row->addWidget(note);
        return;
    }
    ads::CDockManager::setAutoHideConfigFlags(ads::CDockManager::DefaultAutoHideConfig);
    ads::CDockManager::setAutoHideConfigFlag(ads::CDockManager::AutoHideCloseOnOutsideMouseClick,false);
    m_docks=new ads::CDockManager(this); m_docks->setObjectName(QString::fromLatin1(definition.key)+"DockManager"); outer->addWidget(m_docks);
    const auto dock=[this](const QString& title,const QString& name,QWidget* widget) {
        auto* item=new ads::CDockWidget(m_docks,title); item->setObjectName(name);
        item->setWidget(widget,ads::CDockWidget::ForceNoScrollArea); return item;
    };
    const auto key=QString::fromLatin1(definition.key);
    m_center=dock(UiShellText(definition.title),key+"CenterDock",centerContent ? centerContent : empty(definition.title,definition.description));
    m_center->setFeature(ads::CDockWidget::DockWidgetClosable,false);
    m_docks->addDockWidget(ads::CenterDockWidgetArea,m_center);
    auto* list=new QListWidget; list->setMinimumSize(0,0);
    if(definition.id==ModuleId::Simulation || definition.id==ModuleId::Monitoring) m_endpoints=list;
    else list->addItem(UiShellText("尚无条目"));
    if(navigationContent){delete list;if(definition.id==ModuleId::Simulation||definition.id==ModuleId::Monitoring)m_endpoints=qobject_cast<QListWidget*>(navigationContent);}
    if(definition.id==ModuleId::Simulation&&navigationContent&&!m_endpoints)m_endpoints=navigationContent->findChild<QListWidget*>("SimInstances");
    m_navigation=dock(UiShellText(definition.navigation),m_endpoints ? QString::fromUtf8(definition.navigation) : key+"NavigationDock",navigationContent ? navigationContent : list);
    m_navigation->setFeature(ads::CDockWidget::DockWidgetClosable,false);
    m_docks->addDockWidget(ads::LeftDockWidgetArea,m_navigation);
    m_customInspector=bool(inspectorContent);
    if(!inspectorContent) {
        auto* note=new QLabel(UiShellText("检查器 · 尚无选择\n此模块功能尚未接入，没有在线数据。"));note->setWordWrap(true);note->setMargin(16);inspectorContent=note;
    }
    m_inspector=dock(UiShellText("检查器"),key+"InspectorDock",inspectorContent);
    m_docks->addDockWidget(ads::RightDockWidgetArea,m_inspector);
    ResponsiveDockController::DefaultColumns(m_navigation,m_center,m_inspector);
    m_default=m_docks->saveState(1);
    if(!UiLayoutStore::Restore(m_docks,"Modules/"+key,1) || !m_center->dockAreaWidget() || m_center->isClosed()
        || !m_navigation->dockAreaWidget() || m_navigation->isClosed()) {
        if(m_docks->property("LayoutFallback").toString().isEmpty()) {
            UiLayoutStore::Backup("Modules/"+key,UiText("必要面板缺失")); m_docks->setProperty("LayoutFallback",UiText("必要面板缺失"));
        }
        m_docks->restoreState(m_default,1);
    }
    m_responsive=new ResponsiveDockController(m_docks,m_navigation,m_center,m_inspector,1);
    m_defaultColumnsPending=!m_docks->property("LayoutWasRestored").toBool();
    connect(m_responsive,&ResponsiveDockController::InitializeLayout,this,[this] {
        if(m_defaultColumnsPending) {
            ResponsiveDockController::DefaultColumns(m_navigation,m_center,m_inspector);
            m_default=m_docks->saveState(1); m_defaultColumnsPending=false;
        }
        m_responsive->SetReady();
    });
}
WorkbenchModule::~WorkbenchModule() { SaveLayout(); delete m_docks; }
QString WorkbenchModule::ContextSummary() const {return m_contextSummary.isEmpty() ? UiShellText("尚无活动对象 · 范围不适用") : m_contextSummary;}
void WorkbenchModule::SetContextSummary(const QString& value) {m_contextSummary=value;emit ContextChanged();}
void WorkbenchModule::SaveLayout()
{
    if(!m_docks) return;
    m_responsive->Normalize(); UiLayoutStore::Save(m_docks,"Modules/"+QString::fromLatin1(m_definition.key),1);
}
void WorkbenchModule::ResetLayout()
{
    if(!m_docks) return;
    m_responsive->Reset(); m_docks->restoreState(m_default,1);
    ResponsiveDockController::DefaultColumns(m_navigation,m_center,m_inspector); m_responsive->Update();
}
void WorkbenchModule::OpenInspector() { if(m_responsive) m_responsive->OpenInspector(); }
void WorkbenchModule::ToggleInspector() { if(m_responsive) m_responsive->ToggleInspector(); }
void WorkbenchModule::OpenNavigation() { if(m_responsive) m_responsive->OpenNavigation(); }
void WorkbenchModule::hideEvent(QHideEvent* event)
{
    if(m_docks) { m_responsive->Dismiss(); m_docks->hideManagerAndFloatingWidgets(); }
    QWidget::hideEvent(event);
}
void WorkbenchModule::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if(m_docks) {
        m_docks->show();
        m_responsive->Update();
    }
}
void WorkbenchModule::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event); if(event->type()==QEvent::LanguageChange) Retranslate();
}
void WorkbenchModule::Retranslate()
{
    if(auto* heading=findChild<QLabel*>("ModuleEmptyTitle")) heading->setText(UiShellText(m_definition.title));
    if(auto* text=findChild<QLabel*>("ModuleEmptyDescription")) text->setText(UiShellText(m_definition.description));
    if(auto* button=findChild<QPushButton*>("ModuleOpenScl")) button->setText(UiShellText(m_definition.id==ModuleId::Settings ? "外观与语言" : "打开 SCL 文件"));
    if(m_center) m_center->setWindowTitle(UiShellText(m_definition.title));
    if(m_navigation) m_navigation->setWindowTitle(UiShellText(m_definition.navigation));
    if(m_inspector) {
        m_inspector->setWindowTitle(UiShellText("检查器"));
        if(!m_customInspector)static_cast<QLabel*>(m_inspector->widget())->setText(UiShellText("检查器 · 尚无选择\n此模块功能尚未接入，没有在线数据。"));
    }
    if(auto* categories=findChild<QListWidget*>("SettingsCategories"); categories && findChild<QLabel*>("SettingsExplanation")) {
        categories->item(0)->setText(UiShellText("外观与语言")); categories->item(1)->setText(UiShellText("布局"));
        categories->item(1)->setToolTip(UiShellText("完整布局设置尚未接入。可通过视图菜单恢复当前模块布局。"));
        findChild<QLabel*>("SettingsExplanation")->setText(UiShellText("设置仅作用于本地界面。布局重置仅作用于当前模块。"));
    }
}
}
