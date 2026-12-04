// Included by MainWindowBaselineTest.cpp: exercises the production shell and services.
namespace {
bool ShellVisible(QWidget* widget)
{
    if(!widget || !widget->isVisible()) return false;
    QRect rect(widget->mapToGlobal(QPoint(0,0)),widget->size());
    for(auto* parent=widget->parentWidget();parent;parent=parent->parentWidget())
        rect=rect.intersected(QRect(parent->mapToGlobal(QPoint(0,0)),parent->size()));
    return rect.width()>=qMin(widget->width(),20) && rect.height()>=qMin(widget->height(),20);
}
void ShellCapture(QWidget& window,const QString& name)
{
    const auto directory=qEnvironmentVariable("IEC61850_T122_OUTPUT");
    if(directory.isEmpty()) return;
    QVERIFY(QDir().mkpath(directory));
    // Labels request geometry updates after retranslation/module switching.
    // Capture the settled layout, as the desktop paints it on the next event turn.
    QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    QVERIFY(window.grab().save(directory+'/'+name+".png"));
}
}
void MainWindowBaselineTest::ShellNavigation_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("1600x1000")<<QSize(1600,1000);
    QTest::newRow("1280x800")<<QSize(1280,800);
    QTest::newRow("1000x640")<<QSize(1000,640);
}
void MainWindowBaselineTest::ShellNavigation()
{
    if(!QCoreApplication::arguments().contains("ShellNavigation")) QSKIP("Dedicated Task12ShellWorkflow target");
    using namespace iec61850sim;
    QFETCH(QSize,size);
    QTemporaryDir isolated; QVERIFY(isolated.isValid()); IsolateSettings(isolated.path());
    MainWindow window; window.resize(size); window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
    qInfo()<<"SHELL_SIZE"<<size<<window.size()<<window.devicePixelRatioF();
    auto* host=window.findChild<QStackedWidget*>("ModuleHost");
    auto* outer=window.findChild<ads::CDockManager*>("ApplicationDockManager");
    QVERIFY(host && outer); QCOMPARE(host->count(),6); QCOMPARE(outer->dockWidgetsMap().size(),1);
    const QString prefix=QString::fromLatin1(QTest::currentDataTag());
    for(const auto& definition:ModuleRegistry()) {
        auto* button=window.findChild<QToolButton*>("Rail"+QString::fromLatin1(definition.key));
        QVERIFY(button && ShellVisible(button)); QVERIFY(!button->accessibleName().isEmpty());
        QVERIFY(!button->icon().pixmap(20,20).isNull());
        QTest::mouseClick(button,Qt::LeftButton);
        QTRY_COMPARE(host->currentIndex(),int(definition.id));
        QVERIFY(button->isChecked());
        QVERIFY(ShellVisible(window.findChild<QToolButton*>("ModuleCommands")));
        QVERIFY(ShellVisible(window.findChild<QToolButton*>("ModuleTasks")));
        ShellCapture(window,prefix+'-'+definition.key);
    }
    window.findChild<QAction*>("ShowModuleModelRead")->trigger();
    auto* module=window.findChild<WorkbenchModule*>("ModelReadModule"); QVERIFY(module);
    auto* inspector=module->Docks()->findDockWidget("ModelReadInspectorDock");
    auto* navigation=module->Docks()->findDockWidget("ModelReadNavigationDock");
    QWidget* identity=inspector->widget();
    if(module->Docks()->width()<1440) {
        QTRY_VERIFY(inspector->isAutoHide());
        auto* focus=module->findChild<QPushButton*>("ModuleOpenScl"); QVERIFY(focus); focus->setFocus();
        QTRY_VERIFY(focus->hasFocus());
        window.findChild<QToolButton*>("ModuleInspector")->click();
        QTRY_VERIFY(inspector->autoHideDockContainer()->isVisible()); QCOMPARE(inspector->widget(),identity);
        auto* drawer=inspector->autoHideDockContainer();
        QVERIFY(drawer->width()>=280 && drawer->width()<=520);
        const auto point=drawer->mapTo(module->Docks(),QPoint(0,0));
        QVERIFY(point.x()>=0 && point.x()+drawer->width()<=module->Docks()->width());
        ShellCapture(window,prefix+"-drawer");
        QTest::keyClick(drawer,Qt::Key_Escape);
        QTRY_VERIFY(!drawer->isVisible()); QTRY_VERIFY(focus->hasFocus());
        if(module->Docks()->width()<1120) {
            QTRY_VERIFY(navigation->isAutoHide()); window.findChild<QToolButton*>("ModuleNavigation")->click();
            QTRY_VERIFY(navigation->autoHideDockContainer()->isVisible());
            QTest::keyClick(navigation->autoHideDockContainer(),Qt::Key_Escape);
            QTRY_VERIFY(!navigation->autoHideDockContainer()->isVisible());
        }
    } else {
        QVERIFY(!inspector->isAutoHide());
        QVERIFY(navigation->width()>=220 && navigation->width()<=380);
        QVERIFY(inspector->width()>=280 && inspector->width()<=520);
    }
    window.findChild<QToolButton*>("ModuleCommands")->click();
    auto* commands=window.findChild<QDialog*>("CommandPalette"); QVERIFY(commands && commands->isVisible());
    auto* query=commands->findChild<QLineEdit*>("CommandQuery");
    auto* list=commands->findChild<QListWidget*>("CommandList"); QVERIFY(query && list);
    query->setText("no matching command");
    for(int row=0;row<list->count();++row) QVERIFY(list->item(row)->isHidden());
    query->clear();
    const auto commandRow=[&](const QString& id){for(int i=0;i<list->count();++i)if(list->item(i)->data(Qt::UserRole+1).toString()==id)return i;return -1;};
    const int simulationRow=commandRow("module-Simulation"),monitoringRow=commandRow("module-Monitoring");QVERIFY(simulationRow>=0 && monitoringRow>=0);list->setCurrentRow(simulationRow);
    QTest::keyClick(query,Qt::Key_Down); QCOMPARE(list->currentRow(),monitoringRow);
    ShellCapture(*commands,prefix+"-commands"); QTest::keyClick(query,Qt::Key_Return);
    QTRY_COMPARE(host->currentIndex(),int(ModuleId::Monitoring));
    window.findChild<QToolButton*>("ModuleTasks")->click();
    auto* tasks=window.findChild<QDialog*>("TaskCenter"); QVERIFY(tasks && tasks->isVisible());
    QVERIFY(!tasks->findChild<QPushButton*>("TaskCancelScl")->isEnabled());
    ShellCapture(*tasks,prefix+"-tasks");
    tasks->close();
    window.findChild<QToolButton*>("RailDiagnostics")->click();
    auto* diagnostics=window.findChild<QDialog*>("DiagnosticsPanel"); QVERIFY(diagnostics && diagnostics->isVisible());
    ShellCapture(*diagnostics,prefix+"-diagnostics"); diagnostics->close();
    auto* scl=window.findChild<QAction*>("ShowModuleScl"); scl->trigger();
    QVERIFY(window.findChild<QWidget*>("SclContextBar")->isVisible());
    window.close();
    QSettings settings(QSettings::IniFormat,QSettings::UserScope,"IEC61850Simulator","IEC61850Simulator");
    QCOMPARE(settings.value("MainWindow/DockLayoutVersion").toInt(),2);
    QCOMPARE(settings.value("SclWorkspace/LayoutVersion").toInt(),3);
    QCOMPARE(settings.value("Modules/ModelRead/LayoutVersion").toInt(),1);
    const auto saved=settings.value("Modules/ModelRead/Layout").toByteArray();
    // Runtime auto-hide is not serialized as the user's regular layout.
    QVERIFY(module->Docks()->restoreState(saved,1)); QVERIFY(!inspector->isAutoHide()); QVERIFY(!navigation->isAutoHide());
}
void MainWindowBaselineTest::ShellIsolation()
{
    if(!QCoreApplication::arguments().contains("ShellIsolation")) QSKIP("Dedicated Task12ShellWorkflow target");
    using namespace iec61850sim;
    QTemporaryDir isolated; QVERIFY(isolated.isValid()); IsolateSettings(isolated.path());
    MainWindow window; window.resize(1600,1000); window.show();
    auto* service=window.findChild<SclAnalysisService*>(); service->Open(QStringLiteral(SCL_FIXTURE_DIR "/Task8Voltage.scd"));
    QTRY_COMPARE(service->state(),SclAnalysisService::State::Ready);
    const auto snapshot=service->snapshot();
    auto* scope=window.findChild<QComboBox*>("SclTaskIed"); scope->setCurrentIndex(1);
    auto* tasks=window.findChild<QTreeWidget*>("SclTaskTree");
    const auto routes=tasks->findItems(QStringLiteral("报告上送"),Qt::MatchExactly|Qt::MatchRecursive); QCOMPARE(routes.size(),1);
    tasks->setCurrentItem(routes.front());
    auto* table=window.findChild<QTableView*>("SclMmsResults"); QVERIFY(table);
    QTRY_VERIFY(table->model()->rowCount()>0); table->setCurrentIndex(table->model()->index(0,0));
    const auto selected=table->currentIndex().data(Qt::UserRole); const int ied=scope->currentIndex();
    auto* sclDocks=window.findChild<ads::CDockManager*>("SclDockManager");
    auto* inspector=sclDocks->findDockWidget("SclInspectorDock"); inspector->toggleView(true); inspector->setFloating();
    QTRY_VERIFY(inspector->floatingDockContainer() && inspector->floatingDockContainer()->isVisible());
    auto* floating=inspector->floatingDockContainer();
    for(int index=1;index<6;++index) {
        window.findChild<QAction*>("ShowModule"+QString::fromLatin1(ModuleRegistry()[index].key))->trigger();
        QTRY_VERIFY(!floating->isVisible()); QCOMPARE(service->snapshot(),snapshot);
    }
    window.findChild<QAction*>("ShowModuleScl")->trigger(); QTRY_VERIFY(floating->isVisible());
    QCOMPARE(scope->currentIndex(),ied); QCOMPARE(table->currentIndex().data(Qt::UserRole),selected);
    if(auto* preferences=qApp->findChild<AppSettings*>()) {
        const auto theme=preferences->Theme(), language=preferences->Language();
        QVERIFY(preferences->SetTheme(theme=="dark" ? "light" : "dark"));
        QVERIFY(preferences->SetLanguage(language=="zh" ? "en" : "zh"));
        QCOMPARE(service->snapshot(),snapshot); QCOMPARE(scope->currentIndex(),ied);
        QCOMPARE(table->currentIndex().data(Qt::UserRole),selected);
        QVERIFY(floating->isVisible());
        QVERIFY(preferences->SetTheme(theme)); QVERIFY(preferences->SetLanguage(language));
    }
    window.findChild<QAction*>("ResetDockLayout")->trigger(); QVERIFY(!inspector->isFloating()); QCOMPARE(service->snapshot(),snapshot);
    // Hold a real task query in the global pool, hide its module, then release it.
    // The hidden result must be rejected and the same scope resumed on return.
    auto* browser=window.findChild<SclTaskBrowser*>(); auto* pool=QThreadPool::globalInstance();
    QTRY_COMPARE(pool->activeThreadCount(),0);
    struct HeldPool {
        QThreadPool* pool; int workers; QSemaphore started,gate; QFuture<void> future; bool released=false;
        explicit HeldPool(QThreadPool* value):pool(value),workers(value->maxThreadCount()) {
            pool->setMaxThreadCount(1); future=QtConcurrent::run([this]{started.release();gate.acquire();});
        }
        void Release() {if(!released){released=true;gate.release();future.waitForFinished();}}
        ~HeldPool(){Release();pool->waitForDone(5000);pool->setMaxThreadCount(workers);}
    } held(pool);
    QVERIFY(held.started.tryAcquire(1,5000));
    SclTaskBrowser::Location pendingLocation; pendingLocation.page=SclTaskPages::Signals;
    browser->RestoreLocation(pendingLocation); QTest::qWait(230);
    QCOMPARE(browser->View()->Table()->model()->rowCount(),0);
    window.findChild<QAction*>("ShowModuleSimulation")->trigger(); held.Release();
    QTest::qWait(60); QCOMPARE(browser->View()->Table()->model()->rowCount(),0);
    window.findChild<QAction*>("ShowModuleScl")->trigger();
    QTRY_VERIFY(browser->View()->Table()->model()->rowCount()>0); QCOMPARE(service->snapshot(),snapshot);
    window.findChild<QAction*>("ShowModuleMonitoring")->trigger();
    auto* mon=window.findChild<WorkbenchModule*>("MonitoringModule");
    auto* monInspector=mon->Docks()->findDockWidget("MonitoringInspectorDock"); monInspector->toggleView(false);
    window.findChild<QAction*>("ShowModuleSimulation")->trigger();
    auto* sim=window.findChild<WorkbenchModule*>("SimulationModule");
    auto* nav=sim->Docks()->findDockWidget(QStringLiteral("服务器")); sim->Responsive()->Normalize();
    sim->Docks()->addDockWidget(ads::CenterDockWidgetArea,nav,sim->Center()->dockAreaWidget());
    window.findChild<QAction*>("ResetDockLayout")->trigger();
    QVERIFY(nav->dockAreaWidget()!=sim->Center()->dockAreaWidget()); QVERIFY(monInspector->isClosed());
    window.findChild<QAction*>("ShowModuleMonitoring")->trigger(); window.close();
    {MainWindow restored; restored.show(); QCOMPARE(restored.findChild<QStackedWidget*>("ModuleHost")->currentIndex(),int(ModuleId::Monitoring));}
}
void MainWindowBaselineTest::ShellMigration()
{
    if(!QCoreApplication::arguments().contains("ShellMigration")) QSKIP("Dedicated Task12ShellWorkflow target");
    using namespace iec61850sim;
    QTemporaryDir isolated; QVERIFY(isolated.isValid()); IsolateSettings(isolated.path());
    QSettings settings(QSettings::IniFormat,QSettings::UserScope,"IEC61850Simulator","IEC61850Simulator");
    for(int mode=0;mode<3;++mode) {
        settings.clear();
        const QByteArray original=mode==0 ? "old layout" : "damaged ADS state";
        for(const auto& entry:{QPair<QString,int>{"MainWindow",2},{"SclWorkspace",3},{"Modules/ModelRead",1}}) {
            const bool outer=entry.first=="MainWindow"; const auto key=outer ? "DockLayout" : "Layout";
            settings.setValue(entry.first+'/'+key,original);
            settings.setValue(entry.first+'/'+(outer ? "DockLayoutVersion" : "LayoutVersion"),mode==0 ? entry.second-1 : entry.second);
            settings.setValue(entry.first+'/'+(outer ? "DockLayoutSha256" : "LayoutSha256"),
                mode==1 ? QByteArray("bad checksum") : QCryptographicHash::hash(original,QCryptographicHash::Sha256));
        }
        settings.sync();
        {MainWindow window; window.show();
            QVERIFY(window.findChild<QLabel*>("LayoutFallbackNotice")->isVisible());
            QCOMPARE(window.findChildren<QLabel*>("LayoutFallbackNotice").size(),1);
            QCOMPARE(window.findChild<ads::CDockManager*>("ApplicationDockManager")->dockWidgetsMap().size(),1);
            for(const auto& definition:ModuleRegistry()) {
                window.findChild<QAction*>("ShowModule"+QString::fromLatin1(definition.key))->trigger();
                QCOMPARE(window.findChild<QStackedWidget*>("ModuleHost")->currentIndex(),int(definition.id));
            }
            window.close();
        }
        settings.sync(); int copies=0;
        for(const auto& key:settings.allKeys()) if(key.startsWith("UiLayoutBackups/") && (key.endsWith("/Original/Layout") || key.endsWith("/Original/DockLayout"))) {
            QCOMPARE(settings.value(key).toByteArray(),original); ++copies;
        }
        QCOMPARE(copies,3);
        {MainWindow restored; restored.show(); QVERIFY(!restored.findChild<QLabel*>("LayoutFallbackNotice")->isVisible());}
    }
}
void MainWindowBaselineTest::ShellUserLayout()
{
    if(!QCoreApplication::arguments().contains("ShellUserLayout")) QSKIP("Dedicated Task12ShellWorkflow target");
    using namespace iec61850sim;
    QTemporaryDir isolated; QVERIFY(isolated.isValid()); IsolateSettings(isolated.path());
    {
        MainWindow window; window.resize(1280,800); window.show();
        window.findChild<QAction*>("ShowModuleModelRead")->trigger();
        auto* module=window.findChild<WorkbenchModule*>("ModelReadModule");
        auto* navigation=module->Docks()->findDockWidget("ModelReadNavigationDock");
        auto* inspector=module->Docks()->findDockWidget("ModelReadInspectorDock");
        QTRY_VERIFY(inspector->isAutoHide());
        auto* splitter=qobject_cast<QSplitter*>(navigation->dockAreaWidget()->parentWidget()); QVERIFY(splitter);
        auto* handle=splitter->handle(1); QVERIFY(handle && handle->isVisible());
        const int initial=navigation->width(); const auto point=handle->rect().center();
        QTest::mousePress(handle,Qt::LeftButton,Qt::NoModifier,point);
        QTest::mouseMove(handle,point+QPoint(70,0));
        QTest::mouseRelease(handle,Qt::LeftButton,Qt::NoModifier,point+QPoint(70,0));
        QTRY_VERIFY(navigation->width()>initial+20);
        const int adjusted=navigation->width(); module->Responsive()->Normalize();
        QVERIFY2(qAbs(navigation->width()-adjusted)<=8,qPrintable(QStringLiteral("User width %1 restored as %2").arg(adjusted).arg(navigation->width())));
        window.resize(1000,640); module->Responsive()->Update(); QTRY_VERIFY(navigation->isAutoHide());
        navigation->setAutoHide(false); module->Responsive()->Normalize(); module->Responsive()->Update();
        QVERIFY(module->Docks()->property("NavigationPinned").toBool()); QVERIFY(!navigation->isAutoHide());
        qInfo()<<"USER_PIN_BEFORE_SAVE"<<module->Docks()->width()<<navigation->width()<<module->Center()->width()<<inspector->width();
        window.close();
    }
    {
        MainWindow restored; restored.resize(1000,640); restored.show();
        auto* module=restored.findChild<WorkbenchModule*>("ModelReadModule"); QVERIFY(module);
        auto* navigation=module->Docks()->findDockWidget("ModelReadNavigationDock");
        QVERIFY(module->Docks()->property("NavigationPinned").toBool());
        QTest::qWait(30);
        qInfo()<<"USER_PIN_RESTORED"<<module->Docks()->width()<<navigation->width()<<module->Center()->width()<<navigation->isAutoHide();
        QVERIFY(!navigation->isAutoHide());
        restored.findChild<QAction*>("ResetDockLayout")->trigger();
        QVERIFY(!module->Docks()->property("NavigationPinned").toBool()); QTRY_VERIFY(navigation->isAutoHide());
    }
}
