#pragma once

#include "iedsim/IedSimWorkbenchSession.hpp"
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTableView;
class QTreeView;
class QTimer;

namespace iec61850sim {
class IedSimRows;
class IedSimTree;
class ObservationService;

class IedSimWorkbench final : public QWidget {
    Q_OBJECT
public:
    explicit IedSimWorkbench(QWidget* parent = nullptr);
    QWidget* Navigation() const { return m_navigation; }
    QWidget* Inspector() const { return m_inspector; }
    iedsim::WorkbenchSession* Session() const { return m_session; }
    QString Context() const;
    void FocusSearch();
    void Shutdown();
    void ObserveFavorites(ObservationService*);
signals:
    void ContextChanged();
    void RequestInspector();
protected:
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    void changeEvent(QEvent*) override;
private:
    void Refresh();
    void Retranslate();
    void Query(bool reset);
    void LocateKey(const QString&);
    void SelectRow(int row, bool force = false);
    void ApplyPolicy();
    void ConfigureGenerator();
    void SubmitValue(bool forceOnly = false);
    void PreviewBatch();
    void UpdateReports();
    void UpdateGoose();
    void UpdateSv();
    void ConfigureSv();
    const iedsim::SvStatus* SelectedSv() const;
    const iedsim::GooseStatus* SelectedGoose() const;
    void UpdateMembers();
    void UpdateDiagnostics();
    void UpdateModelInfo();
    void UpdateImpact(int slot);
    void UpdateControls();
    void Feedback(const QString&);
    void PreviewDraft();

    iedsim::WorkbenchSession* m_session;
    QWidget *m_navigation, *m_inspector;
    QTreeView* m_tree;
    IedSimTree* m_treeModel;
    QTabWidget *m_tabs, *m_inspectorTabs, *m_publications;
    QTableView *m_sv, *m_svChannels;
    IedSimRows *m_svModel, *m_svChannelsModel;
    QLabel* m_svInfo;
    QPushButton *m_svConfigure, *m_svCheck, *m_svStart, *m_svStep, *m_svCycle, *m_svStop;
    QString m_svKey;
    QTableView* m_goose;
    IedSimRows* m_gooseModel;
    QLabel* m_gooseInfo;
    QCheckBox *m_gooseTest, *m_gooseSimulation;
    QPushButton *m_gooseCheck, *m_gooseStart, *m_gooseStop, *m_stopMms;
    QString m_gooseKey;
    QLabel *m_state, *m_message, *m_modelInfo, *m_planInfo, *m_candidateInfo, *m_pageInfo, *m_selectedInfo, *m_selectionSummary, *m_impactInfo, *m_resultInfo, *m_reportInfo, *m_preview;
    QTimer* m_validation;
    QComboBox *m_targets, *m_fc, *m_sets, *m_scope;
    QLineEdit *m_name, *m_filter, *m_value, *m_quality, *m_time, *m_initial, *m_fixed, *m_group, *m_auditFilter;
    QSpinBox *m_port, *m_clients;
    QPushButton *m_controlMapping, *m_generator, *m_generate;
    QCheckBox *m_initialUse, *m_fixedUse, *m_allowWrite, *m_precision, *m_force, *m_override, *m_favorite, *m_auditFrozen, *m_groupRemove;
    QPushButton *m_open, *m_openScene, *m_compile, *m_applyScene, *m_save, *m_saveAs, *m_check, *m_start, *m_stop, *m_cancel;
    QPushButton *m_prev, *m_next, *m_submit, *m_forceCommit, *m_reload, *m_policy, *m_batch, *m_fixedStep, *m_reportPermit, *m_export;
    QTableView *m_values, *m_reports, *m_members, *m_diagnostics, *m_audit, *m_results;
    IedSimRows *m_valuesModel, *m_reportsModel, *m_membersModel, *m_diagnosticsModel, *m_auditModel, *m_resultsModel;
    std::shared_ptr<const iedsim::Model> m_shownModel;
    std::shared_ptr<const SclSnapshot> m_shownCandidate;
    iedsim::RuntimeIdentity m_shownRun, m_editRun;
    iedsim::Page m_shownPage;
    QString m_selectedKey, m_feedback, m_exactKey, m_lastSessionMessage;
    quint64 m_editRevision = 0;
    QVector<int> m_cursors{0};
    int m_cursorIndex = 0;
    bool m_refreshing = false;
};
}
