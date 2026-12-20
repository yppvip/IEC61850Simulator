#include "SclVirtualCircuitPresentation.hpp"
#include "CsvRecord.hpp"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>
#include <algorithm>
#include <map>
#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace iec61850sim {
using namespace Scl;
namespace {
QString Number(int value) { return value < 0 ? QString{} : QString::number(value); }
QString YesNo(bool value) { return value ? QStringLiteral("覆盖完整") : QStringLiteral("覆盖受限"); }
QString Description(const SclDescription& description)
{
    const auto* title = description.ObjectTitle();
    return title ? title->value : QString{};
}
QString DescriptionSource(const SclDescription& description)
{
    const auto* title = description.ObjectTitle();
    return title ? SclDescriptionLabel(title->source) : QString{};
}
QString EndpointPath(const SclSnapshot& snapshot, const SclVirtualEndpoint& endpoint)
{
    return SclVirtualNodePath(snapshot, endpoint.logicalNode);
}
QString ScopeId(const SclSnapshot& snapshot, NodeId id)
{
    if (id < 0 || id >= int(snapshot.analysis.document->nodes.size())) return {};
    QStringList path;
    const auto& doc=*snapshot.analysis.document;
    for(auto node=id;node!=NoNode;node=doc.nodes[node].parent) {
        const auto& item=doc.nodes[node];
        path.prepend(item.namespaceUri+':'+item.name+'['+QString::number(snapshot.browse.branches[node].row)+']');
    }
    return path.join('/');
}
QString CoverageJson(const SclVirtualPage& page)
{
    QJsonObject rules;
    for (const auto& rule : page.ruleCoverage)
        rules.insert(rule.id, QJsonObject{{"state", int(rule.state)}, {"evaluated", rule.evaluated}, {"limited", rule.limited}});
    return QString::fromUtf8(QJsonDocument(rules).toJson(QJsonDocument::Compact));
}
QString RequestJson(const SclSnapshot& snapshot, const SclVirtualRequest& request)
{
    const auto scope = [&](const SclVirtualScope& value) {
        return QJsonObject{{"ied", ScopeId(snapshot,value.ied)}, {"ap", ScopeId(snapshot,value.accessPoint)},
            {"server", ScopeId(snapshot,value.server)}, {"ld", ScopeId(snapshot,value.logicalDevice)},
            {"ln", ScopeId(snapshot,value.logicalNode)}};
    };
    QJsonObject options{{"kind",int(request.kind)}, {"focus",scope(request.focus)}, {"sender",scope(request.sender)},
        {"receiver",scope(request.receiver)}, {"direction",int(request.direction)}, {"control",ScopeId(snapshot,request.key.control)},
        {"member",ScopeId(snapshot,request.key.member)}, {"input",ScopeId(snapshot,request.key.input)},
        {"ordinal",request.key.ordinal}, {"text",request.text}, {"includeSelf",request.includeSelf}, {"workLimit",request.workLimit}};
    if(request.service) options["service"]=int(*request.service);
    if(request.declaredService) options["declaredService"]=*request.declaredService;
    if(request.state) options["state"]=int(*request.state);
    if(request.inputGroup) options["inputGroup"]=int(*request.inputGroup);
    if(request.severity) options["severity"]=int(*request.severity);
    if(request.signal) options["signal"]=QJsonObject{{"ln",ScopeId(snapshot,request.signal->logicalNode)},{"do",request.signal->doPath},
        {"da",request.signal->daPath},{"fc",request.signal->fc},{"arrayDimension",request.signal->arrayDimension},
        {"arrayIndex",request.signal->arrayIndex},{"wholeArray",request.signal->wholeArray}};
    return QString::fromUtf8(QJsonDocument(options).toJson(QJsonDocument::Compact));
}
}

bool SclVirtualRowKey::operator==(const SclVirtualRowKey& other) const
{
    return terminal.control == other.terminal.control && terminal.member == other.terminal.member
        && terminal.input == other.terminal.input && terminal.ordinal == other.terminal.ordinal
        && sender == other.sender && receiver == other.receiver && service == other.service
        && issueNode == other.issueNode && rule == other.rule;
}

