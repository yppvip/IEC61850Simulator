#pragma once

#include "SclAnalysisService.hpp"
#include "TypedValue.hpp"
#include <QDateTime>
#include <QMap>
#include <QVector>
#include <variant>

namespace iec61850sim::iedsim {

inline constexpr int ModelVersion = 1;
inline constexpr auto ProtocolProfile = "mms-loopback-p0";
using SlotId = int;
inline constexpr SlotId NoSlot = -1;

struct Target {
    QString ied, accessPoint, serverPath;
    bool operator==(const Target& other) const {
        return ied == other.ied && accessPoint == other.accessPoint && serverPath == other.serverPath;
    }
};

struct ModelIdentity {
    QByteArray sha256;
    Target target;
    bool operator==(const ModelIdentity& other) const {
        return sha256 == other.sha256 && target == other.target;
    }
};

struct TargetChoice {
    Target target;
    Scl::LinkState state;
};

// Quality is the IEC bit set in wire bit order (bit 0 is the first transmitted bit).
struct Quality {
    quint16 bits = 0;
    bool operator==(Quality other) const { return bits == other.bits; }
    bool operator!=(Quality other) const { return !(*this == other); }
};

using Value = std::variant<std::monostate, bool, qint64, quint64, float, double, QString, Quality, QDateTime>;
enum class ValueSource { Missing, Instance, Template, Scenario, Manual, Fixed, Mms, Control, Generator };
enum class ValueKind { Unsupported, Boolean, Signed, Unsigned, Float, Double, Enum, Visible, Quality, Timestamp };

struct ValueType {
    ValueKind kind = ValueKind::Unsupported;
    TypedValueSpec spec;
    int maxLength = 0;
    QMap<qint64, QString> enumLabels;
};

struct ParsedValue {
    Value value;
    QString error;
    bool precisionChanged = false;
};

ParsedValue ParseValue(const ValueType&, const QString&, bool xml = false);

struct TreeNode {
    enum class Kind { Device, LogicalNode, Object, Attribute };
    Kind kind;
    int parent = -1;
    QString name;
    Scl::NodeId declaration = Scl::NoNode;
    QVector<int> children;
    SlotId slot = NoSlot;
};

struct Field {
    QString key, domain, item, component, fc, objectPath, attributePath;
    QString description, cdc, basicType;
    int arrayIndex = -1;
    int treeNode = -1;
    Scl::NodeId declaration = Scl::NoNode, instance = Scl::NoNode, initialNode = Scl::NoNode;
    ValueType type;
    Value initial;
    ValueSource initialSource = ValueSource::Missing;
    bool dataChange = false, qualityChange = false, dataUpdate = false;
    bool protocolOwned = false;
};

struct Member {
    int ordinal = 0;
    Scl::NodeId declaration = Scl::NoNode;
    QString declared, domain, item, component, fc;
    int arrayIndex = -1;
    Scl::LinkState state = Scl::LinkState::Unbound;
    QVector<SlotId> fields;
};

struct DataSet {
    QString key;
    Scl::NodeId declaration = Scl::NoNode;
    bool complete = false;
    QVector<Member> members;
};

struct ControlBlock {
    enum class Kind { Report, Goose, SampledValues };
    Kind kind;
    QString key, instanceName;
    Scl::NodeId declaration = Scl::NoNode;
    int dataSet = -1;
    int instanceOrdinal = 0;
    bool eligible = false;
    Scl::MmsReportDefinition report;
};

struct Diagnostic {
    QString code;
    Scl::NodeId node = Scl::NoNode;
    bool blocking = true;
};

struct MemberUse {
    int dataSet, memberIndex;
};

struct Model {
    ModelIdentity identity;
    std::shared_ptr<const SclSnapshot> snapshot;
    SclMmsScope scope;
    QVector<TreeNode> tree;
    QVector<int> roots;
    QVector<Field> fields;
    QHash<QString, SlotId> slotsByKey;
    QVector<DataSet> dataSets;
    QVector<ControlBlock> blocks;
    QVector<QVector<MemberUse>> memberUses;
    QVector<Diagnostic> diagnostics;
    int blocking = 0, warnings = 0;
    qint64 estimatedBytes = 0; // Projection budget estimate; excludes the shared SCL snapshot.

    bool complete() const { return blocking == 0 && !fields.isEmpty(); }
};

struct CompileLimits {
    int visits = 4'000'000;
    int fields = 100'000;
    int treeNodes = 300'000;
    int arrayElements = 4096;
    int memberBindings = 300'000;
    qint64 metadataBytes = 128ll * 1024 * 1024;
};

struct CompileResult {
    enum class Status { Ready, Rejected, Cancelled, Limited };
    Status status;
    std::shared_ptr<const Model> model;
    QString reason;
};

// Worker entry points. NodeIds and slots only identify records within the result.
QVector<TargetChoice> ListTargets(const SclSnapshot&, Scl::TaskControl* = nullptr);
CompileResult Compile(std::shared_ptr<const SclSnapshot>, const Target&,
                      Scl::TaskControl* = nullptr, const CompileLimits& = {});

} // namespace iec61850sim::iedsim
