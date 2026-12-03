#pragma once
#include "MonitoringQuery.hpp"
#include "ConnectionProfileStore.hpp"
#include <QWidget>
class QMenu;class QModelIndex;class QListWidget;class QComboBox;class QLineEdit;class QCheckBox;class QLabel;class QPushButton;class QTabWidget;class QTableWidget;
namespace iec61850sim {
class SclInspector;class SclTableInteraction;
class ObservationService;
class MonitoringView final:public QWidget {
    Q_OBJECT
public:
    explicit MonitoringView(MonitoringService*,ConnectionProfileStore*,QWidget* parent=nullptr);
    QListWidget* Navigation() const {return m_navigation;}
    QWidget* Inspector() const {return m_inspectorPane;}
    QUuid SelectedSession() const {return m_session;}
    QString SelectedKey() const {return m_key;}
    QString Context() const;
    void CreateDemo(const QString& name={});
    void SetObservationService(ObservationService* service){m_observation=service;}
signals:
    void ContextChanged();
    void OpenSimulation();
    void RequestInspector();
    void OpenObservation(const QUuid& card);
protected:
    void changeEvent(QEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
private:
    void Select(const QUuid&);
    void Refresh();
    void RefreshProfiles();
    void RefreshAge();
    void RequestPage();
    void Present(const MonitoringPage&);
    void Inspect();
    void DraftMenu(QMenu&,const QModelIndex&);
    void Retranslate();
    void Feedback(const char*);
    MonitoringService* m_service;
    ObservationService* m_observation=nullptr;QUuid m_lastObservationCard;
    ConnectionProfileStore* m_profilesStore;
    MonitoringQuery* m_query;
    QUuid m_session;
    QString m_key;
    MonitoringSnapshot m_rendered,m_requested;
    MonitoringState m_requestedState=MonitoringState::Idle;
    int m_page=0,m_eventPage=0;
    quint64 m_viewGeneration=0,m_renderCount=0;
    bool m_popupPending=false;
    QString m_feedbackKey;
    QListWidget* m_navigation;
    QWidget* m_inspectorPane;
    SclInspector* m_inspector;
    QComboBox *m_profiles,*m_reportChoice,*m_streamChoice;
    QTabWidget* m_pages;
    QTableWidget *m_data,*m_reports,*m_streams,*m_events,*m_drafts;
    QLineEdit *m_filter,*m_eventFilter;
    QCheckBox *m_frozen,*m_reject,*m_reconnectFails;
    QLabel *m_status,*m_feedback,*m_stats,*m_age,*m_pageInfo,*m_eventInfo,*m_diagnostics,*m_properties,*m_evidence,*m_units;
};
QString MonitoringText(const char*);
}