QString SclVirtualServiceText(SclVirtualService service)
{
    switch (service) {
    case SclVirtualService::Goose: return "GOOSE";
    case SclVirtualService::Sv: return "SV";
    case SclVirtualService::Other: return QStringLiteral("其他服务");
    case SclVirtualService::Unknown: return QStringLiteral("未确认");
    }
    return {};
}
QString SclVirtualSeverityText(SclVirtualSeverity severity)
{
    switch(severity) {
    case SclVirtualSeverity::Error: return QStringLiteral("错误");
    case SclVirtualSeverity::Warning: return QStringLiteral("警告");
    case SclVirtualSeverity::Info: return QStringLiteral("信息");
    case SclVirtualSeverity::Unknown: return QStringLiteral("未知");
    }
    return {};
}
QString SclVirtualShapeText(SclVirtualShape shape)
{
    switch(shape) {
    case SclVirtualShape::Object: return "FCD";
    case SclVirtualShape::Attribute: return "FCDA";
    case SclVirtualShape::Structure: return QStringLiteral("结构");
    case SclVirtualShape::Indexed: return QStringLiteral("数组元素");
    case SclVirtualShape::WholeArray: return QStringLiteral("整数组");
    case SclVirtualShape::Unknown: return QStringLiteral("未知");
    }
    return {};
}
QString SclVirtualCoverageText(Coverage state)
{
    switch(state) {
    case Coverage::Executed: return QStringLiteral("已执行");
    case Coverage::NotApplicable: return QStringLiteral("不适用");
    case Coverage::Blocked: return QStringLiteral("受前置检查阻断");
    case Coverage::NotImplemented: return QStringLiteral("未执行");
    }
    return {};
}
QString SclVirtualNodePath(const SclSnapshot& snapshot, NodeId id)
{
    if (!snapshot.analysis.document || id < 0 || id >= int(snapshot.analysis.document->nodes.size())) return {};
    return SclTaskPath(*snapshot.analysis.document,id,true);
}
QString SclVirtualScopePath(const SclSnapshot& snapshot,const SclVirtualScope& scope)
{
    const auto leaf = scope.logicalNode != NoNode ? scope.logicalNode : scope.logicalDevice != NoNode ? scope.logicalDevice
        : scope.server != NoNode ? scope.server : scope.accessPoint != NoNode ? scope.accessPoint : scope.ied;
    auto path = SclVirtualNodePath(snapshot,leaf);
    // Distinct ServerAt AP paths are retained even when the resolved model is shared.
    if (scope.accessPoint != NoNode && scope.server != NoNode)
        path = SclVirtualNodePath(snapshot,scope.accessPoint) + " → " + path;
    return path;
}

