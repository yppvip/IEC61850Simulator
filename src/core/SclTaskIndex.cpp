#include "SclTaskIndex.hpp"
#include "SclBrowseIndex.hpp"

#include <algorithm>
#include <tuple>
#include <QSet>

namespace iec61850sim
{
using namespace Scl;

SclVirtualService SclPublicationService(const Document& doc, NodeId control)
{
    if (control < 0 || control >= int(doc.nodes.size()) || !doc.nodes[control].isScl())
        return SclVirtualService::Unknown;
    if (doc.nodes[control].name == "SampledValueControl")
        return SclVirtualService::Sv;
    if (doc.nodes[control].name == "GSEControl")
    {
        const auto type = doc.attribute(control, QStringLiteral("type"));
        if (type == "GOOSE") return SclVirtualService::Goose;
        if (type.isEmpty()) return SclVirtualService::Unknown;
    }
    return SclVirtualService::Other;
}

SclVirtualService SclDeclaredService(const QString& serviceType)
{
    if (serviceType == "GOOSE") return SclVirtualService::Goose;
    if (serviceType == "SMV") return SclVirtualService::Sv;
    return serviceType.isEmpty() ? SclVirtualService::Unknown : SclVirtualService::Other;
}

QString SclVirtualStateText(SclVirtualState state)
{
    switch (state) {
    case SclVirtualState::Confirmed: return QStringLiteral("明确关联");
    case SclVirtualState::UniqueCandidate: return QStringLiteral("唯一候选 · 绑定未确认");
    case SclVirtualState::CoverageCandidate: return QStringLiteral("覆盖候选 · 绑定未确认");
    case SclVirtualState::Ambiguous: return QStringLiteral("多候选 / 歧义");
    case SclVirtualState::Conflict: return QStringLiteral("声明冲突");
    case SclVirtualState::Unbound: return QStringLiteral("未绑定");
    case SclVirtualState::Partial: return QStringLiteral("部分声明");
    case SclVirtualState::External: return QStringLiteral("工程外来源");
    case SclVirtualState::Missing: return QStringLiteral("引用缺失");
    case SclVirtualState::Unlocated: return QStringLiteral("发布流未定位");
    case SclVirtualState::Unsupported: return QStringLiteral("未覆盖 · 绑定未确认");
    case SclVirtualState::Limited: return QStringLiteral("资源受限 · 绑定未确认");
    }
    return {};
}

QString SclVirtualReasonText(SclVirtualReason reason)
{
    switch (reason) {
    case SclVirtualReason::None: return {};
    case SclVirtualReason::Explicit: return QStringLiteral("源控制块、服务、FC 和唯一成员均有文件依据");
    case SclVirtualReason::MissingService: return QStringLiteral("未声明服务类型");
    case SclVirtualReason::MissingControl: return QStringLiteral("未声明源控制块");
    case SclVirtualReason::UnconfirmedVersion: return QStringLiteral("源控制绑定适用版本未确认");
    case SclVirtualReason::UnknownSourceFc: return QStringLiteral("源声明 FC 未确认");
    case SclVirtualReason::Containment: return QStringLiteral("同 FC 对象或组件覆盖");
    case SclVirtualReason::MultipleControls: return QStringLiteral("多个控制块候选");
    case SclVirtualReason::MultipleMembers: return QStringLiteral("多个成员出现项候选");
    case SclVirtualReason::SourceReference: return QStringLiteral("源数据引用未唯一解析");
    case SclVirtualReason::ControlReference: return QStringLiteral("源控制引用未唯一解析");
    case SclVirtualReason::ServerMismatch: return QStringLiteral("源数据与控制块不属于同一有效 Server");
    case SclVirtualReason::FcMismatch: return QStringLiteral("原始 FC 声明与解析的源属性 FC 冲突");
    case SclVirtualReason::UnsupportedService: return QStringLiteral("服务或发布控制类型未覆盖 / 冲突");
    case SclVirtualReason::UnsupportedAccess: return QStringLiteral("FC、数组或成员覆盖证据不足");
    case SclVirtualReason::MissingDataSet: return QStringLiteral("发布数据集或其成员未完整解析");
    case SclVirtualReason::NoMatchingMember: return QStringLiteral("未找到相容的发布成员");
    case SclVirtualReason::Budget: return QStringLiteral("候选搜索达到资源上限");
    }
    return {};
}

const SclTaskIndex::Stream* SclTaskIndex::FindStream(NodeId control) const
{
    for (const auto* list : {&goose, &sv, &unsupportedStreams})
    {
        const auto found = std::lower_bound(list->begin(), list->end(), control,
            [](const Stream& stream, NodeId id) { return stream.control < id; });
        if (found != list->end() && found->control == control)
            return &*found;
    }
    return nullptr;
}

namespace {
NodeId Resolved(const Reference& ref)
{
    return ref.state == LinkState::Resolved && ref.candidates.size() == 1 ? ref.candidates.front() : NoNode;
}

NodeId ServerOf(const Document& doc, NodeId node)
{
    for (; node != NoNode; node = doc.nodes[node].parent)
        if (doc.nodes[node].isScl() && doc.nodes[node].name == "Server")
            return node;
    return NoNode;
}

SclVirtualState ReferenceState(LinkState state)
{
    switch (state) {
    case LinkState::Resolved: return SclVirtualState::Unlocated;
    case LinkState::Missing: return SclVirtualState::Missing;
    case LinkState::Ambiguous: return SclVirtualState::Ambiguous;
    case LinkState::Unbound: return SclVirtualState::Unbound;
    case LinkState::External: return SclVirtualState::External;
    case LinkState::Partial: return SclVirtualState::Partial;
    case LinkState::Unsupported: case LinkState::Blocked: return SclVirtualState::Unsupported;
    }
    return SclVirtualState::Unsupported;
}

bool SupportsBinding(const Document& doc)
{
    return doc.attribute(0, QStringLiteral("version")) == "2007"
        && doc.attribute(0, QStringLiteral("revision")) == "B"
        && doc.attribute(0, QStringLiteral("release")) == "4";
}

bool PathContains(const QString& container, const QString& path)
{
    return container.isEmpty() || path == container || path.startsWith(container + '.');
}

enum class MemberMatch { None, Exact, Containment, Unsupported };

MemberMatch CompareMember(const Reference& source, const Reference& member, const QString& declaredFc)
{
    if (source.logicalNode != member.logicalNode)
        return MemberMatch::None;
    const bool sameDo = source.doPath == member.doPath;
    const bool exact = sameDo && source.daPath == member.daPath;
    if (!exact)
    {
        const bool containment = sameDo
            ? PathContains(source.daPath, member.daPath) || PathContains(member.daPath, source.daPath)
            : (source.daPath.isEmpty() && PathContains(source.doPath, member.doPath))
                || (member.daPath.isEmpty() && PathContains(member.doPath, source.doPath));
        if (!containment)
            return MemberMatch::None;
    }
    if ((!source.functionalConstraint.isEmpty() && source.functionalConstraint != member.functionalConstraint)
        || (!declaredFc.isEmpty() && declaredFc != member.functionalConstraint))
        return MemberMatch::None;
    if (source.wholeArray || member.wholeArray)
        return MemberMatch::Unsupported;
    if (source.arrayDimension != member.arrayDimension)
        return MemberMatch::Unsupported;
    if (source.arrayIndex != member.arrayIndex)
        return MemberMatch::None;
    if (member.functionalConstraint.isEmpty() || (!exact && source.functionalConstraint.isEmpty()))
        return MemberMatch::Unsupported;
    return exact ? MemberMatch::Exact : MemberMatch::Containment;
}

void SetInputState(SclTaskIndex::Input& input, SclVirtualState state, SclVirtualReason reason,
                   bool complete = true)
{
    input.state = state;
    input.reason = reason;
    input.candidateSearchComplete = complete;
}
}

SclTaskIndex SclTaskIndex::Build(const Scl::ReferenceAnalysis& analysis, const SclBrowseIndex& browse,
                                 Scl::TaskControl* task)
{
    using namespace Scl;
    SclTaskIndex index;
    index.catalog = SignalCatalog::Build(analysis, task);
    const auto& doc = *analysis.document;
    index.signalDescriptionNodes.reserve(index.catalog.instances.size());
    std::vector<NodeId> templateTitles(index.catalog.definitions.size(), NoNode);
    std::vector<bool> templateTitlesKnown(index.catalog.definitions.size());
    std::vector<QString> rootNames;
    rootNames.reserve(index.catalog.definitions.size());
    for (const auto& definition : index.catalog.definitions)
        rootNames.push_back(definition.path.section('.', 0, 0));
    NodeId previousLn = NoNode;
    QSet<QString> instanceNames;
    for (int row = 0; row < int(index.catalog.instances.size()); ++row)
    {
        checkpoint(task);
        const auto& instance = index.catalog.instances[row];
        index.signalsByIed[browse.iedOwners[instance.logicalNode]].push_back(row);
        if (instance.logicalNode != previousLn)
        {
            previousLn = instance.logicalNode;
            instanceNames.clear();
            for (auto child = doc.nodes[previousLn].firstChild; child != NoNode; child = doc.nodes[child].nextSibling)
            {
                checkpoint(task);
                if (doc.nodes[child].isScl() && doc.nodes[child].name == "DOI")
                    instanceNames.insert(doc.attribute(child, QStringLiteral("name")));
            }
        }
        const bool hasInstance = instanceNames.contains(rootNames[instance.definition]);
        if (!hasInstance && templateTitlesKnown[instance.definition])
        {
            index.signalDescriptionNodes.push_back(templateTitles[instance.definition]);
            continue;
        }
        const auto description = DescribeSclSignal(analysis, instance.logicalNode,
            index.catalog.definitions[instance.definition].path, task);
        const auto* title = description.ObjectTitle();
        const auto node = title ? title->node : NoNode;
        index.signalDescriptionNodes.push_back(node);
        if (!hasInstance)
        {
            templateTitles[instance.definition] = node;
            templateTitlesKnown[instance.definition] = true;
        }
    }
    int declarations = 0;
    bool baseLimited = false;
    QHash<NodeId, NodeId> controlDataSets;
    QHash<NodeId, int> controlReferences;
    QHash<NodeId, int> resolvedMembers;
    QHash<NodeId, std::vector<NodeId>> endpoints;
    QHash<NodeId, Input> inputs;
    std::map<std::pair<NodeId, QString>, std::vector<Usage>> membersByRoot;
    const auto attribute = [&](NodeId id, const char* key) {
        return doc.attribute(id, QString::fromLatin1(key));
    };
    const auto takeDeclaration = [&] {
        if (declarations >= RelationLimit)
        {
            baseLimited = true;
            return false;
        }
        ++declarations;
        return true;
    };
    for (int i = 0; i < int(analysis.references.size()); ++i)
    {
        checkpoint(task);
        const auto& ref = analysis.references[i];
        const auto target = Resolved(ref);
        switch (ref.kind)
        {
        case LinkKind::ControlDataSet:
            if (takeDeclaration())
            {
                controlReferences.insert(ref.source, i);
                if (target != NoNode)
                {
                    controlDataSets.insert(ref.source, target);
                    index.controlsByDataSet[target].push_back(ref.source);
                }
            }
            break;
        case LinkKind::NetworkControl:
            if (target != NoNode && takeDeclaration())
                endpoints[target].push_back(ref.source);
            break;
        case LinkKind::Fcda:
            if (target != NoNode && ref.logicalNode != NoNode && takeDeclaration())
            {
                const Usage use{i, doc.nodes[ref.source].parent};
                ++resolvedMembers[use.dataSet];
                index.usages[{ref.logicalNode, attribute(ref.source, "doName")}].push_back(use);
                membersByRoot[{ref.logicalNode, ref.doPath.section('.', 0, 0)}].push_back(use);
            }
            break;
        case LinkKind::ExtRefData:
            ++index.declaredInputs;
            if (inputs.size() < RelationLimit)
            {
                auto& input = inputs[ref.source];
                input.node = ref.source;
                input.dataReference = i;
            }
            else
                index.declarationsLimited = true;
            break;
        case LinkKind::ExtRefControl:
        {
            auto found = inputs.find(ref.source);
            if (found != inputs.end())
                found->controlReference = i;
            break;
        }
        default:
            break;
        }
    }

    using ControlKey = std::tuple<NodeId, QString, QString, QString, QString, QString>;
    std::map<ControlKey, std::vector<NodeId>> controls;
    const auto addControl = [&](NodeId control) {
        checkpoint(task);
        const auto ln = doc.nodes[control].parent;
        if (ln == NoNode)
            return;
        const auto ld = doc.nodes[ln].parent;
        if (browse.iedOwners[control] == NoNode || ld == NoNode || doc.nodes[ld].name != "LDevice")
            return;
        const bool ln0 = doc.nodes[ln].name == "LN0";
        controls[{browse.iedOwners[control], attribute(ld, "inst"), ln0 ? QString() : attribute(ln, "prefix"),
                  ln0 ? QStringLiteral("LLN0") : attribute(ln, "lnClass"), ln0 ? QString() : attribute(ln, "inst"),
                  attribute(control, "name")}]
            .push_back(control);
    };
    for (const auto& report : analysis.reports)
        addControl(report.source);

    QHash<NodeId, std::vector<NodeId>> incompleteByServer;
    int streamCount = 0;
    for (auto id : browse.categories[size_t(SclCategory::Communication)])
    {
        checkpoint(task);
        const auto& name = doc.nodes[id].name;
        if (browse.iedOwners[id] == NoNode || (name != "GSEControl" && name != "SampledValueControl"))
            continue;
        const auto ln = doc.nodes[id].parent;
        if (ln == NoNode || (doc.nodes[ln].name != "LN" && doc.nodes[ln].name != "LN0")
            || doc.nodes[ln].parent == NoNode || doc.nodes[doc.nodes[ln].parent].name != "LDevice")
            continue;
        if (streamCount >= RelationLimit)
        {
            index.declarationsLimited = true;
            break;
        }
        ++streamCount;
        addControl(id);
        const auto service = SclPublicationService(doc, id);
        const auto dataSet = controlDataSets.value(id, NoNode);
        auto stream = Stream{id, dataSet, endpoints.take(id), {}, controlReferences.value(id, -1), service,
            dataSet != NoNode && resolvedMembers.value(dataSet) == browse.dataSetMembers.value(dataSet).count};
        std::sort(stream.endpoints.begin(), stream.endpoints.end());
        if (!stream.membersComplete || service == SclVirtualService::Unknown)
            incompleteByServer[ServerOf(doc, id)].push_back(id);
        auto& list = service == SclVirtualService::Goose ? index.goose
            : service == SclVirtualService::Sv ? index.sv : index.unsupportedStreams;
        list.push_back(std::move(stream));
    }
    index.declarationsLimited |= baseLimited;
    baseLimited |= index.declarationsLimited;
    index.relationsLimited = baseLimited;

    index.inputs.reserve(inputs.size());
    for (auto it = inputs.begin(); it != inputs.end(); ++it)
    {
        checkpoint(task);
        index.inputs.push_back(std::move(it.value()));
    }
    std::sort(index.inputs.begin(), index.inputs.end(), [](const auto& a, const auto& b) { return a.node < b.node; });

    const bool supportedVersion = SupportsBinding(doc);
    int comparisons = 0;
    const auto takeComparison = [&] {
        checkpoint(task);
        if (comparisons >= RelationLimit)
        {
            index.relationsLimited = true;
            return false;
        }
        ++comparisons;
        return true;
    };
    QHash<NodeId, std::vector<NodeId>> receivers;
    for (int i = 0; i < int(index.inputs.size()); ++i)
    {
        checkpoint(task);
        auto& input = index.inputs[i];
        index.inputByNode.insert(input.node, i);
        const auto& data = analysis.references[input.dataReference];
        if (Resolved(data) == NoNode || data.logicalNode == NoNode)
        {
            SetInputState(input, ReferenceState(data.state), SclVirtualReason::SourceReference, false);
            continue;
        }
        index.inputsBySignal[{data.logicalNode, attribute(input.node, "doName")}].push_back(i);
        const auto server = ServerOf(doc, data.logicalNode);
        const auto service = SclDeclaredService(attribute(input.node, "serviceType"));
        if (server == NoNode || service == SclVirtualService::Other)
        {
            SetInputState(input, SclVirtualState::Unsupported, SclVirtualReason::UnsupportedService, false);
            continue;
        }
        if (!attribute(input.node, "ix").isNull())
        {
            SetInputState(input, SclVirtualState::Unsupported, SclVirtualReason::UnsupportedAccess, false);
            continue;
        }
        const auto sourceLd = attribute(input.node, "srcLDInst");
        const auto sourcePrefix = attribute(input.node, "srcPrefix");
        const auto sourceClass = attribute(input.node, "srcLNClass");
        const auto sourceInst = attribute(input.node, "srcLNInst");
        const auto sourceName = attribute(input.node, "srcCBName");
        const bool hasControl = !sourceLd.isEmpty() || !sourcePrefix.isEmpty()
            || !sourceClass.isEmpty() || !sourceInst.isEmpty() || !sourceName.isEmpty();
        const auto declaredFc = attribute(input.node, "fc");
        if (!declaredFc.isEmpty() && !data.functionalConstraint.isEmpty()
            && declaredFc != data.functionalConstraint)
        {
            SetInputState(input, SclVirtualState::Conflict, SclVirtualReason::FcMismatch);
            continue;
        }
        if (baseLimited || comparisons >= RelationLimit)
        {
            SetInputState(input, SclVirtualState::Limited, SclVirtualReason::Budget, false);
            index.relationsLimited = true;
            continue;
        }

        QSet<NodeId> permittedControls;
        bool limited = false;
        bool unsupportedService = false;
        bool unsupportedAccess = false;
        bool incompleteMembers = false;
        if (hasControl)
        {
            if (sourceLd.isEmpty() || sourceClass.isEmpty() || sourceName.isEmpty())
            {
                SetInputState(input, SclVirtualState::Partial, SclVirtualReason::ControlReference, false);
                continue;
            }
            const auto named = controls.find({browse.iedOwners[data.logicalNode], sourceLd,
                sourcePrefix, sourceClass, sourceInst, sourceName});
            if (service == SclVirtualService::Unknown)
            {
                // Older exports can declare the source control without giving its
                // service. Restrict by the resolved source Server, retaining every
                // compatible control rather than selecting a name match.
                if (named != controls.end())
                {
                    for (const auto control : named->second)
                    {
                        if (!takeComparison()) { limited = true; break; }
                        if (ServerOf(doc, control) == server)
                            input.sourceControlCandidates.push_back(control);
                    }
                }
                if (limited)
                {
                    SetInputState(input, SclVirtualState::Limited, SclVirtualReason::Budget, false);
                    continue;
                }
                if (input.sourceControlCandidates.empty())
                {
                    SetInputState(input, named == controls.end() ? SclVirtualState::Missing : SclVirtualState::Conflict,
                        named == controls.end() ? SclVirtualReason::ControlReference : SclVirtualReason::ServerMismatch);
                    continue;
                }
                input.ambiguousControl = input.sourceControlCandidates.size() > 1;
                if (!input.ambiguousControl)
                {
                    input.sourceControl = input.sourceControlCandidates.front();
                    input.inferred = true;
                }
            }
            else
            {
                const auto* controlRef = input.controlReference < 0 ? nullptr
                    : &analysis.references[input.controlReference];
                const auto control = controlRef ? Resolved(*controlRef) : NoNode;
                if (control == NoNode)
                {
                    const auto state = controlRef ? controlRef->state : LinkState::Partial;
                    input.ambiguousControl = state == LinkState::Ambiguous;
                    // The original reference already owns any non-unique LN or
                    // control nodes. Do not treat those as resolved publishers.
                    bool wrongService = false;
                    if (state == LinkState::Missing && named != controls.end())
                        for (const auto candidate : named->second)
                        {
                            if (!takeComparison()) { limited = true; break; }
                            if (ServerOf(doc, candidate) == server
                                && SclPublicationService(doc, candidate) != service)
                                wrongService = true;
                        }
                    SetInputState(input, limited ? SclVirtualState::Limited
                            : wrongService ? SclVirtualState::Conflict : ReferenceState(state),
                        limited ? SclVirtualReason::Budget : wrongService ? SclVirtualReason::UnsupportedService
                            : SclVirtualReason::ControlReference, !limited && state == LinkState::Missing);
                    continue;
                }
                input.sourceControl = control;
                input.sourceControlCandidates.push_back(control);
                if (ServerOf(doc, control) != server)
                {
                    SetInputState(input, SclVirtualState::Conflict, SclVirtualReason::ServerMismatch);
                    continue;
                }
            }
            for (const auto control : input.sourceControlCandidates)
            {
                checkpoint(task);
                const auto* stream = index.FindStream(control);
                if (!stream || stream->service == SclVirtualService::Unknown
                    || stream->service == SclVirtualService::Other
                    || (service != SclVirtualService::Unknown && stream->service != service))
                {
                    unsupportedService = true;
                    continue;
                }
                permittedControls.insert(control);
                incompleteMembers |= !stream->membersComplete;
            }
            if (permittedControls.isEmpty())
            {
                const bool conflict = service != SclVirtualService::Unknown && input.sourceControl != NoNode
                    && SclPublicationService(doc, input.sourceControl) != SclVirtualService::Unknown;
                SetInputState(input, conflict ? SclVirtualState::Conflict : SclVirtualState::Unsupported,
                    SclVirtualReason::UnsupportedService, conflict);
                continue;
            }
        }
        else
        {
            const auto incomplete = incompleteByServer.constFind(server);
            if (incomplete != incompleteByServer.cend())
                for (const auto control : *incomplete)
                {
                    if (!takeComparison()) { limited = true; break; }
                    const auto* stream = index.FindStream(control);
                    if (stream && (stream->service == service || service == SclVirtualService::Unknown
                        || stream->service == SclVirtualService::Unknown))
                    {
                        incompleteMembers |= !stream->membersComplete;
                        unsupportedService |= stream->service == SclVirtualService::Unknown;
                    }
                }
        }

        const int first = int(index.memberLinks.size());
        const auto uses = membersByRoot.find({data.logicalNode, data.doPath.section('.', 0, 0)});
        QSet<NodeId> publishersSeen;
        if (!limited && uses != membersByRoot.end())
            for (const auto& use : uses->second)
            {
                if (!takeComparison()) { limited = true; break; }
                const auto& member = analysis.references[use.reference];
                const auto match = CompareMember(data, member, declaredFc);
                if (match == MemberMatch::None)
                    continue;
                const auto publishers = index.controlsByDataSet.constFind(use.dataSet);
                if (publishers == index.controlsByDataSet.cend())
                    continue;
                for (const auto control : *publishers)
                {
                    if (!takeComparison() || index.memberLinks.size() >= RelationLimit)
                    {
                        limited = true;
                        break;
                    }
                    if (hasControl && !permittedControls.contains(control))
                        continue;
                    const auto* stream = index.FindStream(control);
                    if (!stream) // Reports and other non-virtual publication declarations.
                        continue;
                    if (stream->service != SclVirtualService::Goose && stream->service != SclVirtualService::Sv)
                    {
                        if (service == SclVirtualService::Unknown || stream->service == SclVirtualService::Unknown)
                            unsupportedService = true;
                        continue;
                    }
                    if (service != SclVirtualService::Unknown && service != stream->service)
                        continue;
                    if (match == MemberMatch::Unsupported)
                    {
                        unsupportedAccess = true;
                        continue;
                    }
                    const int link = int(index.memberLinks.size());
                    index.memberLinks.push_back({control, use.reference, i, false, match == MemberMatch::Containment});
                    index.linksByControl[control].push_back(link);
                    index.linksByInput[input.node].push_back(link);
                    index.linksByOutput[{control, member.source}].push_back(link);
                    index.linksBySender[browse.iedOwners[control]].push_back(link);
                    index.linksByReceiver[browse.iedOwners[input.node]].push_back(link);
                    if (!publishersSeen.contains(control))
                    {
                        publishersSeen.insert(control);
                        input.publisherCandidates.push_back(control);
                    }
                }
                if (limited)
                    break;
            }

        const int count = int(index.memberLinks.size()) - first;
        std::sort(input.publisherCandidates.begin(), input.publisherCandidates.end());
        if (limited)
        {
            index.relationsLimited = true;
            SetInputState(input, SclVirtualState::Limited, SclVirtualReason::Budget, false);
        }
        else if (incompleteMembers || unsupportedService || unsupportedAccess)
            SetInputState(input, SclVirtualState::Unsupported,
                incompleteMembers ? SclVirtualReason::MissingDataSet : unsupportedService ? SclVirtualReason::UnsupportedService
                    : SclVirtualReason::UnsupportedAccess, false);
        else if (input.ambiguousControl || input.publisherCandidates.size() > 1)
            SetInputState(input, SclVirtualState::Ambiguous, SclVirtualReason::MultipleControls);
        else if (count > 1)
            SetInputState(input, SclVirtualState::Ambiguous, SclVirtualReason::MultipleMembers);
        else if (count == 0)
            SetInputState(input, hasControl ? SclVirtualState::Conflict : SclVirtualState::Unlocated,
                SclVirtualReason::NoMatchingMember);
        else
        {
            auto& link = index.memberLinks[first];
            if (link.aggregate)
                SetInputState(input, SclVirtualState::CoverageCandidate, SclVirtualReason::Containment);
            else if (!hasControl)
                SetInputState(input, SclVirtualState::UniqueCandidate, SclVirtualReason::MissingControl);
            else if (service == SclVirtualService::Unknown)
                SetInputState(input, SclVirtualState::UniqueCandidate, SclVirtualReason::MissingService);
            else if (data.functionalConstraint.isEmpty())
                SetInputState(input, SclVirtualState::UniqueCandidate, SclVirtualReason::UnknownSourceFc);
            else if (!supportedVersion)
                SetInputState(input, SclVirtualState::UniqueCandidate, SclVirtualReason::UnconfirmedVersion);
            else
            {
                SetInputState(input, SclVirtualState::Confirmed, SclVirtualReason::Explicit);
                input.matchedStream = link.control;
                link.bound = true;
                receivers[link.control].push_back(input.node);
            }
        }
        for (int link = first; link < int(index.memberLinks.size()); ++link)
        {
            checkpoint(task);
            index.memberLinks[link].state = input.state;
            index.memberLinks[link].reason = input.reason;
        }
    }
    for (auto* list : {&index.goose, &index.sv})
        for (auto& stream : *list)
            stream.receivers = receivers.take(stream.control);
    return index;
}
}
