#include "SclSimulationSeed.hpp"
#include <algorithm>
namespace iec61850sim {
SimulationSeed BuildSclSimulationSeed(const std::shared_ptr<const SclSnapshot>& snapshot,Scl::NodeId ied,const std::shared_ptr<std::atomic_bool>& canceled) {
    SimulationSeed seed;seed.source="DEMO SIM shell from FILE";
    seed.limitation="Object descriptors only; leaf bType and runtime values not acquired. All fields are uninitialized and read only.";
    if((canceled&&canceled->load())||!snapshot||!snapshot->analysis.document||std::find(snapshot->browse.ieds.begin(),snapshot->browse.ieds.end(),ied)==snapshot->browse.ieds.end())return seed;
    const auto& doc=*snapshot->analysis.document;if(ied<0||ied>=int(doc.nodes.size())||doc.nodes[ied].name!="IED")return seed;
    seed.ied=doc.attribute(ied,"name");seed.fingerprint=QString::fromLatin1(snapshot->analysis.sha256.toHex());
    const auto& catalog=snapshot->tasks.catalog;const auto rows=snapshot->tasks.signalsByIed.value(ied);
    int visited=0;
    for(const auto row:rows) {
        if(canceled&&canceled->load()){seed.fields.clear();seed.ied.clear();return seed;}
        if(++visited>100000||seed.fields.size()>=200){seed.limited=true;break;}
        if(row<0||row>=int(catalog.instances.size()))continue;const auto& instance=catalog.instances[row];
        if(instance.definition<0||instance.definition>=int(catalog.definitions.size()))continue;
        const auto& definition=catalog.definitions[instance.definition];const auto ln=instance.logicalNode;
        if(ln<0||ln>=int(doc.nodes.size()))continue;
        SimulationField field;field.key=seed.ied+"/#"+QString::number(ln)+"/"+doc.attribute(ln,"prefix")+doc.attribute(ln,"lnClass")+doc.attribute(ln,"inst")+'.'+definition.path;
        field.key+="/decl#"+QString::number(definition.declaration);
        if(field.key.size()>2048){seed.limited=true;continue;}
        if(definition.declaration>=0&&definition.declaration<int(doc.nodes.size()))field.description=doc.attribute(definition.declaration,"desc");field.spec.writable=false;field.lastSource="FILE configuration only / DEMO uninitialized";
        seed.fields.append(std::move(field));
    }
    seed.limited=seed.limited||catalog.limited;
    if(seed.limited)seed.limitation+=" Bounded subset only.";return seed;
}
}