QList<SclVirtualColumn> SclVirtualColumns(SclVirtualPageKind kind)
{
    switch(kind) {
    case SclVirtualPageKind::Inputs: return {
        {"receiver",QStringLiteral("接收 IED/AP/Server/LD/LN")},{"intAddr",QStringLiteral("内部地址")},
        {"state",QStringLiteral("关联状态"),true},{"declaredSource",QStringLiteral("声明源引用")},{"description",QStringLiteral("输入描述")},
        {"sourceDescription",QStringLiteral("源描述")},{"descriptionSource",QStringLiteral("描述来源"),true},
        {"declaredService",QStringLiteral("原始 serviceType")},{"serviceDeclaration",QStringLiteral("服务声明状态"),true},{"service",QStringLiteral("关联服务"),true},
        {"publishers",QStringLiteral("候选发布流数")},
        {"reason",QStringLiteral("判定原因"),true},{"line",QStringLiteral("接收原文行")}};
    case SclVirtualPageKind::Outputs: return {
        {"publisher",QStringLiteral("发布 IED/AP/Server/LN")},{"service",QStringLiteral("服务"),true},
        {"control",QStringLiteral("控制块")},{"ordinal",QStringLiteral("原始序号")},{"state",QStringLiteral("关联状态"),true},
        {"sourceReference",QStringLiteral("源完整引用")},{"fc","FC"},{"dataset",QStringLiteral("数据集")},{"cdc","CDC"},{"basicType","bType"},
        {"shape",QStringLiteral("访问形态"),true},{"arrayIndex",QStringLiteral("数组索引")},
        {"description",QStringLiteral("源描述")},{"descriptionSource",QStringLiteral("描述来源"),true},
        {"confirmedInputs",QStringLiteral("明确接收数")},{"candidateInputs",QStringLiteral("候选接收数")},
        {"endpoints",QStringLiteral("网络端点数")},
        {"coverage",QStringLiteral("搜索覆盖完整"),true},{"line",QStringLiteral("成员原文行")}};
    case SclVirtualPageKind::Relations: return {
        {"sender",QStringLiteral("发送 IED/AP/Server/LN")},{"receiver",QStringLiteral("接收 IED/AP/Server/LD/LN")},
        {"state",QStringLiteral("关联状态"),true},{"service",QStringLiteral("关联服务"),true},{"sourceReference",QStringLiteral("源完整引用")},
        {"intAddr",QStringLiteral("内部地址")},{"control",QStringLiteral("控制块")},{"dataset",QStringLiteral("数据集")},
        {"ordinal",QStringLiteral("原始序号")},{"fc","FC"},{"declaredService",QStringLiteral("原始 serviceType")},
        {"reason",QStringLiteral("判定原因"),true},
        {"coverage",QStringLiteral("搜索覆盖完整"),true},{"memberLine",QStringLiteral("成员原文行")},
        {"inputLine",QStringLiteral("接收原文行")}};
    case SclVirtualPageKind::Devices: return {
        {"sender",QStringLiteral("发送 IED")},{"receiver",QStringLiteral("接收 IED")},{"service",QStringLiteral("服务"),true},
        {"confirmedInputs",QStringLiteral("明确接收数")},{"candidateInputs",QStringLiteral("候选接收数")},
        {"confirmedRelations",QStringLiteral("明确关系数")},{"candidateRelations",QStringLiteral("候选关系数")},
        {"streams",QStringLiteral("发布流数")},{"coverage",QStringLiteral("搜索覆盖完整"),true}};
    case SclVirtualPageKind::Issues: return {
        {"severity",QStringLiteral("级别"),true},{"rule",QStringLiteral("规则")},{"version",QStringLiteral("规则集")},
        {"path",QStringLiteral("对象路径")},{"detail",QStringLiteral("发现"),true},{"state",QStringLiteral("关联状态"),true},
        {"baseRule",QStringLiteral("根因规则")},{"impact",QStringLiteral("影响"),true},
        {"suggestion",QStringLiteral("核查建议"),true},{"line",QStringLiteral("原文行")}};
    }
    return {};
}
int SclVirtualRowCount(const SclVirtualPage& page)
{
    switch(page.request.kind) {
    case SclVirtualPageKind::Inputs: return int(page.inputs.size());
    case SclVirtualPageKind::Outputs: return int(page.outputs.size());
    case SclVirtualPageKind::Relations: return int(page.relations.size());
    case SclVirtualPageKind::Devices: return int(page.devices.size());
    case SclVirtualPageKind::Issues: return int(page.issues.size());
    }
    return 0;
}
SclVirtualRowPresentation PresentSclVirtualRow(const SclSnapshot& snapshot,const SclVirtualPage& page,int row)
{
    SclVirtualRowPresentation result;
    if(row < 0 || row >= SclVirtualRowCount(page)) return result;
    switch(page.request.kind) {
    case SclVirtualPageKind::Inputs: {
        const auto& v=page.inputs[row]; result.key.terminal=v.key;
        result.cells={EndpointPath(snapshot,v.receiver),v.intAddr,SclVirtualStateText(v.state),v.declaredSource,v.description,Description(v.sourceDescription),
            DescriptionSource(v.sourceDescription),v.declaredService,v.declaredService.isNull()?QStringLiteral("未声明"):v.declaredService.isEmpty()?QStringLiteral("已声明空值"):QStringLiteral("已声明"),
            SclVirtualServiceText(v.service),Number(v.publisherCandidateCount),
            SclVirtualReasonText(v.reason),Number(v.receiver.line)};
        break;
    }
    case SclVirtualPageKind::Outputs: {
        const auto& v=page.outputs[row]; result.key.terminal=v.key;
        result.cells={EndpointPath(snapshot,v.publisher),SclVirtualServiceText(v.service),v.controlName,Number(v.key.ordinal),SclVirtualStateText(v.state),
            v.sourceReference,v.fc,v.dataSetName,v.cdc,v.basicType,SclVirtualShapeText(v.shape),Number(v.arrayIndex),Description(v.description),
            DescriptionSource(v.description),Number(v.confirmedInputs),Number(v.candidateInputs),Number(v.endpointCount),
            YesNo(v.receptionCoverageComplete),Number(v.memberLine)};
        break;
    }
    case SclVirtualPageKind::Relations: {
        const auto& v=page.relations[row]; result.key.terminal=v.key;
        const auto* output=v.output ? &*v.output : nullptr;
        result.cells={output ? EndpointPath(snapshot,output->publisher) : QString{},EndpointPath(snapshot,v.input.receiver),SclVirtualStateText(v.state),
            SclVirtualServiceText(output ? output->service : v.input.service),output ? output->sourceReference : v.input.declaredSource,v.input.intAddr,
            output ? output->controlName : QString{},output ? output->dataSetName : QString{},output ? Number(output->key.ordinal) : QString{},output ? output->fc : QString{},v.input.declaredService,
            SclVirtualReasonText(v.reason),YesNo(v.input.candidateSearchComplete),output ? Number(output->memberLine) : QString{},Number(v.input.receiver.line)};
        break;
    }
    case SclVirtualPageKind::Devices: {
        const auto& v=page.devices[row]; result.key.sender=v.sender; result.key.receiver=v.receiver; result.key.service=v.service;
        result.cells={SclVirtualNodePath(snapshot,v.sender),SclVirtualNodePath(snapshot,v.receiver),SclVirtualServiceText(v.service),
            Number(v.confirmedInputs),Number(v.candidateInputs),Number(v.confirmedRelations),Number(v.candidateRelations),Number(v.streams),YesNo(v.complete)};
        break;
    }
    case SclVirtualPageKind::Issues: {
        const auto& v=page.issues[row]; result.key.terminal=v.key; result.key.issueNode=v.node; result.key.rule=v.rule;
        result.cells={SclVirtualSeverityText(v.severity),v.rule,QString::fromLatin1(SclVirtualPage::RuleSetVersion),SclVirtualNodePath(snapshot,v.node),
            v.detail,SclVirtualStateText(v.state),v.baseRule,v.impact,v.suggestion,Number(v.line)};
        break;
    }
    }
    return result;
}

