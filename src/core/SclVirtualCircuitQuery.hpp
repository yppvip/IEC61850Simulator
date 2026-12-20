#pragma once

#include "SclAnalysisService.hpp"
#include <optional>

namespace iec61850sim
{
enum class SclVirtualPageKind { Inputs, Outputs, Relations, Devices, Issues };
enum class SclVirtualDirection { Either, Incoming, Outgoing };
enum class SclVirtualShape { Unknown, Object, Attribute, Structure, Indexed, WholeArray };
enum class SclVirtualSeverity { Error, Warning, Info, Unknown };
enum class SclVirtualInputGroup { Confirmed, Candidates, Other };

struct SclVirtualScope
{
    Scl::NodeId ied = Scl::NoNode, accessPoint = Scl::NoNode, server = Scl::NoNode;
    Scl::NodeId logicalDevice = Scl::NoNode, logicalNode = Scl::NoNode;
};

// Keys are local to the result's document/fingerprint. A zero ordinal or NoNode
// in a request is unspecified; a resolved output always has its original ordinal.
struct SclVirtualKey
{
    Scl::NodeId control = Scl::NoNode, member = Scl::NoNode, input = Scl::NoNode;
    int ordinal = 0;
};

// Exact source signal view; several publication occurrences can share this
// key. The logical node anchors the effective Server and its type context.
struct SclVirtualSignalKey
{
    Scl::NodeId logicalNode = Scl::NoNode;
    QString doPath, daPath, fc;
    int arrayDimension = -1, arrayIndex = -1;
    bool wholeArray = false;
};

struct SclVirtualRequest
{
    SclVirtualPageKind kind = SclVirtualPageKind::Inputs;
    SclVirtualScope focus, sender, receiver;
    SclVirtualDirection direction = SclVirtualDirection::Either;
    SclVirtualKey key;
    std::optional<SclVirtualSignalKey> signal;
    std::optional<SclVirtualService> service;
    std::optional<QString> declaredService;
    std::optional<SclVirtualState> state;
    std::optional<SclVirtualInputGroup> inputGroup;
    std::optional<SclVirtualSeverity> severity;
    QString text;
    int offset = 0, pageSize = 100, workLimit = 100000;
    bool includeSelf = true;
    quint64 generation = 0;
};

struct SclVirtualEndpoint
{
    Scl::NodeId node = Scl::NoNode, ied = Scl::NoNode, accessPoint = Scl::NoNode;
    Scl::NodeId server = Scl::NoNode, logicalDevice = Scl::NoNode, logicalNode = Scl::NoNode;
    QList<Scl::NodeId> accessPoints; // Verified access paths including ServerAt aliases.
    QString path;
    int line = 0;
};

struct SclVirtualInput
{
    SclVirtualKey key;
    SclVirtualEndpoint receiver, source;
    QString intAddr, description, declaredSource, declaredService, sourceFc;
    QString sourceReference, sourceCdc, sourceBasicType;
    SclVirtualShape sourceShape = SclVirtualShape::Unknown;
    SclDescription sourceDescription;
    Scl::NodeId sourceType = Scl::NoNode, sourceMember = Scl::NoNode;
    int dataReference = -1, controlReference = -1;
    int sourceArrayIndex = -1, sourceArrayDimension = -1;
    Scl::LinkState dataState = Scl::LinkState::Blocked;
    std::optional<Scl::LinkState> controlState; // Absent is distinct from an unresolved reference.
    Scl::NodeId sourceControl = Scl::NoNode;
    std::vector<Scl::NodeId> sourceControlCandidates, publisherCandidates;
    int sourceControlCandidateCount = 0, publisherCandidateCount = 0;
    SclVirtualState state = SclVirtualState::Unlocated;
    SclVirtualReason reason = SclVirtualReason::None;
    SclVirtualService service = SclVirtualService::Unknown;
    int confirmedRelations = 0, candidateRelations = 0;
    bool candidateSearchComplete = false;
    bool receiverTypeKnown = false; // No internal type mapping is inferred from intAddr.
};

struct SclVirtualOutput
{
    SclVirtualKey key;
    SclVirtualEndpoint publisher, signal;
    Scl::NodeId dataSet = Scl::NoNode;
    Scl::NodeId sourceType = Scl::NoNode, sourceMember = Scl::NoNode;
    Scl::LinkState memberState = Scl::LinkState::Blocked;
    SclVirtualService service = SclVirtualService::Unknown;
    SclVirtualState state = SclVirtualState::Unlocated;
    SclVirtualShape shape = SclVirtualShape::Unknown;
    QString controlType, controlName, dataSetName, identifier, sourceReference, fc, cdc, basicType;
    QString mmsDomain, mmsItem, component;
    int arrayIndex = -1, arrayDimension = -1, memberLine = 0;
    SclDescription description;
    std::vector<Scl::NodeId> endpoints;
    int endpointCount = 0;
    int confirmedInputs = 0, candidateInputs = 0;
    bool receptionCoverageComplete = false;
};

struct SclVirtualRelation
{
    SclVirtualKey key;
    SclVirtualInput input;
    std::optional<SclVirtualOutput> output; // No invented publisher for an unresolved declaration.
    SclVirtualState state = SclVirtualState::Unlocated;
    SclVirtualReason reason = SclVirtualReason::None;
    bool containment = false;
};

struct SclVirtualDeviceEdge
{
    Scl::NodeId sender = Scl::NoNode, receiver = Scl::NoNode;
    SclVirtualService service = SclVirtualService::Unknown;
    int streams = 0, confirmedInputs = 0, candidateInputs = 0;
    int confirmedRelations = 0, candidateRelations = 0;
    bool complete = false;
};

struct SclVirtualIssue
{
    QString rule, baseRule, detail, impact, suggestion;
    SclVirtualSeverity severity = SclVirtualSeverity::Unknown;
    SclVirtualState state = SclVirtualState::Unsupported;
    SclVirtualKey key;
    Scl::NodeId node = Scl::NoNode;
    QList<Scl::NodeId> related;
    int line = 0;
};

struct SclVirtualSummary
{
    int ieds = 0, declaredInputs = 0, indexedInputs = 0;
    int gooseStreams = 0, svStreams = 0, unsupportedStreams = 0;
    qint64 outputOccurrences = 0, unsupportedOutputOccurrences = 0;
    int confirmedInputs = 0, candidateInputs = 0, otherInputs = 0;
    int confirmedRelations = 0, candidateRelations = 0;
    bool declarationsComplete = false, relationsComplete = false;
};

struct SclVirtualPage
{
    static constexpr auto RuleSetVersion = "virtual-circuit-0.1";
    QByteArray sha256;
    std::shared_ptr<const Scl::Document> document;
    std::shared_ptr<const Scl::SourceIndex> source;
    SclVirtualRequest request;
    std::vector<SclVirtualInput> inputs;
    std::vector<SclVirtualOutput> outputs;
    std::vector<SclVirtualRelation> relations;
    std::vector<SclVirtualDeviceEdge> devices;
    std::vector<SclVirtualIssue> issues;
    std::vector<Scl::RuleCoverage> ruleCoverage;
    int totalMatches = 0, nextOffset = -1, unresolvedInputs = 0;
    int work = 0;
    bool validScope = true, workLimited = false, coverageLimited = false;
    bool totalKnown() const { return validScope && !workLimited && !coverageLimited; }
};

SclVirtualSummary SummarizeSclVirtualCircuits(const SclSnapshot& snapshot, Scl::TaskControl* task = nullptr);
std::optional<SclVirtualSignalKey> SclVirtualSignalForMember(const SclSnapshot& snapshot,Scl::NodeId member);
SclVirtualPage QuerySclVirtualCircuits(const SclSnapshot& snapshot, SclVirtualRequest request,
                                     Scl::TaskControl* task = nullptr);
}
