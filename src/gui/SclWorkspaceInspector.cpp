#include "UiLiveTranslations.hpp"
#include "UiText.hpp"
#include "SclWorkspace.hpp"
#include "SclUnitButton.hpp"
#include "SclUnitPresentation.hpp"
#include <QAbstractItemView>
#include <QFileInfo>
#include <QLabel>
#include <QTextBrowser>
#include <QTableView>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include <QToolButton>
#include <QMenu>
#include <QWidgetAction>
#include <QTreeView>
#include <QVBoxLayout>

namespace iec61850sim {
void SclWorkspace::CreateInspectorContext(QWidget* host,QVBoxLayout* layout) {
    m_inspectorIdentity=new QLabel(host); m_inspectorIdentity->setObjectName("SclInspectorIdentity");
    m_inspectorScope=new QLabel(host); m_inspectorScope->setObjectName("SclInspectorScope");
    for(auto* label:{m_inspectorIdentity,m_inspectorScope}) {
        label->setTextFormat(Qt::PlainText); label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); layout->addWidget(label);
    }
    m_inspectorIdentity->setText(UiText("请选择一条记录"));
    m_inspectorScope->setText(UiText("FILE · 只读 · 尚无文档"));
    m_fullIdentityButton=new QToolButton(host); m_fullIdentityButton->setObjectName("SclInspectorFullIdentity");
    m_fullIdentityButton->setText(UiText("完整身份")); m_fullIdentityButton->setPopupMode(QToolButton::InstantPopup);
    m_fullIdentityButton->setMinimumHeight(28);
    auto* identityMenu=new QMenu(m_fullIdentityButton); m_fullIdentityButton->setMenu(identityMenu);
    m_fullIdentity=new QPlainTextEdit(identityMenu); m_fullIdentity->setReadOnly(true);
    m_fullIdentity->setFixedSize(360,180); m_fullIdentity->setObjectName("SclInspectorFullIdentityText");
    auto* identityAction=new QWidgetAction(identityMenu); identityAction->setDefaultWidget(m_fullIdentity); identityMenu->addAction(identityAction);
    layout->addWidget(m_fullIdentityButton,0,Qt::AlignLeft);
    auto* page=new QWidget(m_inspector);
    auto* unitsLayout=new QVBoxLayout(page); unitsLayout->setContentsMargins(4,4,4,4);
    m_inspectorUnits=new SclUnitButton(page); m_inspectorUnits->setObjectName("SclInspectorUnitActions");
    m_inspectorUnits->setMinimumHeight(28);
    unitsLayout->addWidget(m_inspectorUnits,0,Qt::AlignLeft);
    m_unitDetails=new QTextBrowser(page); m_unitDetails->setObjectName("SclInspectorUnitDetails");
    m_unitDetails->setOpenLinks(false); m_unitDetails->setMinimumSize(0,0);
    unitsLayout->addWidget(m_unitDetails,1); m_inspector->ShowContent(InspectorPage::Units,page);
    connect(m_inspectorUnits,&SclUnitButton::OpenTrace,this,&SclWorkspace::OpenReferenceTrace);
    connect(m_inspectorUnits,&SclUnitButton::OpenEvidence,this,[this](int node,const QString& label) {
        if(m_taskBrowser->IsVirtualPage() && m_tableModes->currentIndex()==1 && m_centerPages->currentWidget()==m_tableModes){
            m_taskBrowser->View()->VirtualView()->OpenUnitSource(node);return;
        }
        RememberView(); Select(node,false,-1,true); m_signalEvidence=label;
        RefreshSourcePreview(); RememberView();
    });
    SetInspectorUnits(nullptr,UiText("请选择一条记录；尚未取得单位证据。"));
}