SclVirtualGraphPlan BuildSclVirtualGraph(const SclSnapshot& snapshot,const SclVirtualPage& page,int selectedRow,TaskControl* task)
{
    SclVirtualGraphPlan plan;plan.pageRows=SclVirtualRowCount(page);
    if(page.document!=snapshot.analysis.document || page.sha256!=snapshot.analysis.sha256) return plan;
    const auto& doc=*snapshot.analysis.document;
    const auto name=[&](NodeId ied){return ied==NoNode?QString{}:doc.attribute(ied,"name");};
    const auto focus=page.request.focus.ied;
    const auto deviceEdges=[&](const SclVirtualDeviceEdge& item,int row,QPointF from,QPointF to){
        const int needed=int(item.confirmedRelations>0)+int(item.candidateRelations>0);
        if(plan.edges.size()+needed>128)return;
        const auto service=SclVirtualServiceText(item.service);const qreal offset=item.service==SclVirtualService::Sv?50:-50;
        const auto caption=QStringLiteral("%1 · 明确 %2/%3 · 候选 %4/%5").arg(service).arg(item.confirmedInputs).arg(item.confirmedRelations).arg(item.candidateInputs).arg(item.candidateRelations);
        if(item.confirmedRelations) plan.edges.push_back({from,to,caption,true,row,offset-9});
        if(item.candidateRelations) plan.edges.push_back({from,to,item.confirmedRelations?QString{}:caption,false,row,offset+9});
        ++plan.drawnRows;
    };
    if(page.request.kind==SclVirtualPageKind::Devices && focus!=NoNode){
        std::map<std::pair<NodeId,bool>,QPointF> peers;int left=0,right=0;
        for(const auto& item:page.devices){checkpoint(task);
            const bool outgoing=item.sender==focus,incoming=item.receiver==focus;if(!outgoing && !incoming)continue;
            const auto peer=outgoing?item.receiver:item.sender;const auto key=std::make_pair(peer,outgoing);
            if(peer!=focus && !peers.count(key) && peers.size()<63) peers[key]=QPointF(outgoing?760:0,(outgoing?right++:left++)*100);
        }
        const QPointF center(380,qMax(left,right)*50-26);plan.nodes.push_back({center,name(focus),focus});
        for(const auto& [key,pos]:peers) plan.nodes.push_back({pos,name(key.first),key.first});
        for(int row=0;row<int(page.devices.size());++row){checkpoint(task);const auto& item=page.devices[row];
            const bool outgoing=item.sender==focus,incoming=item.receiver==focus;if(!outgoing && !incoming)continue;
            const auto peer=outgoing?item.receiver:item.sender;const auto found=peers.find({peer,outgoing});if(peer!=focus && found==peers.end())continue;
            const QPointF from=peer==focus?center+QPointF(164,26):outgoing?center+QPointF(164,26):found->second+QPointF(164,26);
            const QPointF to=peer==focus?from:outgoing?found->second+QPointF(0,26):center+QPointF(0,26);
            deviceEdges(item,row,from,to);
        }
    } else if(page.request.kind==SclVirtualPageKind::Devices && selectedRow>=0 && selectedRow<int(page.devices.size())){
        const auto& item=page.devices[selectedRow];plan.nodes.push_back({{0,30},name(item.sender),item.sender});
        if(item.sender==item.receiver)deviceEdges(item,selectedRow,{164,56},{164,56});
        else {plan.nodes.push_back({{400,30},name(item.receiver),item.receiver});deviceEdges(item,selectedRow,{164,56},{400,56});}
    } else if(page.request.kind==SclVirtualPageKind::Relations){
        const bool terminalFocus=page.request.key.input!=NoNode || (page.request.key.control!=NoNode && page.request.key.member!=NoNode);
        std::map<std::pair<NodeId,NodeId>,QPointF> outputs;std::map<NodeId,QPointF> inputs;
        const int first=terminalFocus?0:selectedRow,last=terminalFocus?int(page.relations.size()):qMin(selectedRow+1,int(page.relations.size()));
        for(int row=qMax(0,first);row<last && plan.edges.size()<128;++row){checkpoint(task);const auto& item=page.relations[row];if(!item.output)continue;
            const auto key=std::make_pair(item.key.control,item.key.member);const auto input=item.key.input;
            if(outputs.size()+inputs.size()+size_t(!outputs.count(key))+size_t(!inputs.count(input))>64)continue;
            if(!outputs.count(key)){QPointF pos(0,outputs.size()*82);outputs.emplace(key,pos);plan.nodes.push_back({pos,name(item.output->publisher.ied)+QStringLiteral(" · FCDA #%1").arg(item.key.ordinal)});}
            if(!inputs.count(input)){QPointF pos(400,inputs.size()*82);inputs.emplace(input,pos);plan.nodes.push_back({pos,name(item.input.receiver.ied)+" · "+item.input.intAddr});}
            plan.edges.push_back({outputs.at(key)+QPointF(164,26),inputs.at(input)+QPointF(0,26),SclVirtualStateText(item.state),item.state==SclVirtualState::Confirmed,row,0});
            ++plan.drawnRows;
        }
    }
    if(!plan.edges.empty())plan.nodes.erase(std::remove_if(plan.nodes.begin(),plan.nodes.end(),[&](const auto& node){
        const auto left=node.position+QPointF(0,26),right=node.position+QPointF(164,26);
        return std::none_of(plan.edges.begin(),plan.edges.end(),[&](const auto& edge){return edge.from==right || edge.to==left || edge.to==right;});
    }),plan.nodes.end());
    return plan;
}

