#include "SclEditSession.hpp"
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTextStream>
#include <stdexcept>

using namespace iec61850sim;
using namespace Scl;
namespace {
std::shared_ptr<const SclSnapshot> Read(const QString& path) {
    QFile file(path); if(!file.open(QIODevice::ReadOnly)) throw std::runtime_error("Cannot read source");
    return BuildSclEditSnapshot(file.readAll(),QFileInfo(path).absoluteFilePath());
}
NodeId Ancestor(const Document& d,NodeId n,const QString& tag) {
    while(n!=NoNode) { if(d.nodes[n].name==tag && d.nodes[n].isScl()) return n; n=d.nodes[n].parent; } return NoNode;
}
SclUnitEditCommand Target(const SclSnapshot& s,const QString& ied,const QString& ap,const QString& ld,const QString& ln,const QString& object) {
    SclUnitEditCommand c; c.sha256=s.analysis.sha256; c.identityDocument=s.analysis.document; int matches=0;
    const auto& d=*s.analysis.document;
    for(int i=0;i<int(s.tasks.catalog.instances.size());++i) {
        const auto n=s.tasks.catalog.instances[i].logicalNode;
        if(s.tasks.catalog.definitions[s.tasks.catalog.instances[i].definition].path!=object) continue;
        const auto id=Ancestor(d,n,"IED"), access=Ancestor(d,n,"AccessPoint"), dev=Ancestor(d,n,"LDevice");
        if(d.attribute(id,"name")!=ied || d.attribute(access,"name")!=ap || d.attribute(dev,"inst")!=ld
            || d.attribute(n,"prefix")+d.attribute(n,"lnClass")+d.attribute(n,"inst")!=ln) continue;
        auto& r=c.target; r.kind=SclMmsQueryKind::ObjectEvidence; r.identityDocument=s.analysis.document;
        r.scope={id,access,Ancestor(d,n,"Server")}; r.key.kind=SclMmsRecordKind::Signal;
        r.key.node=n; r.key.record=i; r.key.field=object; ++matches;
    }
    if(matches!=1) throw std::runtime_error("Target is missing or ambiguous"); return c;
}
}
int main(int argc,char** argv)
{
    QCoreApplication app(argc,argv); QCommandLineParser parser; parser.addHelpOption();
    parser.setApplicationDescription("Isolated T11.3 prototype. External projects: proposal JSON only. Demo: frozen self-authored fixture only.");
    for(const auto& name:QStringList{"source","proposal","ied","ap","ld","ln","object","si","multiplier","reason","basis","demo"})
        parser.addOption(QCommandLineOption(name,name,"value"));
    parser.process(app);
    try {
        if(parser.isSet("demo")) {
            auto s=Read(QStringLiteral(SCL_FIXTURE_DIR "/Task11Units.scd"));
            if(s->analysis.sha256!="627400cd70fcbce0a3c1e539635313fc2467fb0e8c36a05e5eb5a2aac34564d1")
                throw std::runtime_error("Demo requires the frozen self-authored fixture");
            auto c=Target(*s,"UnitIED","AP1","LD0","MMXU1","PhV.phsA"); c.siLiteral="A"; c.multiplierLiteral="m";
            c.reason="合成原型演示"; c.basis="自建模型的显式导入许可和演示设备约束";
            SclEditDeviceConstraints caps{s->analysis.document,s->analysis.sha256,c.target.scope,c.basis,{"V","A"},{"k","m"}};
            const auto preview=BuildSclUnitEdit(s,c,caps,1,nullptr);
            const auto dir=QFileInfo(parser.value("demo")).absoluteFilePath();
            if(!QDir().mkpath(dir)) throw std::runtime_error("Cannot create demo output directory");
            const auto result=ExportSclUnitEdit(s,preview,caps,std::make_shared<SclEditLease>(),dir+"/Task11Units.unit-revised.scd",dir+"/change.json");
            QTextStream(stdout)<<QJsonDocument(QJsonObject{{"validated",preview.validated},{"sclWritten",result.sclWritten},
                {"recordWritten",result.recordWritten},{"error",result.error},{"impactUs",preview.impactUs},
                {"draftUs",preview.draftUs},{"exportUs",result.workerUs}}).toJson(QJsonDocument::Compact)<<Qt::endl;
            return result.sclWritten && result.recordWritten ? 0:1;
        }
        auto s=Read(parser.value("source"));
        auto c=Target(*s,parser.value("ied"),parser.value("ap"),parser.value("ld"),parser.value("ln"),parser.value("object"));
        if(parser.isSet("si")) c.siLiteral=parser.value("si");
        if(parser.isSet("multiplier")) c.multiplierLiteral=parser.value("multiplier");
        c.reason=parser.value("reason"); c.basis=parser.value("basis");
        const auto preview=BuildSclUnitEdit(s,c,{},1,nullptr); QString error;
        if(!SaveSclUnitProposal(parser.value("proposal"),preview.proposal,error)) throw std::runtime_error(error.toUtf8().constData());
        QTextStream(stdout)<<QJsonDocument(QJsonObject{{"proposalWritten",true},{"sclWritten",false},
            {"blockers",preview.blockers.size()},{"impactComplete",preview.impact.complete}}).toJson(QJsonDocument::Compact)<<Qt::endl;
        return 0;
    } catch(const std::exception& e) { QTextStream(stderr)<<e.what()<<Qt::endl; return 1; }
}
