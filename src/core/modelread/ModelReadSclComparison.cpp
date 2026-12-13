#include "modelread/ModelReadSclComparison.hpp"

#include <QHostAddress>
#include <QSet>
#include <algorithm>
#include <map>
#include <tuple>

namespace iec61850sim {
namespace {
using Scl::NodeId;
using Scl::NoNode;
using Category = OnlineCategory;
using Status = OnlineStatus;
using Difference = ModelReadDifference;
using Reason = ModelReadComparisonReason;

constexpr int CandidateLimit = 4096;

QString Attribute(const Scl::Document& doc, NodeId node, const char* name)
{
    return doc.attribute(node, QString::fromLatin1(name));
}

QString LogicalNodeName(const Scl::Document& doc, NodeId node)
{
    if (node == NoNode || !doc.nodes[node].isScl())
        return {};
    if (doc.nodes[node].name == "LN0")
        return QStringLiteral("LLN0");
    if (doc.nodes[node].name != "LN" || Attribute(doc, node, "lnClass").isEmpty())
        return {};
    return Attribute(doc, node, "prefix") + Attribute(doc, node, "lnClass") + Attribute(doc, node, "inst");
}

QString DataSetItem(const Scl::Document& doc, NodeId dataSet)
{
    const auto name = Attribute(doc, dataSet, "name");
    const auto ln = LogicalNodeName(doc, doc.nodes[dataSet].parent);
    return name.isEmpty() || ln.isEmpty() ? QString() : ln + '$' + name;
}

auto ScopedServer(const SclSnapshot& snapshot, const ModelReadSclScope& scope)
{
    return std::find_if(snapshot.mms.servers.cbegin(), snapshot.mms.servers.cend(), [&](const auto& entry) {
        return entry.ied == scope.ied && entry.accessPoint == scope.accessPoint && entry.model.target() == scope.server;
    });
}

bool HasDomainName(const Scl::MmsDomain& domain)
{
    return !domain.name.isEmpty() && (domain.state == Scl::MmsValueState::Explicit || domain.state == Scl::MmsValueState::Derived);
}

QString Ipv4(const QString& text)
{
    const QHostAddress address(text);
    return address.protocol() == QAbstractSocket::IPv4Protocol && address.toIPv4Address() != 0 ? address.toString() : QString{};
}

enum class Format { Text, Decimal, Hex, Mac, DataSet };

struct Key {
    QString domain, item, kind;
    int ordinal = 0;
    QString memberDomain, memberItem;
    int index = -1;
    QString component;

    bool operator<(const Key& other) const
    {
        return std::tie(domain, item, kind, ordinal, memberDomain, memberItem, index, component)
            < std::tie(other.domain, other.item, other.kind, other.ordinal, other.memberDomain, other.memberItem,
                other.index, other.component);
    }