QString ExportSclVirtualCsv(const SclSnapshot& snapshot,const SclVirtualPage& page,const QString& path,bool allMatches,TaskControl* task,SclVirtualExportContext context)
{
    const QFileInfo target(path), source(snapshot.path);
    if(page.document != snapshot.analysis.document || page.sha256 != snapshot.analysis.sha256 || !page.validScope)
        return QStringLiteral("当前查询证据已失效。");
    if(target.suffix().compare("csv",Qt::CaseInsensitive)!=0 || target.fileName().contains(':'))
        return QStringLiteral("导出文件须使用 .csv 扩展名。");
    if(target.exists() || target.isSymLink() || target.absoluteFilePath().compare(source.absoluteFilePath(),Qt::CaseInsensitive)==0)
        return QStringLiteral("目标已存在或指向源文件，请选择新文件。");
    if(allMatches && !page.totalKnown()) return QStringLiteral("匹配范围受限，无法导出完整结果；可导出当前页。");
    const auto columns=SclVirtualColumns(page.request.kind);
    QStringList headers{"record","schema","file","sha256","ruleSetVersion","mode","uiLocale","displayOffset","authorTextLocale","request","totalKnown","observedMatches","pageOffset","workLimited","coverageLimited","ruleCoverage",
        "keyControlLine","keyMemberLine","keyInputLine","keyOrdinal","keySenderLine","keyReceiverLine","keyIssueNodeLine",
        "keyControlPath","keyMemberPath","keyInputPath","keySenderPath","keyReceiverPath","keyIssuePath",
        "serviceCode","stateCode","reasonCode","severityCode"};
    for(const auto& column:columns) headers << column.key;
    const auto sha=QString::fromLatin1(page.sha256);
    const auto mode=allMatches?QStringLiteral("all-matches"):QStringLiteral("current-page");
    const auto requestText=RequestJson(snapshot,page.request);
    const auto line=[&](NodeId id) { return id==NoNode ? QString{} : Number(snapshot.analysis.document->nodes[id].source.line); };
    QString stagePath;
    try {
        {
            QTemporaryFile stage(target.absoluteDir().filePath(".scl-virtual.XXXXXX"));
            if(!stage.open()) return stage.errorString();
            const auto write=[&](const QByteArray& bytes){return stage.write(bytes)==bytes.size();};
            if(!write(QByteArray::fromHex("efbbbf")+CsvRecord(headers))) return stage.errorString();
            auto writePage=[&](const SclVirtualPage& current) {
                const QStringList common{"virtual-circuit-csv-1",QFileInfo(snapshot.path).fileName(),sha,QString::fromLatin1(SclVirtualPage::RuleSetVersion),mode,context.locale,context.displayOffset,"zh",
                    requestText,current.totalKnown()?"true":"false",Number(current.totalMatches),Number(current.request.offset),
                    current.workLimited?"true":"false",current.coverageLimited?"true":"false",CoverageJson(current)};
                if(SclVirtualRowCount(current)==0) {
                    QStringList blank; for(int i=0;i<17+columns.size();++i) blank<<QString{};
                    return write(CsvRecord(QStringList{"metadata"}+common+blank));
                }
                for(int row=0;row<SclVirtualRowCount(current);++row) {
                    checkpoint(task); const auto item=PresentSclVirtualRow(snapshot,current,row); const auto& key=item.key;
                    QStringList identity{line(key.terminal.control),line(key.terminal.member),line(key.terminal.input),Number(key.terminal.ordinal),
                        line(key.sender),line(key.receiver),line(key.issueNode),ScopeId(snapshot,key.terminal.control),ScopeId(snapshot,key.terminal.member),
                        ScopeId(snapshot,key.terminal.input),ScopeId(snapshot,key.sender),ScopeId(snapshot,key.receiver),ScopeId(snapshot,key.issueNode)};
                    const auto enumCode=[](auto value){return QString::number(int(value));};
                    QStringList codes;
                    switch(current.request.kind){
                    case SclVirtualPageKind::Inputs: {const auto& v=current.inputs[row];codes={enumCode(v.service),enumCode(v.state),enumCode(v.reason),{}};break;}
                    case SclVirtualPageKind::Outputs: {const auto& v=current.outputs[row];codes={enumCode(v.service),enumCode(v.state),{},{}};break;}
                    case SclVirtualPageKind::Relations: {const auto& v=current.relations[row];codes={enumCode(v.output?v.output->service:v.input.service),enumCode(v.state),enumCode(v.reason),{}};break;}
                    case SclVirtualPageKind::Devices: codes={enumCode(current.devices[row].service),{},{},{}};break;
                    case SclVirtualPageKind::Issues: {const auto& v=current.issues[row];codes={{},enumCode(v.state),{},enumCode(v.severity)};break;}
                    }
                    if(!write(CsvRecord(QStringList{"row"}+common+identity+codes+item.cells))) return false;
                }
                return true;
            };
            if(!allMatches) { if(!writePage(page)) return stage.errorString(); }
            else {
                auto request=page.request; request.offset=0; request.pageSize=200;
                int written=0; qint64 work=0;
                for(;;) {
                    checkpoint(task); const auto current=QuerySclVirtualCircuits(snapshot,request,task);
                    work+=current.work;
                    if(!current.totalKnown() || current.totalMatches!=page.totalMatches || work>20'000'000)
                        return QStringLiteral("全匹配导出覆盖或工作预算受限，请缩小筛选范围。");
                    if(!writePage(current)) return stage.errorString();
                    written+=SclVirtualRowCount(current);
                    if(current.nextOffset<0) break;
                    if(current.nextOffset<=request.offset) return QStringLiteral("分页结果不一致，导出取消。");
                    request.offset=current.nextOffset;
                }
                if(written!=page.totalMatches) return QStringLiteral("分页结果不一致，导出取消。");
            }
            checkpoint(task);
            if(!stage.flush()) return stage.errorString();
            stagePath=stage.fileName(); stage.setAutoRemove(false);
        }
        checkpoint(task);
#ifdef Q_OS_WIN
        const auto from=QDir::toNativeSeparators(stagePath), to=QDir::toNativeSeparators(target.absoluteFilePath());
        const bool published=MoveFileExW(reinterpret_cast<LPCWSTR>(from.utf16()),reinterpret_cast<LPCWSTR>(to.utf16()),MOVEFILE_WRITE_THROUGH);
#else
        const bool published=::link(QFile::encodeName(stagePath).constData(),QFile::encodeName(target.absoluteFilePath()).constData())==0;
        if(published) QFile::remove(stagePath);
#endif
        if(published) return {};
        QFile::remove(stagePath);
        return QStringLiteral("无法排他发布 CSV，请检查目录及目标文件。");
    } catch(const TaskCancelled&) {
        if(!stagePath.isEmpty()) QFile::remove(stagePath);
        return QStringLiteral("导出已取消。");
    } catch(...) {
        if(!stagePath.isEmpty()) QFile::remove(stagePath);
        return QStringLiteral("无法完成虚回路 CSV 导出。");
    }
}
}
