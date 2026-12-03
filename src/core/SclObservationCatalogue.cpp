#include "SclObservationCatalogue.hpp"
#include <QFileInfo>
#include <QtConcurrentRun>
namespace iec61850sim {
FileObservationCatalogue BuildFileObservationCatalogue(const std::shared_ptr<const SclSnapshot>& snapshot,const std::shared_ptr<std::atomic_bool>& cancel){
    FileObservationCatalogue result;if(!snapshot||!snapshot->analysis.document)return result;result.fingerprint=QString::fromLatin1(snapshot->analysis.sha256.toHex());result.name=QFileInfo(snapshot->path).fileName();
    const auto& doc=*snapshot->analysis.document;const auto& catalogue=snapshot->tasks.catalog;int budget=100000;QSet<QString> seen;
    const auto stablePath=[&](Scl::NodeId node){QStringList parts;int depth=0;while(node>=0&&node<int(doc.nodes.size())&&++depth<=32){const auto& n=doc.nodes[node];int ordinal=1;if(n.parent>=0)for(auto sibling=doc.nodes[n.parent].firstChild;sibling>=0&&sibling!=node;sibling=doc.nodes[sibling].nextSibling){if(--budget<0)return QString();if(doc.nodes[sibling].name==n.name&&doc.nodes[sibling].namespaceUri==n.namespaceUri)++ordinal;}parts.prepend('{'+n.namespaceUri+'}'+n.name+'['+QString::number(ordinal)+']');node=n.parent;}return depth>32?QString():parts.join('/');};
    for(const auto& instance:catalogue.instances){if(cancel&&cancel->load()){result.variables.clear();result.fingerprint.clear();return result;}if(result.variables.size()>=1000||--budget<0){result.limited=true;break;}if(instance.definition<0||instance.definition>=int(catalogue.definitions.size()))continue;const auto& definition=catalogue.definitions[instance.definition];
        // Expanded XML path with actual sibling ordinals, resolved again only in the exact fingerprint.
        QStringList path;QString ied;auto node=instance.logicalNode;int depth=0;
        while(node>=0&&node<int(doc.nodes.size())&&++depth<=32){const auto& n=doc.nodes[node];if(n.name=="IED"&&n.isScl())ied=doc.attribute(node,"name");int ordinal=1;if(n.parent>=0){for(auto sibling=doc.nodes[n.parent].firstChild;sibling>=0&&sibling!=node;sibling=doc.nodes[sibling].nextSibling){if(--budget<0)break;if(doc.nodes[sibling].name==n.name&&doc.nodes[sibling].namespaceUri==n.namespaceUri)++ordinal;}}if(budget<0)break;path.prepend('{'+n.namespaceUri+'}'+n.name+'['+QString::number(ordinal)+']');node=n.parent;}
        if(budget<0){result.limited=true;break;}if(depth>32)continue;const auto declaration=stablePath(definition.declaration);if(budget<0){result.limited=true;break;}if(declaration.isEmpty())continue;const auto key=path.join('/')+'/'+definition.path+" / declaration="+declaration;if(key.size()>2048){result.limited=true;continue;}if(seen.contains(key))continue;seen.insert(key);ObservationVariable v;v.kind="FILE";v.fingerprint=result.fingerprint;v.ied=ied;v.key=key;v.description="FILE configuration only / no runtime value";result.variables.append(v);
    }result.limited=result.limited||catalogue.limited;return result;
}
SclObservationBridge::SclObservationBridge(SclAnalysisService* scl,ObservationService* observation,QObject* parent):QObject(parent),m_scl(scl),m_observation(observation){connect(scl,&SclAnalysisService::Changed,this,&SclObservationBridge::Refresh);connect(&m_work,&QFutureWatcher<FileObservationCatalogue>::finished,this,[this]{
    const bool retry=m_running!=m_current||m_cancel->load();
    if(m_enabled&&m_running==m_current&&m_current&&!m_cancel->load()){const auto r=m_work.result();if(!r.fingerprint.isEmpty())m_observation->SetFileSource(r.fingerprint,r.name+(r.limited?" [bounded subset]":""),r.variables);}
    // Finished jobs must release their snapshot, including while hidden/closed.
    m_running.reset();
    if(retry)Launch();
});Refresh();}
SclObservationBridge::~SclObservationBridge(){if(m_cancel)m_cancel->store(true);m_work.waitForFinished();}
void SclObservationBridge::SetEnabled(bool enabled){m_enabled=enabled;if(!enabled){if(m_cancel)m_cancel->store(true);}else Launch();}
void SclObservationBridge::Refresh(){const auto snapshot=m_scl->sourceChanged()?std::shared_ptr<const SclSnapshot>{}:m_scl->snapshot();if(snapshot==m_current)return;m_current=snapshot;if(m_cancel)m_cancel->store(true);m_observation->SetFileSource({},{},{});Launch();}
void SclObservationBridge::Launch(){if(!m_enabled||m_running||!m_current)return;m_running=m_current;m_cancel=std::make_shared<std::atomic_bool>(false);const auto source=m_running;const auto cancel=m_cancel;m_work.setFuture(QtConcurrent::run([source,cancel]{return BuildFileObservationCatalogue(source,cancel);}));}
}
