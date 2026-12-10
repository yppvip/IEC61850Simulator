#pragma once

#include "modelread/ModelReadConnectionService.hpp"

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
    void SetEvidence(const ModelReadConnectionEvidence& evidence);
    void SetCategory(OnlineCategory category);
    void SetReading(bool reading);
    void InspectSelection();

signals:
    void Detail(const QString& identity, const QString& properties, const QString& evidence);

protected:
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    const OnlineCategoryResult* Category() const;
    void RequestRows();
    void StartFilter();
    void Render();
    void Retranslate();
    void Export(bool csv);

    ModelReadConnectionEvidence m_evidence;
    QFutureWatcher<QVector<int>> m_filter;
    QFutureWatcher<QString> m_export;
    quint64 m_epoch = 0;
    quint64 m_filterEpoch = 0;
    bool m_filterActive = false;
    bool m_filterPending = false;
    std::shared_ptr<std::atomic_bool> m_filterCancel;
    bool m_exportActive = false;
    bool m_reading = false;
    OnlineCategory m_category = OnlineCategory::Model;
    int m_page = 0;
    QVector<int> m_rows;
    QLabel *m_summary, *m_pageLabel, *m_exportNotice;
    QLineEdit* m_find;
    QTableWidget* m_table;
    QPushButton *m_findButton, *m_previous, *m_next, *m_save, *m_saveCsv;
};

} // namespace iec61850sim
