#include "UiText.hpp"
#include "SclWorkspace.hpp"
#include "ResponsiveDockController.hpp"
#include <DockWidget.h>
#include "SclTableInteraction.hpp"

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QStyle>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QTableView>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace iec61850sim {
namespace {
using Kind = SclMmsQueryKind;
struct Entry {
    const char* key;
    QString title;
    const char* group;
    int page = -1, mms = -1, table = -1;
    bool input = false;
    const char* prerequisite = nullptr;
    int virtualKind = -1;
    bool virtualGraph = false;
};
const QList<Entry>& Entries() {
    static const QList<Entry> entries {
        {"overview", UiText("工程概览"), "", SclTaskPages::Overview, -1, 0},
        {"signals", UiText("信号查阅"), "", SclTaskPages::Signals},
        {"local", UiText("本机对象"), "signals", SclTaskPages::Signals},
        {"inputs", UiText("外部输入"), "signals", SclTaskPages::Signals, -1, -1, true},
        {"objects", UiText("对象（结构）"), "signals", -1, -1, 4},
        {"reports", UiText("报告与数据集"), "", SclTaskPages::Mms, int(Kind::Reports)},
        {"report-list", UiText("报告上送"), "reports", SclTaskPages::Mms, int(Kind::Reports)},
        {"instances", UiText("预期实例"), "reports", SclTaskPages::Mms, int(Kind::Instances), -1, false, "report-list"},
        {"datasets", UiText("数据集与成员"), "reports", -1, -1, 2},
        {"members", UiText("所选数据集的 FCDA（结构）"), "reports", -1, -1, 3, false, "datasets"},
        {"templates", UiText("模板与类型"), "reports", -1, -1, 6},
        {"report-definitions", UiText("报告定义（结构）"), "reports", -1, -1, 1},
        {"communication", QStringLiteral("GOOSE·SV"), "", SclTaskPages::Connections},
        {"goose", QStringLiteral("GOOSE"), "communication", SclTaskPages::Goose},
        {"goose-inputs", UiText("GOOSE 接收声明"), "communication", SclTaskPages::Goose, -1, -1, true},
        {"sv", QStringLiteral("SV"), "communication", SclTaskPages::SampledValues},
        {"sv-inputs", UiText("SV 接收声明"), "communication", SclTaskPages::SampledValues, -1, -1, true},
        {"connections", UiText("双向收发关系"), "communication", SclTaskPages::Connections},
        {"virtual-inputs", UiText("输入虚端子"), "communication", SclTaskPages::VirtualCircuits,-1,-1,false,nullptr,int(SclVirtualPageKind::Inputs)},
        {"virtual-outputs", UiText("输出虚端子"), "communication", SclTaskPages::VirtualCircuits,-1,-1,false,nullptr,int(SclVirtualPageKind::Outputs)},
        {"virtual-relations", UiText("信号级虚回路"), "communication", SclTaskPages::VirtualCircuits,-1,-1,false,nullptr,int(SclVirtualPageKind::Relations)},
        {"virtual-devices", UiText("设备级虚回路"), "communication", SclTaskPages::VirtualCircuits,-1,-1,false,nullptr,int(SclVirtualPageKind::Devices)},
        {"virtual-graph", UiText("设备关系图"), "communication", SclTaskPages::VirtualCircuits,-1,-1,false,nullptr,int(SclVirtualPageKind::Devices),true},
        {"technical-communication", UiText("通信声明（结构）"), "communication", -1, -1, 5},
        {"mms", UiText("MMS 查阅"), "", SclTaskPages::Mms, int(Kind::Signals)},
        {"addresses", UiText("信号地址"), "mms", SclTaskPages::Mms, int(Kind::Signals)},
        {"attributes", UiText("查找属性"), "mms", SclTaskPages::Mms, int(Kind::Attributes)},
        {"attribute-addresses", UiText("所选对象的属性地址"), "mms", SclTaskPages::Mms, int(Kind::Addresses), -1, false, "addresses"},
        {"attribute-reports", UiText("报告使用"), "mms", SclTaskPages::Mms, int(Kind::AttributeReports), -1, false, "attributes"},
        {"coverage", UiText("数据集覆盖"), "mms", SclTaskPages::Mms, int(Kind::DataSetRelations), -1, false, "attributes"},
        {"endpoints", UiText("连接配置"), "mms", SclTaskPages::Mms, int(Kind::Endpoints)},
        {"servers", QStringLiteral("AP·Server"), "mms", SclTaskPages::Mms, int(Kind::Servers)},
        {"capabilities", UiText("服务能力"), "mms", SclTaskPages::Mms, int(Kind::Capabilities)},
        {"clients", UiText("客户端声明（发布侧）"), "mms", SclTaskPages::Mms, int(Kind::Clients), -1, false, "report-list"},
        {"reverse-clients", UiText("作为客户端的文件声明"), "mms", SclTaskPages::Mms, int(Kind::ReverseClients)},
        {"graph", UiText("局部关系图"), "mms", SclTaskPages::Mms, int(Kind::Graph), -1, false, "report-list"},
        {"checks", UiText("校核与问题"), "", SclTaskPages::Mms, int(Kind::Findings)},
        {"findings", UiText("文件检查"), "checks", SclTaskPages::Mms, int(Kind::Findings)},
        {"coverage-rules", UiText("规则覆盖 / 基础问题"), "checks", SclTaskPages::Checks},
        {"virtual-issues", UiText("虚回路异常"), "checks", SclTaskPages::VirtualCircuits,-1,-1,false,nullptr,int(SclVirtualPageKind::Issues)},
        {"offline-check", UiText("离线引用校核"), "checks"},
        {"export", UiText("导出全工程问题"), "checks"},
        {"technical-findings", UiText("问题（结构）"), "checks", -1, -1, 7},
        {"search", UiText("搜索结果（整个工程）"), "checks", -1, -1, 8}
    };
    return entries;
}
const Entry* Find(const QString& key) {
    for (const auto& entry : Entries()) if (key == QLatin1String(entry.key)) return &entry;
    return nullptr;
}
}

void SclWorkspace::CreateNavigation(QWidget* pane, QVBoxLayout* layout) {
    m_navigationKind = new QComboBox(pane);
    m_navigationKind->setObjectName("SclNavigationKind");
    m_navigationKind->setAccessibleName(UiText("SCL 镜头"));
    m_navigationKind->addItems({UiText("业务镜头"), UiText("结构镜头")});
    layout->addWidget(m_navigationKind);
    m_applicableScope = new QLabel(pane);
    m_applicableScope->setObjectName("SclApplicableScope");
    m_applicableScope->setTextFormat(Qt::PlainText);
    m_applicableScope->setWordWrap(true);
    layout->addWidget(m_applicableScope);
    auto* search = new QToolButton(pane);
    search->setObjectName("SclContextSearch");
    search->setText(UiText("搜索与筛选"));
    search->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(search); search->setMenu(menu);
    menu->addAction(UiText("工程全文 · 整个工程"), this, [this] {
        ShowTaskView(false, true); m_searchMode->setCurrentIndex(0); m_query->setFocus();
    });
    menu->addAction(UiText("MMS 搜索 · 整个工程"), this, [this] {
        OpenNavigationRoute(QStringLiteral("addresses"));
        m_taskBrowser->View()->MmsView()->findChild<QLineEdit*>("SclMmsGlobalSearch")->setFocus();
    });
    menu->addAction(UiText("当前表筛选 · 当前 IED / 成员范围"), this, [this] {
        if (m_tableModes->currentIndex() == 1) {
            auto* view = m_taskBrowser->IsMmsPage() ? static_cast<QWidget*>(m_taskBrowser->View()->MmsView())
                : static_cast<QWidget*>(m_taskBrowser->View());
            auto* edit = view->findChild<QLineEdit*>(m_taskBrowser->IsMmsPage() ? "SclMmsFilter" : m_taskBrowser->IsVirtualPage()?"SclVirtualFilter":"SclTaskFilter");
            if (edit) edit->setFocus();
        } else { m_searchMode->setCurrentIndex(1); m_query->setFocus(); }
    });
    layout->addWidget(search);
    m_tasks = new QTreeWidget(pane); m_tasks->setObjectName("SclTaskTree");
    m_tasks->setHeaderHidden(true); m_tasks->setMinimumSize(0, 0);
    m_tasks->setAccessibleName(UiText("SCL 六组导航，两种镜头共用"));
    m_tasks->setUniformRowHeights(true);
    m_tasks->viewport()->installEventFilter(this);
    QHash<QString, QTreeWidgetItem*> groups;
    for (const auto& entry : Entries()) {
        auto* parent = groups.value(QLatin1String(entry.group));
        auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tasks);
        item->setText(0, entry.title); item->setToolTip(0, entry.title);
        item->setSizeHint(0, QSize(0, qMax(26, m_tasks->fontMetrics().height() + 8)));
        if (!parent) {
            auto font = item->font(0); font.setBold(true); item->setFont(0, font);
            item->setIcon(0, style()->standardIcon(QStyle::SP_DirIcon));
        }
        item->setData(0, Qt::UserRole, entry.page);
        item->setData(0, Qt::UserRole + 1, entry.mms);
        item->setData(0, Qt::UserRole + 2, QLatin1String(entry.key));
        groups.insert(QLatin1String(entry.key), item);
        if (QLatin1String(entry.key) == QLatin1String("attributes")) m_mmsAttributeTask = item;
    }
    m_tasks->expandAll();
    layout->addWidget(m_tasks, 3);
    m_navigationModes = new QStackedWidget(pane);
    m_navigationModes->addWidget(m_tree);
    layout->addWidget(m_navigationModes, 2);
    connect(m_navigationKind, &QComboBox::currentIndexChanged, this, [this](int lens) {
        if (!m_restoring) SwitchLens(lens == 0);
    });
    connect(m_tasks, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) {
        if (item && !m_restoring && !m_navigationMousePress)
            OpenNavigationRoute(item->data(0, Qt::UserRole + 2).toString());
    });
    connect(m_tasks, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item) {
        if (!m_restoring) OpenNavigationRoute(item->data(0, Qt::UserRole + 2).toString());
    });
    connect(m_tasks, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item) {
        if (!m_restoring && !m_navigationMousePress)
            OpenNavigationRoute(item->data(0, Qt::UserRole + 2).toString());
    });
}

