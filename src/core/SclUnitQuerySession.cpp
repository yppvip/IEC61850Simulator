#include "SclUnitQuerySession.hpp"
#include "UiTaskJournal.hpp"
#include "SclAnalysisService.hpp"
#include "SclUnitPresentation.hpp"
#include <QElapsedTimer>
#include <QSet>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>

namespace iec61850sim {
using namespace Scl;
namespace {
struct Limited {};
class UnitQuery {
public:
    UnitQuery(const SclSnapshot& snapshot, SclUnitResult& output, TaskControl* control) : out(output), s(snapshot), task(control) {}
    void Run();
private:
    SclUnitResult& out;
    const SclSnapshot& s;
    TaskControl* task;
    void Tick() { checkpoint(task); if (out.workUsed >= out.request.workLimit) throw Limited{}; ++out.workUsed; }
    void Visit(const SclObjectEvidence&, int depth, QSet<NodeId> ancestry = {});
    void Add(const SclObjectEvidence& e) {
        auto unit = ProjectSclUnitEvidence(s,e,[this] { Tick(); });
        for (const auto report : {out.request.target.key.parentReport,out.request.target.report}) {
            Tick();
            if (report != NoNode && !unit.sourceReportCandidates.contains(report)) unit.sourceReportCandidates << report;
        }
        if (!unit.sourceReportCandidates.isEmpty()) {
            unit.sourceReportState = unit.sourceReportCandidates.size() > 1 ? LinkState::Ambiguous : LinkState::Blocked;
            const auto report = unit.sourceReportCandidates.front();
            const auto reportIndex = s.mmsIndex.reports.constFind(report);
            if (unit.sourceReportCandidates.size() == 1 && e.member.node != NoNode && reportIndex != s.mmsIndex.reports.cend()
                && s.mms.reports[*reportIndex].dataSet.target() == s.analysis.document->nodes[e.member.node].parent) {
                unit.parentReport = report; unit.sourceReportState = LinkState::Resolved;
            }
            if (unit.sourceReportState != LinkState::Resolved)
                unit.limitation += QStringLiteral(" 来源报告关联未确认；不推断父报告。");
        }
        const auto member = s.mmsIndex.memberReferences.constFind(e.member.node);
        if (member != s.mmsIndex.memberReferences.cend()) unit.memberOrdinal = s.analysis.references[*member].memberOrdinal;
        if (out.total++ >= out.request.offset && int(out.rows.size()) < out.request.pageSize) out.rows.push_back(std::move(unit));
    }
};

void UnitQuery::Visit(const SclObjectEvidence& e, int depth, QSet<NodeId> ancestry)
{
    Tick();
    if (e.objectPath.size() + e.attributePath.size() > 2048 || depth >= 32 || ancestry.contains(e.objectType)) throw Limited{};
    if (e.objectType == NoNode || !e.attributePath.isEmpty() || e.state != LinkState::Resolved) { Add(e); return; }
    ancestry.insert(e.objectType);
    const auto& doc = *s.analysis.document;
    bool children = false, ownUnits = false;
    for (auto c = doc.nodes[e.objectType].firstChild; c != NoNode; c = doc.nodes[c].nextSibling) {
        Tick(); if (!doc.nodes[c].isScl()) continue;
        children |= doc.nodes[c].name == "SDO";
        ownUnits |= doc.nodes[c].name == "DA" && doc.attribute(c,"name") == "units";
    }
    if (ownUnits || !children) Add(e);
    if (!children) return;
    for (auto c = doc.nodes[e.objectType].firstChild; c != NoNode; c = doc.nodes[c].nextSibling) {
        Tick(); if (!doc.nodes[c].isScl() || doc.nodes[c].name != "SDO") continue;
        SclObjectEvidence child;
        if (e.logicalNode == NoNode) child = ProjectSclNodeEvidence(s,c,[this] { Tick(); });
        else {
            SclMmsRow row; row.key.kind = SclMmsRecordKind::Signal; row.key.node = e.logicalNode;
            row.key.field = e.objectPath + '.' + doc.attribute(c,"name");
            row.key.arrayDeclaration = e.arrayDeclaration; row.arrayIndex = e.arrayIndex;
            row.addressScope = {e.ied,e.accessPoint,e.server};
            child = ProjectSclObjectEvidence(s,row,[this] { Tick(); });
        }
        child.member = e.member; child.dataSet = e.dataSet;
        Visit(child,depth+1,ancestry);
    }
}

void UnitQuery::Run()
{
    const auto& r = out.request.target;
    if (r.identityDocument != s.analysis.document || !s.analysis.document || !s.analysis.source) {
        out.limited = true; out.limitation = QStringLiteral("单位查询的快照身份缺失或已过期。"); return;
    }
    if (r.kind != SclMmsQueryKind::ObjectEvidence && r.kind != SclMmsQueryKind::NodeEvidence) {
        out.limited = true; out.limitation = QStringLiteral("单位查询只接受原始对象/属性/节点身份。"); return;
    }
    try {
        Tick();
        const auto& doc = *s.analysis.document;
        if (r.kind == SclMmsQueryKind::NodeEvidence && r.target >= 0 && r.target < int(doc.nodes.size())
            && doc.nodes[r.target].isScl() && (doc.nodes[r.target].name == "LN" || doc.nodes[r.target].name == "LN0")) {
            // Resolve only the selected LN; no global catalog scan or first user binding.
            for (const auto [node,tag] : {std::pair<NodeId,const char*>{r.scope.ied,"IED"},
                 {r.scope.accessPoint,"AccessPoint"},{r.scope.server,"Server"}}) {
                if (node == NoNode) continue;
                NodeId current = r.target;
                while (current != NoNode && doc.nodes[current].name != QLatin1String(tag)) { Tick(); current = doc.nodes[current].parent; }
                if (current != node) { out.limitation = QStringLiteral("目标不在请求范围。"); return; }
            }
            const auto links = s.analysis.outgoing.equal_range(r.target);
            NodeId type = NoNode; int matches = 0;
            for (auto it = links.first; it != links.second; ++it) {
                Tick(); const auto& ref = s.analysis.references[it.value()];
                if (ref.kind != LinkKind::LogicalNodeType) continue;
                ++matches;
                if (ref.state == LinkState::Resolved && ref.candidates.size() == 1) type = ref.candidates.front();
            }
            if (matches != 1 || type == NoNode) { out.limitation = QStringLiteral("LN 类型未唯一解析。"); return; }
            for (auto c = doc.nodes[type].firstChild; c != NoNode; c = doc.nodes[c].nextSibling) {
                Tick(); if (!doc.nodes[c].isScl() || doc.nodes[c].name != "DO") continue;
                SclMmsRow row; row.key.kind = SclMmsRecordKind::Signal; row.key.node = r.target;
                row.key.field = doc.attribute(c,"name"); row.addressScope = r.scope;
                Visit(ProjectSclObjectEvidence(s,row,[this] { Tick(); }),0);
            }
        } else {
            if (out.workUsed >= out.request.workLimit) throw Limited{};
            auto target = r; target.workLimit = out.request.workLimit - out.workUsed;
            target.presentation = false;
            auto result = QuerySclMms(s,target,task);
            out.workUsed += result.workUsed;
            if (result.limited) { out.limited = true; out.limitation = result.limitation; return; }
            if (result.objectEvidence) Visit(*result.objectEvidence,0);
            else out.limitation = QStringLiteral("目标未找到、在范围外或原始身份不完整。");
        }
    } catch (const Limited&) {
        out.limited = true; out.limitation = QStringLiteral("单位查询工作/路径/深度预算受限；总数为已观察下界。");
    }
    out.hasMore = out.limited || out.total > out.request.offset + int(out.rows.size());
}
}

SclUnitResult QuerySclUnits(std::shared_ptr<const SclSnapshot> snapshot, SclUnitRequest request, TaskControl* task)
{
    if (!snapshot) {
        SclUnitResult out; out.request = std::move(request); out.limited = true;
        out.limitation = QStringLiteral("没有文档快照。"); return out;
    }
    auto result = QuerySclUnits(*snapshot,std::move(request),task);
    result.snapshot = std::move(snapshot); return result;
}

SclUnitResult QuerySclUnits(const SclSnapshot& snapshot, SclUnitRequest request, TaskControl* task)
{
    checkpoint(task);
    request.offset = std::clamp(request.offset,0,1000000);
    request.pageSize = std::clamp(request.pageSize,1,200);
    request.workLimit = std::clamp(request.workLimit,1,100000);
    SclUnitResult out; out.request = std::move(request);
    QElapsedTimer timer; timer.start();
    UnitQuery(snapshot,out,task).Run();
    out.presentation = PresentSclUnits(snapshot,out.rows,out.limited,out.limitation,task);
    out.workerUs = timer.nsecsElapsed()/1000;
    checkpoint(task); return out;
}

SclUnitQuerySession::SclUnitQuerySession(QObject* parent) : QObject(parent) {}
SclUnitQuerySession::~SclUnitQuerySession() { Cancel(); }
void SclUnitQuerySession::Cancel()
{
    ++m_generation;
    if (m_control) {if(!m_control->cancelled.load())ReportUiTask(this,"SCL unit query","Cancelling");m_control->cancelled.store(true,std::memory_order_relaxed);}
    m_pending.reset(); m_result.reset();
}
void SclUnitQuerySession::SetContext(std::shared_ptr<const SclSnapshot> snapshot, SclMmsScope scope)
{
    Cancel(); m_snapshot = std::move(snapshot); m_scope = scope;
}
quint64 SclUnitQuerySession::Query(SclUnitRequest request)
{
    Cancel();
    if (m_snapshot) { request.target.scope = m_scope; m_pending = std::move(request); Start(); }
    return m_generation;
}
void SclUnitQuerySession::Start()
{
    if (m_control || !m_pending || !m_snapshot) return;
    const auto snapshot = m_snapshot; const auto request = std::move(*m_pending); const auto generation = m_generation;
    m_pending.reset(); const auto control = m_control = std::make_shared<TaskControl>();
    ReportUiTask(this,"SCL unit query","Running",[this]{Cancel();});
    using ResultPtr = std::shared_ptr<const SclUnitResult>;
    auto* watcher = new QFutureWatcher<ResultPtr>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,snapshot,request,generation,control] {
        m_control.reset(); auto result = watcher->result(); watcher->deleteLater();
        const bool accepted = result && !control->cancelled.load(std::memory_order_relaxed)
            && generation == m_generation && snapshot == m_snapshot && request.target.scope == m_scope;
        ReportUiTask(this,"SCL unit query",control->cancelled.load()?"Cancelled":result?(result->limited?"Limited":"Completed"):"Failed");
        if (accepted) m_result = std::move(result);
        Start();
        if (accepted) emit Ready();
    });
    watcher->setFuture(QtConcurrent::run([snapshot,request,generation,control]() -> ResultPtr {
        try {
            auto result = QuerySclUnits(snapshot,request,control.get()); result.requestId = generation;
            return std::make_shared<const SclUnitResult>(std::move(result));
        } catch (const TaskCancelled&) { return {}; }
        catch (const std::exception&) {
            SclUnitResult result; result.snapshot = snapshot; result.request = request; result.requestId = generation;
            result.limited = true; result.limitation = QStringLiteral("单位查询未完成。");
            return std::make_shared<const SclUnitResult>(std::move(result));
        }
    }));
}
}
