#include "MmsServerAdapter.hpp"

#include <utility>

#ifdef IEC61850_ENABLE_IED_SIM_MMS
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>

#include "iec61850_dynamic_model.h"
#include "iec61850_server.h"
#include <QSet>
#include <QThread>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <vector>
#endif

namespace iec61850sim::iedsim {

namespace {
constexpr int AuditLimit = 512;
void RecordAudit(Runtime& runtime, MmsServiceStatus& status, const CommitClock& clock,
                 const QString& action, const QString& key, const QString& reason)
{
    if (status.audit.size() == AuditLimit) {
        status.audit.removeFirst();
        ++status.droppedAudit;
    }
    status.audit.push_back({runtime.revision(), clock.utc, action, key, reason});
}
}

#ifdef IEC61850_ENABLE_IED_SIM_MMS
namespace {
std::atomic_bool ActiveServer{false};

// Query both address families and use OS ownership rather than the library's
// running flag (which can be true after a bind failure).
struct Listeners {
    bool valid = false;
    int total = 0;
    int exact = 0;
    int owned = 0;
};
Listeners InspectListeners(quint16 port, bool includeConnections = false)
{
    Listeners out;
    const auto table = [includeConnections](ULONG family, std::vector<unsigned char>& bytes) {
        const auto tableClass = includeConnections ? TCP_TABLE_OWNER_PID_ALL : TCP_TABLE_OWNER_PID_LISTENER;
        DWORD size = 0;
        if (GetExtendedTcpTable(nullptr, &size, FALSE, family, tableClass, 0) != ERROR_INSUFFICIENT_BUFFER)
            return false;
        for (int attempt = 0; attempt < 3 && size <= 16 * 1024 * 1024; ++attempt) {
            bytes.resize(size);
            const auto result = GetExtendedTcpTable(bytes.data(), &size, FALSE, family, tableClass, 0);
            if (result == NO_ERROR) return true;
            if (result != ERROR_INSUFFICIENT_BUFFER) return false;
        }
        return false;
    };
    std::vector<unsigned char> v4, v6;
    if (!table(AF_INET, v4) || !table(AF_INET6, v6)) return out;
    const auto* ipv4 = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(v4.data());
    const auto* ipv6 = reinterpret_cast<const MIB_TCP6TABLE_OWNER_PID*>(v6.data());
    // Closed sockets may leave kernel-side TCP teardown records.
    const auto live = [](DWORD state) {
        return state == MIB_TCP_STATE_LISTEN || state == MIB_TCP_STATE_SYN_SENT ||
               state == MIB_TCP_STATE_SYN_RCVD || state == MIB_TCP_STATE_ESTAB ||
               state == MIB_TCP_STATE_CLOSE_WAIT;
    };
    for (DWORD i = 0; i < ipv4->dwNumEntries; ++i) {
        const auto& row = ipv4->table[i];
        if (ntohs(u_short(row.dwLocalPort)) != port || !live(row.dwState)) continue;
        ++out.total;
        if (row.dwOwningPid == GetCurrentProcessId()) {
            ++out.owned;
            if (row.dwLocalAddr == htonl(INADDR_LOOPBACK)) ++out.exact;
        }
    }
    for (DWORD i = 0; i < ipv6->dwNumEntries; ++i) {
        if (ntohs(u_short(ipv6->table[i].dwLocalPort)) != port || !live(ipv6->table[i].dwState)) continue;
        ++out.total;
        if (ipv6->table[i].dwOwningPid == GetCurrentProcessId()) ++out.owned;
    }
    out.valid = true;
    return out;
}

DataAttributeType StackType(const Field& field)
{
    if (field.protocolOwned && field.basicType == "Octet64") return IEC61850_OCTET_STRING_64;
    if (field.protocolOwned && field.basicType == "Check") return IEC61850_CHECK;
    switch (field.type.kind) {
    case ValueKind::Boolean: return IEC61850_BOOLEAN;
    case ValueKind::Float: return IEC61850_FLOAT32;
    case ValueKind::Double: return IEC61850_FLOAT64;
    case ValueKind::Enum: return IEC61850_ENUMERATED;
    case ValueKind::Quality: return IEC61850_QUALITY;
    case ValueKind::Timestamp: return IEC61850_TIMESTAMP;
    case ValueKind::Signed:
        if (field.type.spec.bType == "INT8") return IEC61850_INT8;
        if (field.type.spec.bType == "INT16") return IEC61850_INT16;
        if (field.type.spec.bType == "INT32") return IEC61850_INT32;
        if (field.type.spec.bType == "INT64") return IEC61850_INT64;
        break;
    case ValueKind::Unsigned:
        if (field.type.spec.bType == "UINT8") return IEC61850_INT8U;
        if (field.type.spec.bType == "UINT16") return IEC61850_INT16U;
        if (field.type.spec.bType == "UINT24") return IEC61850_INT24U;
        if (field.type.spec.bType == "UINT32") return IEC61850_INT32U;
        break;
    case ValueKind::Visible:
        switch (field.type.maxLength) {
        case 32: return IEC61850_VISIBLE_STRING_32;
        case 64: return IEC61850_VISIBLE_STRING_64;
        case 65: return IEC61850_VISIBLE_STRING_65;
        case 129: return IEC61850_VISIBLE_STRING_129;
        case 255: return IEC61850_VISIBLE_STRING_255;
        }
        break;
    case ValueKind::Unsupported: break;
    }
    return IEC61850_UNKNOWN_TYPE;
}

bool WritableType(const Field& field)
{
    return field.type.kind == ValueKind::Float || field.type.kind == ValueKind::Double ||
           field.type.kind == ValueKind::Boolean || field.type.kind == ValueKind::Signed ||
           field.type.kind == ValueKind::Unsigned || field.type.kind == ValueKind::Enum;
}

using WireValue = std::unique_ptr<MmsValue, decltype(&MmsValue_delete)>;
WireValue Encode(const Field& field, const Value& value)
{
    MmsValue* encoded = nullptr;
    if (const auto* boolean = std::get_if<bool>(&value)) encoded = MmsValue_newBoolean(*boolean);
    else if (const auto* integer = std::get_if<qint64>(&value)) {
        switch (StackType(field)) {
        case IEC61850_ENUMERATED:
        case IEC61850_INT8: encoded = MmsValue_newIntegerFromInt8(int8_t(*integer)); break;
        case IEC61850_INT16: encoded = MmsValue_newIntegerFromInt16(int16_t(*integer)); break;
        case IEC61850_INT32: encoded = MmsValue_newIntegerFromInt32(int32_t(*integer)); break;
        case IEC61850_INT64: encoded = MmsValue_newIntegerFromInt64(*integer); break;
        default: break;
        }
    } else if (const auto* integer = std::get_if<quint64>(&value)) encoded = MmsValue_newUnsignedFromUint32(uint32_t(*integer));
    else if (const auto* floating = std::get_if<float>(&value)) encoded = MmsValue_newFloat(*floating);
    else if (const auto* floating = std::get_if<double>(&value)) encoded = MmsValue_newDouble(*floating);
    else if (const auto* text = std::get_if<QString>(&value)) encoded = MmsValue_newVisibleString(text->toLatin1().constData());
    else if (const auto* quality = std::get_if<iedsim::Quality>(&value)) {
        encoded = MmsValue_newBitString(13);
        if (encoded) MmsValue_setBitStringFromInteger(encoded, quality->bits);
    } else if (const auto* stamp = std::get_if<QDateTime>(&value)) {
        encoded = MmsValue_newUtcTimeByMsTime(uint64_t(stamp->toMSecsSinceEpoch()));
        if (encoded) MmsValue_setUtcTimeQuality(encoded, 0x3f);
    }
    return WireValue(encoded, MmsValue_delete);
}

uint8_t Triggers(const Field& field)
{
    return (field.dataChange ? TRG_OPT_DATA_CHANGED : 0) | (field.qualityChange ? TRG_OPT_QUALITY_CHANGED : 0) |
           (field.dataUpdate ? TRG_OPT_DATA_UPDATE : 0);
}

QString Representable(const Value& value)
{
    if (std::holds_alternative<std::monostate>(value)) return QStringLiteral("initial-value-missing");
    if (const auto* timestamp = std::get_if<QDateTime>(&value)) {
        const auto ms = timestamp->toMSecsSinceEpoch();
        if (ms < 0 || ms / 1000 > std::numeric_limits<quint32>::max()) return QStringLiteral("utc-wire-range");
    }
    return {};
}

bool ExplicitTrue(const QMap<QString, Scl::MmsField>& fields, const char* name)
{
    const auto field = fields.value(QString::fromLatin1(name));
    return field.state == Scl::MmsValueState::Explicit && field.value.toBool();
}

bool InvalidFlags(const Scl::MmsParameterGroup& group)
{
    for (const auto& field : group.fields)
        if (field.state == Scl::MmsValueState::Invalid || field.state == Scl::MmsValueState::Limited)
            return true;
    return !group.unknownAttributes.isEmpty();
}

bool BoundedName(const QString& name, int length = 64)
{
    return !name.isEmpty() && name.size() <= length &&
        std::all_of(name.cbegin(), name.cend(), [](QChar c) { return c.unicode() >= 32 && c.unicode() <= 126; });
}

struct ReportPlan {
    const ControlBlock* block = nullptr;
    uint32_t confRev = 0, bufTime = 0, integrity = 0;
    uint8_t triggers = 0, options = 0;
    bool permitted = false, buffered = false;
};
struct ControlPlan {
    QString key;
    SlotId config = NoSlot, feedback = NoSlot;
    int mode = 0;
    DataObject* object = nullptr;
    QHash<ClientConnection, int> lastNumber;
};
}

struct MmsServerAdapter::Impl {
    Runtime& runtime;
    MmsServiceStatus& status;
    std::function<CommitClock()> clock;
    IedModel* model = nullptr;
    IedServer server = nullptr;
    bool leased = false, started = false;
    QVector<DataAttribute*> attributes;
    QHash<DataAttribute*, SlotId> byAttribute;
    QHash<Scl::NodeId, LogicalNode*> logical;
    QHash<QString, LogicalNode*> logicalByKey;
    QHash<QString, QString> instByDomain;
    QHash<QString, int> reportByName;
    QHash<ReportControlBlock*, int> reportByHandle;
    QVector<ReportPlan> reportPlans;
    QHash<ClientConnection, QString> clients;
    QVector<ControlPlan> controls;
    struct Rate { qint64 window = -1; int reads = 0, writes = 0; };
    QHash<ClientConnection, Rate> rates;
    QHash<int, ClientConnection> bufferedOwners;
    QHash<int, qint64> resumeDeadlines;

