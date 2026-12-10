#pragma once
#include "ModelReadService.hpp"
#include "ConnectionProfileStore.hpp"
#include "modelread/ModelReadConnectionService.hpp"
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
class QTabWidget;
namespace iec61850sim {
class SclInspector;
class ModelReadResultView;
class ModelReadDiscoveryView;
class ModelReadSclView;
struct SclSnapshot;
class ModelReadView final : public QWidget {
    Q_OBJECT
public:
    explicit ModelReadView(QWidget* parent=nullptr,ConnectionProfileStore* profiles=nullptr);
    QWidget* Navigation() const;
    QWidget* Inspector() const { return m_inspectorPane; }
    ModelReadService* Service() const { return m_service; }
    QString Context() const;
    bool ShowingConnection() const;
    void SetSclContext(std::shared_ptr<const SclSnapshot> snapshot, bool stale);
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
    void AddConnectionPage();
    void RefreshInterfaces();
    void RefreshConnection();
    ModelReadEndpoint ConnectionDraft() const;
    ModelReadResult Viewed() const;
    ModelReadExportOptions Options() const;
    ModelReadService* m_service;
    ModelReadConnectionService* m_connection;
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
    QWidget* m_connectionPage = nullptr;
    QTabWidget* m_onlineTabs = nullptr;
    ModelReadResultView* m_onlineResults = nullptr;
    ModelReadDiscoveryView* m_discovery = nullptr;
    ModelReadSclView* m_onlineScl = nullptr;
    QLabel *m_demoBanner = nullptr, *m_connectionStatus = nullptr;
    QComboBox* m_interfaces = nullptr;
    QLineEdit* m_target = nullptr;
    QSpinBox *m_targetPort = nullptr, *m_connectionTimeout = nullptr;
    QPushButton *m_testConnection = nullptr, *m_readOnline = nullptr, *m_cancelConnection = nullptr;
    QVector<ModelReadInterface> m_interfaceRows;
};
}