void SclWorkspace::CompleteNavigation() {
    m_tables->tabBar()->hide();
    m_category = new QComboBox(m_tables->parentWidget());
    m_category->setObjectName("SclStructureCategory");
    m_category->setAccessibleName(UiText("结构分类"));
    m_category->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    for (int tab = 0; tab < m_tables->count(); ++tab) m_category->addItem(m_tables->tabText(tab), tab);
    auto* layout = qobject_cast<QVBoxLayout*>(m_tables->parentWidget()->layout());
    layout->insertWidget(0, m_category);
    connect(m_category, &QComboBox::activated, this, [this](int index) {
        m_lensOrigin.reset();
        const int tab = m_category->itemData(index).toInt();
        if (!m_tables->isTabVisible(tab)) {
            RememberView(); ShowNavigationGuide(QStringLiteral("empty:%1").arg(tab)); PushTaskHistory(); return;
        }
        LeaveReferenceTrace();
        OpenAdvancedPage(m_tables->widget(tab));
    });
    m_navigationGuide = new QWidget(m_centerPages);
    m_navigationGuide->setObjectName("SclNavigationGuide");
    auto* guideLayout = new QVBoxLayout(m_navigationGuide);
    m_guideText = new QLabel(m_navigationGuide); m_guideText->setObjectName("SclNavigationGuideText");
    m_guideText->setWordWrap(true); m_guideText->setTextFormat(Qt::PlainText);
    m_guideAction = new QPushButton(m_navigationGuide); m_guideAction->setObjectName("SclNavigationGuideAction");
    guideLayout->addWidget(m_guideText); guideLayout->addWidget(m_guideAction, 0, Qt::AlignLeft); guideLayout->addStretch();
    m_centerPages->addWidget(m_navigationGuide);
    connect(m_guideAction, &QPushButton::clicked, this, [this] {
        const auto* entry = Find(m_guideRoute);
        OpenNavigationRoute(entry && entry->prerequisite ? QLatin1String(entry->prerequisite) : QStringLiteral("overview"));
    });
    connect(m_tables, &QTabWidget::currentChanged, this, &SclWorkspace::UpdateNavigationContext);
    connect(m_taskBrowser, &SclTaskBrowser::SignalPageChanged, this, &SclWorkspace::UpdateNavigationContext);
    connect(m_taskBrowser->View()->MmsView(), &SclMmsView::LocationUpdated, this, &SclWorkspace::UpdateNavigationContext);
    const auto invalidateLens = [this] { if (!m_closing && !m_restoring) m_lensOrigin.reset(); };
    connect(m_taskBrowser->View()->MmsView(), &SclMmsView::RecordSelected, this, invalidateLens);
    connect(m_taskBrowser->View()->MmsView(), &SclMmsView::BeforeNavigate, this, invalidateLens);
    connect(m_taskBrowser->View()->VirtualView(),&SclVirtualCircuitView::RecordSelected,this,invalidateLens);
    connect(m_taskBrowser->View()->VirtualView(),&SclVirtualCircuitView::BeforeNavigate,this,invalidateLens);
    connect(m_taskBrowser->View()->VirtualView(),&SclVirtualCircuitView::LocationUpdated,this,&SclWorkspace::UpdateNavigationContext);
    connect(m_taskBrowser, &SclTaskBrowser::SignalSelectionChanged, this, invalidateLens);
    connect(m_taskBrowser->View(), &SclTaskPages::PageChanged, this, invalidateLens);
    connect(m_taskBrowser->View(), &SclTaskPages::DirectionChanged, this, invalidateLens);
    connect(m_tableModes, &QStackedWidget::currentChanged, this, &SclWorkspace::UpdateNavigationContext);
    UpdateNavigationContext();
}

