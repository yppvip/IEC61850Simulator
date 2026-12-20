#include "SclVirtualCircuitQuery.hpp"

#include <QSet>
#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace iec61850sim
{
namespace {
using namespace Scl;

bool Valid(const Document& doc, NodeId id)
{
    return id >= 0 && id < int(doc.nodes.size());
}

NodeId Ancestor(const Document& doc, NodeId node, const char* kind)
{
    for (; Valid(doc, node); node = doc.nodes[node].parent)
        if (doc.nodes[node].isScl() && doc.nodes[node].name == QLatin1String(kind))
            return node;
    return NoNode;
}

NodeId LogicalNode(const Document& doc, NodeId node)
{
    for (; Valid(doc, node); node = doc.nodes[node].parent)
        if (doc.nodes[node].isScl() && (doc.nodes[node].name == "LN" || doc.nodes[node].name == "LN0"))
            return node;
    return NoNode;
}

bool Active(const SclVirtualScope& scope)
{
    return scope.ied != NoNode || scope.accessPoint != NoNode || scope.server != NoNode
        || scope.logicalDevice != NoNode || scope.logicalNode != NoNode;
}

bool OutputKeyActive(const SclVirtualKey& key)
{
    return key.control != NoNode || key.member != NoNode || key.ordinal != 0;
}

bool SignalMatches(const std::optional<SclVirtualSignalKey>& key,const Reference* ref)
{
    return !key || (ref && ref->state==LinkState::Resolved && ref->logicalNode==key->logicalNode
        && ref->doPath==key->doPath && ref->daPath==key->daPath && ref->functionalConstraint==key->fc
        && ref->arrayDimension==key->arrayDimension && ref->arrayIndex==key->arrayIndex && ref->wholeArray==key->wholeArray);
}

const Reference* ReferenceAt(const SclSnapshot& snapshot, int index)
{
    return index >= 0 && index < int(snapshot.analysis.references.size())
        ? &snapshot.analysis.references[index] : nullptr;
}

const Reference* MemberReference(const SclSnapshot& snapshot, NodeId member)
{
    const auto refs = snapshot.analysis.outgoing.equal_range(member);
    for (auto it = refs.first; it != refs.second; ++it)
    {
        const auto& ref = snapshot.analysis.references[it.value()];
        if (ref.kind == LinkKind::Fcda)
            return &ref;
    }
    return nullptr;
}

const std::vector<int>& InputLinks(const SclTaskIndex& index, NodeId input)
{
    static const std::vector<int> empty;
    const auto found = index.linksByInput.constFind(input);
    return found == index.linksByInput.cend() ? empty : *found;
}

const std::vector<int>& OutputLinks(const SclTaskIndex& index, NodeId control, NodeId member)
{
    static const std::vector<int> empty;
    const auto found = index.linksByOutput.constFind({control, member});
    return found == index.linksByOutput.cend() ? empty : *found;
}

struct Reception
{
    int confirmed = 0, candidate = 0;
    SclVirtualState state = SclVirtualState::Unlocated;
    bool complete = false;
};

struct SourceType
{
    NodeId type = NoNode, member = NoNode;
    QString cdc, basicType;
    SclVirtualShape shape = SclVirtualShape::Unknown;
};

constexpr int EvidencePreviewLimit = 128;

struct BudgetEnd {};

class Query
{
public:
    Query(const SclSnapshot& snapshot, SclVirtualRequest request, TaskControl* task)
        : snapshot(snapshot), doc(*snapshot.analysis.document), index(snapshot.tasks), task(task)
    {
        request.offset = qMax(0, request.offset);
        request.pageSize = qBound(1, request.pageSize, 200);
        request.workLimit = qBound(1, request.workLimit, SclTaskIndex::RelationLimit * 4);
        result.request = std::move(request);
        result.document = snapshot.analysis.document;
        result.source = snapshot.analysis.source;
        result.sha256 = snapshot.analysis.sha256;
        result.coverageLimited = index.relationsLimited || index.declarationsLimited;
    }

    SclVirtualPage Run();

private:
    struct DeviceGroup
    {
        std::set<NodeId> controls, confirmedInputs, candidateInputs;
        int confirmed = 0, candidate = 0;
        bool complete = true;
    };
    using DeviceKey = std::tuple<NodeId, NodeId, SclVirtualService>;

    void Tick()
    {
        checkpoint(task);
        if (result.work >= result.request.workLimit)
            throw BudgetEnd{};
        ++result.work;
    }
    QString Attr(NodeId node, const char* name) const
    {
        return Valid(doc, node) ? doc.attribute(node, QString::fromLatin1(name)) : QString{};
    }
    bool Accept()
    {
        const int position = result.totalMatches++;
        return position >= result.request.offset && position - result.request.offset < result.request.pageSize;
    }
    bool Text(const QString& value) const { return value.contains(result.request.text, Qt::CaseInsensitive); }
    bool ValidateScope(const SclVirtualScope& scope) const;
    bool InScope(NodeId node, const SclVirtualScope& scope) const;
    bool ScopePair(NodeId sender, NodeId receiver) const;
    SclVirtualEndpoint Endpoint(NodeId node) const;
    SclVirtualService InputService(const SclTaskIndex::Input& input);
    SourceType DescribeType(const Reference& ref, const FcdaTrace& trace) const;
    SclDescription SourceDescription(const Reference& ref) const;
    bool InputText(const SclTaskIndex::Input& input, const Reference* data);
    bool OutputText(const SclTaskIndex::Stream& stream, NodeId member, const Reference* ref);
    bool MatchInput(const SclTaskIndex::Input& input);
    bool MatchLink(const SclTaskIndex::MemberLink& link);
    Reception OutputReception(const SclTaskIndex::Stream& stream, NodeId member, const Reference* ref, bool metered);
    bool MatchOutput(const SclTaskIndex::Stream& stream, NodeId member, int ordinal, const Reference* ref);
    SclVirtualInput Input(const SclTaskIndex::Input& input);
    SclVirtualOutput Output(const SclTaskIndex::Stream& stream, NodeId member, int ordinal);
    void Inputs();
    void Outputs();
    void Relations(bool devices);
    void EmitLink(int link, bool devices);
    void EmitUnresolved(const SclTaskIndex::Input& input, bool devices);
    void EmitDevices();
    void Issues();
    void Evaluate(int rule, bool limited = false);
    void EmitIssue(int rule, SclVirtualSeverity severity, SclVirtualState state,
        SclVirtualKey key, NodeId node, QList<NodeId> related, NodeId sender, NodeId receiver,
        SclVirtualService service, const QString& declaredService, const QString& detail,
        const char* baseRule, const QString& impact, const QString& suggestion);

    const SclSnapshot& snapshot;
    const Document& doc;
    const SclTaskIndex& index;
    TaskControl* task;
    SclVirtualPage result;
    QHash<NodeId, QList<NodeId>> aliases;
    QHash<NodeId, SclVirtualService> inputServices;
    QHash<QPair<NodeId, NodeId>, Reception> receptions;
    QHash<NodeId, bool> inputTextMatches;
    QHash<QPair<NodeId, NodeId>, bool> outputTextMatches;
    std::map<DeviceKey, DeviceGroup> deviceGroups;
};

bool Query::ValidateScope(const SclVirtualScope& scope) const
{
    const auto validKind = [&](NodeId id, const char* kind) {
        return id == NoNode || (Valid(doc, id) && doc.nodes[id].isScl() && doc.nodes[id].name == QLatin1String(kind));
    };
    if (!validKind(scope.ied, "IED") || !validKind(scope.accessPoint, "AccessPoint")
        || !validKind(scope.server, "Server") || !validKind(scope.logicalDevice, "LDevice")
        || (scope.logicalNode != NoNode && (!Valid(doc, scope.logicalNode)
            || LogicalNode(doc, scope.logicalNode) != scope.logicalNode)))
        return false;
    // Validate a path as a whole. A ServerAt AP can be an alias of the same
    // Server; it cannot move a node to another unrelated scope.
    for (const auto node : {scope.accessPoint, scope.server, scope.logicalDevice, scope.logicalNode})
        if (node != NoNode && scope.ied != NoNode && snapshot.browse.iedOwners[node] != scope.ied)
            return false;
    const auto leaf = scope.logicalNode != NoNode ? scope.logicalNode
        : scope.logicalDevice != NoNode ? scope.logicalDevice : scope.server;
    if (leaf == NoNode)
        return true;
    return InScope(leaf, scope);
}

bool Query::InScope(NodeId node, const SclVirtualScope& scope) const
{
    if (!Active(scope)) return true;
    if (!Valid(doc, node)) return false;
    if (scope.ied != NoNode && snapshot.browse.iedOwners[node] != scope.ied) return false;
    if (scope.logicalNode != NoNode && LogicalNode(doc, node) != scope.logicalNode) return false;
    if (scope.logicalDevice != NoNode && Ancestor(doc, node, "LDevice") != scope.logicalDevice) return false;
    const auto server = Ancestor(doc, node, "Server");
    if (scope.server != NoNode && server != scope.server) return false;
    if (scope.accessPoint != NoNode && scope.accessPoint != Ancestor(doc, node, "AccessPoint"))
    {
        const auto paths = aliases.constFind(server);
        if (server == NoNode || paths == aliases.cend() || !paths->contains(scope.accessPoint))
            return false;
    }
    return true;
}

bool Query::ScopePair(NodeId sender, NodeId receiver) const
{
    const auto& request = result.request;
    if (!InScope(sender, request.sender) || !InScope(receiver, request.receiver)) return false;
    if (!request.includeSelf && Valid(doc, sender) && Valid(doc, receiver)
        && snapshot.browse.iedOwners[sender] == snapshot.browse.iedOwners[receiver]) return false;
    if (request.direction == SclVirtualDirection::Incoming) return InScope(receiver, request.focus);
    if (request.direction == SclVirtualDirection::Outgoing) return InScope(sender, request.focus);
    return InScope(sender, request.focus) || InScope(receiver, request.focus);
}

SclVirtualEndpoint Query::Endpoint(NodeId node) const
{
    if (!Valid(doc, node)) return {};
    SclVirtualEndpoint endpoint;
    endpoint.node = node;
    endpoint.ied = snapshot.browse.iedOwners[node];
    endpoint.accessPoint = Ancestor(doc, node, "AccessPoint");
    endpoint.server = Ancestor(doc, node, "Server");
    endpoint.logicalDevice = Ancestor(doc, node, "LDevice");
    endpoint.logicalNode = LogicalNode(doc, node);
    endpoint.accessPoints = aliases.value(endpoint.server);
    if (endpoint.accessPoint != NoNode && !endpoint.accessPoints.contains(endpoint.accessPoint))
        endpoint.accessPoints.prepend(endpoint.accessPoint);
    endpoint.path = SclTaskPath(doc, node, true);
    endpoint.line = doc.nodes[node].source.line;
    return endpoint;
}

SclVirtualService Query::InputService(const SclTaskIndex::Input& input)
{
    const auto declared = SclDeclaredService(Attr(input.node, "serviceType"));
    if (declared != SclVirtualService::Unknown) return declared;
    const auto cached = inputServices.constFind(input.node);
    if (cached != inputServices.cend()) return *cached;
    SclVirtualService service = SclVirtualService::Unknown;
    for (const auto control : input.publisherCandidates)
    {
        checkpoint(task);
        const auto candidate = SclPublicationService(doc, control);
        if (service == SclVirtualService::Unknown) service = candidate;
        else if (service != candidate) { service = SclVirtualService::Unknown; break; }
    }
    inputServices.insert(input.node, service);
    return service;
}

SourceType Query::DescribeType(const Reference& ref, const FcdaTrace& trace) const
{
    SourceType result;
    result.member = ref.candidates.size() == 1 ? ref.candidates.front() : NoNode;
    result.basicType = Attr(result.member, "bType");
    result.shape = ref.wholeArray ? SclVirtualShape::WholeArray : ref.arrayIndex >= 0 ? SclVirtualShape::Indexed
        : ref.daPath.isEmpty() ? SclVirtualShape::Object : result.basicType == "Struct" ? SclVirtualShape::Structure
        : SclVirtualShape::Attribute;
    NodeId object = NoNode;
    for (const auto& step : trace.steps)
        if (step.field == FcdaField::DoName) object = step.node;
    const auto types = snapshot.analysis.outgoing.equal_range(object);
    for (auto it = types.first; it != types.second; ++it)
    {
        const auto& type = snapshot.analysis.references[it.value()];
        if (type.kind == LinkKind::MemberType && type.state == LinkState::Resolved && type.candidates.size() == 1)
        {
            result.type = type.candidates.front();
            result.cdc = Attr(result.type, "cdc");
            break;
        }
    }
    return result;
}

SclDescription Query::SourceDescription(const Reference& ref) const
{
    if (ref.state != LinkState::Resolved) return {};
    const auto trace = snapshot.analysis.extRefTraces.constFind(ref.source);
    if (trace == snapshot.analysis.extRefTraces.cend()) return {};
    NodeId indexed = NoNode;
    for (const auto& step : trace->steps)
        if (step.field == FcdaField::Ix) indexed = step.node;
    auto description = DescribeSclSignal(snapshot.analysis, ref.logicalNode, ref.doPath, task, indexed, ref.arrayIndex);
    if (!ref.daPath.isEmpty())
        description = DescribeSclAttribute(snapshot.analysis, description, ref.daPath, ref.functionalConstraint,
            ref.candidates, task, indexed, ref.arrayIndex);
    return description;
}

bool Query::InputText(const SclTaskIndex::Input& input, const Reference* data)
{
    if (result.request.text.isEmpty()) return true;
    const auto cached = inputTextMatches.constFind(input.node);
    if (cached != inputTextMatches.cend()) return *cached;
    bool match = Text(Attr(input.node, "intAddr")) || Text(Attr(input.node, "desc"))
        || Text(Attr(input.node, "iedName")) || Text(Attr(input.node, "serviceType"))
        || Text(Attr(input.node, "srcCBName")) || Text(SclTaskPath(doc, input.node, true))
        || (data && (Text(data->declared) || Text(data->objectReference)));
    if (!match && data)
        for (const auto& field : SourceDescription(*data).fields)
        {
            Tick();
            if (Text(field.value)) { match = true; break; }
        }
    inputTextMatches.insert(input.node, match);
    return match;
}

bool Query::OutputText(const SclTaskIndex::Stream& stream, NodeId member, const Reference* ref)
{
    if (result.request.text.isEmpty()) return true;
    const auto key = qMakePair(stream.control, member);
    const auto cached = outputTextMatches.constFind(key);
    if (cached != outputTextMatches.cend()) return *cached;
    bool match = Text(Attr(stream.control, "name")) || Text(Attr(stream.control, "desc"))
        || Text(Attr(stream.control, "appID")) || Text(Attr(stream.control, "smvID"))
        || Text(Attr(stream.dataSet, "name")) || Text(Attr(member, "desc"))
        || Text(Attr(member, "doName")) || Text(Attr(member, "daName"))
        || Text(SclTaskPath(doc, stream.control, true))
        || (ref && (Text(ref->declared) || Text(ref->objectReference) || Text(ref->mmsItem)
            || Text(SclTaskPath(doc, ref->logicalNode, true))));
    if (!match)
        for (const auto& field : DescribeSclMember(snapshot.analysis, member, task).fields)
        {
            Tick();
            if (Text(field.value)) { match = true; break; }
        }
    outputTextMatches.insert(key, match);
    return match;
}

bool Query::MatchLink(const SclTaskIndex::MemberLink& link)
{
    const auto& request = result.request;
    const auto& input = index.inputs[link.input];
    const auto& ref = snapshot.analysis.references[link.memberReference];
    if ((request.key.input != NoNode && request.key.input != input.node)
        || (request.key.control != NoNode && request.key.control != link.control)
        || (request.key.member != NoNode && request.key.member != ref.source)
        || (request.key.ordinal != 0 && request.key.ordinal != ref.memberOrdinal)
        || !SignalMatches(request.signal,&ref)
        || (request.state && *request.state != link.state)
        || (request.service && *request.service != SclPublicationService(doc, link.control))
        || (request.declaredService && *request.declaredService != Attr(input.node, "serviceType"))
        || !ScopePair(ref.logicalNode, input.node))
        return false;
    const auto* stream = index.FindStream(link.control);
    return InputText(input, ReferenceAt(snapshot, input.dataReference))
        || (stream && OutputText(*stream, ref.source, &ref));
}

bool Query::MatchInput(const SclTaskIndex::Input& input)
{
    const auto& request = result.request;
    if(request.inputGroup) {
        const auto group=input.state==SclVirtualState::Confirmed?SclVirtualInputGroup::Confirmed:
            InputLinks(index,input.node).empty()?SclVirtualInputGroup::Other:SclVirtualInputGroup::Candidates;
        if(*request.inputGroup!=group) return false;
    }
    if ((request.key.input != NoNode && request.key.input != input.node)
        || (request.state && *request.state != input.state)
        || (request.declaredService && *request.declaredService != Attr(input.node, "serviceType")))
        return false;
    const auto* ref = ReferenceAt(snapshot, input.dataReference);
    const auto sender = ref && ref->state == LinkState::Resolved ? ref->logicalNode : NoNode;
    if (!ScopePair(sender, input.node)) return false;
    if (!OutputKeyActive(request.key) && !request.signal && (!request.service || *request.service == InputService(input))
        && InputText(input, ref)) return true;
    for (const auto link : InputLinks(index, input.node))
    {
        Tick();
        if (MatchLink(index.memberLinks[link])) return true;
    }
    return false;
}

Reception Query::OutputReception(const SclTaskIndex::Stream& stream, NodeId member, const Reference* ref, bool metered)
{
    const auto key = qMakePair(stream.control, member);
    const auto cached = receptions.constFind(key);
    if (cached != receptions.cend()) return *cached;
    Reception reception;
    const bool supported = stream.service == SclVirtualService::Goose || stream.service == SclVirtualService::Sv;
    reception.complete = supported && stream.membersComplete && ref && ref->state == LinkState::Resolved
        && !index.relationsLimited;
    bool ambiguous = false, coverage = false, unknown = false;
    for (const auto linkIndex : OutputLinks(index, stream.control, member))
    {
        if (metered) Tick(); else checkpoint(task);
        const auto& link = index.memberLinks[linkIndex];
        link.bound ? ++reception.confirmed : ++reception.candidate;
        ambiguous |= link.state == SclVirtualState::Ambiguous;
        coverage |= link.aggregate;
        unknown |= link.state == SclVirtualState::Unsupported || link.state == SclVirtualState::Limited;
        reception.complete &= index.inputs[link.input].candidateSearchComplete;
    }
    if (reception.confirmed) reception.state = SclVirtualState::Confirmed;
    else if (index.relationsLimited) reception.state = SclVirtualState::Limited;
    else if (!supported || !ref || ref->state != LinkState::Resolved || unknown || !stream.membersComplete)
        reception.state = SclVirtualState::Unsupported;
    else if (ambiguous) reception.state = SclVirtualState::Ambiguous;
    else if (coverage) reception.state = SclVirtualState::CoverageCandidate;
    else if (reception.candidate) reception.state = SclVirtualState::UniqueCandidate;
    receptions.insert(key, reception);
    return reception;
}

bool Query::MatchOutput(const SclTaskIndex::Stream& stream, NodeId member, int ordinal, const Reference* ref)
{
    const auto& request = result.request;
    if ((request.key.control != NoNode && request.key.control != stream.control)
        || (request.key.member != NoNode && request.key.member != member)
        || (request.key.ordinal != 0 && request.key.ordinal != ordinal)
        || !SignalMatches(request.signal,ref)
        || (request.service && *request.service != stream.service)
        || (request.state && *request.state != OutputReception(stream, member, ref, true).state)) return false;
    const auto sender = ref && ref->state == LinkState::Resolved ? ref->logicalNode : stream.control;
    if ((!ref || ref->state != LinkState::Resolved)
        && (request.sender.logicalDevice != NoNode || request.sender.logicalNode != NoNode)) return false;
    if (!InScope(sender, request.sender)) return false;
    const bool signalScope = request.focus.logicalDevice != NoNode || request.focus.logicalNode != NoNode;
    const bool focusOutgoing = !Active(request.focus) || (request.direction != SclVirtualDirection::Incoming
        && (!signalScope || (ref && ref->state == LinkState::Resolved))
        && InScope(sender, request.focus));
    const bool needsReceiver = Active(request.receiver) || !focusOutgoing || request.key.input != NoNode
        || request.declaredService.has_value();
    if (!needsReceiver && OutputText(stream, member, ref)) return true;
    for (const auto linkIndex : OutputLinks(index, stream.control, member))
    {
        Tick();
        const auto& link = index.memberLinks[linkIndex];
        const auto& input = index.inputs[link.input];
        if ((request.key.input != NoNode && request.key.input != input.node)
            || (request.declaredService && *request.declaredService != Attr(input.node, "serviceType"))
            || !ScopePair(sender, input.node)) continue;
        if (InputText(input, ReferenceAt(snapshot, input.dataReference)) || OutputText(stream, member, ref))
            return true;
    }
    return false;
}

SclVirtualInput Query::Input(const SclTaskIndex::Input& input)
{
    SclVirtualInput row;
    row.key.input = input.node;
    row.receiver = Endpoint(input.node);
    row.intAddr = Attr(input.node, "intAddr");
    row.description = Attr(input.node, "desc");
    row.declaredService = Attr(input.node, "serviceType");
    row.dataReference = input.dataReference;
    row.controlReference = input.controlReference;
    row.service = InputService(input);
    if (const auto* data = ReferenceAt(snapshot, input.dataReference))
    {
        row.dataState = data->state;
        row.declaredSource = data->declared;
        row.sourceFc = data->functionalConstraint;
        row.sourceReference = data->objectReference;
        if (data->state == LinkState::Resolved)
        {
            row.source = Endpoint(data->logicalNode);
            row.sourceArrayIndex = data->arrayIndex;
            row.sourceArrayDimension = data->arrayDimension;
            const auto trace = snapshot.analysis.extRefTraces.constFind(input.node);
            if (trace != snapshot.analysis.extRefTraces.cend())
            {
                const auto type = DescribeType(*data, *trace);
                row.sourceShape = type.shape;
                row.sourceType = type.type;
                row.sourceMember = type.member;
                row.sourceCdc = type.cdc;
                row.sourceBasicType = type.basicType;
            }
            row.sourceDescription = SourceDescription(*data);
        }
    }
    if (const auto* control = ReferenceAt(snapshot, input.controlReference))
    {
        row.controlState = control->state;
        if (input.sourceControlCandidates.empty())
        {
            row.sourceControlCandidateCount = int(control->candidates.size());
            row.sourceControlCandidates.assign(control->candidates.begin(),
                control->candidates.begin() + qMin(EvidencePreviewLimit, row.sourceControlCandidateCount));
        }
    }
    if (!input.sourceControlCandidates.empty())
    {
        row.sourceControlCandidateCount = int(input.sourceControlCandidates.size());
        row.sourceControlCandidates.assign(input.sourceControlCandidates.begin(),
            input.sourceControlCandidates.begin() + qMin(EvidencePreviewLimit, row.sourceControlCandidateCount));
    }
    row.sourceControl = input.sourceControl;
    row.publisherCandidateCount = int(input.publisherCandidates.size());
    row.publisherCandidates.assign(input.publisherCandidates.begin(),
        input.publisherCandidates.begin() + qMin(EvidencePreviewLimit, row.publisherCandidateCount));
    row.state = input.state;
    row.reason = input.reason;
    row.candidateSearchComplete = input.candidateSearchComplete;
    row.confirmedRelations = input.state == SclVirtualState::Confirmed ? 1 : 0;
    row.candidateRelations = int(InputLinks(index, input.node).size()) - row.confirmedRelations;
    return row;
}

SclVirtualOutput Query::Output(const SclTaskIndex::Stream& stream, NodeId member, int ordinal)
{
    SclVirtualOutput row;
    row.key = {stream.control, member, NoNode, ordinal};
    row.publisher = Endpoint(stream.control);
    row.dataSet = stream.dataSet;
    row.service = stream.service;
    row.controlType = Attr(stream.control, "type");
    row.controlName = Attr(stream.control, "name");
    row.dataSetName = Attr(stream.dataSet, "name");
    row.identifier = Attr(stream.control, stream.service == SclVirtualService::Sv ? "smvID" : "appID");
    row.memberLine = doc.nodes[member].source.line;
    row.fc = Attr(member, "fc");
    const auto* ref = MemberReference(snapshot, member);
    if (ref)
    {
        row.memberState = ref->state;
        row.sourceReference = ref->declared;
        if (ref->state == LinkState::Resolved)
        {
            row.signal = Endpoint(ref->logicalNode);
            row.sourceReference = row.signal.path + '.' + Attr(member, "doName");
            if (!Attr(member, "daName").isEmpty()) row.sourceReference += '.' + Attr(member, "daName");
            row.mmsDomain = ref->mmsDomain;
            row.mmsItem = ref->mmsItem;
            row.component = ref->mmsComponent;
            row.arrayIndex = ref->arrayIndex;
            row.arrayDimension = ref->arrayDimension;
            const auto trace = snapshot.analysis.fcdaTraces.constFind(member);
            if (trace != snapshot.analysis.fcdaTraces.cend())
            {
                const auto type = DescribeType(*ref, *trace);
                row.shape = type.shape;
                row.sourceType = type.type;
                row.sourceMember = type.member;
                row.cdc = type.cdc;
                row.basicType = type.basicType;
            }
        }
    }
    row.description = DescribeSclMember(snapshot.analysis, member, task);
    row.endpointCount = int(stream.endpoints.size());
    row.endpoints.assign(stream.endpoints.begin(), stream.endpoints.begin() + qMin(EvidencePreviewLimit, row.endpointCount));
    const auto reception = OutputReception(stream, member, ref, false);
    row.confirmedInputs = reception.confirmed;
    row.candidateInputs = reception.candidate;
    row.receptionCoverageComplete = reception.complete;
    row.state = reception.state;
    return row;
}

void Query::Inputs()
{
    const auto visit = [&](const SclTaskIndex::Input& input) {
        Tick();
        if (MatchInput(input) && Accept()) result.inputs.push_back(Input(input));
    };
    if (result.request.key.input != NoNode)
    {
        const auto found = index.inputByNode.constFind(result.request.key.input);
        if (found != index.inputByNode.cend()) visit(index.inputs[*found]);
    }
    else if (result.request.key.control != NoNode && result.request.key.member != NoNode)
    {
        // Output-terminal forward trace. Several links may share the input;
        // the terminal list keeps one occurrence per ExtRef.
        std::set<int> inputs;
        for (const auto link : OutputLinks(index, result.request.key.control, result.request.key.member))
        {
            Tick();
            inputs.insert(index.memberLinks[link].input);
        }
        for (const auto input : inputs) visit(index.inputs[input]);
    }
    else
        for (const auto& input : index.inputs) visit(input);
}

void Query::Outputs()
{
    const auto visit = [&](const SclTaskIndex::Stream& stream) {
        Tick();
        if (result.request.service && *result.request.service != stream.service) return;
        const auto members = snapshot.browse.dataSetMembers.value(stream.dataSet);
        for (int i = 0; i < members.count; ++i)
        {
            Tick();
            const auto member = snapshot.browse.memberRows[members.first + i];
            if (MatchOutput(stream, member, i + 1, MemberReference(snapshot, member)) && Accept())
                result.outputs.push_back(Output(stream, member, i + 1));
        }
    };
    if (result.request.key.control != NoNode)
    {
        if (const auto* stream = index.FindStream(result.request.key.control)) visit(*stream);
    }
    else
        for (const auto* list : {&index.goose, &index.sv, &index.unsupportedStreams})
            for (const auto& stream : *list) visit(stream);
}

void Query::EmitLink(int linkIndex, bool devices)
{
    Tick();
    const auto& link = index.memberLinks[linkIndex];
    if (!MatchLink(link)) return;
    const auto& input = index.inputs[link.input];
    const auto& member = snapshot.analysis.references[link.memberReference];
    const auto* stream = index.FindStream(link.control);
    if (!stream) return;
    if (devices)
    {
        const auto sender = snapshot.browse.iedOwners[link.control];
        const auto receiver = snapshot.browse.iedOwners[input.node];
        if (sender == NoNode || receiver == NoNode) return;
        auto& group = deviceGroups[{sender, receiver, stream->service}];
        group.controls.insert(link.control);
        if (link.bound) { ++group.confirmed; group.confirmedInputs.insert(input.node); }
        else { ++group.candidate; group.candidateInputs.insert(input.node); }
        group.complete &= input.candidateSearchComplete;
    }
    else if (Accept())
    {
        SclVirtualRelation row;
        row.key = {link.control, member.source, input.node, member.memberOrdinal};
        row.input = Input(input);
        row.output = Output(*stream, member.source, member.memberOrdinal);
        row.state = link.state;
        row.reason = link.reason;
        row.containment = link.aggregate;
        result.relations.push_back(std::move(row));
    }
}

void Query::EmitUnresolved(const SclTaskIndex::Input& input, bool devices)
{
    if (OutputKeyActive(result.request.key) || result.request.signal || !MatchInput(input)) return;
    ++result.unresolvedInputs;
    if (!devices && Accept())
    {
        SclVirtualRelation row;
        row.key.input = input.node;
        row.input = Input(input);
        row.state = input.state;
        row.reason = input.reason;
        result.relations.push_back(std::move(row));
    }
}

void Query::Relations(bool devices)
{
    const auto visit = [&](const SclTaskIndex::Input& input) {
        Tick();
        const auto& links = InputLinks(index, input.node);
        if (links.empty()) EmitUnresolved(input, devices);
        else for (const auto link : links) EmitLink(link, devices);
    };
    const auto& key = result.request.key;
    if (key.input != NoNode)
    {
        const auto found = index.inputByNode.constFind(key.input);
        if (found != index.inputByNode.cend()) visit(index.inputs[*found]);
    }
    else if (key.control != NoNode && key.member != NoNode)
        for (const auto link : OutputLinks(index, key.control, key.member)) EmitLink(link, devices);
    else if (key.control != NoNode)
    {
        const auto found = index.linksByControl.constFind(key.control);
        if (found != index.linksByControl.cend())
            for (const auto link : *found) EmitLink(link, devices);
    }
    else
        for (const auto& input : index.inputs) visit(input);
}

void Query::EmitDevices()
{
    for (const auto& entry : deviceGroups)
    {
        checkpoint(task);
        if (!Accept()) continue;
        const auto& [sender, receiver, service] = entry.first;
        const auto& group = entry.second;
        result.devices.push_back({sender, receiver, service, int(group.controls.size()),
            int(group.confirmedInputs.size()), int(group.candidateInputs.size()), group.confirmed, group.candidate,
            group.complete && !result.workLimited && !result.coverageLimited});
    }
}

void Query::Evaluate(int rule, bool limited)
{
    auto& coverage = result.ruleCoverage.at(rule - 1);
    if (coverage.state != Coverage::NotImplemented)
        coverage.state = Coverage::Executed;
    ++(limited ? coverage.limited : coverage.evaluated);
}

void Query::EmitIssue(int rule, SclVirtualSeverity severity, SclVirtualState state,
    SclVirtualKey key, NodeId node, QList<NodeId> related, NodeId sender, NodeId receiver,
    SclVirtualService service, const QString& declaredService, const QString& detail,
    const char* baseRule, const QString& impact, const QString& suggestion)
{
    const auto& request = result.request;
    if ((request.key.input != NoNode && request.key.input != key.input)
        || (request.key.control != NoNode && request.key.control != key.control)
        || (request.key.member != NoNode && request.key.member != key.member)
        || (request.key.ordinal != 0 && request.key.ordinal != key.ordinal)
        || (request.severity && *request.severity != severity) || (request.state && *request.state != state)
        || (request.service && *request.service != service)
        || (request.declaredService && *request.declaredService != declaredService)
        || !ScopePair(sender, receiver)) return;
    const auto id = result.ruleCoverage.at(rule - 1).id;
    if (!request.text.isEmpty() && !Text(id) && !Text(QString::fromLatin1(baseRule)) && !Text(detail) && !Text(impact) && !Text(suggestion)
        && !Text(Attr(node, "intAddr")) && !Text(Attr(node, "doName"))
        && !Text(Attr(node, "name")) && !Text(SclTaskPath(doc, node, true))) return;
    if (!Accept()) return;
    related.removeAll(NoNode);
    result.issues.push_back({id, QString::fromLatin1(baseRule), detail, impact, suggestion, severity,
        state, key, node, std::move(related), Valid(doc, node) ? doc.nodes[node].source.line : 0});
}

void Query::Issues()
{
    using Severity = SclVirtualSeverity;
    using State = SclVirtualState;
    using Reason = SclVirtualReason;
    const auto pathImpact = QStringLiteral("文件内关联证据不足或存在冲突");
    const auto checkSource = QStringLiteral("核对接收声明及源 IED/AP/Server、对象和类型路径");
    const auto checkControl = QStringLiteral("核对发布控制块、数据集及系统配置工具中的订阅声明");

    Evaluate(10);
    if (snapshot.mms.profile != MmsProfile::Explicit2007B4)
        EmitIssue(10, Severity::Info, State::Unsupported, {}, 0, {}, NoNode, NoNode,
            SclVirtualService::Unknown, {}, QStringLiteral("当前文件未确认 2007/B/4 绑定档案"),
            Attr(0, "version").isEmpty() || Attr(0, "revision").isEmpty() || Attr(0, "release").isEmpty() ? "VER001" : "",
            QStringLiteral("版本相关的明确关联规则受限"), QStringLiteral("核对文件采用的 SCL 版本和适用规范"));

    std::map<std::pair<NodeId, QString>, NodeId> localAddresses;
    for (const auto& input : index.inputs)
    {
        Tick();
        const auto* data = ReferenceAt(snapshot, input.dataReference);
        const auto source = data && data->state == LinkState::Resolved ? data->logicalNode : NoNode;
        const auto service = InputService(input);
        const auto declared = Attr(input.node, "serviceType");
        const auto key = SclVirtualKey{input.sourceControl, NoNode, input.node, 0};
        QList<NodeId> related{source, input.sourceControl};
        const auto emitInput = [&](int rule, Severity severity, const QString& detail,
                                   const char* base, const QString& suggestion) {
            EmitIssue(rule, severity, input.state, key, input.node, related, source, input.node, service,
                declared, detail, base, pathImpact, suggestion);
        };
        const auto dataState = data ? data->state : LinkState::Blocked;
        Evaluate(1, dataState == LinkState::Blocked || dataState == LinkState::Unsupported
            || dataState == LinkState::External || dataState == LinkState::Partial || dataState == LinkState::Unbound);
        if (dataState != LinkState::Resolved)
        {
            if (dataState == LinkState::Unbound)
            {
                Evaluate(9);
                emitInput(9, Severity::Info, QStringLiteral("输入未绑定或作为预留声明"), "REF004", checkSource);
            }
            else
                emitInput(1, dataState == LinkState::Missing || dataState == LinkState::Ambiguous
                    ? Severity::Warning : Severity::Unknown, SclVirtualStateText(input.state), "REF004", checkSource);
        }
        else
        {
            Evaluate(4, !input.candidateSearchComplete);
            Evaluate(5, !input.candidateSearchComplete);
            Evaluate(8, true); // Receiving type is not proven by the supported SCL input declaration.
            switch (input.state)
            {
            case State::Confirmed: break;
            case State::Conflict:
                emitInput(4, input.reason == Reason::FcMismatch ? Severity::Warning : Severity::Error,
                    SclVirtualReasonText(input.reason), "REF004", checkControl);
                break;
            case State::Missing: case State::Partial: case State::External:
                emitInput(4, input.state == State::Missing ? Severity::Warning : Severity::Unknown,
                    SclVirtualStateText(input.state), "REF004", checkControl);
                break;
            case State::UniqueCandidate: case State::CoverageCandidate:
                emitInput(5, Severity::Info, SclVirtualReasonText(input.reason), "", checkControl);
                break;
            case State::Ambiguous:
                emitInput(5, Severity::Warning, SclVirtualReasonText(input.reason), "", checkControl);
                break;
            case State::Unlocated: case State::Unbound:
                Evaluate(9);
                emitInput(9, Severity::Info, QStringLiteral("本文件未见可关联的发布成员"), "", checkControl);
                break;
            case State::Unsupported: case State::Limited:
                Evaluate(10, true);
                emitInput(10, Severity::Unknown, SclVirtualReasonText(input.reason), "", checkControl);
                break;
            }
        }

        const auto address = Attr(input.node, "intAddr");
        if (!address.isEmpty())
        {
            Evaluate(7);
            const auto [found, inserted] = localAddresses.emplace(std::make_pair(LogicalNode(doc, input.node), address), input.node);
            if (!inserted)
                EmitIssue(7, Severity::Info, State::Ambiguous, key, input.node, {found->second}, source,
                    input.node, service, declared, QStringLiteral("同一接收 LN 内重复内部地址声明"), "",
                    QStringLiteral("输入出现项需分别核对"), QStringLiteral("核对接收端内部映射及重复声明的工程含义"));
        }
    }

    QSet<NodeId> checkedDataSets;
    for (const auto* list : {&index.goose, &index.sv, &index.unsupportedStreams})
        for (const auto& stream : *list)
        {
            Tick();
            const auto key = SclVirtualKey{stream.control};
            const auto emitStream = [&](int rule, Severity severity, State state, const QString& detail,
                                        const char* base, const QString& suggestion) {
                EmitIssue(rule, severity, state, key, stream.control, {stream.dataSet}, stream.control, NoNode,
                    stream.service, {}, detail, base, pathImpact, suggestion);
            };
            Evaluate(2, stream.dataSetReference < 0);
            if (stream.dataSet == NoNode)
                emitStream(2, Severity::Unknown, State::Unsupported, QStringLiteral("发布数据集未唯一解析"),
                    "REF001", QStringLiteral("核查控制所属 LN、datSet 声明和文件范围"));
            if (stream.service != SclVirtualService::Goose && stream.service != SclVirtualService::Sv)
            {
                Evaluate(10, true);
                emitStream(10, Severity::Unknown, State::Unsupported, QStringLiteral("GSE 控制类型未纳入 GOOSE/SV 关联范围"),
                    "", QStringLiteral("核对原始 type 字段及适用版本"));
            }
            else
            {
                Evaluate(6, index.declarationsLimited);
                if (stream.endpoints.empty())
                    emitStream(6, index.declarationsLimited ? Severity::Unknown : Severity::Info,
                        index.declarationsLimited ? State::Limited : State::Unlocated,
                        QStringLiteral("当前文件未见此发布流的网络端点映射"), "",
                        QStringLiteral("核查 Communication、点对点或组网范围及冗余配置"));
                Evaluate(9, index.relationsLimited || !stream.membersComplete);
                if (!index.relationsLimited && stream.membersComplete && !index.linksByControl.contains(stream.control))
                    emitStream(9, Severity::Info, State::Unlocated, QStringLiteral("本文件未见此发布流的接收关联"),
                        "", QStringLiteral("核查当前文件范围及实际工程订阅表"));
            }
            // A shared data set has one root issue per query. Select a control
            // that belongs to the requested view before claiming its data set.
            const auto& request = result.request;
            if ((request.key.control != NoNode && request.key.control != stream.control)
                || (request.service && *request.service != stream.service)
                || stream.dataSet == NoNode || checkedDataSets.contains(stream.dataSet)) continue;
            checkedDataSets.insert(stream.dataSet);
            const auto members = snapshot.browse.dataSetMembers.value(stream.dataSet);
            using MemberKey = std::tuple<NodeId, QString, QString, QString, int, int, bool>;
            std::map<MemberKey, NodeId> seen;
            for (int ordinal = 0; ordinal < members.count; ++ordinal)
            {
                Tick();
                const auto member = snapshot.browse.memberRows[members.first + ordinal];
                const auto ref = MemberReference(snapshot, member);
                const auto memberKey = SclVirtualKey{stream.control, member, NoNode, ordinal + 1};
                Evaluate(3, !ref || ref->state == LinkState::Blocked || ref->state == LinkState::Unsupported);
                if (!ref || ref->state != LinkState::Resolved)
                {
                    EmitIssue(3, ref && ref->state == LinkState::Missing ? Severity::Warning : Severity::Unknown,
                        ref && ref->state == LinkState::Missing ? State::Missing : State::Unsupported,
                        memberKey, member, {stream.control, stream.dataSet}, stream.control, NoNode, stream.service, {},
                        QStringLiteral("发送成员未唯一解析"), "REF002", pathImpact,
                        QStringLiteral("核对成员 LD/LN、DO/DA、FC、数组及类型路径"));
                    continue;
                }
                Evaluate(7);
                const auto [original, inserted] = seen.emplace(MemberKey{ref->logicalNode, ref->doPath, ref->daPath,
                    ref->functionalConstraint, ref->arrayDimension, ref->arrayIndex, ref->wholeArray}, member);
                if (!inserted)
                    EmitIssue(7, Severity::Info, State::Ambiguous, memberKey, member, {original->second, stream.dataSet},
                        ref->logicalNode, NoNode, stream.service, {}, QStringLiteral("数据集重复成员出现项"), "",
                        QStringLiteral("成员位置需独立核对"), QStringLiteral("按原 FCDA 顺序核查重复成员的工程用途"));
            }
        }
}

SclVirtualPage Query::Run()
{
    checkpoint(task);
    if (result.request.kind == SclVirtualPageKind::Issues)
        for (int i = 1; i <= 11; ++i)
            result.ruleCoverage.push_back({QStringLiteral("VC%1").arg(i, 3, 10, QLatin1Char('0')),
                i == 8 || i == 11 ? Coverage::NotImplemented : Coverage::NotApplicable});
    try
    {
        for (const auto& access : snapshot.mms.servers)
        {
            Tick();
            const auto server = access.model.target();
            if (server != NoNode && !aliases[server].contains(access.accessPoint))
                aliases[server].append(access.accessPoint);
        }
        for (const auto& scope : {result.request.focus, result.request.sender, result.request.receiver})
        {
            if (scope.accessPoint != NoNode && snapshot.mms.resourceLimited)
                result.coverageLimited = true;
            if (!ValidateScope(scope))
            {
                result.validScope = false;
                return std::move(result);
            }
        }
        switch (result.request.kind)
        {
        case SclVirtualPageKind::Inputs: Inputs(); break;
        case SclVirtualPageKind::Outputs: Outputs(); break;
        case SclVirtualPageKind::Relations: Relations(false); break;
        case SclVirtualPageKind::Devices: Relations(true); break;
        case SclVirtualPageKind::Issues: Issues(); break;
        }
    }
    catch (const BudgetEnd&)
    {
        result.workLimited = true;
    }
    if (result.request.kind == SclVirtualPageKind::Devices) EmitDevices();
    if (result.workLimited || result.coverageLimited)
        for (auto& coverage : result.ruleCoverage)
        {
            if (coverage.state == Coverage::NotApplicable) coverage.state = Coverage::Blocked;
            if (coverage.state != Coverage::NotImplemented) ++coverage.limited;
        }
    if (result.request.offset < result.totalMatches
        && result.totalMatches - result.request.offset > result.request.pageSize)
        result.nextOffset = result.request.offset + result.request.pageSize;
    checkpoint(task);
    return std::move(result);
}
} // namespace

SclVirtualSummary SummarizeSclVirtualCircuits(const SclSnapshot& snapshot, TaskControl* task)
{
    checkpoint(task);
    const auto& index = snapshot.tasks;
    SclVirtualSummary summary;
    summary.ieds = int(snapshot.browse.ieds.size());
    summary.declaredInputs = index.declaredInputs;
    summary.indexedInputs = int(index.inputs.size());
    summary.gooseStreams = int(index.goose.size());
    summary.svStreams = int(index.sv.size());
    summary.unsupportedStreams = int(index.unsupportedStreams.size());
    summary.declarationsComplete = !index.declarationsLimited;
    summary.relationsComplete = !index.relationsLimited;
    for (const auto* list : {&index.goose, &index.sv, &index.unsupportedStreams})
        for (const auto& stream : *list)
        {
            checkpoint(task);
            auto& count = list == &index.unsupportedStreams ? summary.unsupportedOutputOccurrences : summary.outputOccurrences;
            count += snapshot.browse.dataSetMembers.value(stream.dataSet).count;
        }
    for (const auto& input : index.inputs)
    {
        checkpoint(task);
        if (input.state == SclVirtualState::Confirmed) ++summary.confirmedInputs;
        else if (!InputLinks(index, input.node).empty()) ++summary.candidateInputs;
        else ++summary.otherInputs;
    }
    for (const auto& link : index.memberLinks)
    {
        checkpoint(task);
        link.bound ? ++summary.confirmedRelations : ++summary.candidateRelations;
    }
    return summary;
}

std::optional<SclVirtualSignalKey> SclVirtualSignalForMember(const SclSnapshot& snapshot,Scl::NodeId member)
{
    const auto* ref=MemberReference(snapshot,member);
    if(!ref || ref->state!=LinkState::Resolved || ref->logicalNode==NoNode) return std::nullopt;
    return SclVirtualSignalKey{ref->logicalNode,ref->doPath,ref->daPath,ref->functionalConstraint,ref->arrayDimension,ref->arrayIndex,ref->wholeArray};
}

SclVirtualPage QuerySclVirtualCircuits(const SclSnapshot& snapshot, SclVirtualRequest request, TaskControl* task)
{
    checkpoint(task);
    if (!snapshot.analysis.document)
    {
        SclVirtualPage result;
        result.request = std::move(request);
        result.validScope = false;
        return result;
    }
    return Query(snapshot, std::move(request), task).Run();
}
}