void SclWorkspace::SetInspectorUnits(std::shared_ptr<const SclUnitPresentation> units,const QString& empty) {
    if(m_unitDetails->property("UnitContextReady").toBool() && units==m_presentedUnits
        && (units || m_unitDetails->property("UnitEmpty").toString()==empty)) return;
    m_unitDetails->setProperty("UnitContextReady",true); m_unitDetails->setProperty("UnitEmpty",empty);
    m_presentedUnits=units; const auto epoch=++m_inspectorEpoch;
    if(!units || !m_snapshot) {
        m_inspectorUnits->Clear(); m_unitDetails->setPlainText(empty); return;
    }
    const auto snapshot=m_snapshot;
    auto* mms=m_taskBrowser->View()->MmsView();
    const bool business=m_tableModes->currentIndex()==1;
    const bool mmsContext=business && m_taskBrowser->IsMmsPage();
    const bool signalContext=business && m_taskBrowser->IsSignalPage();
    const bool virtualContext=business && m_taskBrowser->IsVirtualPage();
    auto* virtualView=m_taskBrowser->View()->VirtualView(); const auto virtualResult=virtualView->Result();
    const auto mmsRevision=mms->ContextRevision();
    const auto selected=m_selected; const auto evidenceId=m_advancedEvidenceId;
    QAbstractItemView* source=m_tree;
    if(m_tableModes->currentIndex()==1) source=m_taskBrowser->IsMmsPage()
        ? m_taskBrowser->View()->MmsView()->Fields() : virtualContext?virtualView->Table():m_taskBrowser->View()->Table();
    m_inspectorUnits->Set(snapshot,units,source,[this,snapshot,units,epoch,mms,mmsContext,signalContext,virtualContext,virtualView,virtualResult,mmsRevision,selected,evidenceId] {
        if(m_snapshot!=snapshot || m_presentedUnits!=units || m_inspectorEpoch!=epoch) return false;
        if(mmsContext) return m_tableModes->currentIndex()==1 && m_taskBrowser->IsMmsPage()
            && mms->ContextRevision()==mmsRevision && mms->Units()==units;
        if(signalContext) return m_tableModes->currentIndex()==1 && m_taskBrowser->IsSignalPage()
            && m_taskBrowser->Units()==units && m_taskBrowser->View()->Table()->isEnabled();
        if(virtualContext) return m_tableModes->currentIndex()==1 && m_taskBrowser->IsVirtualPage()
            && virtualView->Result()==virtualResult && virtualView->Units()==units;
        return m_tableModes->currentIndex()==0 && m_selected==selected && m_advancedEvidenceId==evidenceId;
    },!virtualContext);
    QString html=QStringLiteral("<h3>%1</h3><p>%2</p>").arg(UiHuman(units->summary).toHtmlEscaped(),UiHuman(units->status).toHtmlEscaped());
    for(const auto& field:units->fields) {
        html+=QStringLiteral("<p><b>%1</b><br>%2<br>%3</p>").arg(UiHuman(field.label).toHtmlEscaped(),
            field.present ? UiRawHtml(field.value) : UiText("未声明").toHtmlEscaped(),UiHuman(field.explanation).toHtmlEscaped());
    }
    if(units->limited) html+=UiText("<p>单位证据受限；不能作为完整结论。</p>");
    UiSetHtml(m_unitDetails,html);
}

