#pragma once
#include <QObject>
#include <QPointer>
#include <QByteArray>
#include <QHash>
namespace ads { class CDockManager; class CDockWidget; class CDockAreaWidget; }
namespace iec61850sim {
class ResponsiveDockController final : public QObject {
    Q_OBJECT
public:
    ResponsiveDockController(ads::CDockManager*,ads::CDockWidget* navigation,
        ads::CDockWidget* center,ads::CDockWidget* inspector,int version);
    ~ResponsiveDockController() override;
    void Update();
    void Normalize();
    void Reset();
    void OpenInspector();
    void ToggleInspector();
    void OpenNavigation();
    void Dismiss();
    void SetReady() { m_ready=true; }
    static void DefaultColumns(ads::CDockWidget*,ads::CDockWidget*,ads::CDockWidget*,int navigation=280,int center=800,int inspector=360);
signals:
    void InitializeLayout();
protected:
    bool eventFilter(QObject*,QEvent*) override;
private:
    void Open(ads::CDockWidget*);
    void ConnectSplitters();
    void UserResized(int,int);
    ads::CDockManager* m_manager;
    ads::CDockWidget* m_navigation;
    ads::CDockWidget* m_center;
    ads::CDockWidget* m_inspector;
    int m_version;
    QByteArray m_regular;
    QHash<ads::CDockWidget*,QPointer<ads::CDockAreaWidget>> m_temporaryAreas;
    QPointer<QWidget> m_returnFocus;
    bool m_changing=false;
    bool m_temporaryInspector=false;
    bool m_temporaryNavigation=false;
    bool m_userResized=false;
    bool m_ready=false;
    int m_navigationWidth=280;
    int m_inspectorWidth=360;
};
}