void SclWorkspace::ShowNavigationGuide(const QString& key) {
    m_guideRoute = key;
    const auto* entry = Find(key);
    const auto* prerequisite = entry ? Find(QLatin1String(entry->prerequisite ? entry->prerequisite : "overview")) : nullptr;
    m_guideText->setText(entry ? UiText("%1\n\n请先在「%2」选择适用对象，再进入此页。"
        "\n沿当前快照的实际关系查阅；不会选择第一条记录，也不会猜测父报告。")
        .arg(entry->title, prerequisite->title)
        : UiText("当前范围无此类内容。结构分类保留入口；可切换 IED / 整个工程，或返回工程概览。"));
    m_guideAction->setText(prerequisite ? UiText("前往 %1").arg(prerequisite->title) : UiText("返回工程概览"));
    m_centerPages->setCurrentWidget(m_navigationGuide);
    m_taskBrowser->Suspend(); m_taskBrowser->View()->MmsView()->Cancel();
    SetMemberScope(Scl::NoNode);
    UpdateNavigationContext();
}

void SclWorkspace::OpenNavigationRoute(const QString& key) {
    const auto* entry = Find(key);
    if (!entry || !m_snapshot) return;
    if (key == "export") { SaveIssues(); return; }
    if (key == "offline-check") { OpenOfflineCheck(); return; }
    RememberView();
    const bool related = m_tableModes->currentIndex() == 1 && m_taskBrowser->IsMmsPage()
        && m_centerPages->currentWidget() == m_tableModes;
    LeaveReferenceTrace();
    {
        const QScopedValueRollback<bool> guard(m_restoring, true);
        m_navigationRoute = key; m_guideRoute.clear(); m_lensOrigin.reset();
        m_centerPages->setCurrentWidget(m_tableModes);
        bool opened = true;
        if (entry->prerequisite) {
            if (entry->table == 3 && m_dataSet != Scl::NoNode) {
                ShowTaskView(false); m_tables->setCurrentWidget(m_members); LocateTableRow();
            } else if (entry->mms >= 0 && related) {
                opened = m_taskBrowser->View()->MmsView()->OpenRelated(Kind(entry->mms));
            } else opened = false;
        } else if (entry->table >= 0 && (entry->page < 0 || m_tableModes->currentIndex() == 0)) {
            ShowTaskView(false);
            opened = m_tables->isTabVisible(entry->table);
            if (opened) { m_tables->setCurrentIndex(entry->table); LocateTableRow(); }
        } else {
            ShowTaskView(true);
            auto location = m_taskBrowser->CurrentLocation();
            location.page = SclTaskPages::Page(entry->page); location.inputs = entry->input;
            location.row.reset(); location.top.reset(); location.scroll = 0; location.filter.clear();
            if(entry->virtualKind>=0){
                location.virtualCircuit={}; location.virtualCircuit.sha256=m_snapshot->analysis.sha256;
                auto& request=location.virtualCircuit.request;request.kind=SclVirtualPageKind(entry->virtualKind);request.focus.ied=m_ied;
                if(request.kind==SclVirtualPageKind::Inputs) request.direction=SclVirtualDirection::Incoming;
                else if(request.kind==SclVirtualPageKind::Outputs) request.direction=SclVirtualDirection::Outgoing;
                location.virtualCircuit.graph=entry->virtualGraph;
            }
            m_taskBrowser->RestoreLocation(location);
            if(entry->virtualKind>=0){if(!m_inspectorDock->isAutoHide())m_inspectorDock->toggleView(true);m_responsive->Dismiss();m_inspector->SetPage(InspectorPage::Properties);}
            if (entry->mms >= 0) m_taskBrowser->View()->MmsView()->Open(Kind(entry->mms));
        }
        if (!opened) ShowNavigationGuide(entry->prerequisite ? key : QStringLiteral("empty:%1").arg(entry->table));
        if (entry->table != 2 && entry->table != 3) SetMemberScope(Scl::NoNode);
        if (m_tableModes->currentIndex() == 0 && m_searchMode->currentIndex() == 1) ScheduleSearch();
    }
    UpdateNavigationContext(); PushTaskHistory();
}

