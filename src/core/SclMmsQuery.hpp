#pragma once

#include "SclMmsProjection.hpp"
#include "SclDescriptionResolver.hpp"
#include "SclObjectEvidence.hpp"
#include <QHash>
#include <QObject>
#include <QFutureWatcher>
#include <optional>

namespace iec61850sim {
struct SclSnapshot;
struct SclUnitEvidence;
struct SclUnitPresentation;

// Lightweight indexes only: member data and descriptions stay shared in the
// original snapshot. All integer record keys below are snapshot-local.
struct SclMmsIndex {
    bool limited = false;
    QHash<Scl::NodeId, int> reports;
    QHash<Scl::NodeId, std::vector<int>> reportsByDataSet, clientsByReport,
        clientsByTarget, instancesByReport;
    QHash<Scl::NodeId, int> memberReferences;
    QHash<Scl::NodeId, std::vector<int>> membersByLogicalNode;
    // Includes unresolved FCDA after a known LN, plus pre-LN failures by Server.
    QHash<Scl::NodeId, std::vector<int>> dataSetMembersByLogicalNode, uncertainMembersByServer;
    QHash<Scl::NodeId, std::vector<int>> dataSetUsers;
    bool dataSetIndexLimited = false;
    QHash<Scl::NodeId, Scl::MmsDomain> domainsByDevice;
    static SclMmsIndex Build(const Scl::MmsProjection&, const Scl::ReferenceAnalysis&, Scl::TaskControl*);
};

struct SclMmsScope {
    Scl::NodeId ied = Scl::NoNode, accessPoint = Scl::NoNode, server = Scl::NoNode;
    bool operator==(const SclMmsScope& b) const {
        return ied == b.ied && accessPoint == b.accessPoint && server == b.server;
    }
};
enum class SclMmsQueryKind { Reports, Instances, Members, Clients, Servers, Endpoints,
    Capabilities, Signals, Addresses, ReverseClients, ReverseSignal, Search, Graph, Findings, Detail,
    Attributes, AttributeReports, ObjectEvidence, DataSetRelations, NodeEvidence, OfflineCheck };
enum class SclMmsRecordKind { Report, Instance, Member, Client, Server, Endpoint, Capability, Signal, Address, DataSet, Reference, Finding };
enum class SclMmsAddressShape { None, Scalar, Structure, ArrayTemplate, ObjectMember, AlternateAccess };
enum class SclMmsDirectState { Unavailable, Mapped, Structure, ArraySelectionRequired, AlternateAccess,
    Ambiguous, Missing, Blocked };
enum class SclMmsOnlineState { Unverified };
enum class SclMmsAttributeMatch { None, PathOrAddress, Description, BusinessTerm };
enum class SclMmsReportMatch { None, ExactAttribute, AttributeCoverage, ObjectCoverage };

enum class SclReferenceValueKind { ObjectReference, FunctionalConstraint, MmsDomain, MmsItem,
    ArrayIndex, AlternateAccessComponent, RawFcdaDeclaration, RawArrayIndex, TypeReference,
    DataSetReference, ReportDefinition, ExpectedReportInstance, RawReportId, MmsDataSetList,
    ObjectPath, TypeIdentifier, DataSetDeclaration, ControlPath, SourceControlPath, CandidateControlPath,
    RawExtRef, RawReference, CandidatePath, InternalAddress, AppId, SmvId, NumericAppId, MacAddress,
    VlanId, VlanPriority, NetworkAddress, EndpointPath, IedName, AccessPointName, HitValue,
    UnitCombined, UnitSiRaw, UnitMultiplierRaw, UnitFormula };

struct SclReferenceBasis {
    SclMmsScope scope;
    Scl::NodeId logicalNode = Scl::NoNode;
    QList<Scl::NodeId> path;
    Scl::MmsEvidence fc;
    Scl::NodeId arrayDeclaration = Scl::NoNode, selector = Scl::NoNode;
    int arrayIndex = -1;
    QString component;
    int reference = -1;
    Scl::NodeId report = Scl::NoNode;
    int instance = -1;
    Scl::LinkState state = Scl::LinkState::Resolved;
    QString limitation;
};

struct SclReferenceValue {
    SclReferenceValueKind kind;
    QString value;
    Scl::MmsEvidence evidence;
    Scl::MmsValueState origin = Scl::MmsValueState::Derived;
    std::shared_ptr<const SclReferenceBasis> basis;
    std::shared_ptr<const SclUnitEvidence> unit;
    QString unitField; // Same-snapshot detail field identity; equal text is not equal provenance.
};

struct SclMmsKey {
    SclMmsRecordKind kind = SclMmsRecordKind::Report;
    Scl::NodeId node = Scl::NoNode;
    int record = -1; // Projection/catalog index; never a displayed row.
    int ordinal = 0;
    QString field; // Stable attribute path for addresses.
    QString fc;
    Scl::NodeId declaration = Scl::NoNode;
    Scl::NodeId arrayDeclaration = Scl::NoNode;
    int arrayIndex = -1;
    Scl::NodeId parentReport = Scl::NoNode;

