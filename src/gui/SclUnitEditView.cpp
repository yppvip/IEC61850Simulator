#include "SclUnitEditView.hpp"
#include "SclSheetHeader.hpp"
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QTextOption>
#include <QScrollArea>
#include <QStandardPaths>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace iec61850sim {
namespace {
QString InitialDirectory() { return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation); }
QString LiteralLabel(const QString& value) { return value.isEmpty() ? QStringLiteral("（空 literal）") : value; }
}
SclUnitEditView::SclUnitEditView(QWidget* parent):QWidget(parent),m_session(this)
{
    setObjectName("SclUnitEdit"); setMinimumSize(0,0); setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    auto* root=new QVBoxLayout(this);
    m_sheet=new SclSheetHeader(QStringLiteral("单位修订"),"SclEditBack",this);
    root->addWidget(m_sheet); auto* back=m_sheet->BackButton();
    connect(back,&QPushButton::clicked,this,&SclUnitEditView::ReturnToSource);
    auto* scroll=new QScrollArea(this); scroll->setWidgetResizable(true); scroll->setMinimumSize(0,0); root->addWidget(scroll);
    auto* body=new QWidget(scroll); auto* layout=new QVBoxLayout(body); scroll->setWidget(body);
    m_targetLabel=new QPlainTextEdit(body); m_targetLabel->setReadOnly(true); m_targetLabel->setTabChangesFocus(true);
    m_targetLabel->setWordWrapMode(QTextOption::WrapAnywhere); m_targetLabel->setMaximumHeight(110);
    m_targetLabel->setMinimumSize(0,60); m_targetLabel->setObjectName("SclEditTarget");
    layout->addWidget(new QLabel(QStringLiteral("单位修订 · 锁定原文件对象"),body)); layout->addWidget(m_targetLabel);
    auto* warning=new QLabel(QStringLiteral("只修订单位声明，不换算数值。原文和查阅结果仍属于原文件。离开修订页或切换模块将丢弃未保存的修订，请先保存提案。副本仅通过当前实现的局部检查；完整 XSD/CDC、厂商导入和在线验证未执行。"),body);
    warning->setWordWrap(true); warning->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); layout->addWidget(warning);
    auto* form=new QFormLayout; form->setRowWrapPolicy(QFormLayout::WrapLongRows); layout->addLayout(form);
    m_si=new QComboBox(body); m_multiplier=new QComboBox(body);
    m_si->setObjectName("SclEditSIUnit"); m_multiplier->setObjectName("SclEditMultiplier");
    for(auto* combo:{m_si,m_multiplier}) { combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); combo->setMinimumContentsLength(12); }
    m_reason=new QLineEdit(body); m_basis=new QLineEdit(body);
    m_reason->setMaxLength(4096); m_basis->setMaxLength(4096);
    m_reason->setObjectName("SclEditReason"); m_basis->setObjectName("SclEditBasis");
    form->addRow(QStringLiteral("SIUnit 新 literal"),m_si); form->addRow(QStringLiteral("multiplier 新 literal"),m_multiplier);
    form->addRow(QStringLiteral("纠错理由"),m_reason); form->addRow(QStringLiteral("纠错依据（不授予写权限）"),m_basis);
    const auto button=[&](const QString& text,const char* name) { auto* b=new QPushButton(text,body); b->setObjectName(name); return b; };
    auto* editActions=new QHBoxLayout;
    m_validate=button(QStringLiteral("构建草稿并验证"),"SclEditValidate"); m_undo=button(QStringLiteral("撤销修订"),"SclEditUndo"); m_redo=button(QStringLiteral("重做修订"),"SclEditRedo");
    editActions->addWidget(m_validate); editActions->addWidget(m_undo); editActions->addWidget(m_redo); layout->addLayout(editActions);
    m_status=new QLabel(body); m_status->setObjectName("SclEditStatus"); m_status->setTextFormat(Qt::PlainText); m_status->setWordWrap(true); layout->addWidget(m_status);
    m_status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    m_details=new QTreeWidget(body); m_details->setObjectName("SclEditComparison"); m_details->setColumnCount(3);
    m_details->setHeaderLabels({QStringLiteral("字段 / 检查"),QStringLiteral("原始 / 状态"),QStringLiteral("候选 / 依据")});
    m_details->setWordWrap(true); m_details->setMinimumSize(0,160); m_details->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_details->header()->setStretchLastSection(true); m_details->setColumnWidth(0,150); m_details->setColumnWidth(1,150); layout->addWidget(m_details,1);
    // Export actions each have their own row so narrow windows remain usable.
    m_proposal=button(QStringLiteral("保存修订提案（JSON，未应用）"),"SclEditProposal"); layout->addWidget(m_proposal);
    m_export=button(QStringLiteral("另存已验证的 SCL 副本及变更记录"),"SclEditExport"); layout->addWidget(m_export);
    m_open=button(QStringLiteral("打开副本检查（新文档）"),"SclEditOpenCopy"); layout->addWidget(m_open);
    m_prepare=new QFutureWatcher<SclUnitEditTarget>(this);
    connect(m_prepare,&QFutureWatcherBase::finished,this,[this] {
        const auto result=m_prepare->result();
        m_preparing=false;
        if(m_preparingEpoch==m_epoch && m_snapshot && m_control && !m_control->cancelled) {
            m_target=result; m_prepared=result.error.isEmpty(); m_targetLabel->setPlainText(result.label);
            m_si->clear(); m_multiplier->clear();
            const auto populate=[](QComboBox* c,const SclUnitField& f,const QStringList& values) {
                c->addItem(QStringLiteral("保持原值：")+(f.rawPresent ? LiteralLabel(f.raw) : QStringLiteral("未声明"))+" → "+LiteralLabel(f.literal));
                for(const auto& value:values) c->addItem(LiteralLabel(value),value);
            };
            populate(m_si,result.unit.siUnit,result.siOptions); populate(m_multiplier,result.unit.multiplier,result.multiplierOptions);
            m_session.SetContext(m_snapshot,result.constraints);
            m_status->setText(m_prepared ? (!result.command.proposalOnlyReason.isEmpty() ? result.command.proposalOnlyReason : result.constraints.document ? QStringLiteral("已匹配冻结自建样本工程约束。选择新值，填写理由和依据后验证。")
                : QStringLiteral("没有已核实的设备工程约束。可提出修订并保存提案，禁止导出 SCL。")) : result.error);
            SetBusy(false);
        }
        if(m_pending) Prepare();
    });
    connect(m_validate,&QPushButton::clicked,this,&SclUnitEditView::Validate);
    connect(&m_session,&SclEditSession::Ready,this,[this] { SetBusy(false); Render(); });
    connect(&m_session,&SclEditSession::ProposalSaved,this,[this](const QString& error) {
        SetBusy(false); m_status->setText(error.isEmpty() ? QStringLiteral("提案已保存，建议未应用；不是可导入的 SCL。") : QStringLiteral("提案保存失败：")+error);
    });
    connect(m_undo,&QPushButton::clicked,this,[this] { if(m_session.Undo()) { --m_applied; SetBusy(true); } });
    connect(m_redo,&QPushButton::clicked,this,[this] { if(m_session.Redo()) { ++m_applied; SetBusy(true); } });
    for(auto* combo:{m_si,m_multiplier}) connect(combo,&QComboBox::currentIndexChanged,this,[this] { if(m_prepared) Invalidate(); });
    for(auto* field:{m_reason,m_basis}) connect(field,&QLineEdit::textChanged,this,[this] { if(m_prepared) Invalidate(); });
    connect(m_proposal,&QPushButton::clicked,this,[this] {
        const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("保存未应用的单位修订提案"),InitialDirectory()+"/unit-proposal.json",QStringLiteral("JSON (*.json)"));
        if(!path.isEmpty()) SaveProposal(path);
    });
    connect(m_export,&QPushButton::clicked,this,[this] {
        if(!m_snapshot) return;
        const QFileInfo source(m_snapshot->path);
        const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("另存单位修订副本（不覆盖已有文件）"),
            InitialDirectory()+'/'+source.completeBaseName()+".unit-revised."+source.suffix(),QStringLiteral("SCL (*.%1)").arg(source.suffix()));
        if(!path.isEmpty()) ExportCopy(path);
    });
    connect(&m_session,&SclEditSession::Exported,this,[this] {
        const auto result=m_session.exportResult(); SetBusy(false);
        if(result.sclWritten && result.sha256==m_session.preview()->draft->analysis.sha256) m_copyPath=m_pendingCopy;
        m_status->setText(result.sclWritten ? (result.recordWritten ? QStringLiteral("副本与变更记录已保存并回读核验。原文件未改。")
            : QStringLiteral("副本已提交，变更记录未完成：")+result.error) : QStringLiteral("导出失败：")+result.error);
        UpdateActions();
    });
    connect(m_open,&QPushButton::clicked,this,[this] { if(!m_copyPath.isEmpty()) emit OpenCopy(m_copyPath); });
    connect(m_details,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem* item) {
        if(m_snapshot && item->data(0,Qt::UserRole).isValid()) emit OpenEvidence(item->data(0,Qt::UserRole).toInt());
    });
    Clear();
}
SclUnitEditView::~SclUnitEditView() { Clear(); }
void SclUnitEditView::Clear()
{
    ++m_epoch; if(m_control) m_control->cancelled=true; m_pending=false; m_prepared=false;
    m_session.SetContext({}); m_snapshot.reset(); m_evidence.reset(); m_target={}; m_copyPath.clear(); m_pendingCopy.clear();
    m_applied=m_total=0; m_details->clear(); m_targetLabel->clear(); m_reason->clear(); m_basis->clear();
    m_status->setText(QStringLiteral("请选择单位所属对象。")); SetBusy(false);
}
void SclUnitEditView::Open(std::shared_ptr<const SclSnapshot> s,std::shared_ptr<const SclUnitEvidence> evidence)
{
    Clear(); m_snapshot=std::move(s); m_evidence=std::move(evidence); m_pending=true; Prepare();
}
void SclUnitEditView::Prepare()
{
    if(m_preparing || !m_pending || !m_snapshot || !m_evidence) return;
    m_pending=false; m_preparing=true; m_preparingEpoch=m_epoch; m_control=std::make_shared<Scl::TaskControl>();
    const auto snapshot=m_snapshot; const auto evidence=m_evidence; const auto control=m_control;
    SetBusy(true); m_status->setText(QStringLiteral("正在后台锁定单位对象与可用枚举…"));
    m_prepare->setFuture(QtConcurrent::run([snapshot,evidence,control] {
        try { return PrepareSclUnitEditTarget(snapshot,*evidence,control.get()); }
        catch(const Scl::TaskCancelled&) { return SclUnitEditTarget{}; }
    }));
}
void SclUnitEditView::Invalidate()
{
    m_session.Cancel(); m_details->clear(); m_copyPath.clear();
    m_status->setText(QStringLiteral("表单已改变；旧验证与导出已失效，请重新构建。")); UpdateActions();
}
void SclUnitEditView::Validate()
{
    if(!m_prepared || m_busy) return;
    auto command=m_target.command;
    if(m_si->currentIndex()>0) command.siLiteral=m_si->currentData().toString();
    if(m_multiplier->currentIndex()>0) command.multiplierLiteral=m_multiplier->currentData().toString();
    command.reason=m_reason->text(); command.basis=m_basis->text();
    if(!command.siLiteral && !command.multiplierLiteral) { m_status->setText(QStringLiteral("请选择至少一个要修订的字段。")); return; }
    if(command.reason.trimmed().isEmpty() || command.basis.trimmed().isEmpty()) { m_status->setText(QStringLiteral("请填写纠错理由与依据。")); return; }
    if(m_session.Apply(std::move(command),true)) { ++m_applied; m_total=m_applied; m_status->setText(QStringLiteral("后台影响分析、候选重建与验证中…")); SetBusy(true); }
    else m_status->setText(QStringLiteral("修订未接受（目标身份或 64 次历史预算），请重新进入修订页。"));
}
void SclUnitEditView::SetBusy(bool busy) {
    m_busy=busy;
    m_sheet->SetSource(m_snapshot ? QStringLiteral("FILE · %1 · %2 · %3").arg(QFileInfo(m_snapshot->path).fileName(),
        m_evidence ? m_evidence->objectPath : QString(),m_evidence ? m_evidence->attributePath : QString())
        : QStringLiteral("FILE · 尚未锁定对象"));
    m_sheet->SetStatus(busy ? QStringLiteral("后台处理中 · 原文件只读")
        : QStringLiteral("提案为未应用建议 · SCL 副本受构建及工程约束限制"));
    UpdateActions();
}
void SclUnitEditView::UpdateActions()
{
    const bool ready=m_prepared && !m_busy;
    for(auto* combo:{m_si,m_multiplier}) combo->setEnabled(ready);
    for(auto* field:{m_reason,m_basis}) field->setEnabled(ready);
    m_validate->setEnabled(ready); m_undo->setEnabled(ready && m_applied>0); m_redo->setEnabled(ready && m_applied<m_total);
    const auto preview=m_session.preview(); const bool current=ready && preview && preview->revision==m_session.revision();
    m_proposal->setEnabled(current && !preview->proposal.isEmpty());
    m_export->setEnabled(current && preview->validated && m_target.constraints.document && m_copyPath.isEmpty());
    m_open->setEnabled(ready && !m_copyPath.isEmpty());
}
void SclUnitEditView::Render()
{
    const auto p=m_session.preview(); m_details->clear(); if(!p) return;
    {
        const QSignalBlocker a(m_si), b(m_multiplier), c(m_reason), d(m_basis);
        m_si->setCurrentIndex(p->command.siLiteral ? m_si->findData(*p->command.siLiteral) : 0);
        m_multiplier->setCurrentIndex(p->command.multiplierLiteral ? m_multiplier->findData(*p->command.multiplierLiteral) : 0);
        m_reason->setText(p->command.reason); m_basis->setText(p->command.basis);
    }
    const auto row=[this](const QString& key,const QString& old,const QString& next,int node=Scl::NoNode) {
        auto* item=new QTreeWidgetItem(m_details,{key,old,next});
        for(int c=0;c<3;++c) item->setToolTip(c,item->text(c));
        if(node!=Scl::NoNode) { item->setData(0,Qt::UserRole,node); item->setText(0,key+QStringLiteral(" · 双击查原文")); }
    };
    row(QStringLiteral("editRevision"),QString::number(p->revision),p->validated ? QStringLiteral("候选已验证") : QStringLiteral("仅提案 / 未通过"));
    const auto old=p->before;
    if(old) {
        row("SIUnit",old->siUnit.raw+(old->siUnit.rawPresent ? " → "+old->siUnit.literal : QStringLiteral("（未声明）")),p->command.siLiteral ? LiteralLabel(*p->command.siLiteral) : QStringLiteral("保持原值"),old->siUnit.value.node);
        row("multiplier",old->multiplier.raw+(old->multiplier.rawPresent ? " → "+old->multiplier.literal : QStringLiteral("（未声明）")),p->command.multiplierLiteral ? LiteralLabel(*p->command.multiplierLiteral) : QStringLiteral("保持原值"),old->multiplier.value.node);
        for(const auto& edit:{std::pair<const SclUnitField*,QString>{&old->siUnit,"SIUnit"},{&old->multiplier,"multiplier"}}) {
            const bool selected=edit.second=="SIUnit" ? p->command.siLiteral.has_value() : p->command.multiplierLiteral.has_value();
            if(selected && edit.first->origin!=SclUnitOrigin::Instance)
                row(edit.second+QStringLiteral(" 操作"),QStringLiteral("实例未声明 Val"),QStringLiteral("在已有 DAI 中补充 Val，不修改模板"),edit.first->instance.node);
        }
        row(QStringLiteral("组合单位"),old->combined,p->after ? p->after->combined : QStringLiteral("候选未验证"));
        row(QStringLiteral("倍率因子"),old->multiplier.factor,p->after ? p->after->multiplier.factor : QStringLiteral("未确认"));
        row(QStringLiteral("倍率指数 n（10^n）"),old->multiplier.exponent ? QString::number(*old->multiplier.exponent) : QStringLiteral("未确认"),
            p->after && p->after->multiplier.exponent ? QString::number(*p->after->multiplier.exponent) : QStringLiteral("未确认"));
        const auto sources=[&](const QString& name,const QList<SclEvidenceSource>& list) {
            for(const auto& source:list) row(name+" · "+source.attribute,source.raw,
                source.precision==SclEvidencePrecision::OpeningTag ? QStringLiteral("原文件标签起始行 %1").arg(source.location.line) : QStringLiteral("原文件声明位置"),source.node);
        };
        sources(QStringLiteral("对象声明"),old->declarations); sources(QStringLiteral("类型引用"),old->typeLinks);
        sources(QStringLiteral("版本依据"),old->versionSources);
        for(const auto& field:{old->siUnit,old->multiplier}) {
            sources(QStringLiteral("字段类型"),field.typeLinks);
            sources(QStringLiteral("字段定义"),{field.declaration}); sources(QStringLiteral("枚举定义"),{field.enumType});
        }
        for(const auto& field:{old->siUnit,old->multiplier}) for(const auto& source:field.permissionSources)
            row(QStringLiteral("工程权限 · ")+source.attribute,source.raw,QStringLiteral("原文件声明，不授予额外权限"),source.node);
    }
    row(QStringLiteral("影响完整性"),p->impact.complete ? QStringLiteral("支持模型范围完整") : QStringLiteral("未完成"),QString::number(p->impact.workUsed)+" 工作单元");
    const auto impact=[&](const QString& name,const QList<Scl::NodeId>& nodes) {
        row(name,QString::number(nodes.size()),QStringLiteral("原快照身份"));
        for(auto n:nodes) row(name,p->impact.labels.value(n,QStringLiteral("原文件声明")),QStringLiteral("标签起始位置"),n);
    };
    impact(QStringLiteral("变更 Val"),p->impact.changedValues); impact(QStringLiteral("FCDA 成员"),p->impact.members);
    impact(QStringLiteral("补充 Val 的已有 DAI"),p->impact.insertionParents);
    impact(QStringLiteral("静态使用方"),p->impact.controls); impact(QStringLiteral("需人工复核"),p->impact.manualReview);
    impact(QStringLiteral("模板复用（不修改）"),p->impact.templateUsers);
    const auto coverage=p->proposal.value("coverage").toObject();
    for(auto it=coverage.begin();it!=coverage.end();++it) row(it.key(),it.value().toString(),{});
    m_status->setText(p->validated ? QStringLiteral("同一 editRevision 的候选、单位及结构检查通过，可另存副本。") : p->blockers.join('\n'));
    m_copyPath.clear(); UpdateActions();
}
bool SclUnitEditView::SaveProposal(const QString& path)
{
    if(!m_proposal->isEnabled()) return false;
    if(!m_session.SaveProposal(path)) return false;
    SetBusy(true); return true;
}
bool SclUnitEditView::ExportCopy(const QString& path)
{
    if(!m_export->isEnabled()) return false;
    m_pendingCopy=path;
    if(!m_session.Export(path,path+".unit-change.json")) return false;
    SetBusy(true); m_status->setText(QStringLiteral("正在重新核验同版本草稿、源指纹并原子提交新副本…")); return true;
}
void SclUnitEditView::hideEvent(QHideEvent* event) { Clear(); QWidget::hideEvent(event); }
}
