#pragma once
#include "SimulationService.hpp"
#include "SclSimulationSeed.hpp"
#include <QWidget>
#include <QFutureWatcher>
class QListWidget;
class QTableWidget;
class QLineEdit;
class QComboBox;
class QCheckBox;
class QSpinBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QStackedWidget;
namespace iec61850sim {
class TypedValueEditor;
class IedSimWorkbench;
class ObservationService;
class SimulationView final:public QWidget {
    Q_OBJECT
public:
    void SetObservationService(ObservationService* observation) { m_observation = observation; }
    explicit SimulationView(SimulationService*,QWidget* parent=nullptr);
    ~SimulationView() override;
    QListWidget* Navigation() const {return m_navigation;}
    QWidget* Inspector() const;
    QWidget* NavigationContent() const;
    void ShutdownExperiment();
    bool ExperimentSelected() const;
    void FocusSearch();
    QUuid SelectedInstance() const {return m_selected;}
    void CreateDemo(const QString& name={});
    void SetSclContext(std::shared_ptr<const SclSnapshot>,bool sourceChanged);
    QString Context() const;
signals:
    void ContextChanged();
    void RequestInspector();
protected:
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    void changeEvent(QEvent*) override;
private:
    void Refresh();
    void SetFeedback(const QString& key,const QString& detail={});
    void Select(const QUuid&);
    void SelectField(const QString&);
    void ClearField();
    void RefreshData();
    void RefreshLog();
    void Retranslate();
    void CreateFromScl();
    QWidget* StreamPage(bool sv);
    void LoadStreamForms();
    void ApplyStream(bool sv);
    void PreviewBatch();
    void ApplyBatch();
    bool ConfirmBindings(const SimulationSnapshot&);
    struct StreamUi {
        QLineEdit *identifier,*mac,*dataSet,*controlBlock;
        QSpinBox *appId,*vlan,*priority,*period,*rate,*channels;
        QComboBox* quality;
        QCheckBox* enabled;
        QLabel* counter;
    } m_streams[2];
    SimulationService* m_service;
    ObservationService* m_observation = nullptr;
    QUuid m_selected,m_batchInstance;
    QString m_field,m_feedbackKey,m_feedbackDetail;
    QListWidget* m_navigation;
    QWidget* m_inspectorPane;
    TypedValueEditor* m_editor;
    QTabWidget* m_pages;
    QTableWidget *m_data,*m_log,*m_batchResults;
    QLineEdit *m_filter,*m_logFilter;
    QComboBox *m_ieds,*m_source,*m_clientField;
    QCheckBox *m_conflict,*m_acceptClient,*m_batchSoft,*m_batchPrecision,*m_batchOverride;
    QLabel *m_status,*m_feedback,*m_bindingNotice,*m_evidence,*m_units,*m_pageInfo,*m_logInfo;
    QPlainTextEdit *m_replay,*m_batchText;
    QPushButton *m_batchApply,*m_createScl;
    QVector<SimulationCommit> m_batchCommands;
    int m_page=0,m_logPage=0;
    std::shared_ptr<const SclSnapshot> m_scl;
    bool m_sourceChanged=false,m_popupRefreshPending=false;
    QFutureWatcher<SimulationSeed> m_import;
    std::shared_ptr<std::atomic_bool> m_cancelImport;
    quint64 m_contextGeneration=0,m_importGeneration=0;
    QComboBox* m_mode = nullptr;
    QStackedWidget *m_modePages = nullptr, *m_navigationPages = nullptr, *m_inspectorPages = nullptr;
    IedSimWorkbench* m_experiment = nullptr;
};
}
