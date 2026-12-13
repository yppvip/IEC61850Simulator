#pragma once

#include "modelread/ModelReadSettingsScl.hpp"
#include "SclInspector.hpp"

#include <QFutureWatcher>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace iec61850sim {

class ModelReadSettingsView final : public QWidget {
    Q_OBJECT
public:
    explicit ModelReadSettingsView(QWidget* parent = nullptr);
    ~ModelReadSettingsView() override;
    void SetOnline(const ModelReadConnectionEvidence& evidence);
    void SetFile(std::shared_ptr<const SclSnapshot> snapshot, bool stale,
        std::optional<ModelReadSclScope> scope);
    void SetScope(std::optional<ModelReadSclScope> scope) { SetFile(m_snapshot, m_stale, std::move(scope)); }
    void InspectSelection();

signals:
    void InspectPageRequested(InspectorPage page);
    void Detail(const QString& identity, const QString& properties, const QString& evidence,
        const QString& source, const QString& units);

protected:
    void changeEvent(QEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    struct QueryResult {
        std::shared_ptr<const SettingFileEvidence> file;
        QVector<int> rows;
        QStringList domains, nodes, constraints;
        QHash<QString, QString> domainNames, nodeNames;
        QHash<int, ModelReadTerm> nodeTerms;
    };
    void Invalidate();
    void RequestRows();
    void StartQuery();
    void Render();
    void Retranslate();
    void Export(bool csv);

    ModelReadConnectionEvidence m_online;
    std::shared_ptr<const SclSnapshot> m_snapshot;
    std::optional<ModelReadSclScope> m_scope;
    bool m_stale = false;
    std::shared_ptr<const SettingFileEvidence> m_file;
    QHash<int, ModelReadTerm> m_nodeTerms;
    QVector<int> m_rows;
    int m_page = 0, m_selected = -1;
    bool m_pending = false;
    quint64 m_generation = 0, m_runningGeneration = 0;
    std::shared_ptr<Scl::TaskControl> m_control;
    QFutureWatcher<QueryResult> m_query;
    QFutureWatcher<QString> m_export;
    bool m_exportActive = false;

    QLabel *m_summary, *m_group, *m_pageLabel, *m_exportNotice;
    QComboBox *m_type, *m_domain, *m_node, *m_constraint, *m_status;
    QLineEdit* m_find;
    QTableWidget* m_table;
    QPushButton *m_previous, *m_next, *m_save, *m_saveCsv;
};

} // namespace iec61850sim
