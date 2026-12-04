#include "UiTaskJournal.hpp"
#include <QUuid>
#include <QVariant>
namespace iec61850sim {
UiTaskJournal::UiTaskJournal(QObject* parent):QObject(parent){setObjectName("UiTaskJournal");}
void UiTaskJournal::Update(QObject* owner,const QString& source,const QString& state,std::function<void()> cancel,int progress){
    if(!owner)return;auto id=owner->property("UiTaskIdentity").toString();if(id.isEmpty()){id=QUuid::createUuid().toString();owner->setProperty("UiTaskIdentity",id);connect(owner,&QObject::destroyed,this,[this,id]{for(auto& r:m_records)if(r.id==id&&r.active){r.state="Cancelled";r.active=false;r.finishedUtc=QDateTime::currentDateTimeUtc();r.elapsedMs=r.startedUtc.msecsTo(r.finishedUtc);r.cancel={};emit Changed();break;}});}
    int index=-1;for(int i=0;i<m_records.size();++i)if(m_records[i].id==id)index=i;
    if(index<0){if(m_records.size()>=200){int remove=-1;for(int i=0;i<m_records.size();++i)if(!m_records[i].active){remove=i;break;}if(remove<0)return;m_records.removeAt(remove);}UiTaskRecord record;record.id=id;record.owner=owner;m_records.append(record);index=m_records.size()-1;}
    auto& r=m_records[index];if(r.state==state&&r.source==source&&r.progress==progress){r.cancel=std::move(cancel);return;}const bool active=QStringList{"Running","Connected","Paused","Cancelling","Connecting","Reading","Starting","Stopping","Reconnecting"}.contains(state);if(r.startedUtc.isNull()||(active&&!r.active))r.startedUtc=QDateTime::currentDateTimeUtc();r.source=source;r.state=state;r.active=active;r.progress=progress;r.cancel=std::move(cancel);r.elapsedMs=r.startedUtc.msecsTo(QDateTime::currentDateTimeUtc());if(!active)r.finishedUtc=QDateTime::currentDateTimeUtc();emit Changed();
}
bool UiTaskJournal::Cancel(const QString& id){for(auto& r:m_records)if(r.id==id&&r.active&&r.state!="Cancelling"&&r.owner&&r.cancel){auto callback=r.cancel;r.state="Cancelling";emit Changed();callback();return true;}return false;}
void ReportUiTask(QObject* owner,const QString& source,const QString& state,std::function<void()> cancel,int progress){for(auto* p=owner;p;p=p->parent())if(auto* journal=p->findChild<UiTaskJournal*>("UiTaskJournal",Qt::FindDirectChildrenOnly)){journal->Update(owner,source,state,std::move(cancel),progress);return;}}
}
