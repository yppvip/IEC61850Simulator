#include "SclEditSession.hpp"
#include "SclUnitPresentation.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <algorithm>
#include <stdexcept>

namespace iec61850sim {
using namespace Scl;
namespace {
void Require(bool value,const QString& message) { if (!value) throw std::runtime_error(message.toUtf8().constData()); }
struct Budget {
    int remaining, used=0; TaskControl* task;
    void Tick() { checkpoint(task); Require(remaining>0,"影响查询预算已用尽"); --remaining; ++used; }
    void Spend(int amount) { Require(amount<=remaining,"查询超过剩余预算"); remaining-=amount; used+=amount; }
};
QString NodeKey(const Document& d,NodeId n,Budget* budget=nullptr)
{
    QStringList parts;
    while (n!=NoNode) {
        if(budget) budget->Tick();
        const auto& node=d.nodes[n]; int ordinal=0;
        if (node.parent!=NoNode) for (auto c=d.nodes[node.parent].firstChild;c!=NoNode && c!=n;c=d.nodes[c].nextSibling) {
            if(budget) budget->Tick(); ++ordinal;
        }
        parts.prepend(node.namespaceUri+':'+node.name+'['+QString::number(ordinal)+']'); n=node.parent;
    }
    return parts.join('/');
}
QJsonObject Identity(const SclSnapshot& s,const SclUnitEvidence& u,Budget* budget=nullptr)
{
    const auto& d=*s.analysis.document;
    QJsonObject out{{"ied",d.attribute(u.ied,"name")},{"ap",d.attribute(u.accessPoint,"name")},
        {"ld",d.attribute(u.logicalDevice,"inst")},{"ln",SclTaskPath(d,u.logicalNode,true)},
        {"lnIdentity",NodeKey(d,u.logicalNode,budget)},{"object",u.objectPath},{"unitFc",u.unitFc},
        {"arrayIndex",u.arrayIndex}};
    for(auto it=out.begin();it!=out.end();++it) if(it.value().isString()) Require(it.value().toString().size()<=4096,"提案目标路径超过资源预算");
    return out;
}
QJsonObject Coverage()
{
    return {{"XML","未执行"},{"internalConsistency","未执行"},{"unit","未执行候选检查"},
        {"impact","未执行"},{"fullXsd","未执行"},{"fullCdcNsd","未执行"},
        {"vendorImport","未执行"},{"online","未验证"}};
}
QJsonObject Explanation(const SclUnitEvidence& unit)
{
    const auto field=[](const SclUnitField& f) {
        const auto origin=f.origin==SclUnitOrigin::Instance ? "Instance" : f.origin==SclUnitOrigin::Template ? "Template"
            : f.origin==SclUnitOrigin::RuleDefault ? "RuleDefault" : "Missing";
        QJsonObject out{{"raw",f.raw},{"rawPresent",f.rawPresent},{"origin",origin},{"state",SclUnitStateText(f.state)},
            {"literal",f.literal},{"factor",f.factor},{"importState",int(f.importState)},
            {"valueNode",f.value.node},{"declarationNode",f.declaration.node},{"enumTypeNode",f.enumType.node},
            {"sourcePrecision",f.value.precision==SclEvidencePrecision::OpeningTag ? "opening-tag" : "unavailable"},
            {"sourceLine",f.value.location.line}};
        if(f.ordinal) out.insert("ordinal",*f.ordinal); if(f.exponent) out.insert("exponent",*f.exponent);
        return out;
    };
    return {{"sha256",QString::fromLatin1(unit.sha256)},{"SIUnit",field(unit.siUnit)},{"multiplier",field(unit.multiplier)},
        {"combined",unit.combined},{"formula",unit.formula},{"versionConfirmed",unit.versionConfirmed}};
}
void UniqueAdd(QList<NodeId>& out,NodeId n,int maximum=200) {
    if(n==NoNode || out.contains(n)) return;
    Require(out.size()<maximum,"影响预览达到资源上限"); out << n;
}
SclUnitResult Units(const SclSnapshot& s,SclMmsRequest target,Budget& budget)
{
    Require(budget.remaining>0,"单位查询没有剩余预算"); SclUnitRequest r; r.target=std::move(target); r.workLimit=budget.remaining;
    auto result=QuerySclUnits(s,r,budget.task); budget.Spend(result.workUsed); return result;
}
QStringList Options(const SclSnapshot& s,const SclUnitField& field,bool multiplier,Budget& budget)
{
    static const QSet<QString> editUnits{"","m","s","A","V","W","VA","VAr","Hz","ohm","F","H","S","J","Pa",
        "kg","deg","rad",QString::fromUtf8("°C"),"dB","dBm",QString::fromUtf8("m²"),QString::fromUtf8("m³"),"m/s","V/Hz","Wh","VAh","VArh"};
    QStringList out; const auto& d=*s.analysis.document; const auto type=field.enumType.node;
    if (type<0 || type>=int(d.nodes.size())) return out;
    QHash<QString,int> literals; QHash<int,int> ordinals;
    QList<std::pair<QString,int>> values;
    for (auto n=d.nodes[type].firstChild;n!=NoNode;n=d.nodes[n].nextSibling) {
        budget.Tick(); if (!d.nodes[n].isScl() || d.nodes[n].name!="EnumVal") continue;
        bool ok=false; const auto raw=d.attribute(n,"ord"); const int ord=raw.toInt(&ok);
        if (!ok || raw!=QString::number(ord)) continue;
        const auto literal=d.nodes[n].text.trimmed(); ++literals[literal]; ++ordinals[ord]; values << std::pair{literal,ord};
    }
    for (const auto& [literal,ord]:values) {
        budget.Tick();
        if (literals[literal]!=1 || ordinals[ord]!=1) continue;
        if (multiplier ? UnitMultiplierExponent(literal,ord).has_value() : editUnits.contains(literal)) out << literal;
    }
    return out;
}
std::vector<NodeId> StructuralCheck(const SclSnapshot& a,const SclSnapshot& b,const std::vector<SourcePatch>& patches,TaskControl* task)
{
    const auto& x=*a.analysis.document; const auto& y=*b.analysis.document;
    QSet<NodeId> permitted, insertions;
    for(const auto& p:patches) {
        Require(p.node>=0 && p.node<int(x.nodes.size()),"补丁节点不属于原快照");
        if(p.insertsVal) {
            Require(!insertions.contains(p.node) && x.nodes[p.node].isScl() && x.nodes[p.node].name=="DAI"
                && x.nodes[p.node].firstChild==NoNode,"新增 Val 必须属于唯一已有空 DAI"); insertions.insert(p.node);
        } else permitted.insert(p.node);
    }
    Require(x.nodes.size()+insertions.size()==y.nodes.size() && x.attributes.size()==y.attributes.size(),"候选结构数量变化");
    std::vector<NodeId> mapping(x.nodes.size(),NoNode), reverse(y.nodes.size(),NoNode);
    QHash<NodeId,NodeId> added; int next=0;
    const auto skipAdded=[&] {
        checkpoint(task); if(next>=int(y.nodes.size())) return false;
        const auto& node=y.nodes[next];
        if(node.parent<0 || node.parent>=int(reverse.size()) || !insertions.contains(reverse[node.parent])) return false;
        const auto parent=reverse[node.parent];
        Require(!added.contains(parent) && node.isScl() && node.name=="Val" && node.firstChild==NoNode
            && node.nextSibling==NoNode && node.attributeCount==0,"新增结构超出单个纯文本 Val 白名单");
        added.insert(parent,next++); return true;
    };
    for(int old=0;old<int(x.nodes.size());++old) {
        while(skipAdded()) {}
        Require(next<int(y.nodes.size()),"候选缺少原节点"); mapping[old]=next; reverse[next++]=old;
    }
    while(skipAdded()) {}
    Require(next==int(y.nodes.size()) && added.size()==insertions.size(),"存在未核验的新增节点");
    const auto mapped=[&](NodeId n) { Require(n==NoNode || (n>=0 && n<int(mapping.size())),"原节点映射越界"); return n==NoNode ? NoNode : mapping[n]; };
    for (int n=0;n<int(x.nodes.size());++n) {
        checkpoint(task); const auto& p=x.nodes[n]; const auto& q=y.nodes[mapping[n]];
        Require(p.name==q.name && p.namespaceUri==q.namespaceUri && mapped(p.parent)==q.parent
            && (insertions.contains(n) ? added.value(n,NoNode) : mapped(p.firstChild))==q.firstChild
            && mapped(p.nextSibling)==q.nextSibling && p.firstAttribute==q.firstAttribute && p.attributeCount==q.attributeCount,"候选节点身份/顺序变化");
        if(insertions.contains(n)) Require(p.text.trimmed().isEmpty() && q.text.trimmed().isEmpty(),"新增 Val 的 DAI 出现非空文本");
        else if (!permitted.contains(n)) Require(p.text==q.text,"白名单外文本变化");
    }
    for (int i=0;i<int(x.attributes.size());++i) { checkpoint(task); const auto& p=x.attributes[i]; const auto& q=y.attributes[i];
        Require(p.name==q.name && p.namespaceUri==q.namespaceUri && p.value==q.value,"白名单外属性变化"); }
    const auto& ar=a.analysis.references; const auto& br=b.analysis.references;
    Require(ar.size()==br.size(),"引用数量变化");
    for (int i=0;i<int(ar.size());++i) { checkpoint(task); const auto& p=ar[i]; const auto& q=br[i];
        QList<NodeId> candidates; for(auto node:p.candidates) candidates << mapped(node);
        Require(p.kind==q.kind && p.state==q.state && mapped(p.source)==q.source && candidates==q.candidates
            && mapped(p.logicalNode)==q.logicalNode && mapped(p.instanceNode)==q.instanceNode
            && mapped(p.instanceDescription)==q.instanceDescription && p.memberOrdinal==q.memberOrdinal && p.arrayIndex==q.arrayIndex
            && p.objectReference==q.objectReference && p.mmsDomain==q.mmsDomain && p.mmsItem==q.mmsItem && p.mmsComponent==q.mmsComponent,
            "引用、FCDA 原始序号或地址变化"); }
    const auto findings=[&](const auto& rows,bool original) { QStringList keys; for (const auto& f:rows)
        keys << QString::fromUtf8(QJsonDocument(QJsonArray{original ? mapped(f.node) : f.node,f.rule,int(f.severity),f.scope,f.detail,f.objectPath}).toJson(QJsonDocument::Compact));
        keys.sort(); return keys; };
    Require(findings(a.analysis.findings,true)==findings(b.analysis.findings,false),"基础检查发现变化；未提交");
    Require(findings(a.mms.findings,true)==findings(b.mms.findings,false),"MMS 检查发现变化；未提交");
    return mapping;
}
SclEditImpact Impact(const SclSnapshot& s,const SclUnitEvidence& u,const SclUnitEditCommand& command,Budget& budget)
{
    SclEditImpact out; const auto& d=*s.analysis.document;
    try {
        Require(u.applicationsComplete,"适用字段映射不完整");
        Require(!s.tasks.catalog.limited && !s.tasks.relationsLimited && !s.mms.resourceLimited && !s.mmsIndex.limited
            && !s.mmsIndex.dataSetIndexLimited,"工程索引受限");
        SclMmsRequest r; r.kind=SclMmsQueryKind::Addresses; r.signal=command.target.key.record; r.scope=command.target.scope;
        Require(budget.remaining>0,"对象属性查询没有剩余预算");
        r.workLimit=budget.remaining; auto addresses=QuerySclMms(s,r,budget.task); budget.Spend(addresses.workUsed);
        Require(!addresses.limited && !addresses.hasMore,"对象属性展开受限");
        const auto under=[&](NodeId n,NodeId root) { while(n!=NoNode) { budget.Tick(); if(n==root) return true; n=d.nodes[n].parent; } return false; };
        const auto instance=u.siUnit.instance.node!=NoNode ? u.siUnit.instance.node : u.multiplier.instance.node;
        const auto owner=instance==NoNode ? NoNode : d.nodes[d.nodes[instance].parent].parent;
        for (int n=0;n<int(d.nodes.size());++n) {
            budget.Tick(); const auto& node=d.nodes[n];
            Require(node.namespaceUri!="http://www.w3.org/2000/09/xmldsig#" && node.name!="Signature","签名保护语境只允许提案");
            if (!node.isScl() && under(n,u.ied)) Require(false,"IED 中存在未识别扩展，影响未确认");
            if (node.isScl() && node.name=="Private" && under(n,u.ied)) Require(false,"IED Private 扩展影响未确认");
            for(int a=node.firstAttribute;a<node.firstAttribute+node.attributeCount;++a) {
                budget.Tick(); const auto& attr=d.attributes[a];
                if(!attr.namespaceUri.isEmpty() && attr.namespaceUri!="http://www.w3.org/XML/1998/namespace" && under(n,u.ied))
                    Require(false,"IED 中存在未识别扩展属性，影响未确认");
            }
            if (owner!=NoNode && under(n,owner) && node.name=="Val" && n!=u.siUnit.value.node && n!=u.multiplier.value.node)
                UniqueAdd(out.manualReview,n);
        }
        QSet<NodeId> sets;
        for (const auto& ref:s.analysis.references) {
            budget.Tick();
            if (ref.kind!=LinkKind::Fcda) continue;
            for (const auto& address:addresses.rows) {
                budget.Tick(); bool applies=address.key.field=="units.SIUnit" || address.key.field=="units.multiplier";
                for (const auto& a:u.applications) { budget.Tick(); applies|=a.usesObjectUnits && a.attributePath==address.key.field && a.fc==address.fc; }
                if (!applies) continue;
                if (ref.state!=LinkState::Resolved || ref.candidates.size()!=1) {
                    Require(!CouldSclDataSetMemberAffect(s,address,ref,[&] { budget.Tick(); }),"存在可能受影响但未确定的 FCDA"); continue;
                }
                if (MatchSclDataSetMember(s,address,ref,[&] { budget.Tick(); })!=SclMmsReportMatch::None) {
                    UniqueAdd(out.members,ref.source); sets.insert(d.nodes[ref.source].parent); break;
                }
            }
        }
        for (const auto& ref:s.analysis.references) {
            budget.Tick();
            if (ref.kind==LinkKind::ControlDataSet) for (const auto ds:sets) {
                budget.Tick(); const bool exact=ref.candidates.contains(ds);
                const bool potential=d.nodes[ref.source].parent==d.nodes[ds].parent && d.attribute(ref.source,"datSet")==d.attribute(ds,"name");
                if (!exact && !potential) continue;
                Require(ref.state==LinkState::Resolved && ref.candidates.size()==1,"静态使用方关联未确定"); UniqueAdd(out.controls,ref.source,512);
            }
            if (ref.kind==LinkKind::ExtRefData && ref.logicalNode==u.logicalNode) UniqueAdd(out.manualReview,ref.source);
        }
        Require(out.members.size()<=200 && out.controls.size()<=512 && out.manualReview.size()<=200,"影响清单达到预览预算");
        for (const auto& i:s.tasks.catalog.instances) { budget.Tick();
            const auto& definition=s.tasks.catalog.definitions[i.definition];
            if (definition.type==u.objectType && (i.logicalNode!=u.logicalNode || definition.path!=u.objectPath))
                UniqueAdd(out.templateUsers,i.logicalNode); }
        for(const auto& source:u.relatedScaling) UniqueAdd(out.manualReview,source.node);
        for(const auto& a:u.applications) if(a.usesObjectUnits)
            for(const auto& source:a.declarations) { budget.Tick(); UniqueAdd(out.manualReview,source.node); }
        for(const auto& nodes:{out.members,out.controls,out.manualReview,out.templateUsers}) for(auto node:nodes) {
            QStringList parts; int depth=0;
            for(auto n=node;n!=NoNode;n=d.nodes[n].parent) {
                budget.Tick(); Require(++depth<=32,"影响路径超过深度预算");
                const auto label=d.attribute(n,"name"); const auto inst=d.attribute(n,"inst");
                parts.prepend(d.nodes[n].name+(label.isEmpty() ? inst.isEmpty() ? QString() : '['+inst+']' : '['+label+']'));
            }
            const auto label=parts.join('/'); Require(label.size()<=2048,"影响路径超过字符预算"); out.labels.insert(node,label);
        }
        out.complete=true;
    } catch (const TaskCancelled&) { throw; }
    catch (const std::exception& e) { out.limitations << QString::fromUtf8(e.what()); }
    out.workUsed=budget.used; return out;
}
}

std::shared_ptr<const SclSnapshot> BuildSclEditSnapshot(QByteArray bytes,const QString& path,TaskControl* task)
{
    auto input=Reader::readBytes(std::move(bytes),{},task); Require(bool(input.document),"候选 XML 解析失败");
    auto analysis=ReferenceResolver::analyze(input,task);
    SclBrowseIndex browse(*analysis.document,task); browse.BuildScopes(analysis,task);
    auto tasks=SclTaskIndex::Build(analysis,browse,task); auto mms=MmsProjector::Build(analysis,task);
    auto index=SclMmsIndex::Build(mms,analysis,task);
    return std::make_shared<const SclSnapshot>(SclSnapshot{path,std::move(analysis),std::move(browse),std::move(tasks),std::move(mms),std::move(index)});
}
SclEditPreview BuildSclUnitEdit(const std::shared_ptr<const SclSnapshot>& s,const SclUnitEditCommand& command,
    const SclEditDeviceConstraints& constraints,quint64 revision,TaskControl* task,int workLimit)
{
    SclEditPreview out; out.revision=revision; out.command=command;
    bool draftAttempted=false, draftBuilt=false, invariantsChecked=false, unitAttempted=false;
    Budget budget{std::clamp(workLimit,1,100000),0,task};
    const bool truncated=command.reason.size()>4096 || command.basis.size()>4096 || command.sha256.size()>64
        || command.proposalOnlyReason.size()>4096 || command.proposalContext.size()>4096
        || (command.siLiteral && command.siLiteral->size()>1024) || (command.multiplierLiteral && command.multiplierLiteral->size()>1024);
    out.proposal={{"format","scl-unit-proposal-0.1"},{"ruleVersion","unit-0.1"},{"sourceSha256",QString::fromLatin1(command.sha256.left(64))},
        {"revision",QString::number(revision)},{"reason",command.reason.left(4096)},{"basis",command.basis.left(4096)},{"truncated",truncated},
        {"createdUtc",QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},{"status","建议，未应用"},{"coverage",Coverage()}};
    QJsonObject changes;
    if(command.siLiteral) changes.insert("SIUnit",command.siLiteral->left(1024));
    if(command.multiplierLiteral) changes.insert("multiplier",command.multiplierLiteral->left(1024));
    out.proposal.insert("changes",changes);
    if(!command.proposalOnlyReason.isEmpty()) out.proposal.insert("readOnlyContext",command.proposalContext.left(4096));
    try {
        checkpoint(task); Require(s && s->analysis.document && s->analysis.source,"没有原始快照");
        Require(!truncated,"提案字段超过资源预算；仅保留受限建议");
        Require(command.identityDocument==s->analysis.document && command.sha256==s->analysis.sha256
            && command.target.identityDocument==s->analysis.document,"目标指纹或快照身份过期");
        Require(command.proposalOnlyReason.isEmpty(),command.proposalOnlyReason.left(4096));
        Require(command.target.kind==SclMmsQueryKind::ObjectEvidence && command.target.key.kind==SclMmsRecordKind::Signal,
            "原型只接受规范信号对象身份");
        Require(command.target.key.record>=0 && command.target.key.record<int(s->tasks.catalog.instances.size()),"缺少原始对象记录");
        Require(!command.reason.trimmed().isEmpty() && !command.basis.trimmed().isEmpty()
            && command.reason.size()<=4096 && command.basis.size()<=4096,"需要有界的纠错理由与依据");
        Require(command.siLiteral || command.multiplierLiteral,"没有修订字段");
        const auto queried=Units(*s,command.target,budget);
        Require(!queried.limited && queried.rows.size()==1,"单位对象未唯一确定或查询受限");
        const auto& u=out.before.emplace(queried.rows.front());
        Require(!u.templateOnly && u.logicalNode!=NoNode && u.arrayDeclaration==NoNode && u.arrayIndex<0,"模板、数组或未知实例只允许提案");
        Require(u.kind==UnitValueKind::Object && u.attributePath.isEmpty(),"需要锁定单位所属实例对象");
        Require(u.siUnit.raw.size()<=4096 && u.multiplier.raw.size()<=4096,"原始单位值超过提案预算");
        out.proposal.insert("target",Identity(*s,u,&budget));
        out.proposal.insert("old",QJsonObject{{"SIUnit",u.siUnit.raw},{"SIUnitPresent",u.siUnit.rawPresent},
            {"multiplier",u.multiplier.raw},{"multiplierPresent",u.multiplier.rawPresent},{"combined",u.combined}});
        out.proposal.insert("oldExplanation",Explanation(u));
        const bool supportedObject=QStringList{"MV","CMV","SAV","ASG"}.contains(u.cdc)
            && std::any_of(u.applications.cbegin(),u.applications.cend(),[](const auto& a) { return a.usesObjectUnits; });
        if(!supportedObject) out.blockers << QStringLiteral("CDC 与实际适用数值分支不在写入子集中");
        const auto siOptions=Options(*s,u.siUnit,false,budget), multOptions=Options(*s,u.multiplier,true,budget);
        out.proposal.insert("options",QJsonObject{{"SIUnit",QJsonArray::fromStringList(siOptions)},{"multiplier",QJsonArray::fromStringList(multOptions)}});
        if(command.siLiteral) Require(siOptions.contains(*command.siLiteral),"SIUnit 不是当前唯一枚举与支持规则中的 literal");
        if(command.multiplierLiteral) Require(multOptions.contains(*command.multiplierLiteral),"multiplier 不是当前唯一枚举与支持规则中的 literal");
        QElapsedTimer phase; phase.start(); out.impact=Impact(*s,u,command,budget); out.impactUs=phase.nsecsElapsed()/1000;
        if(!out.impact.complete) out.blockers << out.impact.limitations;
        if(!u.versionConfirmed) out.blockers << QStringLiteral("版本未确认，禁止 SCL 输出");
        const bool device=constraints.document==s->analysis.document && constraints.sha256==s->analysis.sha256
            && constraints.scope==SclMmsScope{u.ied,u.accessPoint,u.server} && !constraints.evidence.trimmed().isEmpty()
            && constraints.evidence.size()<=4096 && constraints.siLiterals.size()<=64 && constraints.multiplierLiterals.size()<=64;
        if(!device) out.blockers << QStringLiteral("没有匹配当前快照与 IED/AP/Server 的设备工程约束证据");
        const auto patch=[&](const QString& name,const SclUnitField& f,const std::optional<QString>& value,const QStringList& allowed) {
            if(!value) return;
            const bool replace=f.origin==SclUnitOrigin::Instance && f.rawPresent && f.value.node!=NoNode;
            auto operations=out.proposal.value("operations").toObject(); operations.insert(name,replace ? "replaceVal" : "insertVal");
            out.proposal.insert("operations",operations);
            Require(replace || f.instance.node!=NoNode,"缺少唯一已有单位 DAI；不创建单位结构或 DAI");
            auto declarations=u.declarations; declarations.append(u.typeLinks); declarations.append(f.typeLinks); declarations.append(f.declaration);
            for(const auto& source:declarations) if(source.node!=NoNode)
                Require(s->analysis.document->attribute(source.node,"count").isNull(),"单位类型链包含数组声明，原型不写入");
            for(auto n=f.instance.node;n!=NoNode && n!=u.logicalNode;n=s->analysis.document->nodes[n].parent)
                Require(s->analysis.document->attribute(n,"ix").isNull(),"实例包含数组选择，原型不写入");
            if(f.importState!=SclUnitImport::DeclaredTrue) out.blockers << QStringLiteral("valImport 未明确允许或声明冲突");
            QSet<QString> valKinds;
            for(const auto& permission:f.permissionSources) if(permission.attribute=="valKind") {
                valKinds.insert(permission.raw);
                if(!QStringList{"RO","Set","Conf"}.contains(permission.raw)) out.blockers << QStringLiteral("valKind 词法尚未支持");
            }
            if(valKinds.size()>1) out.blockers << QStringLiteral("valKind 多层声明语境未确认");
            if(!device || !allowed.contains(*value)) out.blockers << QStringLiteral("新 literal 未获设备约束证据支持");
            if(replace && f.raw==*value) return;
            out.patches.push_back(replace ? MakeUnitValPatch(*s->analysis.document,*s->analysis.source,f.value.node,*value,task)
                : MakeUnitValInsertion(*s->analysis.document,*s->analysis.source,f.instance.node,*value,task));
            if(replace) out.impact.changedValues << f.value.node;
            else out.impact.insertionParents << f.instance.node;
        };
        patch("SIUnit",u.siUnit,command.siLiteral,constraints.siLiterals); patch("multiplier",u.multiplier,command.multiplierLiteral,constraints.multiplierLiterals);
        out.changed=!out.patches.empty();
        if(!out.changed) out.blockers << QStringLiteral("没有字节变更，不输出重新格式化副本");
        Require(out.blockers.isEmpty(),"SCL 输出条件未满足；保留提案");
        phase.restart();
        const auto bytes=ApplySourcePatches(*s->analysis.source,s->analysis.sha256,out.patches,task);
        draftAttempted=true;
        out.draft=BuildSclEditSnapshot(bytes,{},task); draftBuilt=true;
        const auto mapping=StructuralCheck(*s,*out.draft,out.patches,task); invariantsChecked=true;
        auto target=command.target; target.identityDocument=out.draft->analysis.document;
        const auto mapped=[&](NodeId n) { return n==NoNode ? NoNode : mapping.at(n); };
        // Only a proven old-to-new identity map may cross the draft boundary.
        target.key.node=mapped(target.key.node); target.key.declaration=mapped(target.key.declaration);
        target.key.arrayDeclaration=mapped(target.key.arrayDeclaration); target.key.parentReport=mapped(target.key.parentReport);
        target.scope={mapped(target.scope.ied),mapped(target.scope.accessPoint),mapped(target.scope.server)};
        unitAttempted=true; const auto candidate=Units(*out.draft,target,budget);
        Require(!candidate.limited && candidate.rows.size()==1,"候选单位投影受限或不唯一");
        out.after=candidate.rows.front();
        if(command.siLiteral) Require(out.after->siUnit.literal==*command.siLiteral && out.after->siUnit.raw==*command.siLiteral,"候选 SIUnit 语义与目标不符");
        if(command.multiplierLiteral) Require(out.after->multiplier.literal==*command.multiplierLiteral && out.after->multiplier.raw==*command.multiplierLiteral,"候选倍率语义与目标不符");
        Require(!out.after->combined.isEmpty(),"候选单位组合未确认");
        out.validated=true;
        out.draftUs=phase.nsecsElapsed()/1000;
        out.proposal.insert("candidateSha256",QString::fromLatin1(out.draft->analysis.sha256));
        out.proposal.insert("candidateCombined",out.after->combined);
        out.proposal.insert("candidateExplanation",Explanation(*out.after));
    } catch(const TaskCancelled&) { throw; }
    catch(const std::exception& e) { out.blockers << QString::fromUtf8(e.what()); out.draft.reset(); out.validated=false; }
    QJsonArray blockers; for(const auto& b:out.blockers) blockers.append(b); out.proposal.insert("blockers",blockers);
    const auto ids=[](const QList<NodeId>& list) { QJsonArray a; for(auto n:list) a.append(n); return a; };
    // Local IDs are evidence previews only. Import never uses them as edit targets.
    out.proposal.insert("impact",QJsonObject{{"complete",out.impact.complete},{"workUsed",budget.used},
        {"changedValNodes",ids(out.impact.changedValues)},{"insertValDaiNodes",ids(out.impact.insertionParents)},{"memberNodes",ids(out.impact.members)},
        {"staticUserNodes",ids(out.impact.controls)},{"manualReviewNodes",ids(out.impact.manualReview)},
        {"templateReuseNodes",ids(out.impact.templateUsers)}});
    out.proposal.insert("timing",QJsonObject{{"impactUs",out.impactUs},{"draftUs",out.draftUs}});
    auto coverage=Coverage();
    coverage.insert("XML",draftBuilt ? "通过（候选重新读取）" : draftAttempted ? "未通过或资源受限，见阻断原因" : "未执行");
    coverage.insert("internalConsistency",invariantsChecked ? "通过当前结构/引用不变量与诊断比较；原有问题保留"
        : draftBuilt ? "未通过，见阻断原因" : "未执行");
    coverage.insert("unit",out.validated ? "通过 unit-0.1 支持子集候选检查" : unitAttempted ? "未通过或受限，见阻断原因" : "未执行候选检查");
    coverage.insert("impact",out.impact.complete ? "当前支持模型范围已完成" : "未完成，见阻断原因");
    out.proposal.insert("coverage",coverage);
    if(s) { out.proposal.insert("baseRuleVersion",s->analysis.ruleSetVersion); out.proposal.insert("mmsRuleVersion",s->mms.ruleSetVersion); }
    return out;
}
SclUnitEditTarget PrepareSclUnitEditTarget(const std::shared_ptr<const SclSnapshot>& s,const SclUnitEvidence& evidence,TaskControl* task)
{
    SclUnitEditTarget out;
    try {
        Require(s && evidence.document==s->analysis.document && evidence.sha256==s->analysis.sha256,"单位目标快照已失效");
        Budget budget{100000,0,task}; int matches=0;
        auto& c=out.command; c.identityDocument=s->analysis.document; c.sha256=s->analysis.sha256;
        c.target.identityDocument=s->analysis.document;
        if(evidence.templateOnly || evidence.logicalNode==NoNode || evidence.arrayDeclaration!=NoNode || evidence.arrayIndex>=0) {
            out.unit=evidence; c.proposalOnlyReason=QStringLiteral("模板或数组语境尚不支持实例修订；建议未绑定可导入的唯一实例，禁止 SCL 输出");
            c.proposalContext=evidence.objectPath+" / "+evidence.attributePath+" / FC "+evidence.unitFc;
            out.label=c.proposalContext+"\nSHA-256: "+QString::fromLatin1(s->analysis.sha256);
            out.siOptions=Options(*s,evidence.siUnit,false,budget); out.multiplierOptions=Options(*s,evidence.multiplier,true,budget);
            return out;
        }
        for(int i=0;i<int(s->tasks.catalog.instances.size());++i) {
            budget.Tick(); const auto& instance=s->tasks.catalog.instances[i];
            const auto& definition=s->tasks.catalog.definitions[instance.definition];
            if(instance.logicalNode!=evidence.logicalNode || definition.path!=evidence.objectPath) continue;
            c.target.kind=SclMmsQueryKind::ObjectEvidence; c.target.identityDocument=s->analysis.document;
            c.target.key.kind=SclMmsRecordKind::Signal; c.target.key.node=instance.logicalNode;
            c.target.key.record=i; c.target.key.field=definition.path;
            c.target.scope={evidence.ied,evidence.accessPoint,evidence.server}; ++matches;
        }
        Require(matches==1,"单位所属对象缺失或不唯一");
        auto result=Units(*s,c.target,budget);
        Require(!result.limited && result.rows.size()==1,"单位所属对象查询不完整");
        out.unit=result.rows.front();
        out.siOptions=Options(*s,out.unit.siUnit,false,budget);
        out.multiplierOptions=Options(*s,out.unit.multiplier,true,budget);
        const auto& d=*s->analysis.document;
        out.label=SclTaskPath(d,out.unit.logicalNode,true)+" / "+out.unit.objectPath
            +"\n单位 FC: "+out.unit.unitFc+"\nSHA-256: "+QString::fromLatin1(s->analysis.sha256);
#ifdef IEC61850_ENABLE_SCL_UNIT_EXPORT
        // Reviewed evidence catalog: only the frozen self-authored engineering
        // fixture has an import contract. No user toggle, path or filename grants it.
        if((s->analysis.sha256=="627400cd70fcbce0a3c1e539635313fc2467fb0e8c36a05e5eb5a2aac34564d1"
            || s->analysis.sha256=="764c01da96833faa0007ebadf3829769c7c80595e42719fbdd05c0337736c00c")
            && d.attribute(out.unit.ied,"name")=="UnitIED" && d.attribute(out.unit.accessPoint,"name")=="AP1")
            out.constraints={s->analysis.document,s->analysis.sha256,c.target.scope,
                "self-authored Task11Units / Task11UnitsMissingValues engineering contracts v2; local synthetic acceptance only",{"V","A",""},{"k","m",""}};
#endif
    } catch(const TaskCancelled&) { throw; }
    catch(const std::exception& e) { out.error=QString::fromUtf8(e.what()); }
    return out;
}

SclUnitEditCommand ImportSclUnitProposal(const SclSnapshot& s,const QJsonObject& json,TaskControl* task,int workLimit)
{
    Budget budget{std::clamp(workLimit,1,100000),0,task}; budget.Tick();
    Require(json.value("format")=="scl-unit-proposal-0.1" && json.value("ruleVersion")=="unit-0.1","提案格式或规则版本不支持");
    Require(!json.value("truncated").toBool() && QJsonDocument(json).toJson(QJsonDocument::Compact).size()<=1024*1024,"受限或超大提案不能导入");
    Require(json.value("sourceSha256").toString().toLatin1()==s.analysis.sha256,"提案原文件指纹不匹配");
    const auto id=json.value("target").toObject(); const auto changes=json.value("changes").toObject();
    Require(!id.isEmpty() && !changes.isEmpty() && changes.size()<=2,"提案没有完整目标或受支持变更");
    for(auto it=changes.begin();it!=changes.end();++it) Require((it.key()=="SIUnit" || it.key()=="multiplier") && it.value().isString(),"提案字段不在白名单");
    SclUnitEditCommand command; command.identityDocument=s.analysis.document; command.sha256=s.analysis.sha256;
    command.reason=json.value("reason").toString(); command.basis=json.value("basis").toString();
    if(changes.contains("SIUnit")) command.siLiteral=changes.value("SIUnit").toString();
    if(changes.contains("multiplier")) command.multiplierLiteral=changes.value("multiplier").toString();
    int found=0;
    for(int i=0;i<int(s.tasks.catalog.instances.size());++i) {
        budget.Tick();
        const auto& instance=s.tasks.catalog.instances[i]; const auto& definition=s.tasks.catalog.definitions[instance.definition];
        if(definition.path!=id.value("object").toString() || NodeKey(*s.analysis.document,instance.logicalNode,&budget)!=id.value("lnIdentity").toString()) continue;
        auto& target=command.target; target.kind=SclMmsQueryKind::ObjectEvidence; target.identityDocument=s.analysis.document;
        target.key.kind=SclMmsRecordKind::Signal; target.key.node=instance.logicalNode; target.key.record=i; target.key.field=definition.path;
        const auto result=Units(s,target,budget);
        Require(!result.limited && result.rows.size()==1 && Identity(s,result.rows.front(),&budget)==id,"提案完整身份不匹配");
        const auto& u=result.rows.front(); const auto old=json.value("old").toObject();
        Require(old.value("SIUnit").isString() && old.value("multiplier").isString()
            && old.value("SIUnit").toString()==u.siUnit.raw && old.value("SIUnitPresent").toBool()==u.siUnit.rawPresent
            && old.value("multiplier").toString()==u.multiplier.raw && old.value("multiplierPresent").toBool()==u.multiplier.rawPresent
            && old.value("combined").toString()==u.combined,"提案旧值与重新定位的目标不符");
        target.scope={u.ied,u.accessPoint,u.server}; ++found;
    }
    Require(found==1,"提案目标不存在或不唯一"); return command;
}
}
