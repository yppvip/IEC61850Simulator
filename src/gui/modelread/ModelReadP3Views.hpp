#pragma once

#include "modelread/ModelReadDiscovery.hpp"
#include "modelread/ModelReadSclComparison.hpp"
#include <QWidget>
#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace iec61850sim {

class ModelReadDiscoveryView final : public QWidget {
    Q_OBJECT
public:
    explicit ModelReadDiscoveryView(QWidget* parent = nullptr);
    void SetContext(const ModelReadEndpoint& draft, bool busy);
    bool Active() const { return m_service.Active(); }

signals:
    void TargetSelected(const QString& ip);
    void ActivityChanged();

protected:
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void Render();
    void Retranslate();
    ModelReadDiscovery m_service;
    ModelReadEndpoint m_draft;
    QVector<DiscoveryTarget> m_preview;
    bool m_busy = false, m_invalid = false, m_started = false;
    QLabel *m_guide, *m_source, *m_status;
    QLineEdit *m_low, *m_high;
    QPushButton *m_check, *m_start, *m_cancel, *m_select;
    QTableWidget* m_table;
};

class ModelReadSclView final : public QWidget {
    Q_OBJECT
public:
    explicit ModelReadSclView(QWidget* parent = nullptr);
    ~ModelReadSclView() override;
    void SetSnapshot(std::shared_ptr<const SclSnapshot> snapshot, bool stale);
    void SetOnline(const ModelReadConnectionEvidence& online, bool busy);
    void InspectSelection();
    std::optional<ModelReadSclScope> SelectedScope() const;

signals:
    void OpenScl();
    void TargetSelected(const QString& ip);
    void Detail(const QString& identity, const QString& properties, const QString& evidence, const QString& source);
    void ScopeChanged();

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    struct IndexedResult {
        ModelReadComparison model;
        std::array<QVector<int>, int(OnlineCategory::Count)> all, differences;
    };
    const ModelReadSclScope* Scope() const;
    void LoadCandidates();
    void Compare();
    void ClearComparison();
    void Retranslate();
    void Render();
    const QVector<int>& RowIndices() const;

    std::shared_ptr<const SclSnapshot> m_snapshot;
    ModelReadConnectionEvidence m_online;
    ModelReadSclCandidates m_candidates;
    IndexedResult m_result;
    QFutureWatcher<ModelReadSclCandidates> m_scopeWorker;
    QFutureWatcher<IndexedResult> m_compareWorker;
    std::shared_ptr<std::atomic_bool> m_scopeCancel, m_compareCancel;
    bool m_stale = false, m_busy = false, m_loaded = false, m_compared = false, m_userCanceled = false;
    int m_page = 0;
    QLabel *m_file, *m_status, *m_pageLabel;
    QComboBox *m_scopes, *m_category;
    QCheckBox* m_onlyDifferences;
    QPushButton *m_open, *m_target, *m_compare, *m_cancel, *m_previous, *m_next;
    QTableWidget* m_table;
};

} // namespace iec61850sim
