#pragma once
#include <QWidget>
#include <QByteArray>
#include <array>
class QListWidget;
namespace ads { class CDockManager; class CDockWidget; }
namespace iec61850sim {
class ResponsiveDockController;
enum class ModuleId { Scl,ModelRead,Simulation,Monitoring,Observation,Settings };
struct ModuleDefinition {
    ModuleId id;
    const char* key;
    const char* title;
    const char* icon;
    const char* navigation;
    const char* description;
};
const std::array<ModuleDefinition,6>& ModuleRegistry();
QString UiShellText(const char*);
// Temporary module content. Protocol pages are delivered by later Task12 stages.
class WorkbenchModule final : public QWidget {
    Q_OBJECT
public:
    explicit WorkbenchModule(const ModuleDefinition&,QWidget* parent=nullptr,
        QWidget* centerContent=nullptr,QWidget* navigationContent=nullptr,QWidget* inspectorContent=nullptr);
    ~WorkbenchModule() override;
    ads::CDockManager* Docks() const { return m_docks; }
    ads::CDockWidget* Center() const { return m_center; }
    QListWidget* Endpoints() const { return m_endpoints; }
    ResponsiveDockController* Responsive() const { return m_responsive; }
    QString ContextSummary() const;
    void SetContextSummary(const QString& value);
    void ResetLayout();
    void SaveLayout();
    void OpenInspector();
    void ToggleInspector();
    void OpenNavigation();
signals:
    void OpenScl();
    void Appearance();
    void ContextChanged();
protected:
    void hideEvent(QHideEvent*) override;
    void showEvent(QShowEvent*) override;
    void changeEvent(QEvent*) override;
private:
    void Retranslate();
    const ModuleDefinition& m_definition;
    ads::CDockManager* m_docks=nullptr;
    ads::CDockWidget* m_navigation=nullptr;
    ads::CDockWidget* m_center=nullptr;
    ads::CDockWidget* m_inspector=nullptr;
    ResponsiveDockController* m_responsive=nullptr;
    QListWidget* m_endpoints=nullptr;
    bool m_customInspector=false;
    QString m_contextSummary;
    QByteArray m_default;
    bool m_defaultColumnsPending=true;
};
}
