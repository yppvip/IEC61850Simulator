#pragma once
#include "MonitoringService.hpp"
#include <QFutureWatcher>
#include <atomic>
#include <optional>
namespace iec61850sim {
struct MonitoringPage {MonitoringSnapshot source;QString filter;int page=0,total=0;bool canceled=false;QVector<MonitoringSignal> rows;};
class MonitoringQuery final:public QObject {
    Q_OBJECT
public:
    explicit MonitoringQuery(QObject* parent=nullptr);
    ~MonitoringQuery() override;
    void Submit(MonitoringSnapshot,const QString&,int page);
    void Cancel();
    static MonitoringPage Build(MonitoringSnapshot,const QString&,int page,const std::shared_ptr<std::atomic_bool>&);
signals:
    void Ready(const iec61850sim::MonitoringPage&);
private:
    void Launch();
    struct Request {MonitoringSnapshot source;QString filter;int page;quint64 generation;};
    QFutureWatcher<MonitoringPage> m_work;
    std::optional<Request> m_pending;
    std::shared_ptr<std::atomic_bool> m_cancel;
    quint64 m_generation=0,m_running=0;
};
}