    QString Label() const
    {
        auto label = item.isEmpty() ? domain : domain + '/' + item;
        if (ordinal > 0) {
            label += QStringLiteral(" [%1] → %2/%3").arg(ordinal).arg(memberDomain, memberItem);
            if (index >= 0)
                label += QStringLiteral("[%1]").arg(index);
            if (!component.isEmpty())
                label += '$' + component;
        }
        return label;
    }
};

struct Field {
    QString name, raw;
    NodeId node;
    Format format;
};

struct Declaration {
    NodeId node = NoNode;
    QVector<Field> fields;
    bool ambiguous = false;
    bool membershipComplete = false;
};

struct Projection {
    std::map<Key, Declaration> rows;
    bool complete = true;
};

void Add(Projection& projection, const Key& key, Declaration declaration)
{
    const auto [entry, inserted] = projection.rows.emplace(key, std::move(declaration));
    if (!inserted) {
        entry->second.ambiguous = true;
        projection.complete = false;
    }
}

void AddAttribute(Declaration& declaration, const Scl::Document& doc, const char* attribute,
    const char* field, Format format = Format::Text)
{
    const auto raw = Attribute(doc, declaration.node, attribute);
    if (!raw.isNull())
        declaration.fields.append({QString::fromLatin1(field), raw, declaration.node, format});
}

QString Normalize(const QString& raw, Format format, bool declared)
{
    if (format == Format::Decimal || format == Format::Hex) {
        auto number = raw.trimmed();
        if (number.startsWith('-') || number.startsWith('+'))
            return {};
        bool ok = false;
        const auto value = number.toULongLong(&ok, format == Format::Hex && declared ? 16 : 10);
        return ok ? QString::number(value) : QString{};
    }
    if (format == Format::Mac) {
        auto value = raw.trimmed().toUpper();
        value.remove(':').remove('-').remove(' ');
        if (value.size() != 12 || std::any_of(value.cbegin(), value.cend(), [](QChar digit) {
                return !QStringLiteral("0123456789ABCDEF").contains(digit);
            }))
            return {};
        return value;
    }
    if (format == Format::DataSet && !raw.contains('/'))
        return {};
    return raw;
}

void AddStreamAddress(Declaration& row, const Scl::Document& doc, const SclTaskIndex::Stream& stream, NodeId connectedAp)
{
    NodeId endpoint = NoNode;
    for (const auto candidate : stream.endpoints) {
        if (doc.nodes[candidate].parent != connectedAp)
            continue;
        if (endpoint != NoNode)
            return;
        endpoint = candidate;
    }
    if (endpoint == NoNode)
        return;
    struct Mapping { const char* scl; const char* mms; Format format; };
    static constexpr Mapping mappings[] = {
        {"MAC-Address", "DstAddress$Addr", Format::Mac}, {"APPID", "DstAddress$APPID", Format::Hex},
        {"VLAN-ID", "DstAddress$VID", Format::Hex}, {"VLAN-PRIORITY", "DstAddress$Priority", Format::Decimal}
    };
    for (const auto& mapping : mappings) {
        NodeId source = NoNode;
        bool ambiguous = false;
        for (auto address = doc.nodes[endpoint].firstChild; address != NoNode; address = doc.nodes[address].nextSibling) {
            if (!doc.nodes[address].isScl() || doc.nodes[address].name != "Address")
                continue;
            for (auto p = doc.nodes[address].firstChild; p != NoNode; p = doc.nodes[p].nextSibling) {
                if (doc.nodes[p].isScl() && doc.nodes[p].name == "P" && Attribute(doc, p, "type") == mapping.scl) {
                    ambiguous |= source != NoNode;
                    source = p;
                }
            }
        }
        if (source != NoNode && !ambiguous)
            row.fields.append({QString::fromLatin1(mapping.mms), doc.nodes[source].text, source, mapping.format});
    }
}

} // namespace

ModelReadSclCandidates ListModelReadSclScopes(const SclSnapshot& snapshot, const std::atomic_bool& canceled)
{
    ModelReadSclCandidates result;
    if (!snapshot.analysis.document)
        return result;
    const auto& doc = *snapshot.analysis.document;
    QHash<NodeId, const Scl::MmsServer*> serverByAp;
    for (const auto& server : snapshot.mms.servers) {
        if (canceled.load())
            return {};
        if (serverByAp.contains(server.accessPoint))
            serverByAp[server.accessPoint] = nullptr;
        else
            serverByAp.insert(server.accessPoint, &server);
    }
    QHash<NodeId, QHash<QString, int>> endpointCounts;
    for (const auto& endpoint : snapshot.mms.endpoints) {
        if (canceled.load())
            return {};
        const auto ap = endpoint.accessPoint.target();
        const auto* server = serverByAp.value(ap);
        const auto serverId = server ? server->model.target() : NoNode;
        QVector<QString> addresses;
        int declarations = 0;
        for (const auto& address : endpoint.addresses) {
            for (const auto& parameter : address.parameters) {
                if (canceled.load())
                    return {};
                if (parameter.fields.value("type").raw != "IP")
                    continue;
                ++declarations;
                const auto raw = parameter.fields.value("#text");
                const auto ip = Ipv4(raw.raw.trimmed());
                if (raw.state == Scl::MmsValueState::Explicit && !ip.isEmpty() && !addresses.contains(ip))
                    addresses.append(ip);
            }
        }
        for (const auto& ip : addresses) {
            if (ap != NoNode)
                ++endpointCounts[ap][ip];
            if (result.scopes.size() == CandidateLimit) {
                result.limited = true;
                continue;
            }
            const auto iedName = Attribute(doc, endpoint.node, "iedName");
            const auto apName = Attribute(doc, endpoint.node, "apName");
            result.scopes.append({server ? server->ied : NoNode, ap, serverId, endpoint.node, iedName, apName,
                serverId != NoNode ? SclTaskPath(doc, serverId, true) : QString{},
                endpoint.subNetwork != NoNode ? Attribute(doc, endpoint.subNetwork, "name") : QString{}, ip,
                serverId != NoNode && declarations == 1 && snapshot.mms.complete});
        }
    }
    for (auto& scope : result.scopes) {
        const auto counts = endpointCounts.constFind(scope.accessPoint);
        scope.unique = scope.unique && counts != endpointCounts.cend() && counts->value(scope.address) == 1;
    }
    result.limited |= snapshot.mms.resourceLimited;
    return result;
}

QHash<ModelReadDataSetKey, Scl::NodeId> FindModelReadDataSetDeclarations(const SclSnapshot& snapshot,
    const ModelReadSclScope& scope, const QSet<ModelReadDataSetKey>& wanted, const std::atomic_bool& canceled)
{
    QHash<ModelReadDataSetKey, NodeId> matches;
    if (!snapshot.analysis.document || wanted.isEmpty() || scope.server == NoNode)
        return matches;
    const auto server = ScopedServer(snapshot, scope);
    if (server == snapshot.mms.servers.cend())
        return matches;

    QHash<NodeId, QString> domains;
    QHash<QString, int> domainCounts;
    for (const auto& domain : server->domains) {
        if (canceled.load())
            return {};
        if (!HasDomainName(domain))
            continue;
        domains.insert(domain.device, domain.name);
        ++domainCounts[domain.name];
    }
    const auto& doc = *snapshot.analysis.document;
    const auto& dataSets = snapshot.browse.categories[int(SclCategory::DataSets)];
    if (dataSets.size() > 300000)
        return {};
    for (const auto node : dataSets) {
        if (canceled.load())
            return {};
        const auto ln = doc.nodes[node].parent;
        if (ln == NoNode)
            continue;
        const auto domain = domains.value(doc.nodes[ln].parent);
        if (domainCounts.value(domain) != 1)
            continue;
        const ModelReadDataSetKey key{domain, DataSetItem(doc, node)};
        if (wanted.contains(key))
            matches.insert(key, matches.contains(key) ? NoNode : node);
    }
    return matches;
}

ModelReadComparison CompareModelRead(const SclSnapshot& snapshot, const ModelReadConnectionEvidence& online,
    const ModelReadSclScope& scope, const std::atomic_bool& canceled, int rowLimit)
{
    ModelReadComparison result;
    if (!snapshot.analysis.document || !online.model)
        return result;
    const auto& doc = *snapshot.analysis.document;
    const auto server = ScopedServer(snapshot, scope);
    std::array<Projection, int(Category::Count)> file;
    QHash<NodeId, QString> domains;
    QHash<QString, int> domainCounts;
    QSet<QString> onlineDomains;
    for (const auto& record : online.model->categories[int(Category::Model)].records) {
        if (canceled.load())
            return {};
        if (record.kind == "logical-device" && record.status == Status::Available)
            onlineDomains.insert(record.domain);
    }
    if (server != snapshot.mms.servers.cend() && scope.server != NoNode) {
        for (const auto& domain : server->domains) {
            if (canceled.load())
                return {};
            if (HasDomainName(domain)) {
                domains.insert(domain.device, domain.name);
                ++domainCounts[domain.name];
            }
        }
    }
    const auto candidates = ListModelReadSclScopes(snapshot, canceled);
    const bool verifiedScope = std::any_of(candidates.scopes.cbegin(), candidates.scopes.cend(), [&](const auto& candidate) {
        return candidate.unique && candidate.ied == scope.ied && candidate.accessPoint == scope.accessPoint
            && candidate.server == scope.server && candidate.connectedAp == scope.connectedAp
            && candidate.address == online.endpoint.target;
    });
    result.scopeMatched = verifiedScope && std::any_of(domainCounts.keyBegin(), domainCounts.keyEnd(), [&](const auto& domain) {
        return domainCounts.value(domain) == 1 && onlineDomains.contains(domain);
    });
    const bool fullDomains = server != snapshot.mms.servers.cend()
        && domains.size() == qsizetype(server->domains.size());
    for (auto& projection : file)
        projection.complete = fullDomains && snapshot.mms.complete;
    auto& model = file[int(Category::Model)];
    auto& sets = file[int(Category::DataSets)];
    auto& reports = file[int(Category::Reports)];
    auto domainFor = [&](NodeId ln) {
        return ln == NoNode ? QString{} : domains.value(doc.nodes[ln].parent);
    };
    for (auto device = domains.cbegin(); device != domains.cend(); ++device) {
        if (canceled.load())
            return {};
        Add(model, {*device, {}, "logical-device"}, {device.key()});
        for (auto ln = doc.nodes[device.key()].firstChild; ln != NoNode; ln = doc.nodes[ln].nextSibling) {
            if (canceled.load())
                return {};
            const auto name = LogicalNodeName(doc, ln);
            if (!name.isEmpty())
                Add(model, {*device, name, "logical-node"}, {ln});
            else if (doc.nodes[ln].isScl() && doc.nodes[ln].name == "LN")
                model.complete = false;
        }
    }
    for (const auto node : snapshot.browse.categories[int(SclCategory::DataSets)]) {
        if (canceled.load())
            return {};
        const auto ln = doc.nodes[node].parent;
        const auto domain = domainFor(ln);
        if (domain.isEmpty())
            continue;
        const auto item = DataSetItem(doc, node);
        if (item.isEmpty()) {
            sets.complete = false;
            continue;
        }
        Declaration set{node};
        set.membershipComplete = true;
        const auto members = snapshot.browse.dataSetMembers.value(node);
        for (int index = 0; index < members.count; ++index) {
            if (canceled.load())
                return {};
            const auto member = snapshot.browse.memberRows[members.first + index];
            const auto ref = snapshot.mmsIndex.memberReferences.value(member, -1);
            const auto* link = ref >= 0 ? &snapshot.analysis.references[ref] : nullptr;
            if (!link || link->state != Scl::LinkState::Resolved || link->mmsDomain.isEmpty() || link->mmsItem.isEmpty()) {
                set.membershipComplete = false;
                Add(sets, {domain, item, "data-set-member", index + 1}, {member, {}, true});
                continue;
            }
            Add(sets, {domain, item, "data-set-member", link->memberOrdinal, link->mmsDomain, link->mmsItem,
                link->arrayIndex, link->mmsComponent}, {member});
        }
        Add(sets, {domain, item, "data-set"}, std::move(set));
    }
    QHash<NodeId, QVector<const Scl::MmsReportInstance*>> instances;
    for (const auto& instance : snapshot.mms.instances) {
        if (canceled.load())
            return {};
        instances[instance.definition].append(&instance);
    }
    for (const auto& report : snapshot.mms.reports) {
        if (canceled.load())
            return {};
        if (report.ied != scope.ied || report.server != scope.server)
            continue;
        const auto projected = instances.value(report.node);
        if (projected.isEmpty()) {
            reports.complete = false;
            Add(reports, {report.mmsDomain, report.definitionMmsItem, "report-definition"}, {report.node, {}, true});
        }
        for (const auto* instance : projected) {
            Declaration row{report.node};
            if (instance->rptId.state == Scl::MmsValueState::Explicit)
                row.fields.append({"RptID", instance->rptId.raw, report.node, Format::Text});
            AddAttribute(row, doc, "confRev", "ConfRev", Format::Decimal);
            if (report.dataSet.target() != NoNode && report.dataSetMmsName.contains('/'))
                row.fields.append({"DatSet", report.dataSetMmsName, report.node, Format::DataSet});
            Add(reports, {instance->mmsDomain, instance->mmsItem, "control-block"}, std::move(row));
        }
    }
    for (const auto category : {Category::Goose, Category::Sv}) {
        const bool goose = category == Category::Goose;
        auto& projection = file[int(category)];
        projection.complete &= !snapshot.tasks.relationsLimited;
        for (const auto& stream : goose ? snapshot.tasks.goose : snapshot.tasks.sv) {
            if (canceled.load())
                return {};
            const auto ln = doc.nodes[stream.control].parent;
            const auto domain = domainFor(ln);
            if (domain.isEmpty())
                continue;
            const auto multicast = Attribute(doc, stream.control, "multicast");
            const auto name = Attribute(doc, stream.control, "name");
            const auto lnName = LogicalNodeName(doc, ln);
            QString fc = goose ? "GO" : multicast == "true" || multicast == "1" ? "MS"
                : multicast == "false" || multicast == "0" ? "US" : "";
            const auto type = Attribute(doc, stream.control, "type");
            if (name.isEmpty() || lnName.isEmpty() || fc.isEmpty() || (goose && !type.isNull() && type != "GOOSE")) {
                projection.complete = false;
                Add(projection, {domain, lnName + '$' + name, "stream-definition"}, {stream.control, {}, true});
                continue;
            }
            Declaration row{stream.control};
            AddAttribute(row, doc, goose ? "appID" : "smvID", goose ? "GoID" : "MsvID");
            AddAttribute(row, doc, "confRev", "ConfRev", Format::Decimal);
            if (stream.dataSet != NoNode && doc.nodes[stream.dataSet].parent == ln
                && !Attribute(doc, stream.dataSet, "name").isEmpty())
                row.fields.append({"DatSet", domain + '/' + lnName + '$' + Attribute(doc, stream.dataSet, "name"),
                    stream.control, Format::DataSet});
            AddStreamAddress(row, doc, stream, scope.connectedAp);
            Add(projection, {domain, lnName + '$' + fc + '$' + name, "control-block"}, std::move(row));
        }
    }

    for (int index = 0; index < int(Category::Count); ++index) {
        const auto category = Category(index);
        const auto& observed = online.model->categories[index];
        const auto& declared = file[index];
        std::map<Key, QList<const OnlineRecord*>> received;
        for (const auto& row : observed.records) {
            if (canceled.load())
                return {};
            // MMS scope is the selected AP association. Avoid attributing extra LDs
            // to the selected SCL server when their origin cannot be proved.
            received[{row.domain, row.item, row.kind, row.memberOrdinal, row.memberDomain, row.memberItem,
                row.memberOrdinal > 0 ? row.arrayIndex : -1, row.memberOrdinal > 0 ? row.component : QString{}}].append(&row);
        }
        auto append = [&](const Key& key, const QString& field, const QString& scl, const QString& mms,
            NodeId node, Difference difference, Reason reason, Status status) {
            if (result.rows.size() < std::max(0, rowLimit))
                result.rows.append({category, key.Label(), field, scl, mms, node, difference, reason, status});
            else
                result.limited = true;
        };
        for (const auto& [key, entry] : declared.rows) {
            if (canceled.load())
                return {};
            if (result.limited)
                return result;
            const auto found = received.find(key);
            const auto* record = found == received.end() ? nullptr : found->second.constFirst();
            const auto status = record ? record->status : observed.status;
            const auto parentSet = declared.rows.find({key.domain, key.item, "data-set"});
            const auto onlineSet = received.find({key.domain, key.item, "data-set"});
            const bool duplicated = entry.ambiguous || domainCounts.value(key.domain) > 1
                || (key.kind == "data-set-member" && parentSet != declared.rows.end() && parentSet->second.ambiguous)
                || (key.kind == "data-set-member" && onlineSet != received.end() && onlineSet->second.size() != 1)
                || (record && found->second.size() != 1);
            Reason reason = !result.scopeMatched ? Reason::Scope
                : key.kind == "report-definition" || key.kind == "stream-definition" ? Reason::FileCoverage
                : duplicated ? Reason::Identity : Reason::None;
            Difference presence = Difference::Incomparable;
            if (reason == Reason::None) {
                if (record && (record->status == Status::Available
                        || (key.kind != "data-set-member" && record->status == Status::Partial)))
                    presence = Difference::Same;
                else if (!record && observed.status == Status::Available)
                    presence = Difference::FileOnly;
                else
                    reason = Reason::OnlineCoverage;
            }
            append(key, {}, key.Label(), record ? key.Label() : QString{}, entry.node, presence, reason, status);
            QSet<QString> declaredFields;
            for (const auto& field : entry.fields) {
                if (result.limited || canceled.load())
                    break;
                declaredFields.insert(field.name);
                const OnlineField* value = nullptr;
                bool multiple = false;
                if (record) {
                    for (const auto& observedField : record->fields) {
                        if (observedField.name == field.name) {
                            multiple |= value != nullptr;
                            value = &observedField;
                        }
                    }
                }
                auto fieldReason = reason;
                auto verdict = Difference::Incomparable;
                if (fieldReason == Reason::None) {
                    if (multiple)
                        fieldReason = Reason::Identity;
                    else if (!value || value->status != Status::Available)
                        fieldReason = Reason::OnlineCoverage;
                    else {
                        const auto left = Normalize(field.raw, field.format, true);
                        const auto right = Normalize(value->value, field.format, false);
                        if (left.isNull() || right.isNull())
                            fieldReason = Reason::InvalidValue;
                        else
                            verdict = left == right ? Difference::Same : Difference::Different;
                    }
                }
                append(key, field.name, field.raw, value ? value->value : QString{}, field.node, verdict, fieldReason,
                    value ? value->status : status);
            }
            if (record) {
                for (const auto& field : record->fields) {
                    if (result.limited || canceled.load())
                        break;
                    if (!declaredFields.contains(field.name))
                        append(key, field.name, {}, field.value, entry.node, Difference::Incomparable,
                            reason == Reason::None ? Reason::UnpairedField : reason, field.status);
                }
            }
        }
        for (const auto& [key, records] : received) {
            if (canceled.load())
                return {};
            if (result.limited)
                return result;
            if (declared.rows.find(key) != declared.rows.end())
                continue;
            const auto& row = *records.constFirst();
            const auto parent = declared.rows.find({key.domain, key.item, "data-set"});
            const bool identityCovered = key.kind == "data-set-member"
                ? parent != declared.rows.end() && !parent->second.ambiguous && parent->second.membershipComplete
                    && !key.memberDomain.isEmpty() && !key.memberItem.isEmpty()
                : declared.complete && (category != Category::Model || key.kind == "logical-node");
            const auto reason = !result.scopeMatched || domainCounts.value(key.domain) == 0 ? Reason::Scope
                : records.size() > 1 || domainCounts.value(key.domain) > 1 ? Reason::Identity
                : !identityCovered ? Reason::FileCoverage : row.status != Status::Available ? Reason::OnlineCoverage
                : Reason::None;
            const bool comparable = reason == Reason::None;
            append(key, {}, {}, key.Label(), NoNode, comparable ? Difference::OnlineOnly : Difference::Incomparable,
                reason, row.status);
            for (const auto& field : row.fields) {
                if (result.limited || canceled.load())
                    break;
                append(key, field.name, {}, field.value, NoNode, Difference::Incomparable,
                    comparable ? Reason::UnpairedField : reason, field.status);
            }
        }
    }
    return canceled.load() ? ModelReadComparison{} : result;
}

} // namespace iec61850sim
