#include "SclUnitEvidence.hpp"
#include "SclAnalysisService.hpp"
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace iec61850sim {
using namespace Scl;
namespace {
std::optional<int> Integer(const QString& value)
{
    static const QRegularExpression digits(QStringLiteral("^[+-]?[0-9]+$"));
    bool ok = false; const int number = value.toInt(&ok);
    if (ok && digits.match(value).hasMatch()) return number;
    return {};
}
struct Match {
    NodeId node = NoNode;
    SclUnitState state = SclUnitState::Missing;
    QList<NodeId> candidates;
    bool limited = false;
};
class Projector {
public:
    Projector(const SclSnapshot& snapshot, const SclObjectEvidence& target, const std::function<void()>& checkpoint)
        : s(snapshot), e(target), d(*snapshot.analysis.document), tick(checkpoint) {}
    SclUnitEvidence Run();
private:
    const SclSnapshot& s;
    const SclObjectEvidence& e;
    const Document& d;
    const std::function<void()>& tick;
    SclUnitEvidence out;
    QString Attr(NodeId n, const char* a) const { return n == NoNode ? QString{} : d.attribute(n,QLatin1String(a)); }
    Match Child(NodeId parent, const char* tag, const QString& name = QString(), bool instance = false, int index = -1);
    NodeId Type(NodeId declaration, SclUnitField* field = nullptr);
    Match ObjectInstance();
    SclUnitField Field(NodeId unitType, Match instance, const char* name, NodeId unitDeclaration);
    void Applications(NodeId type, QString path = {}, QString fc = {}, QList<SclEvidenceSource> declarations = {},
                      QSet<NodeId> ancestry = {}, int depth = 0);
};

void Projector::Applications(NodeId type, QString path, QString fc, QList<SclEvidenceSource> declarations,
                             QSet<NodeId> ancestry, int depth)
{
    tick();
    if (type == NoNode || ancestry.contains(type) || depth >= 32 || path.size() > 2048) {
        out.applicationsComplete = false; return;
    }
    ancestry.insert(type);
    for (auto c = d.nodes[type].firstChild; c != NoNode; c = d.nodes[c].nextSibling) {
        tick();
        if (!d.nodes[c].isScl() || d.nodes[c].name != (depth ? "BDA" : "DA")) continue;
        const auto name = Attr(c,"name");
        if (!depth && name != "mag" && name != "instMag" && name != "subMag" && name != "cVal"
            && name != "instCVal" && name != "subCVal" && name != "setMag") continue;
        const auto next = path.isEmpty() ? name : path + '.' + name;
        const auto effectiveFc = depth ? fc : Attr(c,"fc");
        auto sources = declarations; sources << SclEvidenceAt(s,c,"name");
        if (Attr(c,"bType") == "Struct") {
            Applications(Type(c),next,effectiveFc,std::move(sources),ancestry,depth+1);
            continue;
        }
        const auto kind = ClassifyUnitValue(e.cdc,next,effectiveFc,Attr(c,"bType"));
        if (kind != UnitValueKind::Magnitude && kind != UnitValueKind::Setting && kind != UnitValueKind::Angle) continue;
        if (out.applications.size() >= 200) { out.applicationsComplete = false; continue; }
        out.applications << SclUnitApplication{next,effectiveFc,kind == UnitValueKind::Angle
            ? QStringLiteral("unit-0.1/UNIT005") : QStringLiteral("unit-0.1/UNIT004"),kind,
            kind != UnitValueKind::Angle,std::move(sources)};
    }
}

Match Projector::Child(NodeId parent, const char* tag, const QString& name, bool instance, int index)
{
    if (parent == NoNode) return {};
    int count = 0; NodeId found = NoNode; bool blocked = false;
    Match result;
    for (auto c = d.nodes[parent].firstChild; c != NoNode; c = d.nodes[c].nextSibling) {
        tick();
        if (!d.nodes[c].isScl() || d.nodes[c].name != QLatin1String(tag)
            || (!name.isNull() && Attr(c,"name") != name)) continue;
        if (instance && index >= 0) {
            const auto rawIndex = Attr(c,"ix");
            static const QRegularExpression indexDigits(QStringLiteral("^[0-9]+$"));
            const auto ix = Integer(rawIndex);
            if (!ix || !indexDigits.match(rawIndex).hasMatch()) {
                // A malformed selector cannot be silently treated as another
                // element and must not turn into a template fallback.
                blocked = true;
                if (result.candidates.size() < 64) result.candidates << c;
                else result.limited = true;
                continue;
            }
            if (*ix != index) continue;
        }
        ++count; found = c;
        if (result.candidates.size() < 64) result.candidates << c;
        else result.limited = true;
        if (instance) blocked |= !Attr(c,"sGroup").isNull() || (index < 0 && !Attr(c,"ix").isNull());
        else blocked |= !Attr(c,"count").isNull();
    }
    if (count > 1 || blocked) {
        result.state = count > 1 ? SclUnitState::Ambiguous : SclUnitState::Blocked;
        return result;
    }
    return {found,count ? SclUnitState::Resolved : SclUnitState::Missing};
}

NodeId Projector::Type(NodeId declaration, SclUnitField* field)
{
    if (declaration == NoNode) return NoNode;
    const auto refs = s.analysis.outgoing.equal_range(declaration);
    NodeId target = NoNode; int count = 0;
    if (field) field->typeLinks << SclEvidenceAt(s,declaration,"type");
    for (auto it = refs.first; it != refs.second; ++it) {
        tick(); const auto& ref = s.analysis.references[it.value()];
        if (ref.kind != LinkKind::MemberType) continue;
        ++count;
        if (ref.state == LinkState::Resolved && ref.candidates.size() == 1) target = ref.candidates.front();
        else if (field) field->state = ref.state == LinkState::Ambiguous ? SclUnitState::Ambiguous : SclUnitState::Blocked;
        if (field) for (const auto n : ref.candidates) {
            tick();
            if (field->typeLinks.size() < 65) field->typeLinks << SclEvidenceAt(s,n,"id");
            else field->candidatesLimited = true;
        }
    }
    if (count != 1) {
        if (field) field->state = count > 1 ? SclUnitState::Ambiguous : SclUnitState::Blocked;
        return NoNode;
    }
    return target;
}

Match Projector::ObjectInstance()
{
    if (e.logicalNode == NoNode) return {};
    Match current{e.logicalNode,SclUnitState::Resolved};
    for (const auto& part : e.declarations) {
        tick(); const auto n = part.node;
        if (d.nodes[n].name != "DO" && d.nodes[n].name != "SDO") break;
        int index = -1;
        const auto count = Attr(n,"count");
        if (!count.isNull()) {
            const auto length = Integer(count);
            if (!length || *length <= 0 || n != e.arrayDeclaration || e.arrayIndex < 0 || e.arrayIndex >= *length)
                return {NoNode,SclUnitState::Blocked};
            index = e.arrayIndex;
        }
        if (current.node == NoNode) return current;
        current = Child(current.node,d.nodes[n].name == "DO" ? "DOI" : "SDI",Attr(n,"name"),true,index);
    }
    return current;
}

SclUnitField Projector::Field(NodeId unitType, Match units, const char* name, NodeId unitDeclaration)
{
    SclUnitField f;
    const auto declaration = Child(unitType,"BDA",QString::fromLatin1(name));
    f.state = declaration.state;
    const auto preserve = [&](const Match& match) {
        f.candidatesLimited |= match.limited;
        for (auto node : match.candidates) {
            tick(); auto source = SclEvidenceAt(s,node);
            source.raw = d.nodes[node].text;
            f.unresolvedSources << source;
        }
    };
    if (declaration.node == NoNode) { preserve(declaration); return f; }
    f.declaration = SclEvidenceAt(s,declaration.node,"name");
    if (Attr(declaration.node,"bType") != "Enum") { f.state = SclUnitState::Unsupported; return f; }
    const auto enumType = Type(declaration.node,&f);
    if (enumType == NoNode) return f;
    f.enumType = SclEvidenceAt(s,enumType,"id");
    if (d.nodes[enumType].name != "EnumType") { f.state = SclUnitState::Blocked; return f; }

    Match instance;
    if (units.node != NoNode) instance = Child(units.node,"DAI",QString::fromLatin1(name),true);
    else instance.state = units.state;
    f.instance = SclEvidenceAt(s,instance.node);
    int trueFlags = 0, falseFlags = 0; bool invalidFlag = false;
    for (const auto n : {unitDeclaration,declaration.node,instance.node}) {
        if (n == NoNode) continue;
        for (const auto* attr : {"valKind","valImport"}) {
            tick(); const auto source = SclEvidenceAt(s,n,QString::fromLatin1(attr));
            if (!source.present) continue;
            f.permissionSources << source;
            if (QString::fromLatin1(attr) == "valImport") {
                if (source.raw == "true" || source.raw == "1") ++trueFlags;
                else if (source.raw == "false" || source.raw == "0") ++falseFlags;
                else invalidFlag = true;
            }
        }
    }
    f.importState = invalidFlag || (trueFlags && falseFlags) ? SclUnitImport::Conflict
        : falseFlags ? SclUnitImport::DeclaredFalse
        : trueFlags && out.versionConfirmed ? SclUnitImport::DeclaredTrue : SclUnitImport::Unknown;
    if (units.state == SclUnitState::Ambiguous || units.state == SclUnitState::Blocked
        || instance.state == SclUnitState::Ambiguous || instance.state == SclUnitState::Blocked) {
        f.state = units.node == NoNode ? units.state : instance.state;
        preserve(units.node == NoNode ? units : instance);
        f.limitation = QStringLiteral("实例数组/定值组/候选不唯一，不能回退模板。"); return f;
    }
    Match val = Child(instance.node,"Val",{},true);
    if (val.state == SclUnitState::Ambiguous || val.state == SclUnitState::Blocked) {
        f.state = val.state; preserve(val); return f;
    }
    if (val.node != NoNode) f.origin = SclUnitOrigin::Instance;
    else {
        val = Child(declaration.node,"Val",{},true);
        if (val.state == SclUnitState::Ambiguous || val.state == SclUnitState::Blocked) { f.state = val.state; preserve(val); return f; }
        if (val.node != NoNode) f.origin = SclUnitOrigin::Template;
    }
    f.rawPresent = val.node != NoNode;
    f.value = SclEvidenceAt(s,val.node);
    if (f.rawPresent) { f.raw = d.nodes[val.node].text; f.value.raw = f.raw; }
    if (f.rawPresent && d.nodes[val.node].firstChild != NoNode) { f.state = SclUnitState::Unsupported; return f; }
    const auto raw = f.raw.trimmed();
    const auto number = f.rawPresent ? Integer(raw) : std::optional<int>{};
    QHash<int,int> ordCounts; QHash<QString,int> literalCounts;
    int matches = 0; NodeId defaultZero = NoNode;
    for (auto c = d.nodes[enumType].firstChild; c != NoNode; c = d.nodes[c].nextSibling) {
        tick(); if (!d.nodes[c].isScl() || d.nodes[c].name != "EnumVal") continue;
        const auto literal = d.nodes[c].text.trimmed(); const auto ordinal = Integer(Attr(c,"ord"));
        ++literalCounts[literal]; if (ordinal) ++ordCounts[*ordinal];
        if (ordinal && *ordinal == 0 && literal.isEmpty()) defaultZero = c;
        if (!f.rawPresent || (literal != raw && (!number || !ordinal || *number != *ordinal))) continue;
        ++matches;
        if (f.candidates.size() < 64)
            f.candidates << SclUnitEnumCandidate{SclEvidenceAt(s,c,"ord"),literal,Attr(c,"ord"),ordinal};
        else f.candidatesLimited = true;
    }
    if (!f.rawPresent) {
        f.state = SclUnitState::Missing;
        if (QString::fromLatin1(name) == "multiplier" && out.versionConfirmed && defaultZero != NoNode
            && ordCounts.value(0) == 1 && literalCounts.value(QStringLiteral("")) == 1) {
            f.state = SclUnitState::RuleDefault; f.origin = SclUnitOrigin::RuleDefault;
            f.literal = QStringLiteral(""); f.ordinal = 0; f.exponent = 0; f.factor = QStringLiteral("1");
            f.candidates << SclUnitEnumCandidate{SclEvidenceAt(s,defaultZero,"ord"),QStringLiteral(""),Attr(defaultZero,"ord"),0};
            f.limitation = QStringLiteral("文件无 Val；unit-0.1/UNIT006 的无倍率默认，不是文件原值或在线值。");
        }
        return f;
    }
    if (matches != 1 || !f.candidates.front().ordinal) {
        f.state = matches > 1 ? SclUnitState::Ambiguous : SclUnitState::Invalid; return f;
    }
    const auto& candidate = f.candidates.front();
    if (ordCounts.value(*candidate.ordinal) != 1 || literalCounts.value(candidate.literal) != 1) {
        f.state = SclUnitState::Ambiguous; return f;
    }
    f.ordinal = candidate.ordinal; f.literal = candidate.literal;
    f.literalMatched = f.literal == raw;
    f.ordinalCompatibility = !f.literalMatched;
    f.state = f.ordinalCompatibility ? SclUnitState::Compatible : SclUnitState::Resolved;
    if (QString::fromLatin1(name) == "multiplier") {
        f.exponent = UnitMultiplierExponent(f.literal,*f.ordinal);
        if (!f.exponent) f.state = SclUnitState::Unsupported;
        else f.factor = UnitMultiplierFactor(*f.exponent);
    }
    return f;
}

SclUnitEvidence Projector::Run()
{
    out.document = s.analysis.document; out.sha256 = s.analysis.sha256;
    out.logicalNode = e.logicalNode; out.objectType = e.objectType;
    out.ied = e.ied; out.accessPoint = e.accessPoint; out.server = e.server; out.logicalDevice = e.logicalDevice;
    out.objectPath = e.objectPath; out.attributePath = e.attributePath; out.valueFc = e.fc; out.cdc = e.cdc;
    out.arrayDeclaration = e.arrayDeclaration; out.arrayIndex = e.arrayIndex;
    out.sourceMember = e.member.node;
    out.declarations = e.declarations; out.typeLinks = e.typeLinks;
    out.templateOnly = e.logicalNode == NoNode;
    out.versionConfirmed = Attr(0,"version") == "2007" && Attr(0,"revision") == "B" && Attr(0,"release") == "4";
    if (out.versionConfirmed) out.profile = UnitProfile::Explicit2007B4;
    for (const auto* name : {"version","revision","release"}) out.versionSources << SclEvidenceAt(s,0,QString::fromLatin1(name));
    out.kind = ClassifyUnitValue(e.cdc,e.attributePath,e.fc,e.basicType);
    if (e.document != out.document || e.sha256 != out.sha256 || e.objectType == NoNode
        || e.state != LinkState::Resolved) {
        out.state = SclUnitState::Blocked; out.limitation = QStringLiteral("对象身份或类型链未唯一确定。"); return out;
    }
    for (const auto& part : e.declarations) {
        tick(); const auto count = Attr(part.node,"count");
        if (!count.isNull()) {
            const auto length = Integer(count);
            if (!length || e.arrayDeclaration != part.node || e.arrayIndex < 0 || e.arrayIndex >= *length) {
                out.state = SclUnitState::Blocked; out.limitation = QStringLiteral("数组未选择唯一有效元素。"); return out;
            }
        }
    }
    if (e.attributePath.isEmpty()) Applications(e.objectType);
    else if (out.kind == UnitValueKind::Magnitude || out.kind == UnitValueKind::Setting || out.kind == UnitValueKind::Angle)
        out.applications << SclUnitApplication{e.attributePath,e.fc,out.kind == UnitValueKind::Angle
            ? QStringLiteral("unit-0.1/UNIT005") : QStringLiteral("unit-0.1/UNIT004"),out.kind,
            out.kind != UnitValueKind::Angle,e.declarations};
    // Value semantics do not depend on the optional amplitude unit DA existing.
    if (out.kind == UnitValueKind::Angle) {
        if (out.versionConfirmed) {
            out.state = SclUnitState::RuleDefault; out.combined = QStringLiteral("deg"); out.formula = QStringLiteral("deg");
            out.rule = QStringLiteral("unit-0.1/UNIT005");
        } else { out.state = SclUnitState::Unsupported; out.limitation = QStringLiteral("相角单位待确认；不继承幅值配置。"); }
    } else if (out.kind == UnitValueKind::NotApplicable || out.kind == UnitValueKind::Configuration) {
        out.state = SclUnitState::NotApplicable; out.limitation = QStringLiteral("该字段不采用对象幅值单位。");
    } else if (out.kind == UnitValueKind::Unsupported) out.state = SclUnitState::Unsupported;
    const auto semanticState = out.state;
    const auto unit = Child(e.objectType,"DA",QStringLiteral("units"));
    for (auto node : unit.candidates) { tick(); out.unresolvedSources << SclEvidenceAt(s,node,"name"); }
    if (unit.node == NoNode) {
        if (out.kind != UnitValueKind::Angle && out.kind != UnitValueKind::NotApplicable
            && out.kind != UnitValueKind::Configuration && out.kind != UnitValueKind::Unsupported)
            out.state = unit.state;
        return out;
    }
    out.declarations << SclEvidenceAt(s,unit.node,"name");
    out.unitFc = Attr(unit.node,"fc");
    const auto amplitudeProblem = [&](SclUnitState state) {
        out.siUnit.state = state; out.multiplier.state = state;
        if (out.kind != UnitValueKind::Angle && out.kind != UnitValueKind::NotApplicable && out.kind != UnitValueKind::Configuration)
            out.state = state;
    };
    if (out.unitFc != "CF" || Attr(unit.node,"bType") != "Struct") { amplitudeProblem(SclUnitState::Unsupported); return out; }
    SclUnitField typeEvidence;
    const auto unitType = Type(unit.node,&typeEvidence); out.typeLinks << typeEvidence.typeLinks;
    if (unitType == NoNode) { amplitudeProblem(typeEvidence.state); return out; }
    auto object = ObjectInstance();
    Match instance = object.node == NoNode ? object : Child(object.node,"SDI",QStringLiteral("units"),true);
    out.siUnit = Field(unitType,instance,"SIUnit",unit.node); out.multiplier = Field(unitType,instance,"multiplier",unit.node);
    for (auto c = d.nodes[e.objectType].firstChild; c != NoNode; c = d.nodes[c].nextSibling) {
        tick(); const auto name = Attr(c,"name");
        if (d.nodes[c].isScl() && d.nodes[c].name == "DA" && (name == "sVC" || name == "magSVC" || name == "angSVC"))
            out.relatedScaling << SclEvidenceAt(s,c,"name");
    }
    if (out.kind == UnitValueKind::NotApplicable || out.kind == UnitValueKind::Configuration) {
        out.state = SclUnitState::NotApplicable; out.limitation = QStringLiteral("该字段不采用对象幅值单位。"); return out;
    }
    if (out.kind == UnitValueKind::Unsupported) { out.state = SclUnitState::Unsupported; return out; }
    if (out.kind == UnitValueKind::Angle) {
        out.state = semanticState;
        return out;
    }
    if (out.kind == UnitValueKind::Object && e.cdc != "MV" && e.cdc != "CMV" && e.cdc != "SAV" && e.cdc != "ASG") {
        out.state = SclUnitState::Unsupported; return out;
    }
    const auto known = [](SclUnitState state) { return state == SclUnitState::Resolved || state == SclUnitState::Compatible || state == SclUnitState::RuleDefault; };
    if (!known(out.siUnit.state)) { out.state = out.siUnit.state; return out; }
    if (!known(out.multiplier.state) || !out.multiplier.exponent) { out.state = out.multiplier.state; return out; }
    static const QSet<QString> knownUnits{"","m","s","A","V","W","VA","VAr","Hz","ohm","F","H","S","J","Pa",
        "kg","deg","rad",QString::fromUtf8("°C"),"dB","dBm",QString::fromUtf8("m²"),QString::fromUtf8("m³"),"m/s","V/Hz","Wh","VAh","VArh"};
    if (!knownUnits.contains(out.siUnit.literal)) {
        out.state = SclUnitState::Unsupported; out.limitation = QStringLiteral("文件枚举可解析；物理单位语义未支持。"); return out;
    }
    out.formula = UnitFormula(out.siUnit.literal,*out.multiplier.exponent);
    out.combined = ComposeUnit(out.siUnit.literal,*out.multiplier.exponent);
    out.rule = QStringLiteral("unit-0.1/UNIT007");
    out.state = !out.versionConfirmed || out.siUnit.ordinalCompatibility || out.multiplier.ordinalCompatibility
        ? SclUnitState::Compatible : SclUnitState::Resolved;
    if (!out.versionConfirmed) out.limitation = QStringLiteral("按实际文件枚举兼容解释；版本及在线值未确认。");
    if (out.templateOnly) out.limitation += QStringLiteral(" 仅模板证据，未绑定实例。");
    return out;
}
}

SclUnitEvidence ProjectSclUnitEvidence(const SclSnapshot& s, const SclObjectEvidence& target,
                                     const std::function<void()>& tick)
{
    return Projector(s,target,tick).Run();
}
}
