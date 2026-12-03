#pragma once
#include "ObservationService.hpp"
#include "ConnectionProfileStore.hpp"
#include <QWidget>
#include <QFutureWatcher>
#include <QPointer>
#include <atomic>
class QMdiArea;class QMdiSubWindow;class QTreeWidget;class QTreeWidgetItem;class QComboBox;class QLineEdit;class QTabWidget;class QLabel;class QTableWidget;class QSpinBox;class QDoubleSpinBox;class QCheckBox;class QDateTimeEdit;
class QStyle;
namespace iec61850sim {
class SclInspector;class TypedValueEditor;
QString ObservationText(const char*);
QString ObservationReason(const QString&);
class ObservationView final:public QWidget {
    Q_OBJECT
public:
    explicit ObservationView(ObservationService*,ConnectionProfileStore*,QWidget* parent=nullptr);
    ~ObservationView() override;
    QWidget* Navigation() const;
    QWidget* Inspector() const{return m_inspectorPane;}
    QString Context() const;
    QUuid SelectedCard() const{return m_selected;}
    void RevealCard(const QUuid&);
    void SaveCurrent(){Save(false);}
signals:
    void ContextChanged();void RequestInspector();
    void VisibilityChanged(bool);
protected:
    void changeEvent(QEvent*) override;void showEvent(QShowEvent*) override;void hideEvent(QHideEvent*) override;
    bool eventFilter(QObject*,QEvent*) override;
private:
    void Reconcile();void Render();void Inspect();void Query();void StartQuery();void Retranslate();
    void AddCard();void ChangeBinding(bool replace);void Save(bool as);void Open();void Feedback(const QString&);
    ObservationBinding ChosenVariable() const;
    ObservationService* m_service;ConnectionProfileStore* m_profiles;
    QWidget *m_navigation,*m_inspectorPane;SclInspector* m_inspector;TypedValueEditor* m_editor;
    QTabWidget* m_tabs=nullptr;QVector<QMdiArea*> m_areas;QStyle* m_mdiStyle=nullptr;
    QHash<QUuid,QPointer<QMdiSubWindow>> m_windows;
    QTreeWidget* m_library;QLineEdit* m_search;QComboBox *m_type,*m_mode,*m_resume,*m_window,*m_demoScenario;
    QLabel *m_feedback,*m_budget,*m_libraryInfo,*m_cardIdentity,*m_sliceInfo;
    QTableWidget* m_bindings;QSpinBox *m_precision,*m_sampling,*m_tolerance;QDoubleSpinBox* m_threshold;
    QLineEdit *m_falseLabel,*m_trueLabel;QDateTimeEdit* m_cursor;QCheckBox *m_paused,*m_clock;
    QUuid m_selected;int m_bindingRow=-1,m_page=0;bool m_reconciling=false,m_queryPending=false,m_loading=false,m_dirty=false,m_framePending=false;
    QString m_path,m_editorIdentity;QUuid m_formatCard;bool m_formatDirty=false;quint64 m_editorRevision=0,m_generation=0,m_runningGeneration=0,m_runningCatalogue=0,m_renderCount=0;
    struct SearchResult {QVector<ObservationVariable> rows;int total=0;};
    QFutureWatcher<SearchResult> m_query;
    std::shared_ptr<std::atomic_bool> m_cancel;
    QVector<ObservationVariable> m_visibleVariables;
};
}