    bool operator==(const SclMmsKey& other) const {
        return kind == other.kind && node == other.node && record == other.record && ordinal == other.ordinal
            && field == other.field && fc == other.fc && declaration == other.declaration
            && arrayDeclaration == other.arrayDeclaration && arrayIndex == other.arrayIndex
            && parentReport == other.parentReport;
    }
    bool operator!=(const SclMmsKey& other) const { return !(*this == other); }
};
struct SclMmsRow {
    SclMmsKey key;
    Scl::NodeId report = Scl::NoNode, dataSet = Scl::NoNode;
    QStringList cells; // Full values; no DisplayRole truncation.
    Scl::LinkState state = Scl::LinkState::Unbound;
    SclMmsAddressShape shape = SclMmsAddressShape::None;
    QString domain, item, component, fc, limitation;
    int arrayIndex = -1;
    SclMmsDirectState direct = SclMmsDirectState::Unavailable;
    SclMmsOnlineState online = SclMmsOnlineState::Unverified;
    SclMmsAttributeMatch attributeMatch = SclMmsAttributeMatch::None;
    SclMmsReportMatch reportMatch = SclMmsReportMatch::None;
    Scl::MmsEvidence matchEvidence;
    SclMmsScope addressScope;
    Scl::NodeId logicalDevice = Scl::NoNode;
    Scl::NodeId arraySelector = Scl::NoNode;
    QString objectPath, objectReference;
    QList<Scl::NodeId> templatePath;
    Scl::MmsEvidence fcEvidence, domainEvidence;
    QList<Scl::MmsEvidence> evidence;
    std::vector<SclReferenceValue> references;
    std::optional<SclDescription> description;
    std::shared_ptr<const SclDataSetRelation> dataSetRelation;
    std::shared_ptr<const SclUnitPresentation> units;
};
enum class SclCheckInputKind { ObjectReference, MmsItem };
enum class SclCheckState { Supported, Unsupported, ContextRequired, Uncertain, Rejected };
struct SclCheckInput {
    SclCheckInputKind kind = SclCheckInputKind::ObjectReference;
    QString original, domain, fc;
    Scl::NodeId logicalDevice = Scl::NoNode; // Explicit candidate choice, snapshot-local.
    bool includeDataSetCoverage = true;
};
struct SclCheckStep {
    QString segment, conclusion;
    SclEvidenceSource source;
};
struct SclCheckCandidate { Scl::NodeId logicalDevice; QString label; };
struct SclOfflineCheck {
    SclCheckState state = SclCheckState::Uncertain;
    QString format, model, mapping, domain, logicalNode, path, fc, stoppedAt;
    QStringList fcCandidates;
    QList<SclCheckStep> steps;
    QList<SclCheckCandidate> candidates; // Bounded, explicit choices only.
    QList<SclEvidenceSource> typeCandidates; // Evidence only; never a navigation success.
    SclEvidenceSource lastConfirmed;
    std::optional<SclMmsRow> target;
    SclDataSetCoverage dataSets;
    QList<SclMmsReportMatch> coverageKinds;
    bool mappingPassed = false;
    int workUsed = 0;
    qint64 elapsedUs = 0;
};
struct SclMmsRequest {
    SclMmsQueryKind kind = SclMmsQueryKind::Reports;
    SclMmsScope scope;
    Scl::NodeId report = Scl::NoNode, target = Scl::NoNode;
    Scl::NodeId arrayMember = Scl::NoNode; // Optional resolved FCDA selection for Addresses/Attributes.
    int signal = -1;
    QString text, fc;
    int offset = 0, pageSize = 200;
    int workLimit = 100000; // Hard ceiling in QuerySclMms: 100000 steps.
    int graphLimit = 128; // Hard ceiling: 128 nodes / 256 edges.
    bool presentation = false;
    SclMmsKey key;
    SclMmsReportMatch reportMatch = SclMmsReportMatch::None; // Evidence from the selected report-use row.
    std::optional<SclMmsKey> locate; // Locate a stable identity's page in the worker, after scope/filter.
    // Mandatory for ObjectEvidence/DataSetRelations: IDs cannot cross snapshots.
    std::shared_ptr<const Scl::Document> identityDocument;
    SclCheckInput check;
};
struct SclMmsDetailField {
    QString key, label, value, explanation;
    bool present = true;
    Scl::MmsEvidence evidence;
};
enum class SclMmsEdgeKind { UsesDataSet, ExpectedInstance, DeclaredClient, SourceReport, DataSetMember, MemberObject };
struct SclMmsEdge { int from, to; SclMmsEdgeKind kind; Scl::LinkState state; };
struct SclMmsResult {
    QByteArray sha256;
    std::shared_ptr<const Scl::Document> document;
    std::shared_ptr<const Scl::SourceIndex> source;
    quint64 requestId = 0;
    SclMmsRequest request;
    std::vector<SclMmsRow> rows;
    std::vector<SclMmsEdge> edges;
    int total = 0; // Exact when !limited; otherwise observed lower bound.
    int workUsed = 0; // Allows composed worker queries to share the hard work ceiling.
    bool limited = false, hasMore = false;
    bool locateFound = false;
    std::optional<SclMmsDirectState> attributeDirect;
    QString limitation;
    QString title, summary;
    std::vector<SclMmsDetailField> fields;
    std::vector<SclReferenceValue> references; // Full values for the requested detail key.
    std::shared_ptr<const SclObjectEvidence> objectEvidence;
    std::shared_ptr<const SclUnitPresentation> units;
    SclDataSetCoverage dataSetCoverage;
    std::shared_ptr<const SclOfflineCheck> check;
};

// Worker-only entry. No XML parsing, I/O, or online queries; evidence and
// descriptions always refer to snapshot.analysis.document/source.
SclMmsResult QuerySclMms(const SclSnapshot&, const SclMmsRequest&, Scl::TaskControl*);
void PresentSclMms(const SclSnapshot&, SclMmsResult&, Scl::TaskControl*);
SclMmsResult DescribeSclMms(const SclSnapshot&, const SclMmsRequest&, Scl::TaskControl*);
std::vector<SclReferenceValue> ProjectSclMmsReferences(const SclSnapshot&, const SclMmsRow&,
    Scl::TaskControl*, bool includeDeclaration = false);
QString SclMmsStateText(Scl::LinkState);
QString SclMmsReportMatchText(SclMmsReportMatch);
bool IsSclMmsAttributeTarget(const SclSnapshot&, Scl::NodeId);

// One instance per independent consumer (list, detail, address, search, graph,
// copy). Owning event-loop thread only. At most one worker plus latest pending
// request. Hide/close => Cancel; scope/file changes => SetContext.
class SclMmsQuerySession final : public QObject {
    Q_OBJECT
public:
    explicit SclMmsQuerySession(QObject* parent = nullptr);
    ~SclMmsQuerySession() override;
    void SetContext(std::shared_ptr<const SclSnapshot>, SclMmsScope = {});
    quint64 Query(SclMmsRequest);
    void Cancel();
    std::shared_ptr<const SclMmsResult> result() const { return m_result; }
signals:
    void Ready();
private:
    void Start();
    std::shared_ptr<const SclSnapshot> m_snapshot;
    SclMmsScope m_scope;
    std::optional<SclMmsRequest> m_pending;
    std::shared_ptr<Scl::TaskControl> m_control;
    std::shared_ptr<const SclMmsResult> m_result;
    quint64 m_generation = 0;
};
}
