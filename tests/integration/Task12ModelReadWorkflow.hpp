// Dedicated production-module integration; no real engineering or protocol data.
#include <QTcpServer>
#include <QTabBar>
#include <QTabWidget>
#ifdef IEC61850_ENABLE_MODEL_READ_UI_TEST
#include "iec61850_dynamic_model.h"
#include "iec61850_server.h"
#endif
void MainWindowBaselineTest::ModelReadWorkflow_data() {
    QTest::addColumn<QSize>("size");QTest::newRow("normal")<<QSize(1280,800);QTest::newRow("short")<<QSize(1000,640);
}
void MainWindowBaselineTest::ModelReadWorkflow() {
    if(!QCoreApplication::arguments().contains("ModelReadWorkflow"))QSKIP("Dedicated T12.5 workflow");
    using namespace iec61850sim;QFETCH(QSize,size);
    QTemporaryDir temporary;QVERIFY(temporary.isValid());IsolateSettings(temporary.path());
    MainWindow window;window.resize(size);window.show();
    auto* scl=window.findChild<SclAnalysisService*>();scl->Open(QStringLiteral(SCL_FIXTURE_DIR "/Task11Units.scd"));
    QTRY_COMPARE(scl->state(),SclAnalysisService::State::Ready);const auto sclSnapshot=scl->snapshot();
    window.findChild<QAction*>("ShowModuleModelRead")->trigger();
    auto* view=window.findChild<ModelReadView*>();QVERIFY(view);auto* service=view->Service();
    const auto capture=[&](const QString& name){
        const auto path=qEnvironmentVariable("IEC61850_T125_OUTPUT");if(path.isEmpty())return;
        QVERIFY(QDir().mkpath(path));QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);QTest::qWait(50);
        QVERIFY(window.grab().save(path+'/'+QString::number(size.width())+'-'+name+".png"));
    };
    auto* start=view->findChild<QPushButton*>("ModelReadStart");QTRY_VERIFY(view->isVisible());
    auto* formScroll=qobject_cast<QScrollArea*>(view->findChild<QStackedWidget*>("ModelReadPages")->widget(0));QVERIFY(formScroll);
    formScroll->ensureWidgetVisible(start);QTRY_VERIFY(ShellVisible(start));capture("connect");
    auto* profile=view->findChild<QLineEdit*>("ModelReadProfileName");auto* host=view->findChild<QLineEdit*>("ModelReadHost");
    host->setText("127.0.0.1");profile->setText("DEMO UI profile");view->findChild<QPushButton*>("ModelReadSaveProfile")->click();
    QCOMPARE(view->findChild<QComboBox*>("ModelReadProfiles")->count(),3);
    start->click();QTRY_VERIFY(service->Current()->state==ModelReadState::Reading);
    QTRY_VERIFY(service->Current()->nodes.size()>0);view->findChild<QPushButton*>("ModelReadPause")->click();
    QTRY_VERIFY(service->Current()->state==ModelReadState::Paused);const auto paused=service->Current();capture("paused");
    window.findChild<QAction*>("ShowModuleMonitoring")->trigger();auto* monitor=window.findChild<WorkbenchModule*>("MonitoringModule");QVERIFY(monitor);
    const auto monitorCount=monitor->Endpoints()->count();QTest::qWait(220);QCOMPARE(service->Current(),paused);QCOMPARE(scl->snapshot(),sclSnapshot);
    window.findChild<QAction*>("ShowModuleModelRead")->trigger();view->findChild<QPushButton*>("ModelReadResume")->click();
    QTRY_VERIFY(service->Current()->state==ModelReadState::Disconnected);QVERIFY(service->Current()->complete);
    QCOMPARE(monitor->Endpoints()->count(),monitorCount);QCOMPARE(scl->snapshot(),sclSnapshot);
    view->findChild<QPushButton*>("ModelReadPage3")->click();QTRY_VERIFY(view->findChild<QPlainTextEdit*>("ModelReadExportPreview")->toPlainText().contains("IEC61850Simulator.DEMO"));
    auto* exportButton=view->findChild<QPushButton*>("ModelReadExportSample");QVERIFY(exportButton->isEnabled());capture("result");
    view->findChild<QComboBox*>("ModelReadEdition")->setCurrentIndex(1);QVERIFY(!exportButton->isEnabled());
    view->findChild<QComboBox*>("ModelReadEdition")->setCurrentIndex(0);QVERIFY(exportButton->isEnabled());
    view->findChild<QCheckBox*>("ModelReadReports")->setChecked(false);QVERIFY(!exportButton->isEnabled());
    view->findChild<QCheckBox*>("ModelReadReports")->setChecked(true);QVERIFY(exportButton->isEnabled());
    auto* resultScroll=qobject_cast<QScrollArea*>(view->findChild<QStackedWidget*>("ModelReadPages")->widget(2));QVERIFY(resultScroll);
    resultScroll->ensureWidgetVisible(exportButton);QTRY_VERIFY(ShellVisible(exportButton));capture("export");
    resultScroll->verticalScrollBar()->setValue(0);
    auto* catalogue=view->findChild<QTreeWidget*>("ModelReadCatalogue");QVERIFY(catalogue->topLevelItemCount()>0);catalogue->setCurrentItem(catalogue->topLevelItem(0));
    window.findChild<QToolButton*>("ModuleInspector")->click();
    auto* inspector=window.findChild<SclInspector*>("ModelReadInspector");QVERIFY(inspector);QCOMPARE(inspector->count(),4);
    const auto identity=window.findChild<QLabel*>("ModelReadIdentity")->text();QVERIFY(identity.contains("DEMO_IED"));capture("inspector");
    if(auto* theme=qApp->findChild<ThemeManager*>("UiThemeManager")) {
        const auto result=service->Current();theme->ApplyLanguage("en");QTRY_COMPARE(inspector->tabText(0),QString("Properties"));
        QCOMPARE(service->Current(),result);QCOMPARE(host->text(),QString("127.0.0.1"));QCOMPARE(window.findChild<QLabel*>("ModelReadIdentity")->text(),identity);
        capture("english-inspector");theme->ApplyLanguage("zh");
    }
    inspector->SetPage(InspectorPage::Units);QVERIFY(inspector->currentWidget()->findChild<QTextBrowser*>()->toPlainText().contains(QStringLiteral("不适用")));
    inspector->SetPage(InspectorPage::Source);QVERIFY(inspector->currentWidget()->findChild<QPlainTextEdit*>()->toPlainText().contains(QStringLiteral("未取得设备原文")));
    auto* module=window.findChild<WorkbenchModule*>("ModelReadModule");if(auto* drawer=module->Docks()->findDockWidget("ModelReadInspectorDock")->autoHideDockContainer())QTest::keyClick(drawer,Qt::Key_Escape);
    const auto completed=service->Current();
    view->findChild<QPushButton*>("ModelReadPage1")->click();view->findChild<QComboBox*>("ModelReadScenario")->setCurrentIndex(3);start->click();
    QTRY_VERIFY(service->Current()->state==ModelReadState::Partial);QVERIFY(service->Current()->id!=completed->id);
    view->findChild<QPushButton*>("ModelReadPage3")->click();QVERIFY(!exportButton->isEnabled());capture("partial");
    view->findChild<QPushButton*>("ModelReadPage2")->click();
    view->findChild<QPushButton*>("ModelReadRetry")->click();QVERIFY(service->Active());view->findChild<QPushButton*>("ModelReadCancel")->click();
    QTRY_VERIFY(service->Current()->state==ModelReadState::Canceled);QVERIFY(!service->Current()->complete);QCOMPARE(scl->snapshot(),sclSnapshot);
    auto* results=window.findChild<QListWidget*>("ModelReadResults");QVERIFY(results->count()>=4);
    results->setCurrentRow(results->count()-1);QTRY_VERIFY(exportButton->isEnabled());QCOMPARE(service->Current()->state,ModelReadState::Canceled);
    QCOMPARE(service->Current()->profile.id,completed->profile.id);
    QString error;QVERIFY(ModelReadService::ExportSample(completed,{},temporary.filePath("DEMO.icd"),&error));
    QFile sample(temporary.filePath("DEMO.icd"));QVERIFY(sample.open(QIODevice::ReadOnly));QCOMPARE(sample.readAll(),ModelReadService::Fixture());
    QVERIFY(ModelReadService::ExportReport(service->Current(),temporary.filePath("Canceled.DEMO.json"),&error));
    QCOMPARE(monitor->Endpoints()->count(),monitorCount);QCOMPARE(scl->snapshot(),sclSnapshot);
    const auto output=qEnvironmentVariable("IEC61850_T125_OUTPUT");
    if(!output.isEmpty()) {
        QVERIFY(ModelReadService::ExportSample(completed,{},output+'/'+QString::number(size.width())+"-DEMO.icd",&error));
        QVERIFY(ModelReadService::ExportReport(service->Current(),output+'/'+QString::number(size.width())+"-Canceled.DEMO.json",&error));
    }
    // The same visible scenario selector reproduces failures and all four difference categories.
    for(int scenario:{1,2,4}) {
        view->findChild<QPushButton*>("ModelReadPage1")->click();
        view->findChild<QComboBox*>("ModelReadScenario")->setCurrentIndex(scenario);start->click();
        QTRY_VERIFY(!service->Active());
        QCOMPARE(service->Current()->complete,scenario==4);
        if(scenario==4) {view->findChild<QPushButton*>("ModelReadPage3")->click();QCOMPARE(view->findChild<QTableWidget*>("ModelReadDifferences")->rowCount(),4);}
        capture(scenario==1?"rejected":scenario==2?"timeout":"difference");
        QCOMPARE(scl->snapshot(),sclSnapshot);QCOMPARE(monitor->Endpoints()->count(),monitorCount);
    }
    if (auto* online = view->findChild<QPushButton*>("ModelReadOnlinePage")) {
        QTcpServer peer;
        QVERIFY(peer.listen(QHostAddress::LocalHost));
        auto* onlineService = view->findChild<ModelReadConnectionService*>();
        QVERIFY(onlineService);
        online->click();
        const auto* header = window.findChild<QLabel*>("CurrentDocumentTitle");
        QVERIFY(header);
        QVERIFY(header->text().startsWith(QStringLiteral("实验网只读")));
        auto* adapter = view->findChild<QComboBox*>("ModelReadOnlineInterface");
        auto* target = view->findChild<QLineEdit*>("ModelReadOnlineTarget");
        auto* test = view->findChild<QPushButton*>("ModelReadOnlineStart");
        auto* status = view->findChild<QLabel*>("ModelReadOnlineStatus");
        QVERIFY(adapter && target && test && status);
        QVERIFY(!test->isEnabled());
        adapter->setCurrentIndex(adapter->findText("127.0.0.1", Qt::MatchEndsWith));
        QVERIFY(adapter->currentIndex() > 0);
        target->setText("127.0.0.1");
        view->findChild<QSpinBox*>("ModelReadOnlinePort")->setValue(peer.serverPort());
        view->findChild<QSpinBox*>("ModelReadOnlineTimeout")->setValue(400);
        QVERIFY(test->isEnabled());
        QVERIFY(!peer.hasPendingConnections());
        const auto demo = service->Current();
        test->click();
        QTRY_VERIFY_WITH_TIMEOUT(!onlineService->Active(), 2000);
        QVERIFY(onlineService->Current().state == ModelReadConnectState::MmsTimeout);
        QVERIFY(status->text().contains(QStringLiteral("TCP 可达")));
        QVERIFY(status->text().contains(QStringLiteral("MMS 握手超时")));
        capture("online-timeout");
        if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
            theme->ApplyLanguage("en");
            QTRY_VERIFY(status->text().contains("MMS handshake timed out."));
            QVERIFY(header->text().startsWith("Lab read-only"));
            QCOMPARE(target->text(), QString("127.0.0.1"));
            theme->ApplyLanguage("zh");
        }
        target->setText("127.0.0.2");
        QCOMPARE(status->text(), QStringLiteral("未测试"));
