#include "IedSimModel.hpp"

#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <algorithm>
#include <tuple>

namespace iec61850sim::iedsim {
using namespace Scl;

ParsedValue ParseValue(const ValueType& type, const QString& raw, bool xml)
{
    if (raw.isNull() || raw.size() > 2048)
        return {{}, QStringLiteral("value-missing-or-too-long")};
    if (type.kind == ValueKind::Visible) {
        if (raw.size() > type.maxLength || std::any_of(raw.cbegin(), raw.cend(),
                [](QChar ch) { return ch.unicode() < 0x20 || ch.unicode() > 0x7e; }))
            return {{}, QStringLiteral("visible-string-range")};
        return {raw, {}};
    }
    if (type.kind == ValueKind::Quality) {
        const auto text = raw.trimmed();
        static const QRegularExpression digits(QStringLiteral("^[0-9]{1,5}$"));
        if (!digits.match(text).hasMatch() || text.toUInt() > 0x1fff)
            return {{}, QStringLiteral("quality-bits-range")};
        return {Quality{quint16(text.toUInt())}, {}};
    }
    auto text = raw;
    if (type.kind == ValueKind::Boolean && xml) {
        if (text.trimmed() == "0") text = QStringLiteral("false");
        if (text.trimmed() == "1") text = QStringLiteral("true");
    } else if (type.kind == ValueKind::Enum) {
        for (auto it = type.enumLabels.cbegin(); it != type.enumLabels.cend(); ++it) {
            if (it.value() == text.trimmed()) {
                text = QString::number(it.key());
                break;
            }
        }
    }
    const auto validation = ValidateTypedValue(type.spec, text);
    if (!validation.valid) return {{}, validation.reason};
    const auto& v = validation.normalized;
    switch (type.kind) {
    case ValueKind::Boolean: return {v == "true", {}};
    case ValueKind::Enum:
    case ValueKind::Signed: return {v.toLongLong(), {}};
    case ValueKind::Unsigned: return {v.toULongLong(), {}};
    case ValueKind::Float: return {v.toFloat(), {}, validation.precisionChanged};
    case ValueKind::Double: return {v.toDouble(), {}, validation.precisionChanged};
    case ValueKind::Timestamp: return {QDateTime::fromString(v, Qt::ISODateWithMs), {}};
    default: return {{}, QStringLiteral("unsupported-type")};
    }
}

namespace {

bool Kind(const Document& doc, NodeId id, const char* name)
{
    return id >= 0 && id < int(doc.nodes.size()) && doc.nodes[id].isScl() && doc.nodes[id].name == name;
}

QString Attr(const Document& doc, NodeId id, const char* name)
{
    return id == NoNode ? QString{} : doc.attribute(id, QString::fromLatin1(name));
}

QString LogicalName(const Document& doc, NodeId id)
{
    return Kind(doc, id, "LN0") ? QStringLiteral("LLN0") :
        Attr(doc, id, "prefix") + Attr(doc, id, "lnClass") + Attr(doc, id, "inst");
}

bool Part(const QString& value)
{
    static const QRegularExpression part(QStringLiteral("^[A-Za-z0-9_]{1,128}$"));
    return part.match(value).hasMatch();
}

bool UnsignedCount(const QString& text, int& result)
{
    static const QRegularExpression number(QStringLiteral("^[0-9]+$"));
    bool ok = false;
    result = text.toInt(&ok);
    return ok && number.match(text).hasMatch();
}

Target TargetFor(const Document& doc, const MmsServer& server)
{
    const auto name = [&](NodeId id, const char* attribute) {
        return QString::fromLatin1(QUrl::toPercentEncoding(Attr(doc, id, attribute)));
    };
    QString path;
    if (server.model.target() != NoNode) {
        path = '/' + NamespaceUri + QStringLiteral("/IED[") + name(server.ied, "name") + ']';
        for (const auto id : server.path) {
            if (Kind(doc, id, "AccessPoint")) path += QStringLiteral("/AccessPoint[") + name(id, "name") + ']';
            else if (Kind(doc, id, "ServerAt")) path += QStringLiteral("/ServerAt[") + name(id, "apName") + ']';
            else if (Kind(doc, id, "Server")) path += QStringLiteral("/Server");
        }
    }
    return {Attr(doc, server.ied, "name"), Attr(doc, server.accessPoint, "name"), path};
}

const QSet<QString> FunctionalConstraints = {"ST","MX","SP","SV","CF","DC","SG","SE","SR","OR",
    "BL","EX","CO","US","MS","RP","BR","LG","GO","GS"};

struct LimitReached {};
struct InstanceMatch { NodeId node = NoNode; bool ambiguous = false; };

struct AttributePath {
    QString ln, domain, object, attribute, fc, cdc;
    QStringList segments;
    int axis = -1, index = -1;
    InstanceMatch instance;
    QString description;
};

QString WireKey(const QString& domain, const QString& item, int index = -1, const QString& component = {})
{
    auto key = domain + '/' + item;
    if (index >= 0) key += '(' + QString::number(index) + ')' + (component.isEmpty() ? QString() : '$' + component);
    return key;
}

class Compiler {
public:
    Compiler(std::shared_ptr<const SclSnapshot> snapshot, const MmsServer& target, Target id,
             TaskControl* control, CompileLimits budget)
        : s(std::move(snapshot)), doc(*s->analysis.document), plan(target), task(control), limits(budget)
    {
        model.snapshot = s;
        model.scope = {target.ied, target.accessPoint, target.model.target()};
        model.identity = {s->analysis.sha256, std::move(id)};
    }

