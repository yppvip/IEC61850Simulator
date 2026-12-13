#pragma once

#include "modelread/ModelReadConnectionService.hpp"
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTextBrowser;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;
class QVBoxLayout;

namespace iec61850sim {
class ModelReadDiscoveryView;
class ModelReadProgressBar;
class ModelReadResultView;
class ModelReadSclView;
class ModelReadSettingsView;
class SclInspector;
struct SclSnapshot;

class ModelReadView final : public QWidget {
    Q_OBJECT
public:
    explicit ModelReadView(QWidget* parent = nullptr);
    QWidget* Navigation() const;
    QWidget* Inspector() const { return m_inspectorPane; }
    QString Context() const;
    void SetSclContext(std::shared_ptr<const SclSnapshot> snapshot, bool stale);

signals:
    void OpenScl();
    void ContextChanged();
    void RequestInspector();

protected:
    void changeEvent(QEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    enum class Route { Address, Discovery, Model, Settings, DataSets, Reports, Goose, Sv, Scl, Count };
    void BuildNavigation();
    void BuildInspector();
    void BuildProgress(QVBoxLayout* outer);
    QWidget* BuildConnectionForm();
    void SelectRoute(Route route);
    void RefreshInterfaces();
    ModelReadEndpoint ConnectionDraft() const;
    void ConnectionChanged();
    void RefreshConnection();
    void RenderProgress();
    void RefreshElapsed();
    void Inspect(const QString& identity, const QString& properties = {}, const QString& evidence = {},
        const QString& source = {}, bool evidenceTable = false);
    void Retranslate();

    ModelReadConnectionService* m_connection;
    Route m_route = Route::Address;
    QTreeWidget* m_navigation;
    QTreeWidgetItem* m_groups[3];
    QTreeWidgetItem* m_routes[int(Route::Count)];
    QWidget* m_inspectorPane;
    SclInspector* m_inspector;
    QLabel* m_identity;
    QTextBrowser *m_properties, *m_evidence, *m_units;
    QPlainTextEdit* m_source;

    QStackedWidget* m_pages;
    QWidget *m_connectionForm, *m_addressPage;
    ModelReadResultView* m_onlineResults;
    ModelReadDiscoveryView* m_discovery;
    ModelReadSclView* m_onlineScl;
    ModelReadSettingsView* m_settingsPage;
    QLabel* m_connectionStatus;
    QComboBox* m_interfaces;
    QLineEdit *m_target, *m_domainScope;
    QSpinBox *m_targetPort, *m_connectionTimeout;
    QPushButton *m_reload, *m_testConnection, *m_readOnline, *m_openScl, *m_continueRead;
    QVector<ModelReadInterface> m_interfaceRows;

    QWidget *m_progressPanel, *m_stepList;
    ModelReadProgressBar* m_progressBar;
    QLabel *m_progressTitle, *m_elapsedLabel, *m_counts;
    QLabel *m_stepTitles[5], *m_stepStates[5];
    QPushButton* m_cancelConnection;
    QTimer* m_elapsedTimer;
    QObject* m_taskOwner = nullptr;
    QUuid m_reviewAfterRead, m_reportedSession;
    ModelReadConnectState m_reportedState = ModelReadConnectState::TestingTcp;
};
}
