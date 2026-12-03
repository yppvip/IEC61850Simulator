#pragma once
#include "ObservationService.hpp"
#include "SclAnalysisService.hpp"
#include <atomic>
#include <QFutureWatcher>
namespace iec61850sim {
struct FileObservationCatalogue {QString fingerprint,name;QVector<ObservationVariable> variables;bool limited=false;};
FileObservationCatalogue BuildFileObservationCatalogue(const std::shared_ptr<const SclSnapshot>&,const std::shared_ptr<std::atomic_bool>&);
class SclObservationBridge final:public QObject {
    Q_OBJECT
public:
    SclObservationBridge(SclAnalysisService*,ObservationService*,QObject* parent=nullptr);
    ~SclObservationBridge() override;
    void SetEnabled(bool);
private:
    void Refresh();void Launch();
    SclAnalysisService* m_scl;ObservationService* m_observation;
    std::shared_ptr<const SclSnapshot> m_current,m_running;
    std::shared_ptr<std::atomic_bool> m_cancel;
    QFutureWatcher<FileObservationCatalogue> m_work;
    bool m_enabled=false;
};
}
