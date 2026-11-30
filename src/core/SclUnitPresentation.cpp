#include "SclUnitPresentation.hpp"
#include "SclUnitQuerySession.hpp"
#include "SclAnalysisService.hpp"
#include <algorithm>
#include <tuple>

namespace iec61850sim {
using namespace Scl;
QString SclUnitStateText(SclUnitState state)
{
    switch (state) {
    case SclUnitState::Missing: return QStringLiteral("文件未声明值");
    case SclUnitState::Resolved: return QStringLiteral("文件枚举已解析");
    case SclUnitState::Compatible: return QStringLiteral("兼容解释；版本或词法未确认");
    case SclUnitState::Ambiguous: return QStringLiteral("候选歧义");
    case SclUnitState::Invalid: return QStringLiteral("原值未匹配枚举");
    case SclUnitState::Blocked: return QStringLiteral("类型 / 实例语境未确定");
    case SclUnitState::Unsupported: return QStringLiteral("规则尚未支持");
    case SclUnitState::RuleDefault: return QStringLiteral("规则解释；不是文件原值");
    case SclUnitState::NotApplicable: return QStringLiteral("不采用对象幅值单位");
    }
    return {};
}
namespace {
QString Origin(SclUnitOrigin origin)
{
    switch (origin) {
    case SclUnitOrigin::Instance: return QStringLiteral("实例 Val");
    case SclUnitOrigin::Template: return QStringLiteral("模板 Val");
    case SclUnitOrigin::RuleDefault: return QStringLiteral("规则默认（无文件 Val）");
    default: return QStringLiteral("无已确认文件值");
    }
}
QString Summary(const SclUnitEvidence& e)
{
    if (!e.combined.isEmpty()) return e.combined;
    if (e.kind == UnitValueKind::Angle) return QStringLiteral("相角单位待确认");
    const bool adoptsObjectUnits = e.kind == UnitValueKind::Object || e.kind == UnitValueKind::Magnitude
        || e.kind == UnitValueKind::Setting;
    if (adoptsObjectUnits && e.state == SclUnitState::Missing
        && !e.siUnit.literal.isEmpty() && e.multiplier.state == SclUnitState::Missing)
        return e.siUnit.literal + QStringLiteral(" · 倍率未确认");
    return SclUnitStateText(e.state);
}
}

std::shared_ptr<const SclUnitPresentation> PresentSclUnits(const SclSnapshot& s,
    const std::vector<SclUnitEvidence>& rows, bool limited, const QString& limitation, TaskControl* task)
{
    auto out = std::make_shared<SclUnitPresentation>(); out->limited = limited;
    for (const auto& e : rows) {
        checkpoint(task);
        if (e.document != s.analysis.document || e.sha256 != s.analysis.sha256) {
            out->limited = true; out->summary = QStringLiteral("单位证据已过期");
            out->status = QStringLiteral("快照身份不匹配；未发布单位值或原文入口"); return out;
        }
    }
    out->summary = limited ? QStringLiteral("单位查询受限") : rows.empty() ? QStringLiteral("无适用单位证据")
        : rows.size() > 1 ? QStringLiteral("多个单位语境") : Summary(rows.front());
    out->status = QStringLiteral("unit-0.1 · 只读离线；在线未验证") + (limited ? QStringLiteral(" · 受限：") + limitation : QString());
    const auto add = [&](const QString& key,const QString& label,const QString& value,const QString& note,SclEvidenceSource source = {},bool present = true) {
        if (out->fields.size() >= 200) { out->limited = true; return; }
        auto explanation = note;
        if (source.precision == SclEvidencePrecision::OpeningTag) explanation += QStringLiteral(" · 标签起始行 %1").arg(source.location.line);
        out->fields.push_back({key,label,value,explanation,present,{source.node,source.attribute,{}}});
    };
    for (const auto& e : rows) {
        checkpoint(task);
        const auto identity = QStringLiteral("unit.%1.%2.%3.%4.%5.").arg(e.logicalNode).arg(e.objectType)
            .arg(e.arrayDeclaration).arg(e.arrayIndex).arg(e.objectPath + '/' + e.attributePath + '/' + e.valueFc);
        const auto context = e.objectPath + (e.attributePath.isEmpty() ? QString() : '.' + e.attributePath)
            + (e.arrayIndex >= 0 ? QStringLiteral(" [%1]").arg(e.arrayIndex) : QString());
        const auto stored = std::make_shared<const SclUnitEvidence>(e);
        if(out->editTargets.size()<64) out->editTargets.push_back(stored);
        else out->limited=true;
        const auto reference = [&](SclReferenceValueKind kind,const QString& value,const QString& fieldKey,SclEvidenceSource source = {}) {
            if (out->references.size() >= 64) { out->limited = true; return; }
            SclReferenceValue r{kind,value,{source.node,source.attribute,{}},MmsValueState::Derived};
            if (kind == SclReferenceValueKind::UnitSiRaw || kind == SclReferenceValueKind::UnitMultiplierRaw)
                r.origin = MmsValueState::Explicit;
            r.unit = stored; r.unitField = identity+fieldKey; out->references.push_back(std::move(r));
        };
        add(identity+"context",QStringLiteral("单位适用语境"),context,QStringLiteral("值 FC=%1；单位配置 FC=%2；%3").arg(e.valueFc,e.unitFc,e.templateOnly ? QStringLiteral("仅模板，未绑定实例") : QStringLiteral("当前实例")));
        add(identity+"combined",QStringLiteral("组合单位"),Summary(e),SclUnitStateText(e.state) + " · " + e.limitation);
        if (!e.combined.isEmpty()) reference(SclReferenceValueKind::UnitCombined,e.combined,"combined");
        for (const auto [field,name,key,kind] : {
            std::tuple<const SclUnitField*,QString,QString,SclReferenceValueKind>{&e.siUnit,"SIUnit","si",SclReferenceValueKind::UnitSiRaw},
            {&e.multiplier,"multiplier","multiplier",SclReferenceValueKind::UnitMultiplierRaw}}) {
            add(identity+key+".raw",name+QStringLiteral(" 文件原值"),field->raw,
                Origin(field->origin)+" · "+SclUnitStateText(field->state)
                    +(e.kind==UnitValueKind::Angle ? QStringLiteral(" · 对象幅值配置，仅作关联证据，不适用于该相角") : QString()),field->value,field->rawPresent);
            if (field->rawPresent) reference(kind,field->raw,key+".raw",field->value);
            const auto interpreted = field->ordinal ? field->literal + QStringLiteral(" [ord=%1]").arg(*field->ordinal) : QStringLiteral("未确认");
            add(identity+key+".enum",name+QStringLiteral(" 枚举解释"),interpreted,
                field->ordinalCompatibility ? QStringLiteral("数字 ord 兼容解释，不等于标准词法通过") : SclUnitStateText(field->state),field->enumType);
            if (field->exponent) add(identity+key+".factor",QStringLiteral("倍率指数 / 精确因子"),QStringLiteral("10^%1 = %2").arg(*field->exponent).arg(field->factor),Origin(field->origin));
            for (const auto& c : field->candidates) add(identity+key+".candidate."+QString::number(c.source.node),name+QStringLiteral(" 枚举依据 / 候选"),c.literal+" [ord="+c.rawOrdinal+']',SclUnitStateText(field->state),c.source);
            for (const auto& source : field->unresolvedSources) add(identity+key+".unresolved."+QString::number(source.node),name+QStringLiteral(" 未确定来源"),source.raw,SclUnitStateText(field->state),source);
        }
        if (!e.formula.isEmpty()) { add(identity+"formula",QStringLiteral("完整单位组合式"),e.formula,e.rule+QStringLiteral("；规则没有 XML 行号")); reference(SclReferenceValueKind::UnitFormula,e.formula,"formula"); }
        int count = 0;
        for (const auto& application : e.applications) {
            if (++count > 32) { out->limited = true; break; }
            add(identity+"applies."+application.attributePath,QStringLiteral("适用值 / 关联规则"),application.attributePath+" ["+application.fc+']',
                application.usesObjectUnits ? QStringLiteral("采用对象单位 · ")+application.rule : QStringLiteral("独立相角规则，不继承幅值倍率 · ")+application.rule,
                application.declarations.isEmpty() ? SclEvidenceSource{} : application.declarations.back());
        }
        if (!e.applicationsComplete) out->limited = true;
    }
    if (out->limited) out->status += QStringLiteral(" · 有界预览；不能视作完整清单");
    return out;
}

std::shared_ptr<const SclUnitPresentation> DescribeSclUnits(const SclSnapshot& s, SclMmsRequest target, TaskControl* task, int& remaining)
{
    if (remaining <= 0) return PresentSclUnits(s,{},true,QStringLiteral("当前页单位预算已用尽"),task);
    target.identityDocument = s.analysis.document; target.presentation = false;
    SclUnitRequest request; request.target = std::move(target); request.workLimit = remaining;
    auto result = QuerySclUnits(s,std::move(request),task); remaining = std::max(0,remaining-result.workUsed);
    return result.presentation;
}

SclReferenceTrace TraceSclUnit(const SclSnapshot& s, const SclReferenceValue& value, TaskControl* task)
{
    SclReferenceTrace out;
    const auto e = value.unit;
    out.node = {SclReferenceLabel(value.kind),value.value,QStringLiteral("只读单位组成；在线未验证"),QStringLiteral("根完整值")};
    if (!e || e->document != s.analysis.document || e->sha256 != s.analysis.sha256) { out.limited = true; return out; }
    QString expected;
    switch (value.kind) {
    case SclReferenceValueKind::UnitCombined: expected = e->combined; break;
    case SclReferenceValueKind::UnitFormula: expected = e->formula; break;
    case SclReferenceValueKind::UnitSiRaw: expected = e->siUnit.raw; if (!e->siUnit.rawPresent) { out.limited = true; return out; } break;
    case SclReferenceValueKind::UnitMultiplierRaw: expected = e->multiplier.raw; if (!e->multiplier.rawPresent) { out.limited = true; return out; } break;
    default: out.limited = true; return out;
    }
    if (value.value != expected) { out.limited = true; return out; }
    const auto add = [&](QString label,QString text,QString relation,SclEvidenceSource source = {}) {
        checkpoint(task);
        if (out.children.size() >= SclReferenceTrace::VisibleLimit-1) { out.limited = true; return; }
        SclTraceNode node{std::move(label),std::move(text),{},std::move(relation),source.node,source.attribute};
        if (source.precision == SclEvidencePrecision::OpeningTag) {
            node.location = source.location; node.explanation = QStringLiteral("标签起始行；同一文档快照");
            node.excerpt = s.analysis.source->line(source.location.line).text;
        }
        out.children.push_back(std::move(node));
    };
    add(e->attributePath.isEmpty() ? QStringLiteral("对象单位语境") : QStringLiteral("适用数值"),
        e->objectPath+(e->attributePath.isEmpty() ? QString() : '.'+e->attributePath)+" ["+e->valueFc+']',QStringLiteral("关联语境，不增加文件成员"));
    if (e->logicalNode != NoNode)
        add(QStringLiteral("实例作用域"),SclTaskPath(*s.analysis.document,e->logicalNode,true),QStringLiteral("所属 LN 实例"),SclEvidenceAt(s,e->logicalNode));
    else add(QStringLiteral("模板语境"),QStringLiteral("未绑定使用实例"),QStringLiteral("模板复用不选首个实例"));
    add(QStringLiteral("组合规则"),e->formula+" · "+e->rule,QStringLiteral("规则组合，无 XML 行"));
    for (const auto [field,name] : {std::pair<const SclUnitField*,QString>{&e->siUnit,"SIUnit"},{&e->multiplier,"multiplier"}}) {
        add(name+QStringLiteral(" 原始值"),field->rawPresent ? field->raw : QStringLiteral("文件未声明值"),Origin(field->origin),field->value);
        add(name+QStringLiteral(" BDA 声明"),name,QStringLiteral("类型声明"),field->declaration);
        for (const auto& source : field->typeLinks) add(name+QStringLiteral(" 类型引用 / 定义"),source.raw,QStringLiteral("引用解析"),source);
        for (const auto& c : field->candidates) add(name+QStringLiteral(" 枚举 literal / ord"),c.literal+" ["+c.rawOrdinal+']',QStringLiteral("枚举解释 / 候选"),c.source);
        for (const auto& source : field->unresolvedSources) add(name+QStringLiteral(" 未确定候选"),source.raw,QStringLiteral("候选，不是唯一关系"),source);
        if (field->exponent) add(QStringLiteral("指数 / 精确因子"),QStringLiteral("10^%1 = %2").arg(*field->exponent).arg(field->factor),Origin(field->origin));
    }
    for (const auto& source : e->declarations) add(QStringLiteral("对象 / 单位结构声明"),source.raw,QStringLiteral("所属类型链"),source);
    for (const auto& source : e->typeLinks) add(QStringLiteral("所属类型引用"),source.raw,QStringLiteral("引用解析"),source);
    for (const auto& application : e->applications) {
        add(QStringLiteral("适用属性"),application.attributePath+" ["+application.fc+']',application.rule,
            application.declarations.isEmpty() ? SclEvidenceSource{} : application.declarations.back());
    }
    for (const auto& source : e->versionSources) add(QStringLiteral("版本依据"),source.raw,QStringLiteral("版本声明；默认规则的适用边界"),source);
    for (const auto& source : e->relatedScaling) add(QStringLiteral("独立缩放配置"),source.raw,QStringLiteral("不是单位 multiplier，不参与单位前缀组合"),source);
    if (!e->applicationsComplete) out.limited = true;
    add(QStringLiteral("状态与限制"),SclUnitStateText(e->state)+" · "+e->limitation,QStringLiteral("证据边界"));
    return out;
}
}
