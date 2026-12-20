#include "SclVirtualCircuitView.hpp"
#include "SclTableInteraction.hpp"
#include "SclUnitPresentation.hpp"
#include "UiText.hpp"
#include "UiTaskJournal.hpp"
#include "AppSettings.hpp"
#include <QAbstractTableModel>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGraphicsItem>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QStackedWidget>
#include <QTableView>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrent/QtConcurrentRun>
#include <map>
#include <cmath>
#include <utility>

namespace iec61850sim {
using namespace Scl;
namespace {
QString RouteName(SclVirtualPageKind kind)
{
    switch(kind) {
    case SclVirtualPageKind::Inputs: return UiText("输入虚端子");
    case SclVirtualPageKind::Outputs: return UiText("输出虚端子");
    case SclVirtualPageKind::Relations: return UiText("信号级虚回路");
    case SclVirtualPageKind::Devices: return UiText("设备级虚回路");
    case SclVirtualPageKind::Issues: return UiText("虚回路异常");
    }
    return {};
}
SclVirtualDirection DefaultDirection(SclVirtualPageKind kind)
{
    return kind==SclVirtualPageKind::Inputs?SclVirtualDirection::Incoming:
        kind==SclVirtualPageKind::Outputs?SclVirtualDirection::Outgoing:SclVirtualDirection::Either;
}
bool ValidNode(const SclSnapshot* snapshot,NodeId node)
{
    return snapshot && snapshot->analysis.document && node>=0 && node<int(snapshot->analysis.document->nodes.size());
}
QString NodeName(const SclSnapshot& snapshot,NodeId node)
{
    if(!ValidNode(&snapshot,node)) return {};
    const auto& doc=*snapshot.analysis.document;
    const auto& n=doc.nodes[node];
    auto name=doc.attribute(node,"name");
    if(n.name=="LN0" || n.name=="LN") name=doc.attribute(node,"prefix")+doc.attribute(node,"lnClass")+doc.attribute(node,"inst");
    if(n.name=="LDevice") name=doc.attribute(node,"inst");
    return name.isEmpty()?n.name:name;
}
QString ReferenceStateText(LinkState state)
{
    switch(state) {
    case LinkState::Resolved: return UiText("已解析");
    case LinkState::Missing: return UiText("引用缺失");
    case LinkState::Ambiguous: return UiText("歧义");
    case LinkState::Unbound: return UiText("未绑定");
    case LinkState::External: return UiText("工程外来源");
    case LinkState::Unsupported: return UiText("未覆盖");
    case LinkState::Blocked: return UiText("受前置检查阻断");
    case LinkState::Partial: return UiText("部分声明");
    }
    return {};
}
void SetCombo(QComboBox* combo,int value)
{
    const QSignalBlocker block(combo);
    combo->setCurrentIndex(qMax(0,combo->findData(value)));
}
QString TextValue(const QString& value)
{
    return value.size()>4096 ? value.left(4096)+UiText(" … 完整值见表格或原文") : value;
}
class VirtualGraphicsView final : public QGraphicsView {
public:
    using QGraphicsView::QGraphicsView;
    std::function<void(int)> focusNode;
protected:
    void wheelEvent(QWheelEvent* event) override {
        if(event->modifiers().testFlag(Qt::ControlModifier)) {
            const double factor=event->angleDelta().y()>0?1.25:0.8;
            const double next=transform().m11()*factor;
            if((factor>1 && next<=6) || (factor<1 && next>=0.12)) {
                setTransformationAnchor(AnchorUnderMouse);scale(factor,factor);
            }
            event->accept();return;
        }
        QGraphicsView::wheelEvent(event);
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        const auto* item=itemAt(event->position().toPoint());
        if(item && item->data(1).isValid() && focusNode){focusNode(item->data(1).toInt());event->accept();return;}
        QGraphicsView::mouseDoubleClickEvent(event);
    }
};
}

class SclVirtualTableModel final : public QAbstractTableModel {
public:
    using QAbstractTableModel::QAbstractTableModel;
    QList<SclVirtualColumn> columns;
    std::vector<SclVirtualRowPresentation> rows;
    void Reset(SclVirtualPageKind kind,std::vector<SclVirtualRowPresentation> data={}) {
        beginResetModel(); columns=SclVirtualColumns(kind); rows=std::move(data); endResetModel();
    }
    int rowCount(const QModelIndex& parent={}) const override { return parent.isValid()?0:int(rows.size()); }
    int columnCount(const QModelIndex& parent={}) const override { return parent.isValid()?0:columns.size(); }
    QVariant headerData(int section,Qt::Orientation orientation,int role) const override {
        if((role==Qt::DisplayRole || role==Qt::ToolTipRole) && orientation==Qt::Horizontal && section>=0 && section<columns.size()) return UiHuman(columns[section].label);
        return {};
    }
    QVariant data(const QModelIndex& index,int role) const override {
        if(!index.isValid() || index.row()>=int(rows.size()) || index.column()>=columns.size()) return {};
        if(role!=Qt::DisplayRole && role!=Qt::ToolTipRole && role!=SclTableInteraction::FullValueRole) return {};
        const auto& column=columns[index.column()];
        auto value=rows[index.row()].cells.value(index.column());
        if(column.authorText) value=UiHuman(value);
        if(role==SclTableInteraction::FullValueRole) return value;
        if(value.size()>SclTableInteraction::PreviewLimit) value=UiText("完整值 %1 字符（右键查看）").arg(value.size());
        return role==Qt::ToolTipRole?value.toHtmlEscaped():value;
    }
    void Retranslate() {
        if(!columns.empty()) emit headerDataChanged(Qt::Horizontal,0,columns.size()-1);
        if(!rows.empty() && !columns.empty()) emit dataChanged(index(0,0),index(rowCount()-1,columnCount()-1));
    }
};

SclVirtualCircuitView::SclVirtualCircuitView(QWidget* parent):QWidget(parent),m_units(this)
{
    setObjectName("SclVirtualCircuitView"); setMinimumSize(0,0);
    m_properties=new QTextBrowser(this); m_properties->setObjectName("SclVirtualProperties"); m_properties->setMinimumSize(0,0); m_properties->hide();
    m_evidence=new QTextBrowser(this); m_evidence->setObjectName("SclVirtualEvidence"); m_evidence->setMinimumSize(0,0); m_evidence->setOpenLinks(false); m_evidence->hide();
}

void SclVirtualCircuitView::BuildControls()
{
    if(m_model) return;
    auto* layout=new QVBoxLayout(this); layout->setContentsMargins(0,0,0,0); layout->setSpacing(4);
    auto* routes=new QHBoxLayout;
    m_route=new QComboBox(this); m_route->setObjectName("SclVirtualRoute");
    m_route->setSizeAdjustPolicy(QComboBox::AdjustToContents); m_route->setMinimumContentsLength(14);
    for(auto kind:{SclVirtualPageKind::Inputs,SclVirtualPageKind::Outputs,SclVirtualPageKind::Relations,SclVirtualPageKind::Devices,SclVirtualPageKind::Issues})
        m_route->addItem(RouteName(kind),int(kind));
    m_scopeLabel=new QLabel(this); m_scopeLabel->setWordWrap(true); m_scopeLabel->setTextFormat(Qt::PlainText);
    m_scopeLabel->setProperty("UiRawValue",true);
    m_scopeLabel->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); m_scopeLabel->setObjectName("SclVirtualScope");
    routes->addWidget(m_route); routes->addWidget(m_scopeLabel,1); layout->addLayout(routes);
    m_advanced=new QWidget(this);auto* advanced=new QGridLayout(m_advanced);advanced->setContentsMargins(0,0,0,0);advanced->setSpacing(4);
    auto* scope=new QGridLayout; scope->setSpacing(4);
    const auto combo=[&](const char* name,const QString& title,QGridLayout* grid,int row,int col) {
        auto* label=new QLabel(title,this); auto* value=new QComboBox(this); value->setObjectName(name);
        value->setAccessibleName(title); value->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        value->setMinimumContentsLength(4); value->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        label->setBuddy(value); grid->addWidget(label,row,col); grid->addWidget(value,row,col+1,1,1); return value;
    };
    m_ap=combo("SclVirtualAp",QStringLiteral("AP"),advanced,0,0);
    m_server=combo("SclVirtualServer",QStringLiteral("Server"),advanced,0,2);
    m_ld=combo("SclVirtualLd",QStringLiteral("LD"),advanced,1,0);
    m_ln=combo("SclVirtualLn",QStringLiteral("LN"),advanced,1,2);
    m_sender=combo("SclVirtualSender",UiText("发送 IED"),advanced,2,0);
    m_receiver=combo("SclVirtualReceiver",UiText("接收 IED"),advanced,2,2);
    m_direction=combo("SclVirtualDirection",UiText("方向"),scope,0,0);
    m_direction->addItem(UiText("全部方向"),int(SclVirtualDirection::Either));
    m_direction->addItem(UiText("接收自"),int(SclVirtualDirection::Incoming));
    m_direction->addItem(UiText("发送到"),int(SclVirtualDirection::Outgoing));
    m_service=combo("SclVirtualService",UiText("服务"),scope,0,2);
    m_service->addItem(UiText("全部"),-1);
    for(auto service:{SclVirtualService::Goose,SclVirtualService::Sv,SclVirtualService::Unknown,SclVirtualService::Other})
        m_service->addItem(UiHuman(SclVirtualServiceText(service)),int(service));
    m_state=combo("SclVirtualState",UiText("关联状态"),scope,1,0);
    m_state->addItem(UiText("全部"),-1);
    m_state->addItem(UiText("候选输入组"),-2);m_state->addItem(UiText("其他输入组"),-3);
    for(auto state:{SclVirtualState::Confirmed,SclVirtualState::UniqueCandidate,SclVirtualState::CoverageCandidate,SclVirtualState::Ambiguous,
        SclVirtualState::Conflict,SclVirtualState::Unbound,SclVirtualState::Partial,SclVirtualState::External,SclVirtualState::Missing,
        SclVirtualState::Unlocated,SclVirtualState::Unsupported,SclVirtualState::Limited}) m_state->addItem(UiHuman(SclVirtualStateText(state)),int(state));
    m_severity=combo("SclVirtualSeverity",UiText("级别"),scope,1,2); m_severity->addItem(UiText("全部"),-1);
    for(auto severity:{SclVirtualSeverity::Error,SclVirtualSeverity::Warning,SclVirtualSeverity::Info,SclVirtualSeverity::Unknown})
        m_severity->addItem(UiHuman(SclVirtualSeverityText(severity)),int(severity));
    m_declaredService=combo("SclVirtualDeclaredService",UiText("原始服务"),advanced,3,0);
    m_declaredService->addItem(UiText("全部")); m_declaredService->addItem(UiText("未声明 / 空值"),QString{});
    for(const auto* value:{"GOOSE","SMV","Report","GSSE"}) m_declaredService->addItem(QString::fromLatin1(value),QString::fromLatin1(value));
    for(auto* value:{m_ap,m_server,m_ld,m_ln,m_sender,m_receiver,m_declaredService})value->setProperty("UiRawChoices",true);
    m_self=new QCheckBox(UiText("含同一 IED"),this); m_self->setObjectName("SclVirtualSelf"); m_self->setChecked(true);
    advanced->addWidget(m_self,3,2,1,2); advanced->setColumnStretch(1,1);advanced->setColumnStretch(3,1);
    scope->setColumnStretch(1,1); scope->setColumnStretch(3,1); layout->addLayout(scope);
    auto* filter=new QHBoxLayout;
    m_filter=new QLineEdit(this); m_filter->setObjectName("SclVirtualFilter"); m_filter->setClearButtonEnabled(true);
    m_filter->setPlaceholderText(UiText("筛选当前范围（引用 / 地址 / 描述 / 规则）")); filter->addWidget(m_filter,1);
    const auto button=[&](const char* name,const QString& label,QHBoxLayout* row){auto* b=new QPushButton(label,this); b->setObjectName(name); row->addWidget(b); return b;};
    m_advancedButton=button("SclVirtualAdvanced",UiText("更多筛选"),filter);m_advancedButton->setCheckable(true);
    m_clear=button("SclVirtualClear",UiText("清除"),filter); m_cancel=button("SclVirtualCancel",UiText("取消"),filter);
    layout->addLayout(filter);layout->addWidget(m_advanced);m_advanced->hide();
    connect(m_advancedButton,&QPushButton::toggled,this,[this](bool checked){m_advanced->setVisible(checked);if(!m_updating)emit LocationUpdated();});
    m_summaryLabel=new QLabel(this); m_summaryLabel->setObjectName("SclVirtualSummary"); m_summaryLabel->setTextFormat(Qt::RichText);
    m_summaryLabel->setProperty("UiRawValue",true);m_summaryLabel->setOpenExternalLinks(false);
    m_summaryLabel->setTextInteractionFlags(Qt::LinksAccessibleByMouse|Qt::LinksAccessibleByKeyboard);
    m_summaryLabel->setWordWrap(true); layout->addWidget(m_summaryLabel);
    m_status=new QLabel(this); m_status->setObjectName("SclVirtualStatus"); m_status->setWordWrap(true); m_status->setTextFormat(Qt::PlainText); layout->addWidget(m_status);
    auto* actions=new QHBoxLayout;
    m_trace=button("SclVirtualTrace",UiText("查来源"),actions);m_sameSignal=button("SclVirtualSameSignal",UiText("同源信号"),actions);
    m_original=button("SclVirtualSource",UiText("原文"),actions);
    m_graphButton=button("SclVirtualGraphToggle",UiText("关系图"),actions);
    m_coverage=button("SclVirtualCoverage",UiText("规则覆盖"),actions);
    actions->addStretch(); layout->addLayout(actions);
    m_body=new QStackedWidget(this); m_body->setMinimumSize(0,0); m_body->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Expanding);
    m_table=new QTableView(m_body); m_table->setObjectName("SclVirtualResults"); m_table->setAlternatingRowColors(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows); m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers); m_table->setWordWrap(true);
    m_table->setMinimumSize(0,70); m_table->verticalHeader()->hide(); m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->verticalHeader()->setDefaultSectionSize(qMax(26,fontMetrics().height()+8));
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive); m_table->horizontalHeader()->setDefaultSectionSize(145);
    m_table->horizontalHeader()->setTextElideMode(Qt::ElideRight);
    m_model=new SclVirtualTableModel(this); m_model->Reset(m_request.kind); m_table->setModel(m_model);
    m_interaction=new SclTableInteraction(m_table); m_interaction->SetModel(m_model); m_interaction->SetEnabled(true);
    connect(m_table->horizontalHeader(),&QHeaderView::sectionResized,this,[this](int section,int,int size){
        if(!m_updating && section>=0 && section<m_model->columns.size()) m_columnWidths.insert(m_model->columns[section].key,size);
    });
    m_body->addWidget(m_table);
    auto* graphPane=new QWidget(m_body); auto* graphLayout=new QVBoxLayout(graphPane); graphLayout->setContentsMargins(0,0,0,0);
    m_graphStatus=new QLabel(graphPane); m_graphStatus->setObjectName("SclVirtualGraphStatus"); m_graphStatus->setWordWrap(true); m_graphStatus->setTextFormat(Qt::PlainText);
    graphLayout->addWidget(m_graphStatus); auto* zoom=new QHBoxLayout;
    m_zoomIn=button("SclVirtualZoomIn",UiText("放大"),zoom); m_zoomOut=button("SclVirtualZoomOut",UiText("缩小"),zoom); m_fit=button("SclVirtualFit",UiText("适应"),zoom);
    zoom->addStretch(); graphLayout->addLayout(zoom);
    m_scene=new QGraphicsScene(this); auto* graphics=new VirtualGraphicsView(m_scene,graphPane);m_graph=graphics; m_graph->setObjectName("SclVirtualGraph");
    graphics->focusNode=[this](int ied){if(m_result && m_graphMode && ValidNode(m_snapshot.get(),ied) && m_snapshot->analysis.document->nodes[ied].name=="IED")emit FocusRequested(ied);};
    m_graph->setRenderHint(QPainter::Antialiasing); m_graph->setDragMode(QGraphicsView::ScrollHandDrag); m_graph->setMinimumSize(0,80);
    graphLayout->addWidget(m_graph,1); m_body->addWidget(graphPane); layout->addWidget(m_body,1);
    auto* pages=new QHBoxLayout;
    m_prev=button("SclVirtualPrevious",UiText("上一页"),pages); m_pageLabel=new QLabel(this); m_pageLabel->setObjectName("SclVirtualPageLabel");
    pages->addWidget(m_pageLabel,1); m_next=button("SclVirtualNext",UiText("下一页"),pages);
    m_exportButton=button("SclVirtualExport",UiText("CSV 导出"),pages);
    auto* exportMenu=new QMenu(m_exportButton);m_exportButton->setMenu(exportMenu);
    m_exportPage=exportMenu->addAction(UiText("导出当前页 CSV"));m_exportPage->setObjectName("SclVirtualExportPage");
    m_exportAll=exportMenu->addAction(UiText("导出全部匹配 CSV"));m_exportAll->setObjectName("SclVirtualExportAll");
    layout->addLayout(pages);
    connect(m_evidence,&QTextBrowser::anchorClicked,this,[this](const QUrl& href){
        if(href.isRelative() && href.path()=="base-rule" && HasSelection() && !m_baseRule.isEmpty()){
            emit BaseRuleRequested(m_baseRule);return;
        }
        bool ok=false; const auto node=href.path().toInt(&ok); if(ok && href.isRelative() && m_evidenceNodes.contains(node)) ShowSource(node);
    });
    connect(m_route,&QComboBox::activated,this,[this](int){SclVirtualRequest request; request.kind=SclVirtualPageKind(m_route->currentData().toInt());
        request.focus.ied=m_ied; request.direction=DefaultDirection(request.kind); Navigate(request,false);});
    connect(m_summaryLabel,&QLabel::linkActivated,this,[this](const QString& link){
        SclVirtualRequest request;request.focus.ied=m_ied;
        if(link=="outputs" || link=="goose" || link=="sv"){request.kind=SclVirtualPageKind::Outputs;request.direction=SclVirtualDirection::Outgoing;
            if(link=="goose")request.service=SclVirtualService::Goose;else if(link=="sv")request.service=SclVirtualService::Sv;}
        else if(link=="inputs" || link=="confirmed" || link=="candidate" || link=="other"){
            request.kind=SclVirtualPageKind::Inputs;request.direction=SclVirtualDirection::Incoming;
            if(link=="confirmed")request.state=SclVirtualState::Confirmed;else if(link=="candidate")request.inputGroup=SclVirtualInputGroup::Candidates;
            else if(link=="other")request.inputGroup=SclVirtualInputGroup::Other;
        } else return;
        Navigate(request,false);
    });
    const QList<QComboBox*> levels{m_ap,m_server,m_ld,m_ln};
    for(int i=0;i<levels.size();++i) connect(levels[i],&QComboBox::activated,this,[this,i](int){ChangeScope(i);});
    for(auto* c:{m_sender,m_receiver,m_direction,m_service,m_state,m_severity,m_declaredService})
        connect(c,&QComboBox::activated,this,[this](int){ChangeFilters();});
    connect(m_self,&QCheckBox::toggled,this,[this]{ChangeFilters();});
    m_delay.setSingleShot(true); m_delay.setInterval(160); connect(&m_delay,&QTimer::timeout,this,[this]{Run();});
    connect(m_filter,&QLineEdit::textChanged,this,[this](const QString& text){
        if(m_updating) return; m_request.text=text; m_request.offset=0; m_restore.reset(); CancelWork(); ClearResult();
        m_status->setText(UiText("准备查询当前范围…")); m_delay.start(); UpdateActions(); emit LocationUpdated();
    });
    connect(m_clear,&QPushButton::clicked,this,[this]{SclVirtualRequest request; request.kind=m_request.kind; request.focus.ied=m_ied;
        request.direction=DefaultDirection(request.kind); Navigate(request,m_graphMode);});
    connect(m_cancel,&QPushButton::clicked,this,[this]{CancelWork(); m_dirty=false; UpdateStatus(); m_status->setText(UiText("查询或导出已取消，可调整筛选后重查。"));});
    connect(m_prev,&QPushButton::clicked,this,[this]{auto request=m_request; request.offset=qMax(0,request.offset-request.pageSize); Navigate(request,m_graphMode);});
    connect(m_next,&QPushButton::clicked,this,[this]{if(m_result && m_result->nextOffset>=0){auto request=m_request; request.offset=m_result->nextOffset; Navigate(request,m_graphMode);}});
    connect(m_table->selectionModel(),&QItemSelectionModel::currentRowChanged,this,[this](const QModelIndex& current){if(!m_updating) SelectRow(current.row());});
    connect(m_table,&QTableView::activated,this,[this](const QModelIndex&){if(HasSelection()) emit ShowInspector();});
    connect(m_interaction,&SclTableInteraction::OpenSource,this,[this]{ShowSource(SelectedNode());});
    connect(m_interaction,&SclTableInteraction::PopulateContextMenu,this,[this](QMenu& menu,const QModelIndex& index){
        if(!m_result || !index.isValid() || index.row()>=int(m_model->rows.size())) return;
        const auto key=m_model->rows[index.row()].key; const auto generation=m_generation; const auto result=std::weak_ptr<const SclVirtualPage>(m_result);
        menu.addAction(UiText("追踪虚回路"),this,[this,key,generation,result]{
            if(generation!=m_generation || result.lock()!=m_result) return;
            const int row=Locate(key); if(row>=0){m_table->setCurrentIndex(m_model->index(row,0)); Trace();}
        });
    });
    connect(m_trace,&QPushButton::clicked,this,&SclVirtualCircuitView::Trace);
    connect(m_sameSignal,&QPushButton::clicked,this,&SclVirtualCircuitView::SameSignal);
    connect(m_original,&QPushButton::clicked,this,[this]{ShowSource(SelectedNode());});
    connect(m_graphButton,&QPushButton::clicked,this,&SclVirtualCircuitView::ShowGraph);
    connect(m_zoomIn,&QPushButton::clicked,this,[this]{if(m_graph->transform().m11()<4) m_graph->scale(1.25,1.25);});
    connect(m_zoomOut,&QPushButton::clicked,this,[this]{if(m_graph->transform().m11()>0.15) m_graph->scale(0.8,0.8);});
    connect(m_fit,&QPushButton::clicked,this,[this]{if(!m_scene->items().isEmpty()) m_graph->fitInView(m_scene->itemsBoundingRect().adjusted(-20,-20,20,20),Qt::KeepAspectRatio);});
    connect(m_scene,&QGraphicsScene::selectionChanged,this,[this]{if(m_updating) return;
        for(auto* item:m_scene->selectedItems()) if(item->data(0).isValid()) {const int row=item->data(0).toInt(); if(row>=0 && row<m_model->rowCount()){
            m_table->setCurrentIndex(m_model->index(row,0)); emit ShowInspector();} break;}
    });
    connect(m_exportPage,&QAction::triggered,this,[this]{RequestExport(false);});
    connect(m_exportAll,&QAction::triggered,this,[this]{RequestExport(true);});
    connect(m_coverage,&QPushButton::clicked,this,[this]{if(!m_result) return;
        QStringList coverage; coverage<<QString::fromLatin1(SclVirtualPage::RuleSetVersion);
        for(const auto& rule:m_result->ruleCoverage) coverage<<UiText("%1 · %2 · 检查 %3 · 覆盖受限 %4").arg(rule.id,UiHuman(SclVirtualCoverageText(rule.state))).arg(rule.evaluated).arg(rule.limited);
        QMessageBox dialog(QMessageBox::Information,UiText("规则覆盖"),coverage.join('\n'),QMessageBox::Ok,this); dialog.setTextFormat(Qt::PlainText); dialog.exec();
    });
    connect(&m_units,&SclUnitQuerySession::Ready,this,[this]{
        const auto units=Units();if(!units)return;
        const auto target=std::exchange(m_unitSourceToRestore,NoNode);
        if(target!=NoNode && std::any_of(units->fields.begin(),units->fields.end(),[target](const auto& field){return field.evidence.node==target;})){
            m_evidenceNodes.insert(target);m_source=target;
        }
        emit LocationUpdated();
    });
    RestoreControls(); UpdateStatus(); UpdateActions();
}

