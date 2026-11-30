#include "SclEditSession.hpp"
#include <QFutureWatcher>
#include <QMutexLocker>
#include <QtConcurrentRun>

namespace iec61850sim {
SclEditSession::SclEditSession(QObject* parent):QObject(parent) {}
SclEditSession::~SclEditSession() { Invalidate(); }
void SclEditSession::Invalidate()
{
    if(m_lease) {
        QMutexLocker guard(&m_lease->mutex); m_lease->cancelled=true;
        if(m_control) m_control->cancelled=true;
        ++m_revision;
    } else { if(m_control) m_control->cancelled=true; ++m_revision; }
    m_pending=false; m_preview.reset(); m_export={};
}
void SclEditSession::Cancel() { Invalidate(); }
void SclEditSession::SetContext(std::shared_ptr<const SclSnapshot> snapshot,SclEditDeviceConstraints constraints)
{
    Invalidate(); m_snapshot=std::move(snapshot); m_constraints=std::move(constraints); m_history.clear(); m_cursor=0;
}
bool SclEditSession::Apply(SclUnitEditCommand command,bool completeCommand)
{
    if(!m_snapshot || command.identityDocument!=m_snapshot->analysis.document || command.sha256!=m_snapshot->analysis.sha256
        || command.target.identityDocument!=m_snapshot->analysis.document || command.target.key.field.size()>2048
        || command.reason.size()>4096 || command.basis.size()>4096
        || command.proposalOnlyReason.size()>4096 || command.proposalContext.size()>4096
        || (command.siLiteral && command.siLiteral->size()>1024) || (command.multiplierLiteral && command.multiplierLiteral->size()>1024)) return false;
    if(m_cursor>0) {
        const auto& previous=m_history[m_cursor-1];
        if(previous.target.key!=command.target.key || !(previous.target.scope==command.target.scope)) return false;
        if(!completeCommand && !command.siLiteral) command.siLiteral=previous.siLiteral;
        if(!completeCommand && !command.multiplierLiteral) command.multiplierLiteral=previous.multiplierLiteral;
    }
    if(m_cursor>=64) return false;
    m_history.resize(m_cursor); m_history.push_back(std::move(command)); ++m_cursor; Schedule(); return true;
}
bool SclEditSession::Undo() { if(m_cursor<=0) return false; --m_cursor; Schedule(); return true; }
bool SclEditSession::Redo() { if(m_cursor>=int(m_history.size())) return false; ++m_cursor; Schedule(); return true; }
void SclEditSession::Schedule() { Invalidate(); m_pending=bool(m_snapshot); Start(); }
void SclEditSession::Start()
{
    if(m_running || !m_pending || !m_snapshot) return;
    m_pending=false; m_running=true;
    const auto snapshot=m_snapshot; const auto constraints=m_constraints; const auto revision=m_revision;
    const auto command=m_cursor ? std::optional(m_history[m_cursor-1]) : std::nullopt;
    const auto control=m_control=std::make_shared<Scl::TaskControl>();
    auto* watcher=new QFutureWatcher<std::shared_ptr<const SclEditPreview>>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,snapshot,revision,control] {
        auto result=watcher->result(); watcher->deleteLater(); m_running=false;
        const bool accepted=m_snapshot==snapshot && m_revision==revision && !control->cancelled && result;
        if(accepted) { m_preview=std::move(result); m_lease=std::make_shared<SclEditLease>(); }
        Start(); if(accepted) emit Ready();
    });
    watcher->setFuture(QtConcurrent::run([snapshot,constraints,revision,command,control]() -> std::shared_ptr<const SclEditPreview> {
        try {
            if(command) return std::make_shared<const SclEditPreview>(BuildSclUnitEdit(snapshot,*command,constraints,revision,control.get()));
            auto result=std::make_shared<SclEditPreview>(); result->revision=revision; result->draft=snapshot;
            result->blockers << QStringLiteral("已撤销至原始快照，没有变更"); return result;
        } catch(const Scl::TaskCancelled&) { return {}; }
        catch(const std::exception&) {
            auto failed=std::make_shared<SclEditPreview>(); failed->revision=revision;
            failed->blockers << QStringLiteral("草稿构建异常，未提交；请重新进入修订页"); return failed;
        }
    }));
}
bool SclEditSession::Export(const QString& sclPath,const QString& recordPath)
{
    if(m_running || !m_snapshot || !m_preview || m_preview->revision!=m_revision || !m_preview->validated) return false;
    m_running=true; const auto snapshot=m_snapshot; const auto constraints=m_constraints; const auto result=m_preview;
    const auto revision=m_revision; const auto lease=m_lease; const auto control=m_control=std::make_shared<Scl::TaskControl>();
    auto* watcher=new QFutureWatcher<SclEditExport>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,snapshot,revision,control] {
        auto result=watcher->result(); watcher->deleteLater(); m_running=false;
        const bool accepted=m_snapshot==snapshot && m_revision==revision && !control->cancelled;
        if(accepted) m_export=std::move(result);
        Start(); if(accepted) emit Exported();
    });
    watcher->setFuture(QtConcurrent::run([snapshot,result,constraints,lease,sclPath,recordPath,control] {
        return ExportSclUnitEdit(snapshot,*result,constraints,lease,sclPath,recordPath,control.get());
    })); return true;
}
bool SclEditSession::SaveProposal(const QString& path)
{
    if(m_running || !m_snapshot || !m_preview || m_preview->revision!=m_revision || m_preview->proposal.isEmpty() || !m_lease) return false;
    m_running=true; const auto snapshot=m_snapshot; const auto preview=m_preview;
    const auto revision=m_revision; const auto lease=m_lease; const auto control=m_control=std::make_shared<Scl::TaskControl>();
    auto* watcher=new QFutureWatcher<QString>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,snapshot,revision,control] {
        const auto error=watcher->result(); watcher->deleteLater(); m_running=false;
        const bool accepted=m_snapshot==snapshot && m_revision==revision && !control->cancelled;
        Start(); if(accepted) emit ProposalSaved(error);
    });
    watcher->setFuture(QtConcurrent::run([preview,lease,control,path] {
        QMutexLocker guard(&lease->mutex);
        if(lease->cancelled || control->cancelled) return QStringLiteral("提案保存已取消");
        QString error; SaveSclUnitProposal(path,preview->proposal,error); return error;
    })); return true;
}
}
