#include "MonitoringQuery.hpp"
#include <QtConcurrentRun>
namespace iec61850sim {
MonitoringQuery::MonitoringQuery(QObject* parent):QObject(parent){connect(&m_work,&QFutureWatcher<MonitoringPage>::finished,this,[this]{const auto result=m_work.result();if(m_running==m_generation&&!result.canceled)emit Ready(result);Launch();});}
MonitoringQuery::~MonitoringQuery(){Cancel();m_work.waitForFinished();}
void MonitoringQuery::Cancel(){++m_generation;m_pending.reset();if(m_cancel)m_cancel->store(true);}
void MonitoringQuery::Submit(MonitoringSnapshot source,const QString& filter,int page){++m_generation;if(m_cancel)m_cancel->store(true);m_pending=Request{std::move(source),filter.left(256),page,m_generation};Launch();}
void MonitoringQuery::Launch(){if(m_work.isRunning()||!m_pending)return;const auto request=*m_pending;m_pending.reset();m_running=request.generation;m_cancel=std::make_shared<std::atomic_bool>(false);const auto canceled=m_cancel;m_work.setFuture(QtConcurrent::run([request,canceled]{return Build(request.source,request.filter,request.page,canceled);}));}
MonitoringPage MonitoringQuery::Build(MonitoringSnapshot source,const QString& filter,int page,const std::shared_ptr<std::atomic_bool>& canceled){
    MonitoringPage result;result.source=source;result.filter=filter;result.page=page;if(!source||page<0||page>MonitoringService::CatalogueSize/50)return result;
    for(int row=0;row<MonitoringService::CatalogueSize;++row){if(canceled&&canceled->load()){result.canceled=true;result.rows.clear();return result;}const auto value=MonitoringService::Signal(source,row);if(!filter.isEmpty()&&!(value.key+' '+value.description+' '+value.bType).contains(filter,Qt::CaseInsensitive))continue;
        if(result.total>=page*50&&result.rows.size()<50)result.rows.append(value);++result.total;}
    return result;
}
}