void SclWorkspace::SwitchLens(bool business) {
    if (!m_snapshot || business == (m_tableModes->currentIndex() == 1)) return;
    RememberView();
    if (m_lensOrigin && m_lensOrigin->taskView == business && m_lensMappedNode == m_selected
        && m_lensOrigin->ied == m_ied) {
        const auto location = *m_lensOrigin;
        m_lensOrigin.reset();
        m_history.resize(size_t(m_historyIndex + 1)); m_history.push_back(location); ++m_historyIndex;
        { const QScopedValueRollback<bool> restoring(m_restoring, true); Navigate(0); }
        m_preferTaskView = business;
    } else {
        if (m_historyIndex >= 0) m_lensOrigin = m_history[m_historyIndex];
        ShowTaskView(business, true);
        m_lensMappedNode = m_selected;
    }
    UpdateNavigationContext();
}

void SclWorkspace::UpdateNavigationContext() {
    if (m_closing || !m_applicableScope || !m_category) return;
    RefreshInspectorContext();
    const bool business = m_tableModes->currentIndex() == 1;
    const QSignalBlocker block(m_navigationKind), category(m_category);
    m_navigationKind->setCurrentIndex(business ? 0 : 1);
    m_navigationModes->setVisible(!business);
    m_category->setCurrentIndex(m_tables->currentIndex());
    m_tasks->setEnabled(bool(m_snapshot)); m_navigationKind->setEnabled(bool(m_snapshot));
    QString scope = !m_snapshot ? UiText("尚无文档") : m_ied == Scl::NoNode ? UiText("整个工程")
        : QStringLiteral("IED %1").arg(m_snapshot->analysis.document->attribute(m_ied, "name"));
    if (business && m_centerPages->currentWidget() == m_tableModes && m_taskBrowser->IsMmsPage()) {
        const auto request = m_taskBrowser->View()->MmsView()->CurrentLocation().request;
        if (request.kind == Kind::Search) scope = UiText("整个工程 · MMS 搜索");
        else {
            scope += request.scope.accessPoint == Scl::NoNode ? UiText(" · AP 全部")
                : QStringLiteral(" · AP %1").arg(m_snapshot->analysis.document->attribute(request.scope.accessPoint, "name"));
            scope += request.scope.server == Scl::NoNode ? UiText(" · Server 全部") : QStringLiteral(" · Server #%1").arg(request.scope.server);
        }
    } else if(business && m_centerPages->currentWidget()==m_tableModes && m_taskBrowser->IsVirtualPage()) {
        scope=m_taskBrowser->View()->VirtualView()->ScopeTitle();
    } else scope += UiText(" · AP / Server 不适用");
    if (!business && m_tables->currentWidget() == m_members && m_dataSet != Scl::NoNode)
        scope += UiText(" · 数据集 #%1").arg(m_dataSet);
    const auto text = UiText("FILE · 只读\n适用范围：%1\n全文搜索：整个工程；表筛选：当前范围").arg(scope);
    if (m_applicableScope->text() != text) {
        m_applicableScope->setText(text); m_applicableScope->setToolTip(text);
    }
    if (!m_navigationRoute.isEmpty()) {
        const QSignalBlocker selection(m_tasks);
        for (QTreeWidgetItemIterator it(m_tasks); *it; ++it)
            if ((*it)->data(0, Qt::UserRole + 2).toString() == m_navigationRoute) {
                m_tasks->setCurrentItem(*it); break;
            }
    }
}
}