#ifdef IEC61850_ENABLE_MODEL_READ_UI_TEST
        struct ReadPeer {
            IedModel* model = IedModel_create("P2VIEW");
            IedServer server = nullptr;
            ~ReadPeer()
            {
                if (server) {
                    IedServer_stop(server);
                    IedServer_destroy(server);
                }
                IedModel_destroy(model);
            }
        } readPeer;
        auto* device = LogicalDevice_create("LD0", readPeer.model);
        auto* lln0 = LogicalNode_create("LLN0", device);
        auto* node = LogicalNode_create("GGIO1", device);
        CDC_SPS_create("Ind1", reinterpret_cast<ModelNode*>(node), 0);
        auto* events = DataSet_create("Events", lln0);
        DataSetEntry_create(events, "GGIO1$ST$Ind1$stVal", -1, nullptr);
        readPeer.server = IedServer_create(readPeer.model);
        IedServer_setLocalIpAddress(readPeer.server, "127.0.0.1");
        const auto port = peer.serverPort();
        peer.close();
        IedServer_start(readPeer.server, port);
        QVERIFY(IedServer_isRunning(readPeer.server));
        target->setText("127.0.0.1");
        auto* read = view->findChild<QPushButton*>("ModelReadOnlineRead");
        QVERIFY(read && read->isEnabled());
        read->click();
        QTRY_VERIFY_WITH_TIMEOUT(!onlineService->Active(), 5000);
        QVERIFY(onlineService->LastRead().model);
        auto* tabs = view->findChild<QTabWidget*>("ModelReadOnlineTabs");
        auto* categories = view->findChild<QTabBar*>("OnlineModelCategories");
        auto* records = view->findChild<QTableWidget*>("OnlineModelRecords");
        QVERIFY(tabs && categories && records);
        QCOMPARE(tabs->currentIndex(), 1);
        QTRY_VERIFY(records->rowCount() > 3);
        capture("online-model");
        categories->setCurrentIndex(1);
        QTRY_COMPARE(records->rowCount(), 2);
        QVERIFY(records->item(1, 1)->text().contains("GGIO1$ST$Ind1$stVal"));
        records->selectRow(1);
        QVERIFY(view->Inspector()->findChild<QLabel*>("ModelReadIdentity")->text().contains("LLN0$Events"));
        auto* filter = view->findChild<QLineEdit*>("OnlineModelFilter");
        QVERIFY(filter);
        filter->setText("GGIO1");
        QTest::keyClick(filter, Qt::Key_Return);
        QTRY_COMPARE(records->rowCount(), 1);
        auto* exportOnline = view->findChild<QPushButton*>("OnlineModelExportJson");
        QVERIFY(exportOnline && exportOnline->isEnabled());
        if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
            theme->ApplyLanguage("en");
            QTRY_COMPARE(categories->tabText(0), QString("MMS model"));
            QCOMPARE(filter->text(), QString("GGIO1"));
            QCOMPARE(records->rowCount(), 1);
            theme->ApplyLanguage("zh");
        }
        tabs->setCurrentIndex(0);
        target->setText("127.0.0.2");
        tabs->setCurrentIndex(1);
        QCOMPARE(records->rowCount(), 0);
        QVERIFY(!exportOnline->isEnabled());
        QVERIFY(!view->findChild<QPushButton*>("OnlineModelExportCsv")->isEnabled());
        QCOMPARE(scl->snapshot(), sclSnapshot);

        tabs->setCurrentIndex(2);
        const auto readId = onlineService->LastRead().id;
        auto* first = view->findChild<QLineEdit*>("ModelReadDiscoveryFirst");
        auto* last = view->findChild<QLineEdit*>("ModelReadDiscoveryLast");
        auto* preview = view->findChild<QPushButton*>("ModelReadDiscoveryPreview");
        auto* probe = view->findChild<QPushButton*>("ModelReadDiscoveryStart");
        auto* candidates = view->findChild<QTableWidget*>("ModelReadDiscoveryResults");
        QVERIFY(first && last && preview && probe && candidates);
        QVERIFY(first->text().isEmpty() && last->text().isEmpty());
        QCOMPARE(first->placeholderText(), QStringLiteral("起始 IPv4，例如 192.0.2.10"));
        QCOMPARE(last->placeholderText(), QStringLiteral("结束 IPv4，例如 192.0.2.20（可留空）"));
        capture("discovery-ip-format");
        if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
            theme->ApplyLanguage("en");
            QTRY_COMPARE(first->placeholderText(), QString("First IPv4, e.g. 192.0.2.10"));
            QCOMPARE(last->placeholderText(), QString("Last IPv4, e.g. 192.0.2.20 (optional)"));
            capture("discovery-ip-format-en");
            theme->ApplyLanguage("zh");
        }
        QVERIFY(!probe->isEnabled());
        first->setText("127.0.0.1");
        preview->click();
        QCOMPARE(candidates->rowCount(), 1);
        QCOMPARE(candidates->item(0, 4)->text(), QStringLiteral("未探测"));
        QCOMPARE(onlineService->LastRead().id, readId);
        QVERIFY(probe->isEnabled());
        capture("discovery-preview");
        probe->click();
        QTRY_COMPARE_WITH_TIMEOUT(candidates->item(0, 4)->text(), QStringLiteral("IEC 61850 目录已确认"), 4000);
        candidates->selectRow(0);
        auto* selectCandidate = view->findChild<QPushButton*>("ModelReadDiscoverySelect");
        QTRY_VERIFY(selectCandidate->isEnabled());
        selectCandidate->click();
        QCOMPARE(tabs->currentIndex(), 0);
        QCOMPARE(target->text(), QString("127.0.0.1"));
        QCOMPARE(onlineService->LastRead().id, readId);
        QVERIFY(!onlineService->Active());

        QFile fixture(QStringLiteral(SCL_FIXTURE_DIR "/Task6Mms.scd"));
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        auto bytes = fixture.readAll();
        bytes.replace("192.0.2.10", "127.0.0.1").replace("192.0.2.11", "127.0.0.2").replace("DemoDomain", "P2VIEWLD0");
        QFile comparisonFile(temporary.filePath("Loopback.scd"));
        QVERIFY(comparisonFile.open(QIODevice::WriteOnly));
        QCOMPARE(comparisonFile.write(bytes), bytes.size());
        comparisonFile.close();
        SclAnalysisService comparisonSource;
        comparisonSource.Open(comparisonFile.fileName());
        QTRY_COMPARE(comparisonSource.state(), SclAnalysisService::State::Ready);
        view->SetSclContext(comparisonSource.snapshot(), false);
        tabs->setCurrentIndex(3);
        auto* scopes = view->findChild<QComboBox*>("ModelReadSclScope");
        auto* compare = view->findChild<QPushButton*>("ModelReadSclCompare");
        auto* rows = view->findChild<QTableWidget*>("ModelReadSclRows");
        QVERIFY(scopes && compare && rows);
        QTRY_COMPARE(scopes->count(), 3);
        QVERIFY(!compare->isEnabled());
        scopes->setCurrentIndex(1);
        QTRY_VERIFY(compare->isEnabled());
        compare->click();
        QTRY_VERIFY(rows->rowCount() >= 3);
        view->findChild<QComboBox*>("ModelReadSclCategory")->setCurrentIndex(1);
        QTRY_VERIFY(rows->rowCount() >= 2);
        QVERIFY(rows->item(0, 1)->text().contains("LLN0$Events"));
        rows->selectRow(0);
        QVERIFY(view->Inspector()->findChild<QPlainTextEdit*>()->toPlainText().contains("DataSet"));
        capture("scl-comparison");
        if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
            theme->ApplyLanguage("en");
            QTRY_COMPARE(tabs->tabText(3), QString("SCL comparison"));
            QTRY_COMPARE(module->ContextSummary(), QString("Lab read-only · SCL comparison"));
            QCOMPARE(scopes->currentIndex(), 1);
            QVERIFY(rows->rowCount() >= 2);
            capture("scl-comparison-en");
            theme->ApplyLanguage("zh");
        }
        scopes->setCurrentIndex(2);
        QVERIFY(!compare->isEnabled());
        QCOMPARE(rows->rowCount(), 0);
        view->SetSclContext(sclSnapshot, false);
#endif
        QCOMPARE(service->Current(), demo);
        QCOMPARE(scl->snapshot(), sclSnapshot);
        QCOMPARE(monitor->Endpoints()->count(), monitorCount);
    }
}