SclVirtualCircuitView::~SclVirtualCircuitView() { CancelWork(); }
QWidget* SclVirtualCircuitView::Inspector() const { return m_properties; }
QWidget* SclVirtualCircuitView::EvidencePanel() const { return m_evidence; }

void SclVirtualCircuitView::CancelWork()
{
    m_delay.stop(); ++m_generation; m_pending.reset();
    if(m_active){if(!m_active->cancelled)ReportUiTask(this,"SCL virtual circuit query","Cancelling");m_active->cancelled=true;}
    if(m_export){if(!m_export->cancelled)ReportUiTask(this,"SCL virtual circuit CSV","Cancelling");m_export->cancelled=true;}
    m_units.Cancel(); m_unitMember=NoNode;
}
void SclVirtualCircuitView::ClearResult()
{
    QScopedValueRollback<bool> updating(m_updating,true);
    m_result.reset(); m_selected.reset(); m_source=NoNode;m_unitSourceToRestore=NoNode;m_evidenceNodes.clear();m_baseRule.clear();m_graphPlan={};
    m_table->clearSelection(); m_table->setCurrentIndex({}); m_interaction->CancelRestore(); m_model->Reset(m_request.kind);
    m_scene->clear();m_graphStatus->clear();m_pageLabel->clear();
    m_properties->setPlainText(UiText("请选择一条虚回路记录")); m_evidence->clear();
    UpdateActions();
}
void SclVirtualCircuitView::SetContext(std::shared_ptr<const SclSnapshot> snapshot,NodeId ied)
{
    if(snapshot==m_snapshot && ied==m_ied) return;
    CancelWork(); m_hidden.reset(); m_restore.reset(); m_snapshot=std::move(snapshot); m_ied=ied;m_scopeReady=false;
    const auto kind=m_request.kind; m_request={}; m_request.kind=kind; m_request.focus.ied=ied; m_request.direction=DefaultDirection(kind);
    m_summary={};m_units.SetContext(m_snapshot);m_dirty=true;
    if(!m_model) return;
    m_summaryLabel->clear();ClearResult();RestoreControls();UpdateStatus();
    if(isVisible() && !m_suspended) Run();
}
void SclVirtualCircuitView::Cancel()
{
    if(m_snapshot && m_model) m_hidden=CurrentLocation();
    CancelWork(); m_suspended=true; m_dirty=true;
    if(m_model) ClearResult();
}
void SclVirtualCircuitView::Resume()
{
    m_suspended=false;
    if(!isVisible()) return;
    BuildControls();
    if(!m_snapshot || !m_dirty) return;
    if(m_hidden) {const auto location=*m_hidden; m_hidden.reset(); RestoreLocation(location);}
    else Run();
}
void SclVirtualCircuitView::hideEvent(QHideEvent* event) { Cancel(); QWidget::hideEvent(event); }
void SclVirtualCircuitView::showEvent(QShowEvent* event) { QWidget::showEvent(event); Resume(); }

