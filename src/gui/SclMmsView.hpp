#pragma once
#include "SclAnalysisService.hpp"
#include <QWidget>
#include <QTimer>
#include <optional>

class QTableView; class QLabel; class QLineEdit; class QComboBox;
class QPushButton; class QGraphicsView; class QGraphicsScene;
class QToolButton;
class QHBoxLayout;
class QVBoxLayout;
namespace iec61850sim {
class SclMmsTableModel;
class SclTableInteraction;
class SclUnitButton;
class SclMmsView final : public QWidget {
    Q_OBJECT
public:
    struct Location {
        std::shared_ptr<const SclSnapshot> snapshot;
        SclMmsRequest request;
        std::optional<SclMmsKey> selected, top;
        int column = 0, topOffset = 0;
        QString field, topField;
        int fieldOffset = 0;
        int horizontal = 0, fieldHorizontal = 0;
        Scl::NodeId viewIed = Scl::NoNode;
        bool inspectorVisible = true;
        bool selectionVisible = true, fieldVisible = true;
        // Business ancestry is part of the workspace history, never another back stack.
        std::shared_ptr<const Location> parent, searchOrigin;
    };
    explicit SclMmsView(QWidget* parent = nullptr);
    ~SclMmsView() override;
    QWidget* Inspector() const { return m_inspector; }
    QWidget* EvidencePanel() const { return m_evidencePanel; }
    std::shared_ptr<const SclUnitPresentation> Units() const;
    quint64 ContextRevision() const { return m_epoch; }
    QString SelectionTitle() const;
    void SetContext(std::shared_ptr<const SclSnapshot>, Scl::NodeId);
    void Open(SclMmsQueryKind);
    bool OpenRelated(SclMmsQueryKind);
    void OpenNode(Scl::NodeId);
    void OpenAttributeTarget(Scl::NodeId, bool inspectorVisible);
    void OpenCheckedTarget(const SclMmsRow&);
    Location CurrentLocation() const;
    void RestoreLocation(const Location&);
    void Cancel();
    void SetHistoryEnabled(bool back, bool forward);
    void SetInspectorVisible(bool visible) { m_inspectorVisible = visible; }
    QTableView* Table() const { return m_table; }
    QTableView* Fields() const { return m_fields; }
    std::shared_ptr<const SclMmsResult> Result() const { return m_result; }
    std::optional<SclMmsKey> Selected() const { return m_selected; }
    std::shared_ptr<const SclObjectEvidence> ObjectEvidence() const {
        return m_detail && m_selected && m_detail->request.key == *m_selected ? m_detail->objectEvidence : nullptr;
    }
    bool IsNavigating() const { return m_navigating; }
signals:
    void BeforeNavigate();
    void Navigated();
    void LocationUpdated();
    void RecordSelected();
    void SelectedNode(int node);
    void OpenEvidence(int node, const QString& label);
    void ScopeRequested(int ied);
    void ShowInspector();
    void ExportIssues();
    void HistoryRequested(int direction);
    void RestoreInspector(bool visible);
    void GeometryChanged();
private:
    void hideEvent(QHideEvent*) override;
    void showEvent(QShowEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void Navigate(SclMmsRequest);
    void Commit(Location);
    void ChangePage(int offset);
    void ChangeFilter(const QString& text, const QString& fc);
    void OpenAncestor(std::shared_ptr<const Location>);
    void CompleteRestore();
    void UpdateNavigation();
    void EnsureParent();
    QString PageLabel(const Location&, bool selection = true) const;
    void Run();
    void ApplyList();
    void Select(int row, bool navigate);
    const SclMmsRow* SelectedRow() const;
    void Detail();
    void ApplyDetail();
    void SetupObjectEvidence(QVBoxLayout*);
    void ResetObjectEvidence();
    void QueryDataSets();
    void ApplyDataSets();
    void RenderObjectEvidence();
    void OpenDataSets(bool currentOnly);
    void UpdateActions();
    void OpenSource();
    void OpenRowSource();
    void Continue(SclMmsQueryKind);
    void RenderGraph();
    void Coverage();
    bool m_applying = false;
    bool m_navigating = false;
    bool m_inspectorVisible = true;
    quint64 m_epoch = 0, m_pathEpoch = 0;
    std::shared_ptr<const Location> m_parent, m_searchOrigin;
    std::vector<std::shared_ptr<const Location>> m_ancestors;
    std::shared_ptr<const SclSnapshot> m_snapshot;
    Scl::NodeId m_ied = Scl::NoNode;
    SclMmsRequest m_request;
    std::optional<SclMmsKey> m_selected;
    std::optional<Location> m_restore;
    std::shared_ptr<const SclMmsResult> m_result, m_detail;
    SclMmsQuerySession m_list, m_details;
    SclMmsQuerySession m_relations;
    std::shared_ptr<const SclMmsResult> m_dataSets;
    quint64 m_relationRequest = 0;
    QLabel* m_objectSummary = nullptr;
    QLabel* m_fieldEvidence = nullptr;
    SclUnitButton* m_unitButton = nullptr;
    QToolButton *m_dataSetSource = nullptr, *m_instanceSource = nullptr, *m_typeSource = nullptr, *m_composition = nullptr;
    SclTableInteraction *m_tableInteraction = nullptr, *m_fieldInteraction = nullptr;
    QTimer m_delay;
    SclMmsTableModel *m_model, *m_fieldModel;
    QTableView *m_table, *m_fields;
    QWidget* m_inspector;
    QWidget* m_evidencePanel = nullptr;
    QLabel *m_title, *m_status, *m_fieldTitle;
    QComboBox* m_route;
    QLineEdit* m_filter;
    QLineEdit* m_global;
    QPushButton *m_previous, *m_next, *m_open, *m_source;
    QPushButton *m_back, *m_forward, *m_up, *m_searchReturn;
    QToolButton* m_pathMenu = nullptr;
    QToolButton* m_compactSearch = nullptr;
    QHBoxLayout *m_pathLayout = nullptr, *m_controlsLayout = nullptr;
    bool m_compactPaths = false;
    QString m_navigationSignature;
    const Location *m_renderedParent = nullptr, *m_renderedOrigin = nullptr;
    QToolButton* m_actions;
    QGraphicsView* m_graph;
    QGraphicsScene* m_scene;
};
}