    Rate& RateFor(ClientConnection client) {
        auto& rate = rates[client];
        const auto now = clock().monotonicMs;
        if (rate.window < 0 || now - rate.window >= 1000) rate = {now, 0, 0};
        return rate;
    }

    void Note(const QString& action, const QString& key = {}, const QString& reason = {}) {
        RecordAudit(runtime, status, clock(), action, key, reason);
    }
    QString Fail(const QString& code, const QString& key = {}) {
        status.errorKey = key;
        return code;
    }
    QString Preflight();
    QString Build();
    QString BuildReports();
    QString PrepareControls();
    bool Mirror(SlotId, const Value&);
    QString Validate(SlotId, const Value&) const;
    void Apply(const CommitResult&, bool callback);
    QString Start();
    void Stop();
    static MmsDataAccessError Write(DataAttribute*, MmsValue*, ClientConnection, void*);
    static MmsDataAccessError Deny(DataAttribute*, MmsValue*, ClientConnection, void*);
    static MmsDataAccessError Read(LogicalDevice*, LogicalNode*, DataObject*, FunctionalConstraint, ClientConnection, void*);
    static void Connection(IedServer, ClientConnection, bool, void*);
    static bool DataSetAccess(void*, ClientConnection, IedServer_DataSetOperation, const char*);
    static bool BlockAccess(void*, ClientConnection, ACSIClass, LogicalDevice*, LogicalNode*, const char*, const char*, IedServer_ControlBlockAccessType);
    static void ReportEvent(void*, ReportControlBlock*, ClientConnection, IedServer_RCBEventType, const char*, MmsDataAccessError);
    static CheckHandlerResult CheckControl(ControlAction, void*, MmsValue*, bool, bool);
    static ControlHandlerResult ExecuteControl(ControlAction, void*, MmsValue*, bool);
    static void SelectChanged(ControlAction, void*, bool, SelectStateChangedReason);
    ControlPlan* FindControl(ControlAction);
};

QString MmsServerAdapter::Impl::PrepareControls()
{
    controls.clear();
    const auto& definition = *runtime.model();
    QMap<QString, QMap<QString, QStringList>> shapes;
    const QMap<QString, QString> oper{{"ctlVal","BOOLEAN"},{"origin.orCat","Enum"},{"origin.orIdent","Octet64"},
        {"ctlNum","INT8U"},{"T","Timestamp"},{"Test","BOOLEAN"},{"Check","Check"}};
    for (const auto& field : definition.fields) {
        if (!field.protocolOwned) continue;
        const auto prefix = field.domain + '/' + field.item.section('$',0,0) + "$CF$" + field.objectPath + "$ctlModel";
        const auto command = field.attributePath.section('.',0,0);
        const auto member = field.attributePath.section('.',1);
        const bool allowed = (command == "Oper" || command == "Cancel") &&
            oper.value(member) == field.basicType && !(command == "Cancel" && member == "Check");
        if (!allowed && !(field.attributePath == "SBO" && field.basicType == "VisString129"))
            return Fail(QStringLiteral("control-shape-unsupported"), field.key);
        if (field.objectPath.contains('.') || field.arrayIndex >= 0)
            return Fail(QStringLiteral("control-path-unsupported"), field.key);
        shapes[prefix][command].append(member);
    }
    for (auto it = shapes.cbegin(); it != shapes.cend(); ++it) {
        const auto slot = definition.slotsByKey.value(it.key(), NoSlot);
        if (slot < 0) return Fail(QStringLiteral("control-model-missing"), it.key());
        const auto* mode = std::get_if<qint64>(&runtime.Record(slot)->value);
        if (!mode || (*mode != 1 && *mode != 2)) return Fail(QStringLiteral("control-model-unsupported"), it.key());
        const QStringList operOrder{"ctlVal", "origin.orCat", "origin.orIdent", "ctlNum", "T", "Test", "Check"};
        const QStringList cancelOrder{"ctlVal", "origin.orCat", "origin.orIdent", "ctlNum", "T", "Test"};
        if (it.value().value("Oper") != operOrder) return Fail(QStringLiteral("control-oper-layout"), it.key());
        if (it.value().contains("Cancel") && it.value().value("Cancel") != cancelOrder)
            return Fail(QStringLiteral("control-cancel-layout"), it.key());
        if (*mode == 2) {
            if (!it.value().contains("Cancel")) return Fail(QStringLiteral("control-cancel-incomplete"), it.key());
            if (!it.value().contains("SBO")) return Fail(QStringLiteral("control-sbo-missing"), it.key());
            const auto timeoutKey = it.key().chopped(8) + "sboTimeout";
            const auto timeoutSlot = definition.slotsByKey.value(timeoutKey, NoSlot);
            if (timeoutSlot < 0) return Fail(QStringLiteral("control-timeout-missing"), it.key());
            const auto* timeout = std::get_if<quint64>(&runtime.Record(timeoutSlot)->value);
            if (!timeout || *timeout < 100 || *timeout > 60'000)
                return Fail(QStringLiteral("control-timeout-range"), it.key());
        }
        const auto feedback = definition.slotsByKey.value(runtime.scenario().controls.value(it.key()), NoSlot);
        controls.push_back({it.key(), slot, feedback, int(*mode)});
    }
    if (controls.size() > 128) return Fail(QStringLiteral("control-budget"));
    for (auto it = runtime.scenario().controls.cbegin(); it != runtime.scenario().controls.cend(); ++it)
        if (!shapes.contains(it.key())) return Fail(QStringLiteral("control-declaration-missing"), it.key());
    return {};
}

QString MmsServerAdapter::Impl::Preflight()
{
    reportPlans.clear();
    const auto& definition = *runtime.model();
    const auto& scene = runtime.scenario();
    if (definition.snapshot->mms.profile != Scl::MmsProfile::Explicit2007B4)
        return Fail(QStringLiteral("protocol-profile-unverified"));
    if (definition.fields.size() > 10'000 || definition.tree.size() > 30'000 ||
        definition.dataSets.size() > 256 || definition.blocks.size() > 512)
        return Fail(QStringLiteral("server-model-budget"));
    for (SlotId slot = 0; slot < definition.fields.size(); ++slot) {
        const auto& field = definition.fields[slot];
        if (field.arrayIndex >= 0)
            return Fail(QStringLiteral("wire-array-unsupported"), field.key);
        if (StackType(field) == IEC61850_UNKNOWN_TYPE)
            return Fail(QStringLiteral("wire-type-unsupported"), field.key);
        if (field.type.kind == ValueKind::Enum &&
            (field.type.enumLabels.firstKey() < -128 || field.type.enumLabels.lastKey() > 127))
            return Fail(QStringLiteral("wire-enum-range"), field.key);
        if (!field.protocolOwned && !QStringList{"ST", "MX", "SP", "CF", "DC"}.contains(field.fc))
            return Fail(QStringLiteral("wire-fc-unsupported"), field.key);
        if (!BoundedName(field.domain) || !BoundedName(field.item))
            return Fail(QStringLiteral("wire-reference-range"), field.key);
        const auto error = field.protocolOwned ? QString() : Representable(runtime.Record(slot)->value);
        if (!error.isEmpty()) return Fail(error, field.key);
        const auto policy = scene.fields.value(field.key);
        if (policy.allowWrite && !WritableType(field))
            return Fail(QStringLiteral("wire-write-type-unsupported"), field.key);
    }
    for (const auto& node : definition.tree)
        if (!BoundedName(node.name) || (node.slot == NoSlot && node.children.isEmpty()))
            return Fail(QStringLiteral("wire-tree-unsupported"), node.name);
    for (const auto& dataset : definition.dataSets) {
        if (!dataset.complete || dataset.members.size() > 256 || !BoundedName(dataset.key.section('/', 1)))
            return Fail(QStringLiteral("wire-dataset-unsupported"), dataset.key);
        for (const auto& member : dataset.members) {
            // The pinned library's static list creation uses the owner's
            // functional LD name for cross-LD entries. Keep this contract exact.
            if (member.domain != dataset.key.section('/', 0, 0) || member.arrayIndex >= 0 ||
                !member.component.isEmpty() || !BoundedName(member.item))
                return Fail(QStringLiteral("wire-member-unsupported"), dataset.key);
        }
    }
    for (const auto& block : definition.blocks) {
        if (!block.instanceOrdinal || block.kind != ControlBlock::Kind::Report) continue;
        const bool permitted = scene.reports.value(block.key, false);
        if (!block.eligible) {
            if (permitted) return Fail(QStringLiteral("wire-report-ineligible"), block.key);
            continue;
        }
        const auto& r = block.report;
        const bool buffered = r.fields.value("buffered").value.toBool();
        if (buffered && permitted && scene.maxClients != 1)
            return Fail(QStringLiteral("buffered-loopback-owner-requires-single-client"), block.key);
        const auto reportLn = r.mmsDomain + '/' + r.definitionMmsItem.section('$', 0, 0);
        if (definition.dataSets[block.dataSet].key.section('$', 0, 0) != reportLn)
            return Fail(QStringLiteral("wire-report-dataset-owner"), block.key);
        const auto reportId = r.fields.value("rptID").raw;
        const auto conf = r.fields.value("confRev");
        const auto buf = r.fields.value("bufTime");
        const auto intg = r.fields.value("intgPd");
        if (r.triggers.size() != 1 || r.options.size() != 1 || !BoundedName(block.instanceName) ||
            !BoundedName(reportId, 129) || conf.state != Scl::MmsValueState::Explicit ||
            buf.state != Scl::MmsValueState::Explicit || intg.state != Scl::MmsValueState::Explicit ||
            conf.value.toULongLong() > std::numeric_limits<quint32>::max() ||
            buf.value.toULongLong() > 60'000 || intg.value.toULongLong() > 86'400'000 ||
            InvalidFlags(r.triggers[0]) || InvalidFlags(r.options[0]))
            return Fail(QStringLiteral("wire-report-profile-unsupported"), block.key);
        const auto& tr = r.triggers[0].fields;
        const auto& op = r.options[0].fields;
        if ((ExplicitTrue(tr, "period") != (intg.value.toULongLong() > 0)) ||
            (!buffered && (ExplicitTrue(op, "entryID") || ExplicitTrue(op, "bufOvfl"))) || ExplicitTrue(op, "segmentation"))
            return Fail(QStringLiteral("wire-report-options-unsupported"), block.key);
        // The library's report observer currently resolves the first matching
        // occurrence; overlapping members cannot promise correct inclusion.
        QSet<SlotId> seen;
        for (const auto& member : definition.dataSets[block.dataSet].members)
            for (const auto slot : member.fields) {
                if (seen.contains(slot) && permitted)
                    return Fail(QStringLiteral("wire-report-overlapping-members"), block.key);
                seen.insert(slot);
            }
        ReportPlan plan;
        plan.block = &block;
        plan.permitted = permitted;
        plan.buffered = buffered;
        plan.integrity = intg.value.toUInt();
        plan.confRev = conf.value.toUInt();
        plan.bufTime = buf.value.toUInt();
        plan.triggers = (ExplicitTrue(tr, "dchg") ? TRG_OPT_DATA_CHANGED : 0) |
                        (ExplicitTrue(tr, "qchg") ? TRG_OPT_QUALITY_CHANGED : 0) |
                        (ExplicitTrue(tr, "gi") ? TRG_OPT_GI : 0) |
                        (ExplicitTrue(tr, "dupd") ? TRG_OPT_DATA_UPDATE : 0) |
                        (ExplicitTrue(tr, "period") ? TRG_OPT_INTEGRITY : 0);
        plan.options = (ExplicitTrue(op, "seqNum") ? RPT_OPT_SEQ_NUM : 0) |
                       (ExplicitTrue(op, "timeStamp") ? RPT_OPT_TIME_STAMP : 0) |
                       (ExplicitTrue(op, "dataSet") ? RPT_OPT_DATA_SET : 0) |
                       (ExplicitTrue(op, "reasonCode") ? RPT_OPT_REASON_FOR_INCLUSION : 0) |
                       (ExplicitTrue(op, "dataRef") ? RPT_OPT_DATA_REFERENCE : 0) |
                       (ExplicitTrue(op, "configRef") ? RPT_OPT_CONF_REV : 0) |
                       (ExplicitTrue(op, "entryID") ? RPT_OPT_ENTRY_ID : 0) |
                       (ExplicitTrue(op, "bufOvfl") ? RPT_OPT_BUFFER_OVERFLOW : 0);
        reportPlans.push_back(plan);
    }
    return PrepareControls();
}

QString MmsServerAdapter::Impl::Build()
{
    const auto& definition = *runtime.model();
    const auto& doc = *definition.snapshot->analysis.document;
    const auto ied = definition.identity.target.ied;
    if (!BoundedName(ied)) return Fail(QStringLiteral("wire-ied-name"), ied);
    model = IedModel_create(ied.toLatin1().constData());
    if (!model) return Fail(QStringLiteral("wire-model-allocation"));
    QVector<ModelNode*> nodes(definition.tree.size(), nullptr);
    attributes.resize(definition.fields.size());
    for (int i = 0; i < definition.tree.size(); ++i) {
        const auto& entry = definition.tree[i];
        ModelNode* parent = entry.parent < 0 ? nullptr : nodes[entry.parent];
        const auto name = entry.name.toLatin1();
        ModelNode* result = nullptr;
        switch (entry.kind) {
        case TreeNode::Kind::Device: {
            const auto domain = definition.snapshot->mmsIndex.domainsByDevice.value(entry.declaration).name;
            const auto ldName = doc.attribute(entry.declaration, QStringLiteral("ldName"));
            auto* ld = LogicalDevice_createEx(name.constData(), model, ldName.isEmpty() ? nullptr : domain.toLatin1().constData());
            instByDomain.insert(domain, entry.name);
            result = reinterpret_cast<ModelNode*>(ld);
            break;
        }
        case TreeNode::Kind::LogicalNode: {
            auto* ln = LogicalNode_create(name.constData(), reinterpret_cast<LogicalDevice*>(parent));
            const auto ld = definition.tree[entry.parent].declaration;
            const auto domain = definition.snapshot->mmsIndex.domainsByDevice.value(ld).name;
            logical.insert(entry.declaration, ln);
            logicalByKey.insert(domain + '/' + entry.name, ln);
            result = reinterpret_cast<ModelNode*>(ln);
            break;
        }
        case TreeNode::Kind::Object:
            result = reinterpret_cast<ModelNode*>(DataObject_create(name.constData(), parent, 0));
            break;
        case TreeNode::Kind::Attribute: {
            const auto rawFc = doc.attribute(entry.declaration, QStringLiteral("fc"));
            const auto fc = parent->modelType == DataAttributeModelType ? reinterpret_cast<DataAttribute*>(parent)->fc :
                FunctionalConstraint_fromString(rawFc.toLatin1().constData());
            const auto type = entry.slot == NoSlot ? IEC61850_CONSTRUCTED : StackType(definition.fields[entry.slot]);
            const auto flags = entry.slot == NoSlot ? 0 : Triggers(definition.fields[entry.slot]);
            auto* attribute = DataAttribute_create(name.constData(), parent, type, fc, flags, 0, 0);
            if (entry.slot >= 0) {
                if (!attribute) return Fail(QStringLiteral("wire-field-allocation"), definition.fields[entry.slot].key);
                attributes[entry.slot] = attribute;
                byAttribute.insert(attribute, entry.slot);
            }
            result = reinterpret_cast<ModelNode*>(attribute);
            break;
        }
        }
        if (!result) return Fail(QStringLiteral("wire-tree-allocation"), entry.name);
        nodes[i] = result;
    }

    for (const auto& dataset : definition.dataSets) {
        const auto slash = dataset.key.indexOf('/');
        const auto split = dataset.key.indexOf('$', slash + 1);
        auto* ln = logicalByKey.value(dataset.key.left(split));
        if (!ln) return Fail(QStringLiteral("wire-dataset-owner"), dataset.key);
        auto* set = DataSet_create(dataset.key.mid(split + 1).toLatin1().constData(), ln);
        if (!set) return Fail(QStringLiteral("wire-dataset-allocation"), dataset.key);
        for (const auto& member : dataset.members) {
            const auto reference = instByDomain.value(member.domain) + '/' + member.item;
            if (!DataSetEntry_create(set, reference.toLatin1().constData(), -1, nullptr))
                return Fail(QStringLiteral("wire-member-allocation"), dataset.key);
        }
    }
    for (auto& control : controls) {
        const auto& field = definition.fields[control.config];
        const auto parent = definition.tree[field.treeNode].parent;
        control.object = reinterpret_cast<DataObject*>(nodes[parent]);
    }
    return BuildReports();
}

QString MmsServerAdapter::Impl::BuildReports()
{
    for (const auto& plan : reportPlans) {
        const auto& block = *plan.block;
        auto* ln = logical.value(block.report.logicalNode);
        if (!ln) return Fail(QStringLiteral("wire-report-owner"), block.key);
        const auto& set = runtime.model()->dataSets[block.dataSet];
        // T4.0 established a local-LN DataSet name. Other placements must be
        // explicitly resolved instead of relying on the library's default.
        const auto reportLn = block.report.mmsDomain + '/' + block.report.definitionMmsItem.section('$', 0, 0);
        if (set.key.section('$', 0, 0) != reportLn)
            return Fail(QStringLiteral("wire-report-dataset-owner"), block.key);
        auto* rcb = ReportControlBlock_create(block.instanceName.toLatin1().constData(), ln,
            block.report.fields.value("rptID").raw.toLatin1().constData(), plan.buffered,
            set.key.section('$', 1).toLatin1().constData(), plan.confRev, plan.triggers, plan.options, plan.bufTime, plan.integrity);
        if (!rcb) return Fail(QStringLiteral("wire-report-allocation"), block.key);
        const int index = int(status.reports.size());
        const auto* ld = reinterpret_cast<LogicalDevice*>(ln->parent);
        const auto name = QString::fromLatin1(ld->name) + '/' + QString::fromLatin1(ln->name) + '$' + block.instanceName;
        reportByName.insert((plan.buffered ? QStringLiteral("BR/") : QStringLiteral("RP/")) + name, index);
        reportByHandle.insert(rcb, index);
        status.reports.push_back({block.key, plan.permitted});
        status.reports.last().buffered = plan.buffered;
    }
    return {};
}

QString MmsServerAdapter::Impl::Validate(SlotId slot, const Value& value) const
{
    auto error = Representable(value);
    if (!error.isEmpty()) return error;
    if (!server || slot < 0 || slot >= attributes.size()) return QStringLiteral("wire-slot-missing");
    const auto encoded = Encode(runtime.model()->fields[slot], value);
    const WireValue copy(MmsValue_clone(IedServer_getAttributeValue(server, attributes[slot])), MmsValue_delete);
    if (!encoded || !copy || !MmsValue_update(copy.get(), encoded.get()) || !MmsValue_equals(copy.get(), encoded.get()))
        return QStringLiteral("wire-value-unsupported");
    return {};
}

bool MmsServerAdapter::Impl::Mirror(SlotId slot, const Value& value)
{
    auto* attribute = attributes[slot];
    const auto encoded = Encode(runtime.model()->fields[slot], value);
    if (!encoded) return false;
    if (const auto* quality = std::get_if<iedsim::Quality>(&value))
        IedServer_updateQuality(server, attribute, ::Quality(quality->bits));
    else IedServer_updateAttributeValue(server, attribute, encoded.get());
    return MmsValue_equals(IedServer_getAttributeValue(server, attribute), encoded.get());
}

void MmsServerAdapter::Impl::Apply(const CommitResult& result, bool callback)
{
    if (!server || result.changes.isEmpty()) return;
    // For a local batch, hold the MMS model lock across the complete commit.
    // In a library write callback its lock is already held.
    if (!callback) IedServer_lockDataModel(server);
    for (const auto& change : result.changes) {
        if ((change.valueChanged || (change.updated && runtime.model()->fields[change.slot].dataUpdate)) && !Mirror(change.slot, change.record.value)) {
            status.error = QStringLiteral("wire-mirror-failed");
            status.errorKey = runtime.model()->fields[change.slot].key;
            Note(QStringLiteral("mirror-failed"), status.errorKey, status.error);
            break;
        }
    }
    if (!callback) IedServer_unlockDataModel(server);
    if (!callback) Note(QStringLiteral("local-commit"), {}, QString::number(result.changes.size()));
}

MmsDataAccessError MmsServerAdapter::Impl::Write(DataAttribute* attribute, MmsValue* value,
                                                 ClientConnection client, void* context)
{
    auto& self = *static_cast<Impl*>(context);
    const auto slot = self.byAttribute.value(attribute, NoSlot);
    const auto& runtime = self.runtime;
    const auto key = slot < 0 ? QString() : runtime.model()->fields[slot].key;
    const auto reject = [&](MmsDataAccessError code, const QString& reason) {
        ++self.status.rejectedCallbacks;
        self.Note(QStringLiteral("write-rejected"), key, reason);
        return code;
    };
    if (!self.clients.contains(client) || slot < 0 || !runtime.running())
        return reject(DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED, QStringLiteral("write-context"));
    const auto now = self.clock();
    if (++self.RateFor(client).writes > 100) {
        ++self.status.rateRejectedWrites;
        return reject(DATA_ACCESS_ERROR_TEMPORARILY_UNAVAILABLE, QStringLiteral("write-rate-budget"));
    }
    auto* copy = MmsValue_clone(IedServer_getAttributeValue(self.server, attribute));
    const bool valid = copy && MmsValue_update(copy, value); // validates float width as well as MMS kind
    if (copy) MmsValue_delete(copy);
    if (!valid) return reject(DATA_ACCESS_ERROR_OBJECT_VALUE_INVALID, QStringLiteral("wire-type"));
    const auto& field = runtime.model()->fields[slot];
    const auto kind = field.type.kind;
    QString text;
    if (kind == ValueKind::Boolean) text = MmsValue_getBoolean(value) ? QStringLiteral("true") : QStringLiteral("false");
    else if (kind == ValueKind::Float) text = QString::number(MmsValue_toFloat(value), 'g', std::numeric_limits<float>::max_digits10);
    else if (kind == ValueKind::Double) text = QString::number(MmsValue_toDouble(value), 'g', std::numeric_limits<double>::max_digits10);
    else if (kind == ValueKind::Signed || kind == ValueKind::Enum) text = QString::number(MmsValue_toInt64(value));
    else if (kind == ValueKind::Unsigned) text = QString::number(MmsValue_toUint32(value));
    else return reject(DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED, QStringLiteral("wire-write-type"));
    if (kind == ValueKind::Signed || kind == ValueKind::Enum || kind == ValueKind::Unsigned) {
        const auto parsed = ParseValue(field.type, text);
        const auto encoded = Encode(field, parsed.value);
        if (!parsed.error.isEmpty() || !encoded || !MmsValue_equals(encoded.get(), value))
            return reject(DATA_ACCESS_ERROR_OBJECT_VALUE_INVALID, QStringLiteral("wire-integer-range"));
    }
    const auto result = self.runtime.SubmitMms(runtime.revision().run, slot, text, now,
        [&self](SlotId id, const Value& next) { return self.Validate(id, next); });
    const auto error = !result.error.isEmpty() ? result.error : result.items.value(0).error;
    if (!error.isEmpty()) return reject(error == "forced" || error == "write-denied" ?
        DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED : DATA_ACCESS_ERROR_OBJECT_VALUE_INVALID, error);
    self.Apply(result, true);
    if (!self.status.error.isEmpty()) return reject(DATA_ACCESS_ERROR_TEMPORARILY_UNAVAILABLE, self.status.error);
    ++self.status.acceptedWrites;
    self.Note(QStringLiteral("write-accepted"), key);
    return DATA_ACCESS_ERROR_SUCCESS_NO_UPDATE;
}

MmsDataAccessError MmsServerAdapter::Impl::Deny(DataAttribute* attribute, MmsValue*, ClientConnection, void* context)
{
    auto& self = *static_cast<Impl*>(context);
    ++self.status.rejectedCallbacks;
    const auto slot = self.byAttribute.value(attribute, NoSlot);
    const auto key = slot < 0 ? QString() : self.runtime.model()->fields[slot].key;
    self.Note(QStringLiteral("write-rejected"), key, QStringLiteral("not-whitelisted"));
    return DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED;
}

MmsDataAccessError MmsServerAdapter::Impl::Read(LogicalDevice* ld, LogicalNode* ln, DataObject* object,
                                                FunctionalConstraint fc, ClientConnection client, void* context)
{
    auto& self = *static_cast<Impl*>(context);
    ++self.status.readCallbacks;
    if (self.clients.contains(client) && ++self.RateFor(client).reads > 1000) {
        if (self.RateFor(client).reads == 1001) self.Note("read-rate-budget");
        return DATA_ACCESS_ERROR_TEMPORARILY_UNAVAILABLE;
    }
    if (self.status.readCallbacks == 1 || self.status.readCallbacks % 64 == 0) {
        const auto key = ld && ln && object ? QString::fromLatin1(ld->name) + '/' +
            QString::fromLatin1(ln->name) + '$' + QString::fromLatin1(FunctionalConstraint_toString(fc)) +
            '$' + QString::fromLatin1(object->name) : QString();
        self.Note(QStringLiteral("read-callback"), key);
    }
    return DATA_ACCESS_ERROR_SUCCESS;
}

void MmsServerAdapter::Impl::Connection(IedServer, ClientConnection client, bool connected, void* context)
{
    auto& self = *static_cast<Impl*>(context);
    if (connected) self.clients.insert(client, QString::fromLatin1(ClientConnection_getPeerAddress(client)));
    else {
        self.clients.remove(client);
        self.rates.remove(client);
        for (auto it = self.bufferedOwners.begin(); it != self.bufferedOwners.end();) {
            if (it.value() == client) {
                self.resumeDeadlines.insert(it.key(), self.clock().monotonicMs + 10000);
                it = self.bufferedOwners.erase(it);
            } else ++it;
        }
        for (auto& control : self.controls) control.lastNumber.remove(client);
    }
    self.status.client = QStringList(self.clients.values()).join(", ");
    self.Note(connected ? QStringLiteral("association-opened") : QStringLiteral("association-closed"));
}

bool MmsServerAdapter::Impl::DataSetAccess(void* context, ClientConnection, IedServer_DataSetOperation operation, const char* name)
{
    auto& self = *static_cast<Impl*>(context);
    const bool allowed = operation == DATASET_READ || operation == DATASET_GET_DIRECTORY;
    self.Note(allowed ? QStringLiteral("dataset-access") : QStringLiteral("dataset-denied"),
        QString::fromLatin1(name), QString::number(int(operation)));
    return allowed;
}

bool MmsServerAdapter::Impl::BlockAccess(void* context, ClientConnection, ACSIClass cls, LogicalDevice* ld,
    LogicalNode* ln, const char* object, const char* element, IedServer_ControlBlockAccessType access)
{
    auto& self = *static_cast<Impl*>(context);
    if ((cls != ACSI_CLASS_URCB && cls != ACSI_CLASS_BRCB) || !ld || !ln || !object) return false;
    const auto key = (cls == ACSI_CLASS_BRCB ? QStringLiteral("BR/") : QStringLiteral("RP/")) +
        QString::fromLatin1(ld->name) + '/' + QString::fromLatin1(ln->name) + '$' + QString::fromLatin1(object);
    const int index = self.reportByName.value(key, -1);
    if (index < 0) return false;
    if (access == IEC61850_CB_ACCESS_TYPE_READ) return true;
    const auto& report = self.status.reports[index];
    const auto field = QString::fromLatin1(element);
    const bool expired = report.buffered && self.resumeDeadlines.contains(index) &&
        self.clock().monotonicMs >= self.resumeDeadlines.value(index);
    if (expired && field != "PurgeBuf") {
        self.Note("report-resume-expired", report.key, field);
        return false;
    }
    const bool allowed = report.permitted && (field == "RptEna" || field == "GI" ||
        (!report.buffered && field == "Resv") || (report.buffered && (field == "EntryID" || field == "PurgeBuf")));
    if (!allowed) self.Note(QStringLiteral("report-write-rejected"), report.key, field);
    return allowed;
}

void MmsServerAdapter::Impl::ReportEvent(void* context, ReportControlBlock* block, ClientConnection client,
    IedServer_RCBEventType event, const char* parameter, MmsDataAccessError error)
{
    auto& self = *static_cast<Impl*>(context);
    const int index = self.reportByHandle.value(block, -1);
    if (index < 0) return;
    auto& report = self.status.reports[index];
    QString action;
    switch (event) {
    case RCB_EVENT_RESERVED: report.reserved = true; report.owner = self.clients.value(client); action = QStringLiteral("report-reserved"); break;
    case RCB_EVENT_UNRESERVED: report.reserved = false; report.owner.clear(); action = QStringLiteral("report-unreserved"); break;
    case RCB_EVENT_ENABLE:
        report.enabled = true; report.owner = self.clients.value(client); action = QStringLiteral("report-enabled");
        if (report.buffered) { self.bufferedOwners.insert(index, client); self.resumeDeadlines.remove(index); }
        break;
    case RCB_EVENT_DISABLE: report.enabled = false; action = QStringLiteral("report-disabled"); break;
    case RCB_EVENT_GI: ++report.gi; action = QStringLiteral("report-gi"); break;
    case RCB_EVENT_REPORT_CREATED: ++report.created; action = QStringLiteral("report-created"); break;
    case RCB_EVENT_OVERFLOW: ++report.overflow; action = QStringLiteral("report-overflow"); break;
    case RCB_EVENT_PURGEBUF: ++report.purged; action = QStringLiteral("report-purged"); break;
    case RCB_EVENT_SET_PARAMETER:
        if (report.buffered && error == DATA_ACCESS_ERROR_SUCCESS && QString::fromLatin1(parameter) == "PurgeBuf")
            self.resumeDeadlines.remove(index);
        self.Note(QStringLiteral("report-parameter"), report.key,
            QString::fromLatin1(parameter) + '/' + QString::number(int(error)));
        return;
    default: return;
    }
    self.Note(action, report.key);
}

ControlPlan* MmsServerAdapter::Impl::FindControl(ControlAction action)
{
    const auto object = ControlAction_getControlObject(action);
    for (auto& control : controls) if (control.object == object) return &control;
    return nullptr;
}

CheckHandlerResult MmsServerAdapter::Impl::CheckControl(ControlAction action, void* context, MmsValue* value, bool test, bool interlock)
{
    auto& self = *static_cast<Impl*>(context);
    auto* control = self.FindControl(action);
    const auto client = ControlAction_getClientConnection(action);
    if (!control || control->feedback < 0 || !self.runtime.running() || !self.clients.contains(client) ||
        test || interlock || ControlAction_getSynchroCheck(action) || ControlAction_getControlTime(action) ||
        self.runtime.Record(control->feedback)->forced) {
        self.Note("control-rejected", control ? control->key : QString(), "permission-or-check");
        return CONTROL_OBJECT_ACCESS_DENIED;
    }
    if (!ControlAction_isSelect(action)) {
        const int number = ControlAction_getCtlNum(action);
        int originSize = 0;
        ControlAction_getOrIdent(action, &originSize);
        const int category = ControlAction_getOrCat(action);
        const auto timestamp = Timestamp_getTimeInMs(ControlAction_getT(action));
        const auto now = self.clock().utc.toMSecsSinceEpoch();
        if (!value || MmsValue_getType(value) != MMS_BOOLEAN || number < 0 || number > 255 ||
            category < 0 || category > 8 || originSize < 0 || originSize > 64 ||
            timestamp > quint64(now + 30000) || timestamp < quint64(now - 30000) ||
            control->lastNumber.value(client, -1) == number) {
            self.Note("control-rejected", control->key, "value-origin-or-duplicate");
            return CONTROL_VALUE_INVALID;
        }
    }
    self.Note(ControlAction_isSelect(action) ? "control-select-check" : "control-accepted", control->key);
    return CONTROL_ACCEPTED;
}

ControlHandlerResult MmsServerAdapter::Impl::ExecuteControl(ControlAction action, void* context, MmsValue* value, bool test)
{
    auto& self = *static_cast<Impl*>(context);
    auto* control = self.FindControl(action);
    if (!control || test || !self.runtime.running() || !value || MmsValue_getType(value) != MMS_BOOLEAN)
        return CONTROL_RESULT_FAILED;
    const auto client = ControlAction_getClientConnection(action);
    if (!self.clients.contains(client)) return CONTROL_RESULT_FAILED;
    const int number = ControlAction_getCtlNum(action);
    if (control->lastNumber.value(client, -1) == number) return CONTROL_RESULT_FAILED;
    const auto result = self.runtime.SubmitControl(self.runtime.revision().run, control->key, MmsValue_getBoolean(value), self.clock(),
        [&self](SlotId slot, const Value& next) { return self.Validate(slot, next); });
    if (!result.error.isEmpty() || result.changes.size() != 1) {
        self.Note("control-execution-rejected", control->key, result.error.isEmpty() ? result.items.value(0).error : result.error);
        return CONTROL_RESULT_FAILED;
    }
    control->lastNumber.insert(client, number);
    self.Apply(result, false);
    self.Note("control-feedback", control->key, QString::number(result.revision.commit));
    return self.status.error.isEmpty() ? CONTROL_RESULT_OK : CONTROL_RESULT_FAILED;
}

void MmsServerAdapter::Impl::SelectChanged(ControlAction action, void* context, bool selected, SelectStateChangedReason reason)
{
    auto& self = *static_cast<Impl*>(context);
    const auto* control = self.FindControl(action);
    if (control) self.Note(selected ? "control-selected" : "control-selection-released", control->key, QString::number(int(reason)));
}

QString MmsServerAdapter::Impl::Start()
{
    auto error = Preflight();
    if (!error.isEmpty()) return error;
    if (ActiveServer.exchange(true)) return Fail(QStringLiteral("server-instance-limit"));
    leased = true;
    const auto before = InspectListeners(status.port);
    if (!before.valid) return Fail(QStringLiteral("listener-inspection-failed"));
    if (before.total) return Fail(QStringLiteral("port-in-use"));
    error = Build();
    if (!error.isEmpty()) return error;
    auto config = IedServerConfig_create();
    if (!config) return Fail(QStringLiteral("wire-config-allocation"));
    status.maxClients = runtime.scenario().maxClients;
    IedServerConfig_setMaxMmsConnections(config, status.maxClients);
    IedServerConfig_setReportBufferSize(config, 16 * 1024);
    IedServerConfig_enableFileService(config, false);
    IedServerConfig_enableLogService(config, false);
    IedServerConfig_enableDynamicDataSetService(config, false);
    IedServerConfig_enableEditSG(config, false);
    IedServerConfig_setReportBufferSizeForURCBs(config, 16 * 1024);
    server = IedServer_createWithConfig(model, nullptr, config);
    IedServerConfig_destroy(config);
    if (!server) return Fail(QStringLiteral("wire-server-allocation"));

    for (auto fc : {IEC61850_FC_SP, IEC61850_FC_CF, IEC61850_FC_DC, IEC61850_FC_SV, IEC61850_FC_SE, IEC61850_FC_BL})
        IedServer_setWriteAccessPolicy(server, fc, ACCESS_POLICY_DENY);
    IedServer_handleWriteAccessGlobally(server, Deny, this);
    IedServer_setReadAccessHandler(server, Read, this);
    IedServer_setDataSetAccessHandler(server, DataSetAccess, this);
    IedServer_setControlBlockAccessHandler(server, BlockAccess, this);
    IedServer_setRCBEventHandler(server, ReportEvent, this);
    IedServer_setConnectionIndicationHandler(server, Connection, this);
    IedServer_setRequestTimeout(server, 1000);
    for (SlotId slot = 0; slot < attributes.size(); ++slot) {
        const auto& field = runtime.model()->fields[slot];
        if (field.protocolOwned) continue;
        if (!IedServer_getAttributeValue(server, attributes[slot])) return Fail(QStringLiteral("wire-cache-missing"), field.key);
        if (!Validate(slot, runtime.Record(slot)->value).isEmpty() || !Mirror(slot, runtime.Record(slot)->value))
            return Fail(QStringLiteral("wire-initialization-failed"), field.key);
        if (runtime.scenario().fields.value(field.key).allowWrite)
            IedServer_handleWriteAccess(server, attributes[slot], Write, this);
    }
    for (auto& control : controls) {
        IedServer_updateCtlModel(server, control.object, ControlModel(control.mode));
        IedServer_setPerformCheckHandler(server, control.object, CheckControl, this);
        IedServer_setControlHandler(server, control.object, ExecuteControl, this);
        IedServer_setSelectStateChangedHandler(server, control.object, SelectChanged, this);
    }
    IedServer_setLocalIpAddress(server, "127.0.0.1");
    IedServer_startThreadless(server, status.port);
    started = true;
    const auto after = InspectListeners(status.port);
    if (!after.valid || after.total != 1 || after.exact != 1)
        return Fail(QStringLiteral("listener-not-exact"));
    status.address = QStringLiteral("127.0.0.1");
    status.listenerVerified = true;
    return {};
}

void MmsServerAdapter::Impl::Stop()
{
    if (server) {
        if (started) IedServer_stopThreadless(server);
        IedServer_destroy(server);
        server = nullptr;
    }
    if (model) {
        IedModel_destroy(model);
        model = nullptr;
    }
    if (started) {
        // Windows can publish a final TCP state asynchronously after the
        // library closes the active association. Verify again within the
        // stop deadline; the terminal state still requires zero live sockets.
        QElapsedTimer elapsed;
        elapsed.start();
        do {
            const auto after = InspectListeners(status.port, true);
            status.releaseVerified = after.valid && after.owned == 0;
            if (status.releaseVerified) break;
            QThread::msleep(10);
        } while (elapsed.elapsed() < 250);
    }
    started = false;
    status.listenerVerified = false;
    status.connections = 0;
    status.client.clear();
    for (auto& report : status.reports) { report.enabled = false; report.reserved = false; report.owner.clear(); }
    clients.clear();
    rates.clear();
    bufferedOwners.clear();
    resumeDeadlines.clear();
    attributes.clear();
    byAttribute.clear();
    logical.clear();
    logicalByKey.clear();
    instByDomain.clear();
    reportByName.clear();
    reportByHandle.clear();
    reportPlans.clear();
    controls.clear();
    if (leased) {
        ActiveServer.store(false);
        leased = false;
    }
}

#else
struct MmsServerAdapter::Impl {
    Runtime& runtime;
    MmsServiceStatus& status;
    std::function<CommitClock()> clock;
};
#endif

MmsServerAdapter::MmsServerAdapter(Runtime& runtime, MmsServiceStatus& status, std::function<CommitClock()> clock)
    : m_impl(new Impl{runtime, status, std::move(clock)}) {}
MmsServerAdapter::~MmsServerAdapter() { Stop(); }

bool MmsServerAdapter::Available()
{
#ifdef IEC61850_ENABLE_IED_SIM_MMS
    return true;
#else
    return false;
#endif
}

QString MmsServerAdapter::CheckStart()
{
#ifdef IEC61850_ENABLE_IED_SIM_MMS
    const auto error = m_impl->Preflight();
    if (!error.isEmpty()) return error;
    if (ActiveServer.load()) return QStringLiteral("server-instance-limit");
    const auto listeners = InspectListeners(m_impl->status.port);
    if (!listeners.valid) return QStringLiteral("listener-inspection-failed");
    if (listeners.total) return QStringLiteral("port-in-use");
    return {};
#else
    return QStringLiteral("mms-server-unavailable");
#endif
}
QString MmsServerAdapter::Start()
{
#ifdef IEC61850_ENABLE_IED_SIM_MMS
    return m_impl->Start();
#else
    return QStringLiteral("mms-server-unavailable");
#endif
}
void MmsServerAdapter::Stop()
{
#ifdef IEC61850_ENABLE_IED_SIM_MMS
    m_impl->Stop();
#endif
}
void MmsServerAdapter::Pump()
{
#ifdef IEC61850_ENABLE_IED_SIM_MMS
    if (!m_impl->server) return;
    IedServer_processIncomingData(m_impl->server);
    IedServer_performPeriodicTasks(m_impl->server);
    m_impl->status.connections = IedServer_getNumberOfOpenConnections(m_impl->server);
    if (!m_impl->status.connections) {
        m_impl->status.client.clear();
        for (auto& report : m_impl->status.reports) {
            report.enabled = false;
            if (!report.buffered) { report.reserved = false; report.owner.clear(); }
        }
    }
#endif
}
QString MmsServerAdapter::Validate(SlotId slot, const Value& value) const
{
#ifdef IEC61850_ENABLE_IED_SIM_MMS
    return m_impl->Validate(slot, value);
#else
    Q_UNUSED(slot)
    Q_UNUSED(value)
    return QStringLiteral("mms-server-unavailable");
#endif
}
void MmsServerAdapter::Apply(const CommitResult& result)
{
#ifdef IEC61850_ENABLE_IED_SIM_MMS
    m_impl->Apply(result, false);
#else
    Q_UNUSED(result)
#endif
}
void MmsServerAdapter::Audit(const QString& action, const QString& key, const QString& reason)
{
    RecordAudit(m_impl->runtime, m_impl->status, m_impl->clock(), action, key, reason);
}
} // namespace iec61850sim::iedsim