    Model Build();

private:
    void Tick() {
        checkpoint(task);
        if (++visits > limits.visits) throw LimitReached{};
    }
    void Charge(qint64 bytes) {
        model.estimatedBytes += bytes;
        if (model.estimatedBytes > limits.metadataBytes) throw LimitReached{};
    }
    void Issue(const QString& code, NodeId node, bool blocking = true) {
        ++(blocking ? model.blocking : model.warnings);
        if (model.diagnostics.size() < 256) model.diagnostics.push_back({code, node, blocking});
    }
    NodeId Resolve(NodeId, LinkKind);
    int Tree(TreeNode::Kind, int parent, const QString&, NodeId);
    using InstanceMap = QHash<QString, InstanceMatch>;
    InstanceMatch Instance(InstanceMatch, const char* tag, const QString&, int);
    ValueType Type(NodeId);
    void Initial(Field&, InstanceMatch);
    void Device(NodeId ld, const QString& domain);
    void Members(NodeId type, bool objects, bool top, int parent, const AttributePath&, int depth);
    void Expand(NodeId child, const QString& name, bool object, bool top, int parent,
                const AttributePath&, int depth, int index);
    void Leaf(NodeId, int parent, const AttributePath&);
    void AddDataSets();
    void AddBlocks();
    QVector<SlotId> BoundSlots(const Reference&);