void SclVirtualCircuitView::Open(SclVirtualPageKind kind,bool graph,std::optional<SclVirtualService> service,SclVirtualKey key)
{
    Location location; location.request.kind=kind; location.request.focus.ied=m_ied; location.request.direction=DefaultDirection(kind);
    location.request.service=service; location.request.key=key; location.graph=graph;
    if(m_snapshot) location.sha256=m_snapshot->analysis.sha256;
    RestoreLocation(location);
}
void SclVirtualCircuitView::Navigate(SclVirtualRequest request,bool graph)
{
    if(!m_snapshot) return; emit BeforeNavigate();
    {QScopedValueRollback<bool> navigating(m_navigating,true); Location location; location.sha256=m_snapshot->analysis.sha256;
        location.request=std::move(request); location.graph=graph;location.advanced=m_advancedButton->isChecked();RestoreLocation(location);}
    emit Navigated();
}
SclVirtualCircuitView::Location SclVirtualCircuitView::CurrentLocation() const
{
    if(m_hidden && !m_result) return *m_hidden;
    if(m_restore && !m_result) return *m_restore;
    Location location; if(m_snapshot) location.sha256=m_snapshot->analysis.sha256;
    location.request=m_request; location.graph=m_graphMode; location.selected=m_selected; location.source=m_source;
    if(!m_model) return location;
    const auto current=m_table->currentIndex(); location.column=current.isValid()?current.column():0;
    const int top=m_table->rowAt(0); if(top>=0 && top<m_model->rowCount()) {location.top=m_model->rows[top].key; location.topOffset=-m_table->rowViewportPosition(top);}
    location.horizontal=m_table->horizontalScrollBar()->value();location.advanced=m_advancedButton->isChecked();
    if(m_graphMode && m_scene && !m_scene->items().isEmpty()){location.graphScale=m_graph->transform().m11();location.graphCenter=m_graph->mapToScene(m_graph->viewport()->rect().center());}
    return location;
}
void SclVirtualCircuitView::RestoreLocation(const Location& location)
{
    if(!m_snapshot || (!location.sha256.isEmpty() && location.sha256!=m_snapshot->analysis.sha256)) return;
    BuildControls();
    CancelWork(); m_hidden.reset(); m_request=location.request; m_request.focus.ied=m_ied; m_graphMode=location.graph;
    m_restore=location; m_restore->request=m_request; m_dirty=true; ClearResult(); RestoreControls();
    {QSignalBlocker block(m_advancedButton);m_advancedButton->setChecked(location.advanced);m_advanced->setVisible(location.advanced);}
    if(isVisible() && !m_suspended) Run(true); else UpdateStatus();
}

