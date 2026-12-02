#include "ResponsiveDockController.hpp"
#include <DockManager.h>
#include <DockWidget.h>
#include <AutoHideDockContainer.h>
#include <AutoHideTab.h>
#include <DockAreaWidget.h>
#include <QApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QTimer>
#include <QLineEdit>
#include <QLayout>
#include <QLoggingCategory>
#include <QTextEdit>
#include <QPlainTextEdit>
#include <QSplitter>
#include <functional>
namespace iec61850sim {
Q_LOGGING_CATEGORY(DockLayoutLog,"iec61850sim.ui.layout",QtWarningMsg)
void ResponsiveDockController::DefaultColumns(ads::CDockWidget* navigation,ads::CDockWidget* center,ads::CDockWidget* inspector,
    int navigationWidth,int centerWidth,int inspectorWidth)
{
    auto* root=qobject_cast<QSplitter*>(center->dockAreaWidget()->parentWidget());
    while(root && qobject_cast<QSplitter*>(root->parentWidget())) root=qobject_cast<QSplitter*>(root->parentWidget());
    if(root && root->orientation()!=Qt::Horizontal) return;
    std::function<int(QWidget*)> weight=[&](QWidget* widget) {
        if(widget==navigation->dockAreaWidget()) return navigationWidth;
        if(widget==center->dockAreaWidget()) return centerWidth;
        if(widget==inspector->dockAreaWidget()) return inspectorWidth;
        if(auto* splitter=qobject_cast<QSplitter*>(widget)) {
            QList<int> sizes; int total=0;
            for(int index=0;index<splitter->count();++index) {const int value=weight(splitter->widget(index)); sizes<<value; total+=value;}
            splitter->setSizes(sizes); return total;
        }
        return 0;
    };
    if(root) weight(root);
}
ResponsiveDockController::ResponsiveDockController(ads::CDockManager* manager,ads::CDockWidget* navigation,
    ads::CDockWidget* center,ads::CDockWidget* inspector,int version)
    :QObject(manager),m_manager(manager),m_navigation(navigation),m_center(center),m_inspector(inspector),m_version(version)
{
    setObjectName("ResponsiveDockController");
    manager->installEventFilter(this); qApp->installEventFilter(this);
    ConnectSplitters();
    connect(qApp,&QApplication::focusChanged,this,[this](QWidget*,QWidget* now){
        if(now && m_manager->isAncestorOf(now) && !m_inspector->isAncestorOf(now)
            && !m_navigation->isAncestorOf(now)) m_returnFocus=now;
    });
}
ResponsiveDockController::~ResponsiveDockController() { qApp->removeEventFilter(this); }
void ResponsiveDockController::ConnectSplitters()
{
    for(auto* dock:{m_navigation,m_center,m_inspector})
        for(auto* splitter=dock->dockAreaWidget() ? qobject_cast<QSplitter*>(dock->dockAreaWidget()->parentWidget()) : nullptr;
            splitter;splitter=qobject_cast<QSplitter*>(splitter->parentWidget()))
            connect(splitter,&QSplitter::splitterMoved,this,&ResponsiveDockController::UserResized,Qt::UniqueConnection);
}
void ResponsiveDockController::UserResized(int,int)
{
    if(m_changing || m_regular.isEmpty()) return;
    m_userResized=true;
    if(!m_navigation->isAutoHide() && !m_navigation->isFloating()) m_navigationWidth=m_navigation->width();
    if(!m_inspector->isAutoHide() && !m_inspector->isFloating()) m_inspectorWidth=m_inspector->width();
}
bool ResponsiveDockController::eventFilter(QObject* object,QEvent* event)
{
    if(object==m_manager && (event->type()==QEvent::Resize || event->type()==QEvent::Show))
        QTimer::singleShot(0,this,&ResponsiveDockController::Update);
    if(event->type()==QEvent::MouseButtonPress && m_manager->isVisible() && !QApplication::activePopupWidget()) {
        auto* target=qobject_cast<QWidget*>(object);
        if(target && target->objectName()!="ModuleInspector" && target->objectName()!="ModuleNavigation")
            for(auto* dock:{m_inspector,m_navigation})
                if(auto* drawer=dock->autoHideDockContainer(); drawer && drawer->isVisible()
                    && target!=drawer && !drawer->isAncestorOf(target) && target!=dock->sideTabWidget())
                    drawer->collapseView(true);
    }
    if((event->type()==QEvent::KeyPress || event->type()==QEvent::ShortcutOverride) && m_manager->isVisible()
        && static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape) {
        auto* target=qobject_cast<QWidget*>(object);
        if(QApplication::activePopupWidget() || (target && target->window()!=m_manager->window()
            && !m_inspector->isAncestorOf(target) && !m_navigation->isAncestorOf(target)))
            return QObject::eventFilter(object,event);
        for(auto* dock:{m_inspector,m_navigation})
            if(auto* drawer=dock->autoHideDockContainer(); drawer && drawer->isVisible()) {
                auto* target=qobject_cast<QWidget*>(object);
                auto* focus=QApplication::focusWidget();
                if(focus && !drawer->isAncestorOf(focus) && focus!=drawer
                    && (qobject_cast<QLineEdit*>(focus) || qobject_cast<QTextEdit*>(focus) || qobject_cast<QPlainTextEdit*>(focus)))
                    return QObject::eventFilter(object,event);
                if(target && !drawer->isAncestorOf(target) && target!=drawer
                    && (qobject_cast<QLineEdit*>(target) || qobject_cast<QTextEdit*>(target) || qobject_cast<QPlainTextEdit*>(target)))
                    return QObject::eventFilter(object,event);
                if(event->type()==QEvent::ShortcutOverride) {event->accept(); return true;}
                Dismiss(); return true;
            }
    }
    return QObject::eventFilter(object,event);
}
void ResponsiveDockController::Update()
{
    if(m_changing || !m_manager->isVisible()) return;
    const int width=m_manager->width();
    // A newly restored stacked page is briefly shown at QWidget's 100px default.
    // Do not interpret that allocation as the user's narrow-window layout.
    if(width<320 && m_manager->window()->width()>=620) return;
    if(!m_ready) {emit InitializeLayout(); if(!m_ready) return;}
    const bool inspector=width<1440, navigation=width<1120;
    if(m_temporaryInspector && !m_inspector->isAutoHide() && !m_inspector->isFloating())
        m_manager->setProperty("InspectorPinned",true);
    if(m_temporaryNavigation && !m_navigation->isAutoHide() && !m_navigation->isFloating())
        m_manager->setProperty("NavigationPinned",true);
    if(!m_regular.isEmpty() && (!inspector || (m_temporaryNavigation && !navigation))) Normalize();
    if(!inspector) return;
    // A user's floating, tabbed, closed or pinned panel is already an explicit layout.
    // Only adapt ordinary three-column docks; never replace a customized arrangement.
    const auto ordinary=[this](ads::CDockWidget* dock) {
        auto* splitter=dock->dockAreaWidget() ? qobject_cast<QSplitter*>(dock->dockAreaWidget()->parentWidget()) : nullptr;
        return !dock->isFloating() && !dock->isAutoHide() && !dock->isClosed()
            && dock->dockAreaWidget() && dock->dockAreaWidget()!=m_center->dockAreaWidget()
            && dock->dockAreaWidget()->dockWidgetsCount()==1 && splitter && splitter->orientation()==Qt::Horizontal;
    };
    const auto centralSpace=[this,width] {
        const auto panel=[](ads::CDockWidget* dock) {
            return dock->isClosed() || dock->isFloating() ? 0 : dock->isAutoHide() ? 24 : dock->width();
        };
        // The splitter may not have processed its layout request after auto-hide yet.
        return width-panel(m_navigation)-panel(m_inspector)-12;
    };
    qCDebug(DockLayoutLog)<<"responsive"<<m_manager->objectName()<<width
        <<m_navigation->width()<<m_center->width()<<m_inspector->width()<<centralSpace()
        <<"auto"<<m_navigation->isAutoHide()<<m_inspector->isAutoHide()
        <<"temporary"<<m_temporaryNavigation<<m_temporaryInspector
        <<"pinned"<<m_manager->property("NavigationPinned")<<m_manager->property("InspectorPinned")
        <<"ordinary"<<ordinary(m_navigation)<<ordinary(m_inspector);
    if(!m_temporaryInspector && ordinary(m_inspector)
        && (!m_manager->property("InspectorPinned").toBool() || centralSpace()<320)) {
        m_changing=true;
        const int navigationWidth=qBound(220,m_navigation->width(),380);
        if(m_regular.isEmpty()) {
            m_regular=m_manager->saveState(m_version); m_inspectorWidth=m_inspector->width(); m_navigationWidth=m_navigation->width();
        }
        m_inspector->setAutoHide(true,ads::SideBarRight);
        m_inspector->autoHideDockContainer()->setSize(360);
        m_inspector->autoHideDockContainer()->collapseView(true);
        if(m_manager->layout()) m_manager->layout()->activate();
        if(!m_navigation->isAutoHide() && !m_navigation->isFloating() && !m_navigation->isClosed()
            && m_navigation->dockAreaWidget()!=m_center->dockAreaWidget())
            DefaultColumns(m_navigation,m_center,m_inspector,navigationWidth,qMax(1,width-navigationWidth-36),0);
        m_temporaryInspector=true;
        for(auto* dock:m_manager->dockWidgetsMap()) m_temporaryAreas.insert(dock,dock->dockAreaWidget());
        m_changing=false;
    }
    if(navigation && !m_temporaryNavigation && ordinary(m_navigation)
        && (!m_manager->property("NavigationPinned").toBool() || centralSpace()<320)) {
        m_changing=true;
        const int inspectorWidth=qBound(280,m_inspector->width(),520);
        if(m_regular.isEmpty()) {
            m_regular=m_manager->saveState(m_version); m_inspectorWidth=m_inspector->width(); m_navigationWidth=m_navigation->width();
        }
        m_navigation->setAutoHide(true,ads::SideBarLeft);
        m_navigation->autoHideDockContainer()->setSize(280);
        m_navigation->autoHideDockContainer()->collapseView(true);
        if(m_manager->layout()) m_manager->layout()->activate();
        if(!m_inspector->isAutoHide() && !m_inspector->isFloating() && !m_inspector->isClosed()
            && m_inspector->dockAreaWidget()!=m_center->dockAreaWidget())
            DefaultColumns(m_navigation,m_center,m_inspector,0,qMax(1,width-inspectorWidth-36),inspectorWidth);
        m_temporaryNavigation=true;
        for(auto* dock:m_manager->dockWidgetsMap()) m_temporaryAreas.insert(dock,dock->dockAreaWidget());
        m_changing=false;
    }
    ConnectSplitters();
}
void ResponsiveDockController::Normalize()
{
    if(m_regular.isEmpty()) return;
    m_changing=true;
    const bool inspectorOpen=!m_inspector->isClosed(),navigationOpen=!m_navigation->isClosed();
    // Preserve explicit user floating/pinning during the temporary mode.
    const bool inspectorChanged=m_temporaryInspector && !m_inspector->isAutoHide();
    if(inspectorChanged && !m_inspector->isFloating()) m_manager->setProperty("InspectorPinned",true);
    const bool navigationChanged=m_temporaryNavigation && !m_navigation->isAutoHide();
    if(navigationChanged && !m_navigation->isFloating()) m_manager->setProperty("NavigationPinned",true);
    bool changed=m_temporaryAreas.size()!=m_manager->dockWidgetsMap().size();
    for(auto* dock:m_manager->dockWidgetsMap()) if(m_temporaryAreas.value(dock)!=dock->dockAreaWidget()) changed=true;
    if(!inspectorChanged && !navigationChanged && !changed && !m_userResized) {
        m_manager->restoreState(m_regular,m_version);
        m_inspector->toggleView(inspectorOpen); m_navigation->toggleView(navigationOpen);
    } else {
        if(m_temporaryInspector && m_inspector->isAutoHide()) m_inspector->setAutoHide(false);
        if(m_temporaryNavigation && m_navigation->isAutoHide()) m_navigation->setAutoHide(false);
        m_inspector->toggleView(inspectorOpen); m_navigation->toggleView(navigationOpen);
    }
    if((m_userResized || m_manager->property("NavigationPinned").toBool() || m_manager->property("InspectorPinned").toBool())
        && !m_navigation->isFloating() && !m_inspector->isFloating()
        && m_navigation->dockAreaWidget()!=m_center->dockAreaWidget()
        && m_inspector->dockAreaWidget()!=m_center->dockAreaWidget()) {
        if(m_manager->layout()) m_manager->layout()->activate();
        const int navigation=qBound(220,m_userResized ? m_navigationWidth : m_navigation->width(),380);
        const int inspector=inspectorOpen ? qBound(280,m_userResized ? m_inspectorWidth : m_inspector->width(),520) : 0;
        DefaultColumns(m_navigation,m_center,m_inspector,navigation,
            qMax(1,m_manager->width()-navigation-inspector),inspector);
    }
    m_regular.clear(); m_temporaryAreas.clear(); m_temporaryInspector=false; m_temporaryNavigation=false; m_userResized=false; m_changing=false;
}
void ResponsiveDockController::Reset() {
    Normalize(); m_regular.clear(); m_manager->setProperty("InspectorPinned",false); m_manager->setProperty("NavigationPinned",false);
}
void ResponsiveDockController::Open(ads::CDockWidget* dock)
{
    auto* focus=QApplication::focusWidget();
    const QPointer<QWidget> returnFocus=focus && !dock->isAncestorOf(focus) ? focus : m_returnFocus.data();
    dock->toggleView(true); dock->raise();
    if(auto* drawer=dock->autoHideDockContainer()) drawer->collapseView(false);
    dock->widget()->setFocus(Qt::ShortcutFocusReason);
    m_returnFocus=returnFocus;
}
void ResponsiveDockController::OpenInspector() { Open(m_inspector); }
void ResponsiveDockController::ToggleInspector()
{
    if(auto* drawer=m_inspector->autoHideDockContainer()) {
        if(drawer->isVisible()) Dismiss(); else OpenInspector();
    } else if(m_inspector->isClosed()) OpenInspector();
    else m_inspector->toggleView(false);
}
void ResponsiveDockController::OpenNavigation() { Open(m_navigation); }
void ResponsiveDockController::Dismiss()
{
    const QPointer<QWidget> returnFocus=m_returnFocus;
    for(auto* dock:{m_inspector,m_navigation}) if(auto* drawer=dock->autoHideDockContainer()) drawer->collapseView(true);
    if(returnFocus && returnFocus->isVisible()) returnFocus->setFocus(Qt::ShortcutFocusReason);
}
}