    std::shared_ptr<const SclSnapshot> s;
    const Document& doc;
    const MmsServer& plan;
    TaskControl* task;
    CompileLimits limits;
    Model model;
    int visits = 0, bindings = 0;
    QHash<NodeId, InstanceMap> instances;
    QHash<NodeId, ValueType> types;
    QSet<NodeId> ancestry;
    QVector<NodeId> sets, blocks;
    QHash<NodeId, int> setIndex;
    QVector<SlotId> ordered;
};

NodeId Compiler::Resolve(NodeId node, LinkKind kind)
{
    NodeId result = NoNode;
    int count = 0;
    const auto range = s->analysis.outgoing.equal_range(node);
    for (auto it = range.first; it != range.second; ++it) {
        Tick();
        const auto& ref = s->analysis.references[it.value()];
        if (ref.kind != kind) continue;
        ++count;
        if (ref.state == LinkState::Resolved && ref.candidates.size() == 1) result = ref.candidates.front();
    }
    return count == 1 ? result : NoNode;
}

int Compiler::Tree(TreeNode::Kind kind, int parent, const QString& name, NodeId declaration)
{
    if (model.tree.size() >= limits.treeNodes) throw LimitReached{};
    Charge(sizeof(TreeNode) + sizeof(int) + 32 + name.size() * 2);
    const auto id = int(model.tree.size());
    model.tree.push_back({kind, parent, name, declaration, {}, NoSlot});
    if (parent < 0) model.roots.push_back(id);
    else model.tree[parent].children.push_back(id);
    return id;
}

InstanceMatch Compiler::Instance(InstanceMatch parent, const char* tag, const QString& name, int index)
{
    if (parent.node == NoNode || parent.ambiguous) return parent;
    const auto key = [](const QString& kind, const QString& value, const QString& ix) {
        return kind + '/' + value + '/' + ix;
    };
    auto cached = instances.constFind(parent.node);
    if (cached == instances.cend()) {
        InstanceMap children;
        for (auto child = doc.nodes[parent.node].firstChild; child != NoNode; child = doc.nodes[child].nextSibling) {
            Tick();
            if (!Kind(doc, child, "DOI") && !Kind(doc, child, "SDI") && !Kind(doc, child, "DAI")) continue;
            const auto raw = Attr(doc, child, "ix");
            int parsed = 0;
            const auto ix = raw.isNull() ? QString() : UnsignedCount(raw, parsed) ? QString::number(parsed) : raw;
            const auto id = key(doc.nodes[child].name, Attr(doc, child, "name"), ix);
            if (!children.contains(id)) Charge(sizeof(InstanceMatch) + 64 + id.size() * 2);
            auto& entry = children[id];
            if (entry.node != NoNode) entry.ambiguous = true;
            else entry.node = child;
        }
        cached = instances.insert(parent.node, std::move(children));
    }
    return cached.value().value(key(QString::fromLatin1(tag), name, index < 0 ? QString() : QString::number(index)));
}

ValueType Compiler::Type(NodeId node)
{
    if (auto it = types.constFind(node); it != types.cend()) return it.value();
    ValueType type;
    const auto basic = Attr(doc, node, "bType");
    type.spec.bType = basic;
    type.spec.writable = true;
    if (basic == "BOOLEAN") type.kind = ValueKind::Boolean;
    else if (basic == "FLOAT32") type.kind = ValueKind::Float;
    else if (basic == "FLOAT64") type.kind = ValueKind::Double;
    else if (basic == "Quality") type.kind = ValueKind::Quality;
    else if (basic == "Timestamp") {
        type.kind = ValueKind::Timestamp;
        type.spec.bType = QStringLiteral("TIMESTAMP_DTO");
    } else if (basic == "Enum") {
        const auto target = Resolve(node, LinkKind::MemberType);
        if (Kind(doc, target, "EnumType")) {
            bool valid = true;
            QSet<QString> labels;
            for (auto e = doc.nodes[target].firstChild; e != NoNode; e = doc.nodes[e].nextSibling) {
                Tick();
                if (!Kind(doc, e, "EnumVal")) continue;
                bool ok = false;
                const auto ordinal = Attr(doc, e, "ord").toInt(&ok);
                const auto label = doc.nodes[e].text.trimmed();
                if (type.enumLabels.size() >= 4096) throw LimitReached{};
                if (!ok || label.isEmpty() || label.size() > 256 || labels.contains(label) || type.enumLabels.contains(ordinal)) {
                    valid = false;
                    continue;
                }
                labels.insert(label);
                Charge(96 + label.size() * 2);
                type.enumLabels.insert(ordinal, label);
                type.spec.enumValues.push_back(QString::number(ordinal));
            }
            if (valid && !labels.isEmpty()) {
                for (auto it = type.enumLabels.cbegin(); it != type.enumLabels.cend(); ++it)
                    if (type.spec.enumValues.contains(it.value()) && it.value() != QString::number(it.key())) valid = false;
                if (valid) {
                    type.kind = ValueKind::Enum;
                    type.spec.bType = QStringLiteral("ENUM");
                }
            }
        }
    } else {
        static const QRegularExpression integer(QStringLiteral("^INT(8|16|24|32|64)(U?)$"));
        static const QRegularExpression visible(QStringLiteral("^VisString(32|64|65|129|255)$"));
        const auto number = integer.match(basic);
        const auto string = visible.match(basic);
        if (number.hasMatch()) {
            const bool unsignedType = !number.captured(2).isEmpty();
            type.kind = unsignedType ? ValueKind::Unsigned : ValueKind::Signed;
            type.spec.bType = (unsignedType ? QStringLiteral("UINT") : QStringLiteral("INT")) + number.captured(1);
        } else if (string.hasMatch()) {
            type.kind = ValueKind::Visible;
            type.maxLength = string.captured(1).toInt();
        }
    }
    type.spec.writable = type.kind != ValueKind::Unsupported;
    types.insert(node, type);
    return type;
}

void Compiler::Initial(Field& field, InstanceMatch instance)
{
    if (instance.ambiguous) {
        Issue(QStringLiteral("instance-ambiguous"), instance.node);
        return;
    }
    for (const auto& candidate : {std::pair{instance.node, ValueSource::Instance},
                                  std::pair{field.declaration, ValueSource::Template}}) {
        if (candidate.first == NoNode) continue;
        NodeId val = NoNode;
        bool grouped = false;
        for (auto child = doc.nodes[candidate.first].firstChild; child != NoNode; child = doc.nodes[child].nextSibling) {
            Tick();
            if (!Kind(doc, child, "Val")) continue;
            if (!Attr(doc, child, "sGroup").isNull()) {
                grouped = true;
                continue;
            }
            if (val != NoNode) {
                Issue(QStringLiteral("initial-value-ambiguous"), child);
                return;
            }
            val = child;
        }
        if (val == NoNode) {
            if (grouped) {
                Issue(QStringLiteral("initial-value-setting-group"), candidate.first, false);
                return;
            }
            continue;
        }
        field.initialNode = val;
        const auto& raw = doc.nodes[val].text;
        const auto parsed = ParseValue(field.type, raw.isNull() ? QStringLiteral("") : raw, true);
        if (!parsed.error.isEmpty()) {
            Issue(QStringLiteral("initial-value-invalid"), val);
            return;
        }
        field.initial = parsed.value;
        field.initialSource = candidate.second;
        if (parsed.precisionChanged) Issue(QStringLiteral("initial-value-rounded"), val, false);
        return;
    }
}

void Compiler::Device(NodeId ld, const QString& domain)
{
    const auto root = Tree(TreeNode::Kind::Device, -1, Attr(doc, ld, "inst"), ld);
    QHash<QString, int> names;
    for (auto ln = doc.nodes[ld].firstChild; ln != NoNode; ln = doc.nodes[ln].nextSibling) {
        Tick();
        if (Kind(doc, ln, "LN0") || Kind(doc, ln, "LN")) ++names[LogicalName(doc, ln)];
    }
    if (names.isEmpty()) Issue(QStringLiteral("logical-node-missing"), ld);
    for (auto ln = doc.nodes[ld].firstChild; ln != NoNode; ln = doc.nodes[ln].nextSibling) {
        Tick();
        const bool zero = Kind(doc, ln, "LN0");
        if (!zero && !Kind(doc, ln, "LN")) continue;
        const auto name = LogicalName(doc, ln);
        const auto cls = Attr(doc, ln, "lnClass");
        const auto inst = Attr(doc, ln, "inst");
        if (!Part(name) || names.value(name) != 1 || cls.isEmpty() ||
            (zero ? cls != "LLN0" || !inst.isEmpty() : inst.isNull())) {
            Issue(QStringLiteral("logical-node-identity"), ln);
            continue;
        }
        const auto parent = Tree(TreeNode::Kind::LogicalNode, root, name, ln);
        const auto type = Resolve(ln, LinkKind::LogicalNodeType);
        if (!Kind(doc, type, "LNodeType")) Issue(QStringLiteral("logical-node-type"), ln);
        else {
            AttributePath path;
            path.domain = domain;
            path.ln = name;
            path.instance.node = ln;
            Members(type, true, true, parent, path, 0);
        }
        for (auto child = doc.nodes[ln].firstChild; child != NoNode; child = doc.nodes[child].nextSibling) {
            Tick();
            if (Kind(doc, child, "DataSet")) sets.push_back(child);
            else if (Kind(doc, child, "ReportControl") || Kind(doc, child, "GSEControl") ||
                     Kind(doc, child, "SampledValueControl")) blocks.push_back(child);
        }
    }
}

void Compiler::Members(NodeId type, bool objects, bool top, int parent,
                       const AttributePath& path, int depth)
{
    Tick();
    if (depth >= 32 || ancestry.contains(type)) {
        Issue(QStringLiteral("type-depth-or-cycle"), type);
        return;
    }
    ancestry.insert(type);
    const auto selected = [&](NodeId id) {
        if (top) return Kind(doc, id, "DO");
        return objects ? Kind(doc, id, "SDO") || Kind(doc, id, "DA") : Kind(doc, id, "BDA");
    };
    const auto nameKey = [&](NodeId id, const QString& name) {
        return Kind(doc, id, "DA") ? name + '$' + Attr(doc, id, "fc") : name;
    };
    QHash<QString, int> names;
    QHash<QString, int> plainAttributes;
    for (auto id = doc.nodes[type].firstChild; id != NoNode; id = doc.nodes[id].nextSibling) {
        Tick();
        if (!selected(id)) continue;
        const auto name = Attr(doc, id, "name");
        ++names[nameKey(id, name)];
        if (Kind(doc, id, "DA")) ++plainAttributes[name];
    }
    for (auto id = doc.nodes[type].firstChild; id != NoNode; id = doc.nodes[id].nextSibling) {
        Tick();
        if (!selected(id)) continue;
        const auto name = Attr(doc, id, "name");
        if (!Part(name) || names.value(nameKey(id, name)) != 1 ||
                (Kind(doc, id, "SDO") && plainAttributes.contains(name))) {
            Issue(QStringLiteral("template-member-identity"), id);
            continue;
        }
        const auto rawCount = Attr(doc, id, "count");
        int count = 0;
        if (!rawCount.isNull() && (!UnsignedCount(rawCount, count) || count < 1)) {
            Issue(QStringLiteral("array-count-invalid"), id);
            continue;
        }
        if (count > limits.arrayElements) throw LimitReached{};
        if (count && path.axis >= 0) {
            Issue(QStringLiteral("nested-array-unsupported"), id);
            continue;
        }
        auto childPath = path;
        if (Kind(doc, id, "DA") && plainAttributes.value(name) > 1 && path.instance.node != NoNode) {
            // A DAI/SDI has no FC selector. Do not assign one instance value to multiple FCs.
            for (const char* tag : {"DAI", "SDI"}) {
                for (int index = count ? 0 : -1; index < count; ++index) {
                    Tick();
                    auto instance = Instance(path.instance, tag, name, index);
                    if (instance.node != NoNode) {
                        childPath.instance = {instance.node, true};
                        break;
                    }
                }
            }
        }
        for (int index = count ? 0 : -1; index < count; ++index)
            Expand(id, name, top || Kind(doc, id, "SDO"), top, parent, childPath, depth, index);
    }
    ancestry.remove(type);
}

void Compiler::Expand(NodeId node, const QString& name, bool object, bool top, int parent,
                      const AttributePath& context, int depth, int index)
{
    Tick();
    auto path = context;
    if (index >= 0) {
        path.axis = int(path.segments.size());
        path.index = index;
    }
    path.segments.push_back(name);
    const auto display = index < 0 ? name : name + '(' + QString::number(index) + ')';
    const auto type = Attr(doc, node, "bType");
    const bool structure = type == "Struct";
    path.instance = Instance(context.instance, top ? "DOI" : object || structure ? "SDI" : "DAI", name, index);
    if (object) {
        path.object = context.object.isEmpty() ? display : context.object + '.' + display;
        const auto target = Resolve(node, LinkKind::MemberType);
        if (!Kind(doc, target, "DOType")) {
            Issue(QStringLiteral("object-type"), node);
            return;
        }
        path.cdc = Attr(doc, target, "cdc");
        if (path.cdc.isEmpty()) Issue(QStringLiteral("cdc-missing"), target);
        const auto description = Attr(doc, node, "desc");
        if (!description.isEmpty()) path.description = description;
        Members(target, true, false, Tree(TreeNode::Kind::Object, parent, display, node), path, depth + 1);
    } else {
        path.attribute = context.attribute.isEmpty() ? display : context.attribute + '.' + display;
        if (context.attribute.isEmpty()) path.fc = Attr(doc, node, "fc");
        if (!FunctionalConstraints.contains(path.fc)) {
            Issue(QStringLiteral("functional-constraint"), node);
            return;
        }
        const auto element = Tree(TreeNode::Kind::Attribute, parent, display, node);
        if (structure) {
            const auto target = Resolve(node, LinkKind::MemberType);
            if (!Kind(doc, target, "DAType")) Issue(QStringLiteral("structured-type"), node);
            else Members(target, false, false, element, path, depth + 1);
        } else Leaf(node, element, path);
    }
}

void Compiler::Leaf(NodeId node, int parent, const AttributePath& path)
{
    if (model.fields.size() >= limits.fields) throw LimitReached{};
    Field field;
    field.domain = path.domain;
    const int itemParts = path.axis < 0 ? int(path.segments.size()) : path.axis + 1;
    field.item = path.ln + '$' + path.fc + '$' + path.segments.mid(0, itemParts).join('$');
    field.component = path.segments.mid(itemParts).join('$');
    field.key = WireKey(field.domain, field.item, path.index, field.component);
    if (field.key.size() > 2048 || model.slotsByKey.contains(field.key)) {
        Issue(QStringLiteral("field-identity"), node);
        return;
    }
    field.fc = path.fc;
    field.arrayIndex = path.index;
    field.objectPath = path.object;
    field.attributePath = path.attribute;
    field.cdc = path.cdc;
    field.basicType = Attr(doc, node, "bType");
    field.treeNode = parent;
    field.declaration = node;
    field.instance = path.instance.ambiguous ? NoNode : path.instance.node;
    field.description = Attr(doc, field.instance, "desc");
    if (field.description.isEmpty()) field.description = Attr(doc, node, "desc");
    if (field.description.isEmpty()) field.description = path.description;
    field.type = Type(node);
    field.protocolOwned = field.fc == "CO" && field.cdc == "SPC";
    if (field.protocolOwned) field.type.spec.writable = false;
    else if (field.type.kind == ValueKind::Unsupported) Issue(QStringLiteral("leaf-type-unsupported"), node);
    else Initial(field, path.instance);
    Charge(sizeof(Field) + sizeof(QVector<MemberUse>) + sizeof(SlotId) + 160 + 2 *
        (field.key.size() + field.domain.size() + field.item.size() + field.component.size() +
         field.objectPath.size() + field.attributePath.size() + field.description.size()));
    if (const auto* string = std::get_if<QString>(&field.initial)) Charge(string->size() * 2);

    for (auto declaration = parent; declaration >= 0 &&
            model.tree[declaration].kind == TreeNode::Kind::Attribute; declaration = model.tree[declaration].parent) {
        Tick();
        const auto source = model.tree[declaration].declaration;
        const auto enabled = [&](const char* name) {
            const auto raw = Attr(doc, source, name);
            return raw == "true" || raw == "1";
        };
        field.dataChange |= enabled("dchg");
        field.qualityChange |= enabled("qchg");
        field.dataUpdate |= enabled("dupd");
    }
    const auto slot = int(model.fields.size());
    model.tree[parent].slot = slot;
    model.slotsByKey.insert(field.key, slot);
    model.fields.push_back(std::move(field));
}

QVector<SlotId> Compiler::BoundSlots(const Reference& ref)
{
    QVector<SlotId> result;
    const auto key = WireKey(ref.mmsDomain, ref.mmsItem, ref.arrayIndex, ref.mmsComponent);
    if (const auto exact = model.slotsByKey.constFind(key); exact != model.slotsByKey.cend()) {
        if (++bindings > limits.memberBindings) throw LimitReached{};
        Charge(sizeof(SlotId) + sizeof(MemberUse));
        if (!model.fields[exact.value()].protocolOwned && model.fields[exact.value()].type.kind != ValueKind::Unsupported) result.push_back(exact.value());
        return result;
    }
    // A structured member projects its covered leaves in declaration order. An
    // unindexed array is kept as a declaration until a single element is selected.
    const auto prefix = key + '$';
    auto it = std::lower_bound(ordered.cbegin(), ordered.cend(), prefix,
        [&](SlotId slot, const QString& value) { return model.fields[slot].key < value; });
    for (; it != ordered.cend() && model.fields[*it].key.startsWith(prefix); ++it) {
        Tick();
        if (++bindings > limits.memberBindings) throw LimitReached{};
        Charge(sizeof(SlotId) + sizeof(MemberUse));
        const auto& field = model.fields[*it];
        if (field.protocolOwned || field.type.kind == ValueKind::Unsupported || field.arrayIndex != ref.arrayIndex) return {};
        result.push_back(*it);
    }
    std::sort(result.begin(), result.end());
    return result;
}

void Compiler::AddDataSets()
{
    model.memberUses.resize(model.fields.size());
    if (sets.isEmpty()) return;
    ordered.reserve(model.fields.size());
    for (SlotId slot = 0; slot < model.fields.size(); ++slot) ordered.push_back(slot);
    std::sort(ordered.begin(), ordered.end(), [&](SlotId a, SlotId b) {
        checkpoint(task);
        return model.fields[a].key < model.fields[b].key;
    });
    const auto key = [&](NodeId set) {
        const auto ln = doc.nodes[set].parent;
        const auto domain = s->mmsIndex.domainsByDevice.value(doc.nodes[ln].parent).name;
        return domain + '/' + LogicalName(doc, ln) + '$' + Attr(doc, set, "name");
    };
    QHash<QString, int> counts;
    for (const auto node : sets) { Tick(); ++counts[key(node)]; }
    for (const auto node : sets) {
        Tick();
        DataSet set;
        set.key = key(node);
        Charge(sizeof(DataSet) + 48 + set.key.size() * 2);
        set.declaration = node;
        set.complete = Part(Attr(doc, node, "name")) && counts.value(set.key) == 1;
        if (!set.complete) Issue(QStringLiteral("dataset-identity"), node);
        const auto index = int(model.dataSets.size());
        int ordinal = 0;
        for (auto child = doc.nodes[node].firstChild; child != NoNode; child = doc.nodes[child].nextSibling) {
            Tick();
            if (!Kind(doc, child, "FCDA")) continue;
            Member member;
            member.ordinal = ++ordinal;
            member.declaration = child;
            member.fc = Attr(doc, child, "fc");
            if (const auto found = s->mmsIndex.memberReferences.constFind(child); found != s->mmsIndex.memberReferences.cend()) {
                const auto& ref = s->analysis.references[found.value()];
                member.declared = ref.declared;
                member.domain = ref.mmsDomain;
                member.item = ref.mmsItem;
                member.component = ref.mmsComponent;
                member.arrayIndex = ref.arrayIndex;
                member.state = ref.state;
                if (ref.state == LinkState::Resolved) {
                    if (!ref.mmsItem.isEmpty()) member.fields = BoundSlots(ref);
                    if (member.fields.isEmpty()) member.state = LinkState::Unsupported;
                }
            }
            if (member.fields.isEmpty()) {
                Issue(QStringLiteral("dataset-member-unbound"), child);
                set.complete = false;
            }
            for (const auto slot : member.fields) model.memberUses[slot].push_back({index, ordinal - 1});
            Charge(sizeof(Member) + 48 + 2 * (member.declared.size() + member.domain.size() +
                member.item.size() + member.component.size()));
            set.members.push_back(std::move(member));
        }
        if (!ordinal) {
            Issue(QStringLiteral("dataset-empty"), node);
            set.complete = false;
        }
        setIndex.insert(node, index);
        model.dataSets.push_back(std::move(set));
    }
}

void Compiler::AddBlocks()
{
    QHash<QString, int> counts;
    const auto key = [&](NodeId node) {
        const auto ln = doc.nodes[node].parent;
        return s->mmsIndex.domainsByDevice.value(doc.nodes[ln].parent).name + '/' +
               LogicalName(doc, ln) + '$' + doc.nodes[node].name + '$' + Attr(doc, node, "name");
    };
    for (const auto node : blocks) { Tick(); ++counts[key(node)]; }
    for (const auto node : blocks) {
        Tick();
        ControlBlock block;
        block.declaration = node;
        block.kind = Kind(doc, node, "ReportControl") ? ControlBlock::Kind::Report :
            Kind(doc, node, "GSEControl") ? ControlBlock::Kind::Goose : ControlBlock::Kind::SampledValues;
        block.key = key(node);
        Charge(sizeof(ControlBlock) + 64 + block.key.size() * 2);
        const auto source = Resolve(node, LinkKind::ControlDataSet);
        block.dataSet = setIndex.value(source, -1);
        const bool bound = block.dataSet >= 0 && model.dataSets[block.dataSet].complete;
        const bool unique = Part(Attr(doc, node, "name")) && counts.value(block.key) == 1;
        if (!unique || !bound) Issue(QStringLiteral("control-dataset-unbound"), node, false);
        if (block.kind == ControlBlock::Kind::Report) {
            const int reportIndex = s->mmsIndex.reports.value(node, -1);
            if (reportIndex >= 0) {
                block.report = s->mms.reports[reportIndex];
                const auto buffered = block.report.fields.value("buffered");
                const bool reportTypeKnown = buffered.value.isValid();
                for (const int index : s->mmsIndex.instancesByReport.value(node)) {
                    Tick();
                    const auto& instance = s->mms.instances[index];
                    auto copy = block;
                    copy.instanceName = instance.name;
                    copy.instanceOrdinal = instance.ordinal;
                    copy.key += '$' + QString::number(instance.ordinal);
                    Charge(sizeof(ControlBlock) + 64 + 2 * (copy.key.size() + copy.instanceName.size()));
                    copy.eligible = unique && bound && reportTypeKnown && !instance.mmsItem.isEmpty();
                    model.blocks.push_back(std::move(copy));
                }
            }
        }
        model.blocks.push_back(std::move(block)); // The source declaration also survives without an instance.
    }
}

Model Compiler::Build()
{
    for (const auto& domain : plan.domains) {
        Tick();
        if (domain.state != MmsValueState::Derived || !Part(domain.name))
            Issue(QStringLiteral("logical-device-domain"), domain.device);
        else Device(domain.device, domain.name);
    }
    if (model.fields.isEmpty()) Issue(QStringLiteral("no-fields"), model.scope.server);
    AddDataSets();
    AddBlocks();
    checkpoint(task);
    return std::move(model);
}
} // namespace

QVector<TargetChoice> ListTargets(const SclSnapshot& snapshot, TaskControl* task)
{
    checkpoint(task);
    QVector<TargetChoice> result;
    if (!snapshot.analysis.document || !snapshot.mms.complete) return result;
    for (const auto& server : snapshot.mms.servers) {
        checkpoint(task);
        result.push_back({TargetFor(*snapshot.analysis.document, server), server.model.state});
    }
    return result;
}

CompileResult Compile(std::shared_ptr<const SclSnapshot> snapshot, const Target& request,
                      TaskControl* task, const CompileLimits& limits)
{
    using Status = CompileResult::Status;
    try {
        checkpoint(task);
        if (!snapshot || !snapshot->analysis.document || snapshot->analysis.sha256.size() != 64)
            return {Status::Rejected, {}, QStringLiteral("snapshot-required")};
        if (!snapshot->mms.complete || snapshot->mmsIndex.limited)
            return {Status::Limited, {}, QStringLiteral("snapshot-coverage-limited")};
        const MmsServer* chosen = nullptr;
        Target target;
        for (const auto& candidate : snapshot->mms.servers) {
            checkpoint(task);
            const auto id = TargetFor(*snapshot->analysis.document, candidate);
            if (id.ied != request.ied || id.accessPoint != request.accessPoint) continue;
            if (chosen || candidate.model.target() == NoNode)
                return {Status::Rejected, {}, QStringLiteral("server-unresolved-or-ambiguous")};
            chosen = &candidate;
            target = id;
        }
        if (!chosen || request.ied.isEmpty() || request.accessPoint.isEmpty() ||
            (!request.serverPath.isEmpty() && target.serverPath != request.serverPath))
            return {Status::Rejected, {}, QStringLiteral("server-selection-mismatch")};
        const CompileLimits defaults;
        const CompileLimits budget{std::min(limits.visits, defaults.visits), std::min(limits.fields, defaults.fields),
            std::min(limits.treeNodes, defaults.treeNodes), std::min(limits.arrayElements, defaults.arrayElements),
            std::min(limits.memberBindings, defaults.memberBindings), std::min(limits.metadataBytes, defaults.metadataBytes)};
        auto model = std::make_shared<const Model>(Compiler(snapshot, *chosen, target, task, budget).Build());
        return {model->complete() ? Status::Ready : Status::Rejected, model,
            model->complete() ? QString() : QStringLiteral("model-diagnostics-blocking")};
    } catch (const TaskCancelled&) {
        return {Status::Cancelled, {}, QStringLiteral("cancelled")};
    } catch (const LimitReached&) {
        return {Status::Limited, {}, QStringLiteral("model-budget-exceeded")};
    }
}

} // namespace iec61850sim::iedsim