void SclVirtualCircuitView::PopulateScope()
{
    const QSignalBlocker a(m_ap),s(m_server),d(m_ld),l(m_ln),from(m_sender),to(m_receiver);
    for(auto* c:{m_ap,m_server,m_ld,m_ln,m_sender,m_receiver}){c->clear(); c->addItem(UiText("全部"),NoNode);}
    if(!m_snapshot) return;
    const auto& snap=*m_snapshot; const auto& doc=*snap.analysis.document;
    auto add=[&](QComboBox* combo,NodeId node){if(combo->findData(node)<0) combo->addItem(NodeName(snap,node),node);};
    for(auto ied:snap.browse.ieds){add(m_sender,ied); add(m_receiver,ied);}
    if(ValidNode(&snap,m_ied)) for(auto n=doc.nodes[m_ied].firstChild;n!=NoNode;n=doc.nodes[n].nextSibling)
        if(doc.nodes[n].isScl() && doc.nodes[n].name=="AccessPoint") add(m_ap,n);
    QList<NodeId> servers;
    for(const auto& access:snap.mms.servers) {
        if(m_ied==NoNode || access.ied!=m_ied || (m_request.focus.accessPoint!=NoNode && access.accessPoint!=m_request.focus.accessPoint)) continue;
        const auto model=access.model.target(); if(model==NoNode) continue;
        if(!servers.contains(model)) {m_server->addItem(SclVirtualNodePath(snap,model)+QStringLiteral(" #%1").arg(doc.nodes[model].source.line),model);servers.append(model);}
    }
    std::sort(servers.begin(),servers.end());
    for(auto server:servers) {
        if(m_request.focus.server!=NoNode && m_request.focus.server!=server) continue;
        for(auto n=doc.nodes[server].firstChild;n!=NoNode;n=doc.nodes[n].nextSibling)
            if(doc.nodes[n].isScl() && doc.nodes[n].name=="LDevice") m_ld->addItem(SclVirtualNodePath(snap,n),n);
    }
    const auto ld=m_request.focus.logicalDevice;
    if(ValidNode(&snap,ld)) for(auto n=doc.nodes[ld].firstChild;n!=NoNode;n=doc.nodes[n].nextSibling)
        if(doc.nodes[n].isScl() && (doc.nodes[n].name=="LN" || doc.nodes[n].name=="LN0")) add(m_ln,n);
    for(auto pair:{qMakePair(m_ap,m_request.focus.accessPoint),qMakePair(m_server,m_request.focus.server),qMakePair(m_ld,m_request.focus.logicalDevice),
        qMakePair(m_ln,m_request.focus.logicalNode),qMakePair(m_sender,m_request.sender.ied),qMakePair(m_receiver,m_request.receiver.ied)}) SetCombo(pair.first,pair.second);
    m_ap->setEnabled(m_ied!=NoNode); m_server->setEnabled(m_ied!=NoNode); m_ld->setEnabled(m_ied!=NoNode); m_ln->setEnabled(ld!=NoNode);
    m_scopeReady=true;m_scopeOptions=m_request.focus;
}
void SclVirtualCircuitView::RestoreControls()
{
    QScopedValueRollback<bool> restoring(m_updating,true);
    if(!m_scopeReady || m_scopeOptions.ied!=m_request.focus.ied || m_scopeOptions.accessPoint!=m_request.focus.accessPoint
        || m_scopeOptions.server!=m_request.focus.server || m_scopeOptions.logicalDevice!=m_request.focus.logicalDevice)
        PopulateScope();
    SetCombo(m_ln,m_request.focus.logicalNode);SetCombo(m_sender,m_request.sender.ied);SetCombo(m_receiver,m_request.receiver.ied);
    SetCombo(m_route,int(m_request.kind)); SetCombo(m_direction,int(m_request.direction));
    SetCombo(m_service,m_request.service?int(*m_request.service):-1);
    if(auto* model=qobject_cast<QStandardItemModel*>(m_state->model()))for(int i=1;i<=2;++i)model->item(i)->setEnabled(m_request.kind==SclVirtualPageKind::Inputs);
    const int group=m_request.inputGroup?*m_request.inputGroup==SclVirtualInputGroup::Candidates?-2:
        *m_request.inputGroup==SclVirtualInputGroup::Other?-3:int(SclVirtualState::Confirmed):-1;
    SetCombo(m_state,m_request.inputGroup?group:m_request.state?int(*m_request.state):-1);
    SetCombo(m_severity,m_request.severity?int(*m_request.severity):-1); m_severity->setEnabled(m_request.kind==SclVirtualPageKind::Issues);
    {QSignalBlocker block(m_declaredService); m_declaredService->setCurrentIndex(m_request.declaredService ? qMax(1,m_declaredService->findData(*m_request.declaredService)):0);}
    {QSignalBlocker block(m_filter); m_filter->setText(m_request.text);}
    {QSignalBlocker block(m_self); m_self->setChecked(m_request.includeSelf);}
    m_scopeLabel->setText(UiText("FILE · 只读 · %1").arg(ScopeTitle())); m_scopeLabel->setToolTip(ScopeTitle());
    m_body->setCurrentIndex(m_graphMode?1:0); UpdateActions();
}
void SclVirtualCircuitView::ChangeScope(int level)
{
    auto request=m_request; auto& focus=request.focus;
    if(level==0){focus.accessPoint=m_ap->currentData().toInt(); focus.server=NoNode;}
    if(level<=1){if(level==1) focus.server=m_server->currentData().toInt(); focus.logicalDevice=NoNode;}
    if(level<=2){if(level==2) focus.logicalDevice=m_ld->currentData().toInt(); focus.logicalNode=NoNode;}
    if(level==3) focus.logicalNode=m_ln->currentData().toInt();
    request.key={}; request.offset=0; Navigate(request,m_graphMode);
}
void SclVirtualCircuitView::ChangeFilters()
{
    if(m_updating) return; auto request=m_request;
    request.sender.ied=m_sender->currentData().toInt(); request.receiver.ied=m_receiver->currentData().toInt();
    request.direction=SclVirtualDirection(m_direction->currentData().toInt());
    const int service=m_service->currentData().toInt(),state=m_state->currentData().toInt(),severity=m_severity->currentData().toInt();
    request.service=service<0?std::nullopt:std::optional(SclVirtualService(service));
    request.state=state<0?std::nullopt:std::optional(SclVirtualState(state));
    request.inputGroup=request.kind==SclVirtualPageKind::Inputs && state==-2?std::optional(SclVirtualInputGroup::Candidates):
        request.kind==SclVirtualPageKind::Inputs && state==-3?std::optional(SclVirtualInputGroup::Other):std::nullopt;
    request.severity=severity<0?std::nullopt:std::optional(SclVirtualSeverity(severity));
    request.declaredService=m_declaredService->currentIndex()==0?std::nullopt:std::optional(m_declaredService->currentData().toString());
    request.includeSelf=m_self->isChecked(); request.offset=0; Navigate(request,m_graphMode);
}

