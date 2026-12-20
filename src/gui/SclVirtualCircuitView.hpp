#pragma once

#include "SclVirtualCircuitPresentation.hpp"
#include "SclUnitQuerySession.hpp"
#include <QSet>
#include <QPointF>
#include <QTimer>
#include <QWidget>

class QCheckBox;
class QAction;
class QComboBox;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTableView;
class QTextBrowser;

namespace iec61850sim {
class SclVirtualTableModel;
class SclTableInteraction;

class SclVirtualCircuitView final : public QWidget {
    Q_OBJECT
public:
    struct Location {
        QByteArray sha256;
        SclVirtualRequest request;
        std::optional<SclVirtualRowKey> selected, top;
        int column = 0, topOffset = 0, horizontal = 0;
        Scl::NodeId source = Scl::NoNode;
        bool graph = false;
        double graphScale = 0;
        QPointF graphCenter;
        bool advanced = false;
    };
    explicit SclVirtualCircuitView(QWidget* parent = nullptr);
    ~SclVirtualCircuitView() override;
    void SetContext(std::shared_ptr<const SclSnapshot>, Scl::NodeId);
    void Open(SclVirtualPageKind kind, bool graph = false, std::optional<SclVirtualService> service = {},
        SclVirtualKey key = {});
    Location CurrentLocation() const;
    void RestoreLocation(const Location&);
    void Cancel();
    void Resume();
    QWidget* Inspector() const;
    QWidget* EvidencePanel() const;
    QTableView* Table() const { return m_table; }
    std::shared_ptr<const SclVirtualPage> Result() const { return m_result; }
    std::shared_ptr<const SclUnitPresentation> Units() const;
    QString SelectionTitle() const;
    QString ScopeTitle() const;
    Scl::NodeId OpenedSource() const { return m_source; }
    Scl::NodeId SelectedNode() const;
    bool IsNavigating() const { return m_navigating; }
    bool HasSelection() const;
    void ExportTo(const QString& path, bool allMatches);
    void OpenUnitSource(Scl::NodeId node);

signals:
    void BeforeNavigate();
    void Navigated();
    void LocationUpdated();
    void RecordSelected();
    void OpenEvidence();
    void ShowInspector();
    void ExportFinished(const QString& error);
    void FocusRequested(int ied);
    void BaseRuleRequested(const QString& rule);

protected:
    void hideEvent(QHideEvent*) override;
    void showEvent(QShowEvent*) override;
    void changeEvent(QEvent*) override;

private:
    struct Delivery {
        std::shared_ptr<const SclVirtualPage> page;
        std::vector<SclVirtualRowPresentation> rows;
        SclVirtualSummary summary;
        SclVirtualGraphPlan graph;
    };
    void BuildControls();
    void Navigate(SclVirtualRequest, bool graph);
    void RestoreControls();
    void PopulateScope();
    void ChangeScope(int level);
    void ChangeFilters();
    void Run(bool preserve = false);
    void Start();
    void ClearResult();
    void CancelWork();
    void UpdateStatus();
    void UpdateActions();
    void SelectRow(int row, bool restoring = false);
    void ShowSelection();
    void ShowSource(Scl::NodeId node);
    void Trace();
    void SameSignal();
    void ShowGraph();
    void DrawGraph();
    void HighlightGraph();
    void RequestExport(bool allMatches);
    void RequestUnits(Scl::NodeId member, int ordinal);
    int SelectedRow() const;
    int Locate(const std::optional<SclVirtualRowKey>& key) const;

    std::shared_ptr<const SclSnapshot> m_snapshot;
    Scl::NodeId m_ied = Scl::NoNode, m_source = Scl::NoNode;
    SclVirtualRequest m_request;
    std::optional<Location> m_restore;
    std::optional<Location> m_hidden;
    std::optional<SclVirtualRequest> m_pending;
    std::shared_ptr<Scl::TaskControl> m_active, m_export;
    std::shared_ptr<const SclVirtualPage> m_result;
    std::optional<SclVirtualRowKey> m_selected;
    SclVirtualSummary m_summary;
    SclVirtualGraphPlan m_graphPlan;
    SclVirtualScope m_scopeOptions;
    QHash<QString,int> m_columnWidths;
    SclUnitQuerySession m_units;
    quint64 m_generation = 0, m_unitGeneration = 0;
    Scl::NodeId m_unitMember = Scl::NoNode;
    Scl::NodeId m_unitSourceToRestore = Scl::NoNode;
    QSet<Scl::NodeId> m_evidenceNodes;
    QString m_baseRule;
    bool m_graphMode = false, m_navigating = false, m_updating = false, m_dirty = true, m_suspended = false, m_scopeReady = false;
    QTimer m_delay;
    QComboBox *m_route, *m_ap, *m_server, *m_ld, *m_ln, *m_sender, *m_receiver;
    QComboBox *m_direction, *m_service, *m_state, *m_severity, *m_declaredService;
    QCheckBox* m_self;
    QLineEdit* m_filter;
    QLabel *m_status, *m_scopeLabel, *m_graphStatus, *m_summaryLabel, *m_pageLabel;
    QPushButton *m_prev, *m_next, *m_trace, *m_sameSignal, *m_graphButton, *m_original, *m_clear, *m_cancel,
        *m_exportButton, *m_coverage, *m_zoomIn, *m_zoomOut, *m_fit, *m_advancedButton;
    QAction *m_exportPage, *m_exportAll;
    QWidget* m_advanced;
    QStackedWidget* m_body;
    QTableView* m_table = nullptr;
    SclVirtualTableModel* m_model = nullptr;
    SclTableInteraction* m_interaction;
    QTextBrowser *m_properties, *m_evidence;
    QGraphicsView* m_graph = nullptr;
    QGraphicsScene* m_scene = nullptr;
};
}
