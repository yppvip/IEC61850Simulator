#pragma once
#include "ModelReadService.hpp"
#include "ConnectionProfileStore.hpp"
#include <QWidget>
class QListWidget;
class QComboBox;
class QLineEdit;
class QSpinBox;
class QStackedWidget;
class QLabel;
class QPushButton;
class QProgressBar;
class QTableWidget;
class QTreeWidget;
class QPlainTextEdit;
class QTextBrowser;
class QCheckBox;
namespace iec61850sim {
class SclInspector;
class ModelReadView final : public QWidget {
    Q_OBJECT
public:
    explicit ModelReadView(QWidget* parent=nullptr,ConnectionProfileStore* profiles=nullptr);
    QWidget* Navigation() const;
    QWidget* Inspector() const { return m_inspectorPane; }
    ModelReadService* Service() const { return m_service; }
    QString Context() const;
signals:
    void OpenScl();
    void ContextChanged();
protected:
    void changeEvent(QEvent*) override;
    void showEvent(QShowEvent*) override;
private:
    void Refresh();
    void Retranslate();
    void Start();
    void RefreshPreview();
    void Inspect(const QString& identity,const QString& properties,const QString& evidence);
    ModelReadResult Viewed() const;
    ModelReadExportOptions Options() const;
    ModelReadService* m_service;
    ConnectionProfileStore* m_profileStore;
    QListWidget* m_navigation;
    QWidget* m_inspectorPane;
    SclInspector* m_inspector;
    QTextBrowser *m_properties,*m_evidence,*m_units;
    QPlainTextEdit* m_source;
    QLabel *m_identity,*m_status,*m_exportState,*m_scope,*m_diffEmpty;
    QComboBox *m_profiles,*m_scenario,*m_edition,*m_namespace;
    QLineEdit *m_name,*m_host,*m_comparison;
    QSpinBox *m_port,*m_timeout;
    QStackedWidget* m_pages;
    QProgressBar* m_progress;
    QTableWidget *m_steps,*m_differences;
    QTreeWidget* m_catalogue;
    QPlainTextEdit* m_preview;
    QPushButton *m_start,*m_pause,*m_resume,*m_cancel,*m_retry,*m_export,*m_report;
    QCheckBox *m_structure,*m_dataSets,*m_reports;
    QVector<ConnectionProfile> m_profileData;
    QUuid m_viewedHistory;
    ModelReadResult m_rendered;
    QString m_inspection;
};
}