void SclVirtualCircuitView::Run(bool preserve)
{
    if(!m_snapshot || !isVisible() || m_suspended) {m_dirty=true; return;}
    if(!preserve) m_restore.reset();
    CancelWork(); ClearResult(); m_dirty=false; m_request.generation=m_generation;
    m_pending=m_request; m_status->setText(UiText("正在查询当前虚回路范围…")); UpdateActions(); Start();
}
void SclVirtualCircuitView::Start()
{
    if(m_active || !m_pending || !m_snapshot || m_suspended || !isVisible()) return;
    auto snapshot=m_snapshot; const auto request=*m_pending; m_pending.reset();
    const auto control=m_active=std::make_shared<TaskControl>();
    ReportUiTask(this,"SCL virtual circuit query","Running",[this]{CancelWork();UpdateActions();m_status->setText(UiText("查询或导出已取消，可调整筛选后重查。"));});
    auto* watcher=new QFutureWatcher<std::shared_ptr<Delivery>>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,snapshot,control,request]{
        const auto delivery=watcher->result(); watcher->deleteLater(); m_active.reset();
        ReportUiTask(this,"SCL virtual circuit query",control->cancelled?"Cancelled":delivery && delivery->page?(delivery->page->totalKnown()?"Completed":"Limited"):"Failed");
        if(!control->cancelled && snapshot==m_snapshot && request.generation==m_generation && isVisible() && !m_suspended){
            if(delivery && delivery->page && delivery->page->document==snapshot->analysis.document && delivery->page->sha256==snapshot->analysis.sha256
                && delivery->page->request.generation==request.generation){
                QScopedValueRollback<bool> updating(m_updating,true); m_result=delivery->page; m_summary=delivery->summary;m_graphPlan=std::move(delivery->graph);
                m_request=m_result->request; m_model->Reset(m_request.kind,std::move(delivery->rows));
                const auto columns=m_model->columns;for(int c=0;c<columns.size();++c){
                    const auto& key=columns[c].key;const bool shortValue=key=="fc"||key=="cdc"||key=="ordinal"||key=="service"||key.endsWith("Line")||key.endsWith("Inputs")||key.endsWith("Relations");
                    m_table->setColumnWidth(c,m_columnWidths.value(key,shortValue?95:key=="state"?180:165));}
                const auto saved=m_restore;
                if(saved){m_restore.reset(); const int row=Locate(saved->selected),top=Locate(saved->top);
                    const auto current=row<0?QModelIndex{}:m_model->index(row,qBound(0,saved->column,m_model->columnCount()-1));
                    m_interaction->RestorePosition(current,top<0?QModelIndex{}:m_model->index(top,0),saved->topOffset,saved->horizontal);
                    if(row>=0){m_table->setCurrentIndex(current);SelectRow(row,true);
                        if(m_evidenceNodes.contains(saved->source))m_source=saved->source;
                        else if(m_unitMember!=NoNode)m_unitSourceToRestore=saved->source;}
                }
                UpdateStatus(); UpdateActions(); DrawGraph();
                if(saved && m_graphMode && saved->graphScale>0){m_graph->resetTransform();m_graph->scale(saved->graphScale,saved->graphScale);m_graph->centerOn(saved->graphCenter);}
                emit LocationUpdated();
            } else {m_status->setText(UiText("虚回路查询失败，请重试。")); UpdateActions();}
        }
        Start(); UpdateActions();
    });
    watcher->setFuture(QtConcurrent::run([snapshot,request,control]()->std::shared_ptr<Delivery>{
        try {auto delivery=std::make_shared<Delivery>(); auto page=QuerySclVirtualCircuits(*snapshot,request,control.get());
            delivery->rows.reserve(SclVirtualRowCount(page));
            for(int row=0;row<SclVirtualRowCount(page);++row){checkpoint(control.get()); delivery->rows.push_back(PresentSclVirtualRow(*snapshot,page,row));}
            delivery->summary=SummarizeSclVirtualCircuits(*snapshot,control.get());
            delivery->graph=BuildSclVirtualGraph(*snapshot,page,-1,control.get());delivery->page=std::make_shared<const SclVirtualPage>(std::move(page)); return delivery;
        } catch(...) {return {};}
    }));
}
QString SclVirtualCircuitView::ScopeTitle() const
{
    if(!m_snapshot) return UiText("尚无文档");
    auto path=SclVirtualScopePath(*m_snapshot,m_request.focus); if(path.isEmpty()) path=UiText("整个工程");
    if(m_request.focus.accessPoint==NoNode)path+=UiText(" · AP 全部");
    if(m_request.focus.server==NoNode)path+=UiText(" · Server 全部");
    return path;
}
void SclVirtualCircuitView::UpdateStatus()
{
    if(!m_snapshot){m_status->setText(UiText("打开 SCL 文件以查阅虚端子和虚回路。"));m_summaryLabel->clear();m_pageLabel->clear();return;}
    if(!m_result){m_status->setText(UiText("等待当前范围查询"));m_pageLabel->clear();return;}
    const auto& page=*m_result;
    const auto link=[](const QString& key,const QString& caption){return QStringLiteral("<a href='%1'>%2</a>").arg(key,caption.toHtmlEscaped());};
    m_summaryLabel->setText((QStringList{UiText("全工程")+QStringLiteral(" · IED %1").arg(m_summary.ieds),link("inputs",UiText("输入 %1").arg(m_summary.declaredInputs)),
        link("goose",QStringLiteral("GOOSE %1").arg(m_summary.gooseStreams)),link("sv",QStringLiteral("SV %1").arg(m_summary.svStreams)),
        link("outputs",UiText("输出出现项 %1").arg(m_summary.outputOccurrences+m_summary.unsupportedOutputOccurrences)),link("confirmed",UiText("明确输入 %1").arg(m_summary.confirmedInputs)),
        link("candidate",UiText("候选输入 %1").arg(m_summary.candidateInputs)),link("other",UiText("其他输入 %1").arg(m_summary.otherInputs))}).join(" · ")
        +(m_summary.unsupportedStreams?UiText(" · 未覆盖发布流 %1 / 输出 %2").arg(m_summary.unsupportedStreams).arg(m_summary.unsupportedOutputOccurrences):QString{})
        +(m_summary.declarationsComplete && m_summary.relationsComplete?QString{}:UiText(" · 覆盖受限")));
    m_summaryLabel->setToolTip(UiText("计数为全工程，点击按当前装置范围查阅。"));
    QString status=page.totalKnown()?UiText("当前范围 %1 条匹配").arg(page.totalMatches):UiText("当前范围已观察 %1 条，覆盖或工作预算受限").arg(page.totalMatches);
    if(!page.validScope) status=UiText("当前作用域无效，请清除筛选或重新选择范围。");
    else if(page.totalMatches==0 && page.totalKnown()) status+=UiText(" · 当前范围无匹配记录");
    if(page.request.key.input!=NoNode || page.request.key.control!=NoNode || page.request.key.member!=NoNode)
        status+=UiText(" · 已沿选中端子或成员追踪");
    if(page.request.signal) status+=UiText(" · 同源信号全部发布出现项");
    if(page.request.kind==SclVirtualPageKind::Devices && page.unresolvedInputs) status+=UiText(" · %1 个输入尚无可绘制关系，可在信号级列表查看").arg(page.unresolvedInputs);
    m_status->setText(status); m_pageLabel->setText(UiText("%1–%2 / %3 行").arg(SclVirtualRowCount(page)?page.request.offset+1:0)
        .arg(page.request.offset+SclVirtualRowCount(page)).arg(page.totalKnown()?QString::number(page.totalMatches):QStringLiteral("≥%1").arg(page.totalMatches)));
}
void SclVirtualCircuitView::UpdateActions()
{
    const bool ready=bool(m_result), selected=HasSelection();
    m_prev->setEnabled(ready && m_request.offset>0); m_next->setEnabled(ready && m_result->nextOffset>=0);
    m_trace->setEnabled(selected && m_request.kind!=SclVirtualPageKind::Issues);
    m_trace->setText(m_request.kind==SclVirtualPageKind::Inputs?UiText("查来源"):m_request.kind==SclVirtualPageKind::Outputs?UiText("查去向"):UiText("查看信号级关系"));
    m_original->setEnabled(selected && SelectedNode()!=NoNode); m_graphButton->setEnabled(ready && (m_request.kind==SclVirtualPageKind::Devices || m_request.kind==SclVirtualPageKind::Relations));
    m_sameSignal->setVisible(m_request.kind==SclVirtualPageKind::Outputs);m_sameSignal->setEnabled(selected && m_request.kind==SclVirtualPageKind::Outputs
        && SclVirtualSignalForMember(*m_snapshot,m_model->rows[SelectedRow()].key.terminal.member).has_value());
    m_graphButton->setText(m_graphMode?UiText("列表"):UiText("关系图")); m_coverage->setVisible(m_request.kind==SclVirtualPageKind::Issues);
    m_coverage->setEnabled(ready && !m_result->ruleCoverage.empty());
    m_exportButton->setEnabled(ready && !m_export);m_exportPage->setEnabled(ready && !m_export); m_exportAll->setEnabled(ready && m_result->totalKnown() && !m_export);
    m_cancel->setEnabled(bool(m_active)||bool(m_pending)||m_delay.isActive()||bool(m_export));
}
int SclVirtualCircuitView::Locate(const std::optional<SclVirtualRowKey>& key) const
{
    if(!key) return -1;
    for(int row=0;row<m_model->rowCount();++row) if(m_model->rows[row].key==*key) return row;
    return -1;
}
int SclVirtualCircuitView::SelectedRow() const {return m_result?Locate(m_selected):-1;}
bool SclVirtualCircuitView::HasSelection() const {return SelectedRow()>=0;}
NodeId SclVirtualCircuitView::SelectedNode() const
{
    const auto row=SelectedRow(); if(row<0) return NoNode; const auto& key=m_model->rows[row].key;
    if(key.terminal.input!=NoNode) return key.terminal.input;
    if(key.terminal.member!=NoNode) return key.terminal.member;
    if(key.issueNode!=NoNode) return key.issueNode;
    if(key.sender!=NoNode) return key.sender;
    return key.terminal.control;
}
QString SclVirtualCircuitView::SelectionTitle() const
{
    const auto row=SelectedRow(); if(row<0) return {};
    const auto& v=m_model->rows[row]; const auto& key=v.key;
    if(m_request.kind==SclVirtualPageKind::Devices) return v.cells.value(0)+" → "+v.cells.value(1)+" · "+v.cells.value(2);
    if(m_request.kind==SclVirtualPageKind::Issues) return key.rule+" · "+v.cells.value(3);
    if(m_request.kind==SclVirtualPageKind::Relations){const auto& relation=m_result->relations[row];
        return (relation.output?relation.output->sourceReference:relation.input.declaredSource)+" → "+relation.input.receiver.path+" · "+relation.input.intAddr;}
    if(key.terminal.member!=NoNode) return SclVirtualNodePath(*m_snapshot,key.terminal.control)+QStringLiteral(" · FCDA #%1").arg(key.terminal.ordinal)
        +" · "+m_result->outputs[row].sourceReference;
    return v.cells.value(0)+" · "+v.cells.value(1);
}
void SclVirtualCircuitView::SelectRow(int row,bool restoring)
{
    m_unitSourceToRestore=NoNode;
    if(!m_result || row<0 || row>=m_model->rowCount()) {m_selected.reset();m_source=NoNode;ShowSelection();UpdateActions();return;}
    m_selected=m_model->rows[row].key; m_source=SelectedNode(); ShowSelection(); UpdateActions(); HighlightGraph();
    if(!restoring){emit RecordSelected();emit LocationUpdated();}
}