void SclWorkspace::RefreshInspectorContext() {
    if(m_closing || !m_inspectorIdentity || !m_structureEvidence || !m_signalBasis) return;
    auto* mms=m_taskBrowser->View()->MmsView();
    const bool guide=m_navigationGuide && m_centerPages->currentWidget()==m_navigationGuide;
    const bool business=m_tableModes->currentIndex()==1 && !guide;
    const bool mmsContext=business && m_taskBrowser->IsMmsPage();
    const bool signal=business && m_taskBrowser->IsSignalPage();
    auto* virtualView=m_taskBrowser->View()->VirtualView();
    const bool virtualContext=business && m_centerPages->currentWidget()==m_tableModes && m_taskBrowser->IsVirtualPage();
    const bool available=m_snapshot && !guide;
    QString identity=UiText("请选择一条记录");
    if(available && m_selected>=0 && m_selected<int(m_snapshot->analysis.document->nodes.size())) {
        const auto& doc=*m_snapshot->analysis.document; const auto& node=doc.nodes[m_selected];
        auto name=doc.attribute(m_selected,"name"); if(name.isEmpty()) name=doc.attribute(m_selected,"id");
        identity=node.name+(name.isEmpty() ? QString() : " · "+name);
    }
    if(mmsContext) identity=mms->Selected() ? mms->SelectionTitle() : UiText("请选择一条 MMS 记录");
    if(signal) identity=m_taskBrowser->SignalPath().isEmpty() ? UiText("请选择一个信号") : m_taskBrowser->SignalPath();
    if(virtualContext) identity=virtualView->HasSelection()?virtualView->SelectionTitle():UiText("请选择一条虚回路记录");
    QString scope=!m_snapshot ? UiText("尚无文档") : m_ied==Scl::NoNode ? UiText("整个工程")
        : QStringLiteral("IED %1").arg(m_snapshot->analysis.document->attribute(m_ied,"name"));
    if(mmsContext && m_snapshot) {
        const auto request=mms->CurrentLocation().request;
        scope=request.kind==SclMmsQueryKind::Search ? UiText("整个工程 · MMS 搜索") : scope;
        scope+=request.scope.accessPoint==Scl::NoNode ? UiText(" · AP 全部")
            : QStringLiteral(" · AP %1").arg(m_snapshot->analysis.document->attribute(request.scope.accessPoint,"name"));
        scope+=request.scope.server==Scl::NoNode ? UiText(" · Server 全部")
            : QStringLiteral(" · Server #%1").arg(request.scope.server);
    } else if(virtualContext) scope=virtualView->ScopeTitle();
    else scope+=UiText(" · AP / Server 不适用");
    const auto provenance=UiText("FILE · 只读%1").arg(mmsContext || signal || virtualContext
        ? UiText(" · DERIVED 类型/规则投影") : QString());
    QString full=identity+'\n'+provenance+'\n'+scope;
    if(m_snapshot) full+='\n'+m_snapshot->path+UiText("\n快照 SHA-256：")+QString::fromLatin1(m_snapshot->analysis.sha256.toHex());
    if(mmsContext && mms->Selected()) {
        const auto& key=*mms->Selected();
        const auto location=mms->CurrentLocation();
        const QStringList keys {"kind="+QString::number(int(key.kind)),"node="+QString::number(key.node),
            "record="+QString::number(key.record),"ordinal="+QString::number(key.ordinal),"field="+key.field,"fc="+key.fc,
            "declaration="+QString::number(key.declaration),"arrayDeclaration="+QString::number(key.arrayDeclaration),
            "arrayIndex="+QString::number(key.arrayIndex),"parentReport="+QString::number(key.parentReport),
            "request.report="+QString::number(location.request.report),"request.target="+QString::number(location.request.target),
            "request.signal="+QString::number(location.request.signal),"request.arrayMember="+QString::number(location.request.arrayMember),
            "detail.field="+location.field};
        full+=UiText("\n记录键与查阅来源：\n")+keys.join('\n');
    }
    if(virtualContext && virtualView->HasSelection()) {
        const auto location=virtualView->CurrentLocation();const auto& key=*location.selected;
        const auto identityFor=[&](Scl::NodeId node){return node==Scl::NoNode?QString{}:
            SclVirtualNodePath(*m_snapshot,node)+QStringLiteral(" · XML line %1").arg(m_snapshot->analysis.document->nodes[node].source.line);};
        full+=UiText("\n记录键与查阅来源：\n")+QStringList{"control="+identityFor(key.terminal.control),"member="+identityFor(key.terminal.member),
            "ordinal="+QString::number(key.terminal.ordinal),"input="+identityFor(key.terminal.input),"sender="+identityFor(key.sender),
            "receiver="+identityFor(key.receiver),"rule="+key.rule,"source="+identityFor(location.source)}.join('\n');
    }
    if(m_fullIdentity->toPlainText()!=full) { m_fullIdentityButton->menu()->close(); m_fullIdentity->setPlainText(full); }
    m_fullIdentityButton->setEnabled(bool(m_snapshot));
    m_inspectorIdentity->setText(identity.size()>160 ? (virtualContext?UiText("所选虚回路记录 · 请查看完整身份"):UiText("所选记录 #%1 · 请查看完整身份").arg(m_selected)) : identity);
    m_inspectorIdentity->setToolTip(identity.toHtmlEscaped());
    m_inspectorScope->setText(provenance+'\n'+(scope.size()>160 ? UiText("范围详见完整身份") : scope));
    if(!available) {
        m_inspector->ShowEmpty(InspectorPage::Properties);
        m_inspector->ShowEmpty(InspectorPage::Evidence);
        SetInspectorUnits(nullptr,UiText("请选择适用记录；尚未取得单位证据。")); return;
    }
    m_inspector->ShowContent(InspectorPage::Properties,mmsContext ? mms->Inspector() : virtualContext?virtualView->Inspector():signal ? m_signalInspector : m_properties);
    if(mmsContext) m_inspector->ShowContent(InspectorPage::Evidence,mms->EvidencePanel());
    else if(virtualContext) m_inspector->ShowContent(InspectorPage::Evidence,virtualView->EvidencePanel());
    else if(signal) m_inspector->ShowContent(InspectorPage::Evidence,m_signalBasis);
    else m_inspector->ShowContent(InspectorPage::Evidence,m_structureRelations);
    std::shared_ptr<const SclUnitPresentation> units;
    bool structuralReady=false;
    QString empty=UiText("不适用：当前记录不提供单位投影。");
    if(mmsContext) units=mms->Units();
    else if(virtualContext) {units=virtualView->Units();empty=UiText("当前虚端子未取得可确认的发送成员单位证据。");}
    else if(signal) units=m_taskBrowser->Units();
    else if(const auto evidence=m_advancedEvidence->result(); evidence && evidence->document==m_snapshot->analysis.document
        && evidence->request.target==m_selected && evidence->requestId==m_advancedEvidenceId) {
        units=evidence->units; structuralReady=true;
    }
    if((mmsContext && !mms->Selected()) || (!mmsContext && m_selected==Scl::NoNode)
        || (signal && m_taskBrowser->SignalPath().isEmpty()))
        empty=UiText("请选择一条记录；尚未取得单位证据。");
    else if((mmsContext && (!mms->isVisible() || !mms->Table()->isEnabled() || !mms->Fields()->isEnabled()))
        || (signal && !m_taskBrowser->View()->Table()->isEnabled()))
        empty=UiText("尚未取得当前可操作的单位证据；等待后台交付，或返回来源继续查阅。");
    else if(!business && m_snapshot->browse.objects.contains(m_selected) && !units && !structuralReady)
        empty=m_advancedEvidenceId ? UiText("尚未取得单位证据；后台查询中。")
            : UiText("未执行单位查询；切换属性、依据或单位页按需取得证据。");
    SetInspectorUnits(units,empty);
}
}
