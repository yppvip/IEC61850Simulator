#pragma once

#include "modelread/ModelReadSclEvidence.hpp"
#include "SclInspector.hpp"

#include <QFutureWatcher>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace iec61850sim {

class ModelReadResultView final : public QWidget {
    Q_OBJECT
public:
    explicit ModelReadResultView(QWidget* parent = nullptr);
    ~ModelReadResultView() override;
    void SetEvidence(const ModelReadConnectionEvidence& evidence);
    void SetFile(std::shared_ptr<const SclSnapshot> snapshot, bool stale, std::optional<ModelReadSclScope> scope);
    void SetScope(std::optional<ModelReadSclScope> scope) { SetFile(m_snapshot, m_stale, std::move(scope)); }
    void SetCategory(OnlineCategory category);
    void SetReading(bool reading);
    void InspectSelection();

signals:
    void InspectPageRequested(InspectorPage page);
    void Detail(const QString& identity, const QString& properties, const QString& evidence, const QString& source);

protected:
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    struct QueryResult {
        QVector<int> rows;
        ModelReadDescriptionPage descriptions;
        QHash<ModelReadDataSetKey, Scl::NodeId> dataSets;
    };
    const OnlineCategoryResult* Category() const;
    void RequestRows();
    void RequestPage();
    void StartFilter();
    void Render();
    void Retranslate();
    void Export(bool csv);

    ModelReadConnectionEvidence m_evidence;
    std::shared_ptr<const SclSnapshot> m_snapshot;
    std::optional<ModelReadSclScope> m_scope;
    bool m_stale = false;
    ModelReadDescriptionPage m_descriptions;
    QHash<ModelReadDataSetKey, Scl::NodeId> m_dataSets;
    QFutureWatcher<QueryResult> m_filter;
    QFutureWatcher<QString> m_export;
    quint64 m_epoch = 0;
    quint64 m_filterEpoch = 0;
    bool m_filterActive = false;
    bool m_filterPending = false;
    std::shared_ptr<Scl::TaskControl> m_filterTask;
    bool m_exportActive = false;
    bool m_reading = false;
    OnlineCategory m_category = OnlineCategory::Model;
    int m_page = 0;
    QString m_query;
    QVector<int> m_rows;
    QLabel *m_summary, *m_pageLabel, *m_exportNotice;
    QLineEdit* m_find;
    QTableWidget* m_table;
    QPushButton *m_findButton, *m_previous, *m_next, *m_save, *m_saveCsv;
};

} // namespace iec61850sim