void SclVirtualCircuitView::ShowSelection()
{
    m_evidenceNodes.clear();m_baseRule.clear();m_units.Cancel();m_unitMember=NoNode;
    const int row=SelectedRow(); if(row<0 || !m_snapshot){m_properties->setPlainText(UiText("请选择一条虚回路记录"));m_evidence->clear();return;}
    const auto& snap=*m_snapshot; const auto& doc=*snap.analysis.document; const auto& v=m_model->rows[row];
    QStringList properties; for(int i=0;i<m_model->columns.size();++i) {
        const auto& column=m_model->columns[i];auto value=v.cells.value(i); if(column.authorText) value=UiHuman(value);
        properties<<UiHuman(column.label)+QStringLiteral("  ")+TextValue(value);
    }
    QString evidence; auto add=[&](const QString& label,NodeId node){if(!ValidNode(&snap,node)) return;
        m_evidenceNodes.insert(node); evidence+=QStringLiteral("<p><b>%1</b><br>%2 · %3 <a href='%4'>%5</a></p>")
            .arg(label.toHtmlEscaped(),TextValue(SclVirtualNodePath(snap,node)).toHtmlEscaped(),UiText("原文行 %1").arg(doc.nodes[node].source.line),QString::number(node),UiText("原文"));};
    auto raw=[&](NodeId node){if(!ValidNode(&snap,node)) return;
        const auto& n=doc.nodes[node]; for(int i=n.firstAttribute;i<n.firstAttribute+n.attributeCount;++i){const auto& attribute=doc.attributes[i];
            properties<<attribute.name+QStringLiteral(" = ")+TextValue(attribute.value);}};
    auto descriptions=[&](const SclDescription& value){for(const auto& field:value.fields){
        const auto label=UiHuman(SclDescriptionLabel(field.source)); properties<<label+QStringLiteral("  ")+TextValue(field.value);
        add(label,field.node); for(auto candidate:field.candidates) add(label+UiText(" · 候选"),candidate);}};
    auto input=[&](const SclVirtualInput& item){
        properties<<UiText("接收端期望类型未确认")<<UiText("源数据解析 %1").arg(ReferenceStateText(item.dataState))
            <<UiText("源控制解析 %1").arg(item.controlState?ReferenceStateText(*item.controlState):UiText("未声明"))
            <<QStringLiteral("FC %1 · CDC %2 · bType %3 · %4").arg(item.sourceFc,item.sourceCdc,item.sourceBasicType,UiHuman(SclVirtualShapeText(item.sourceShape)));
        properties<<UiText("明确关系 %1 · 候选关系 %2 · 源控制候选 %3 · 发布候选 %4").arg(item.confirmedRelations).arg(item.candidateRelations).arg(item.sourceControlCandidateCount).arg(item.publisherCandidateCount);
        add(UiText("接收声明"),item.key.input); raw(item.key.input); add(UiText("接收逻辑节点"),item.receiver.logicalNode);
        add(UiText("源逻辑节点"),item.source.logicalNode); add(UiText("源控制块"),item.sourceControl); add(UiText("源类型"),item.sourceType); add(UiText("源模板成员"),item.sourceMember);
        for(auto control:item.sourceControlCandidates) add(UiText("源控制候选"),control);
        for(auto control:item.publisherCandidates) add(UiText("发布候选"),control);
        if(item.sourceControlCandidateCount>int(item.sourceControlCandidates.size()) || item.publisherCandidateCount>int(item.publisherCandidates.size()))
            properties<<UiText("候选证据预览受限，可沿信号级关系继续分页查阅。");
        descriptions(item.sourceDescription);
    };
    auto output=[&](const SclVirtualOutput& item){
        properties<<UiText("成员解析 %1").arg(ReferenceStateText(item.memberState))<<QStringLiteral("Domain %1\nItem %2\ncomponent %3").arg(item.mmsDomain,item.mmsItem,item.component);
        properties<<UiText("网络端点 %1 · 原始标识 %2").arg(item.endpointCount).arg(item.identifier);
        add(UiText("发布控制块"),item.key.control); raw(item.key.control); add(UiText("数据集"),item.dataSet); add(UiText("发送成员 FCDA"),item.key.member); raw(item.key.member);
        add(UiText("源逻辑节点"),item.signal.logicalNode); add(UiText("源类型"),item.sourceType); add(UiText("源模板成员"),item.sourceMember);
        for(auto endpoint:item.endpoints){add(UiText("网络端点"),endpoint); raw(endpoint);
            for(auto n=doc.nodes[endpoint].firstChild;n!=NoNode;n=doc.nodes[n].nextSibling) if(doc.nodes[n].isScl() && doc.nodes[n].name=="Address"){
                add(UiText("网络地址"),n); for(auto p=doc.nodes[n].firstChild;p!=NoNode;p=doc.nodes[p].nextSibling) if(doc.nodes[p].isScl() && doc.nodes[p].name=="P"){
                    properties<<doc.attribute(p,"type")+QStringLiteral(" = ")+TextValue(doc.nodes[p].text);add(doc.attribute(p,"type"),p);}}}
        if(item.endpointCount>int(item.endpoints.size())) properties<<UiText("网络端点预览受限，请查看原文。");
        descriptions(item.description); RequestUnits(item.key.member,item.key.ordinal);
    };
    switch(m_request.kind) {
    case SclVirtualPageKind::Inputs: input(m_result->inputs[row]); break;
    case SclVirtualPageKind::Outputs: output(m_result->outputs[row]); break;
    case SclVirtualPageKind::Relations: {const auto& item=m_result->relations[row];input(item.input); if(item.output) output(*item.output);break;}
    case SclVirtualPageKind::Devices: {const auto& item=m_result->devices[row];add(UiText("发送 IED"),item.sender);add(UiText("接收 IED"),item.receiver);break;}
    case SclVirtualPageKind::Issues: {const auto& item=m_result->issues[row];add(UiText("主要依据"),item.node);raw(item.node);
        for(auto node:item.related) add(UiText("相关依据"),node);
        m_baseRule=item.baseRule;if(!m_baseRule.isEmpty())evidence+=QStringLiteral("<p><a href='base-rule'>%1 (%2)</a></p>")
            .arg(UiText("按根因规则查文件问题").toHtmlEscaped(),m_baseRule.toHtmlEscaped());break;}
    }
    m_properties->setPlainText(properties.join('\n')); m_evidence->setHtml(evidence); if(m_source==NoNode) m_source=SelectedNode();
}
void SclVirtualCircuitView::RequestUnits(NodeId member,int ordinal)
{
    if(member==NoNode || !m_snapshot) return;
    const auto reference=m_snapshot->mmsIndex.memberReferences.constFind(member);
    if(reference==m_snapshot->mmsIndex.memberReferences.cend() || m_snapshot->analysis.references[*reference].memberOrdinal!=ordinal)return;
    m_unitMember=member; SclUnitRequest request; request.target.kind=SclMmsQueryKind::ObjectEvidence;
    request.target.identityDocument=m_snapshot->analysis.document; request.target.key.kind=SclMmsRecordKind::Member;
    request.target.key.node=member;request.target.key.record=*reference; request.target.key.ordinal=ordinal; m_unitGeneration=m_units.Query(request);
}
std::shared_ptr<const SclUnitPresentation> SclVirtualCircuitView::Units() const
{
    const auto result=m_units.result(); return result && result->snapshot==m_snapshot && result->requestId==m_unitGeneration &&
        result->request.target.key.node==m_unitMember && HasSelection()?result->presentation:nullptr;
}
void SclVirtualCircuitView::ShowSource(NodeId node)
{
    if(!HasSelection() || !ValidNode(m_snapshot.get(),node) || (!m_evidenceNodes.contains(node) && node!=SelectedNode())) return;
    m_source=node; emit OpenEvidence(); emit LocationUpdated();
}
void SclVirtualCircuitView::OpenUnitSource(NodeId node)
{
    const auto units=Units();
    if(!units || !ValidNode(m_snapshot.get(),node) || !std::any_of(units->fields.begin(),units->fields.end(),[node](const auto& field){return field.evidence.node==node;}))return;
    m_evidenceNodes.insert(node);ShowSource(node);
}
void SclVirtualCircuitView::Trace()
{
    const int row=SelectedRow(); if(row<0) return;
    auto request=m_request; request.kind=SclVirtualPageKind::Relations; request.offset=0; request.text.clear(); request.state.reset(); request.severity.reset();
    request.declaredService.reset(); request.sender={}; request.receiver={}; request.key={};request.signal.reset();request.inputGroup.reset();
    const auto& key=m_model->rows[row].key;
    if(m_request.kind==SclVirtualPageKind::Inputs){request.key.input=key.terminal.input;request.direction=SclVirtualDirection::Incoming;}
    else if(m_request.kind==SclVirtualPageKind::Outputs){request.key=key.terminal;request.direction=SclVirtualDirection::Outgoing;}
    else if(m_request.kind==SclVirtualPageKind::Devices){request.sender.ied=key.sender;request.receiver.ied=key.receiver;request.service=key.service;request.direction=SclVirtualDirection::Either;}
    else if(m_request.kind==SclVirtualPageKind::Relations){request.key=key.terminal;request.direction=SclVirtualDirection::Either;}
    else return;
    // A terminal drill-down follows the exact key, even if the prior view's
    // service or direction filter was responsible for a candidate being shown.
    if(m_request.kind!=SclVirtualPageKind::Devices) {request.service.reset();request.focus={};request.focus.ied=m_ied;request.direction=SclVirtualDirection::Either;}
    Navigate(request,false);
}
void SclVirtualCircuitView::SameSignal()
{
    if(m_request.kind!=SclVirtualPageKind::Outputs || !HasSelection()) return;
    auto signal=SclVirtualSignalForMember(*m_snapshot,m_model->rows[SelectedRow()].key.terminal.member);if(!signal)return;
    auto request=m_request;request.key={};request.signal=std::move(signal);request.service.reset();request.state.reset();request.text.clear();
    request.sender={};request.receiver={};request.declaredService.reset();request.offset=0;request.direction=SclVirtualDirection::Outgoing;
    Navigate(request,false);
}
void SclVirtualCircuitView::ShowGraph()
{
    if(!m_result) return;
    emit BeforeNavigate();m_graphMode=!m_graphMode;m_body->setCurrentIndex(m_graphMode?1:0);DrawGraph();UpdateActions();emit Navigated();
}
void SclVirtualCircuitView::HighlightGraph()
{
    if(!m_graphMode || m_updating) return;
    QScopedValueRollback<bool> updating(m_updating,true);const int row=SelectedRow();
    for(auto* item:m_scene->items()) if(item->flags().testFlag(QGraphicsItem::ItemIsSelectable) && item->data(0).isValid())
        item->setSelected(item->data(0).toInt()==row);
}
void SclVirtualCircuitView::DrawGraph()
{
    QScopedValueRollback<bool> updating(m_updating,true);m_scene->clear();
    if(!m_graphMode || !m_result || !m_snapshot) return;
    const QColor text=palette().color(QPalette::Text),panel=palette().color(QPalette::Base),accent=palette().color(QPalette::Link);
    auto node=[&](const QPointF& pos,const QString& caption,NodeId focusIed){auto* item=m_scene->addRect(QRectF(pos,QSizeF(164,52)),QPen(accent,1.5),QBrush(panel));
        auto* label=m_scene->addText(fontMetrics().elidedText(caption,Qt::ElideRight,155));label->setDefaultTextColor(text);label->setTextWidth(156);
        label->setPos(pos+QPointF(4,2));const auto tooltip=caption.toHtmlEscaped()+(focusIed==NoNode?QString{}:UiText("<br>双击聚焦 IED"));
        label->setToolTip(tooltip);item->setToolTip(tooltip);
        if(focusIed!=NoNode){item->setData(1,focusIed);label->setData(1,focusIed);}return item;};
    const auto edge=[&](QPointF from,QPointF to,const QString& label,bool confirmed,int row, qreal offset=0){
        QPainterPath path(from); if(from==to){path.cubicTo(from+QPointF(110,-60),from+QPointF(110,60),to+QPointF(0,15));to+=QPointF(0,15);} else {
            const QPointF center=(from+to)/2+QPointF(0,offset); path.quadTo(center,to);}
        auto* line=m_scene->addPath(path,QPen(accent,2,confirmed?Qt::SolidLine:Qt::DashLine));line->setData(0,row);line->setFlag(QGraphicsItem::ItemIsSelectable);
        line->setToolTip(label.toHtmlEscaped()); line->setSelected(row==SelectedRow());
        const auto previous=path.pointAtPercent(0.94); const QLineF tangent(previous,to); if(tangent.length()>0){const double angle=std::atan2(to.y()-previous.y(),to.x()-previous.x());
            QPolygonF arrow{to,to-QPointF(std::cos(angle-0.5)*12,std::sin(angle-0.5)*12),to-QPointF(std::cos(angle+0.5)*12,std::sin(angle+0.5)*12)};
            m_scene->addPolygon(arrow,QPen(accent),QBrush(accent))->setData(0,row);}
        if(!label.isEmpty()){auto* caption=m_scene->addText(label);caption->setDefaultTextColor(text);caption->setTextWidth(200);
            caption->setPos(path.pointAtPercent(0.5)+QPointF(-100,-22+offset*0.22));caption->setData(0,row);caption->setFlag(QGraphicsItem::ItemIsSelectable);caption->setSelected(row==SelectedRow());}
    };
    // Full-page coordinates were prepared in the query worker. When the user
    // explicitly selects a single row in an unfocused list, project that edge.
    const auto single=m_graphPlan.drawnRows==0 && HasSelection()?BuildSclVirtualGraph(*m_snapshot,*m_result,SelectedRow()):SclVirtualGraphPlan{};
    const auto& plan=single.drawnRows ? single : m_graphPlan;
    for(const auto& entry:plan.nodes) node(entry.position,entry.caption,entry.focusIed);
    for(const auto& entry:plan.edges) edge(entry.from,entry.to,UiHuman(entry.caption),entry.confirmed,entry.row,entry.offset);
    const int drawn=plan.drawnRows,shown=plan.pageRows,drawnEdges=int(plan.edges.size());
    if(drawn==0) m_graphStatus->setText(m_request.kind==SclVirtualPageKind::Devices?UiText("选择焦点 IED 后显示入向和出向关系；全部设备边可在列表查阅。"):
        UiText("请在列表选择有发布成员的信号关系；未定位源保留在列表中。"));
    else m_graphStatus->setText(UiText("已绘制 %1 / 当前页 %2 · 未绘制 %3 · 边 %4 · 实线明确 / 虚线候选").arg(drawn).arg(shown).arg(shown-drawn).arg(drawnEdges)
        +(m_request.kind==SclVirtualPageKind::Devices?UiText(" · 输入数 / 关系数"):QString{}));
    m_scene->setSceneRect(m_scene->itemsBoundingRect().adjusted(-20,-20,20,20)); m_graph->resetTransform();
    if(drawn) {
        m_graph->fitInView(m_scene->sceneRect(),Qt::KeepAspectRatio);
        // For a tall fan-out, fitting the entire scene makes node labels and
        // edge hit areas unusably small. Start at a readable local view; the
        // explicit Fit action remains available for an overview.
        if(plan.nodes.size()>8 && m_graph->transform().m11()<0.75) {
            m_graph->resetTransform();
            m_graph->scale(0.75,0.75);
            m_graph->centerOn(plan.nodes.front().position+QPointF(82,26));
        }
    }
}
void SclVirtualCircuitView::RequestExport(bool allMatches)
{
    if(!m_result || m_export) return;
    const auto path=QFileDialog::getSaveFileName(this,UiText("导出虚回路 CSV"),{},QStringLiteral("CSV (*.csv)"),nullptr,QFileDialog::DontConfirmOverwrite);
    if(!path.isEmpty()) ExportTo(path,allMatches);
}
void SclVirtualCircuitView::ExportTo(const QString& path,bool allMatches)
{
    if(!m_result || !m_snapshot || m_export) return;
    const auto snapshot=m_snapshot;const auto page=m_result;const auto control=m_export=std::make_shared<TaskControl>();
    const SclVirtualExportContext context{DisplayLocale(),DisplayOffsetMetadata()};
    ReportUiTask(this,"SCL virtual circuit CSV","Running",[this]{if(m_export){m_export->cancelled=true;ReportUiTask(this,"SCL virtual circuit CSV","Cancelling");}});
    auto* watcher=new QFutureWatcher<QString>(this);UpdateActions();
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,snapshot,control]{const auto error=watcher->result();watcher->deleteLater();m_export.reset();UpdateActions();
        ReportUiTask(this,"SCL virtual circuit CSV",control->cancelled?"Cancelled":error.isEmpty()?"Completed":"Failed");
        if(snapshot==m_snapshot && isVisible() && !control->cancelled){m_status->setText(error.isEmpty()?UiText("CSV 已导出"):UiHuman(error));emit ExportFinished(error);}
    });
    watcher->setFuture(QtConcurrent::run([snapshot,page,path,allMatches,control,context]{return ExportSclVirtualCsv(*snapshot,*page,path,allMatches,control.get(),context);}));
}
void SclVirtualCircuitView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if(!m_model || !m_graph || !m_scene) return;
    if(event->type()==QEvent::LanguageChange){
        for(auto* combo:{m_ap,m_server,m_ld,m_ln,m_sender,m_receiver,m_declaredService}) if(combo->count())combo->setItemText(0,UiText("全部"));
        m_declaredService->setItemText(1,UiText("未声明 / 空值"));m_scopeLabel->setText(UiText("FILE · 只读 · %1").arg(ScopeTitle()));
        m_model->Retranslate();UpdateStatus();UpdateActions();
        if(HasSelection()) {const int prop=m_properties->verticalScrollBar()->value(),evidence=m_evidence->verticalScrollBar()->value();
            ShowSelection();m_properties->verticalScrollBar()->setValue(prop);m_evidence->verticalScrollBar()->setValue(evidence);}
        if(m_graphMode){const auto transform=m_graph->transform();const auto center=m_graph->mapToScene(m_graph->viewport()->rect().center());DrawGraph();m_graph->setTransform(transform);m_graph->centerOn(center);}
    }
    if(event->type()==QEvent::PaletteChange) DrawGraph();
}
}
