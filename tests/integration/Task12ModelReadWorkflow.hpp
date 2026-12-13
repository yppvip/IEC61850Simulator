#include <QProgressBar>
#include <QProxyStyle>
#include <QTcpServer>
#include <QThread>
#include <QTreeWidgetItemIterator>
#include "UiTaskJournal.hpp"

#ifdef IEC61850_ENABLE_MODEL_READ_UI_TEST
#include "iec61850_dynamic_model.h"
#include "iec61850_cdc.h"
#include "iec61850_server.h"
#endif

void MainWindowBaselineTest::ModelReadWorkflow_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("large") << QSize(1600, 1000);
    QTest::newRow("normal") << QSize(1280, 800);
    QTest::newRow("short") << QSize(1000, 640);
}

void MainWindowBaselineTest::ModelReadWorkflow()
{
    if (!QCoreApplication::arguments().contains("ModelReadWorkflow"))
        QSKIP("Dedicated model-read workflow");
    using namespace iec61850sim;
    QFETCH(QSize, size);
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    IsolateSettings(temporary.path());
    MainWindow window;
    window.resize(size);
    window.show();
    auto* scl = window.findChild<SclAnalysisService*>();
    scl->Open(QStringLiteral(SCL_FIXTURE_DIR "/Task11Units.scd"));
    QTRY_COMPARE(scl->state(), SclAnalysisService::State::Ready);
    const auto sclSnapshot = scl->snapshot();
    auto* profileStore = window.findChild<ConnectionProfileStore*>();
    QVERIFY(profileStore);
    const auto profileCount = profileStore->Profiles().size();
    window.findChild<QAction*>("ShowModuleModelRead")->trigger();
    auto* view = window.findChild<ModelReadView*>();
    auto* module = window.findChild<WorkbenchModule*>("ModelReadModule");
    QVERIFY(view && module);
    if (size.width() == 1600) {
        class StaticProgressStyle final : public QProxyStyle {
        public:
            StaticProgressStyle() : QProxyStyle(QStringLiteral("Fusion")) {}
            int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget, QStyleHintReturn* data) const override
            {
                return hint == QStyle::SH_Widget_Animation_Duration ? 0 : QProxyStyle::styleHint(hint, option, widget, data);
            }
        };
        auto* style = new StaticProgressStyle;
        style->setParent(view);
        view->setStyle(style);
    }
    auto* onlineService = view->findChild<ModelReadConnectionService*>();
    auto* navigation = qobject_cast<QTreeWidget*>(view->Navigation());
    QVERIFY(onlineService && navigation);
    QCOMPARE(navigation->topLevelItemCount(), 3);
    QCOMPARE(navigation->topLevelItem(0)->childCount(), 2);
    QCOMPARE(navigation->topLevelItem(1)->childCount(), 6);
    QCOMPARE(navigation->topLevelItem(2)->childCount(), 1);
    QVERIFY(!view->findChild<QObject*>("ModelReadProfiles"));
    QVERIFY(!view->findChild<QObject*>("ModelReadOnlineUseProfile"));
    QVERIFY(!view->findChild<QObject*>("ModelReadStart"));
    QVERIFY(!view->findChild<QObject*>("ModelReadExportSample"));

    const auto route = [navigation](const QString& id) -> QTreeWidgetItem* {
        for (QTreeWidgetItemIterator item(navigation); *item; ++item)
            if ((*item)->data(0, Qt::UserRole + 1).toString() == id)
                return *item;
        return nullptr;
    };
    const auto selectRoute = [&](const QString& id) {
        auto* item = route(id);
        QVERIFY(item);
        navigation->setCurrentItem(item);
    };
    const auto routeId = [navigation] {
        return navigation->currentItem()->data(0, Qt::UserRole + 1).toString();
    };
    QCOMPARE(routeId(), QString("known-address"));
    auto* adapter = view->findChild<QComboBox*>("ModelReadOnlineInterface");
    auto* target = view->findChild<QLineEdit*>("ModelReadOnlineTarget");
    auto* test = view->findChild<QPushButton*>("ModelReadOnlineStart");
    auto* status = view->findChild<QLabel*>("ModelReadOnlineStatus");
    auto* read = view->findChild<QPushButton*>("ModelReadOnlineRead");
    auto* progress = view->findChild<QProgressBar*>("ModelReadOnlineProgress");
    auto* phase = view->findChild<QLabel*>("ModelReadOnlinePhase");
    auto* counts = view->findChild<QLabel*>("ModelReadOnlineCounts");
    auto* cancel = view->findChild<QPushButton*>("ModelReadOnlineCancel");
    QVERIFY(adapter && target && test && status && read && progress && phase && counts && cancel);
    QVERIFY(!test->isEnabled() && !read->isEnabled());
    QTRY_VERIFY(ShellVisible(read));
    auto* inspector = view->Inspector()->findChild<SclInspector*>("ModelReadInspector");
    QVERIFY(inspector);
    QCOMPARE(inspector->count(), 4);
    const auto capture = [&](const QString& name) {
        const auto path = qEnvironmentVariable("IEC61850_T125_OUTPUT");
        if (path.isEmpty())
            return;
        QVERIFY(QDir().mkpath(path));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        QTest::qWait(50);
        QVERIFY(window.grab().save(path + '/' + QString::number(size.width()) + '-' + name + ".png"));
    };
    capture("connect");
    selectRoute("settings");
    QVERIFY(ShellVisible(view->findChild<QLabel*>("ModelReadSettingsSummary")));
    QVERIFY(!view->findChild<QPushButton*>("ModelReadSettingsExportJson")->isEnabled());
    QVERIFY(!onlineService->Active());
    selectRoute("known-address");
    if (!ModelReadConnectionService::Available()) {
        QVERIFY(ShellVisible(status));
        QVERIFY(status->text().contains(QStringLiteral("未启用")));
        QVERIFY(!adapter->isEnabled() && !target->isEnabled());
        QVERIFY(!ShellVisible(progress) && !ShellVisible(cancel));
        if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
            theme->ApplyLanguage("en");
            QTRY_COMPARE(status->text(), QString("Online model reading is disabled in this build."));
            theme->ApplyLanguage("zh");
        }
        QCOMPARE(profileStore->Profiles().size(), profileCount);
        QCOMPARE(scl->snapshot(), sclSnapshot);
        return;
    }
    QTcpServer peer;
    QVERIFY(peer.listen(QHostAddress::LocalHost));
    const auto* header = window.findChild<QLabel*>("CurrentDocumentTitle");
    QVERIFY(header);
    QVERIFY(header->text().startsWith(QStringLiteral("实验网只读")));
    QVERIFY(!test->isEnabled());
    adapter->setCurrentIndex(adapter->findText("127.0.0.1", Qt::MatchEndsWith));
    QVERIFY(adapter->currentIndex() > 0);
    target->setText("127.0.0.1");
    view->findChild<QSpinBox*>("ModelReadOnlinePort")->setValue(peer.serverPort());
    view->findChild<QSpinBox*>("ModelReadOnlineTimeout")->setValue(400);
    QVERIFY(test->isEnabled());
    QVERIFY(!peer.hasPendingConnections());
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
        DataObject* denied = nullptr;
        std::atomic_int valueReads{0};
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
    auto* indication = CDC_SPS_create("Ind1", reinterpret_cast<ModelNode*>(node), 0);
    SettingGroupControlBlock_create(lln0, 1, 2);
    const auto asNode = [](auto* pointer) { return reinterpret_cast<ModelNode*>(pointer); };
    const auto attr = [](const char* name, ModelNode* parent, DataAttributeType type, FunctionalConstraint fc) {
        return DataAttribute_create(name, parent, type, fc, 0, 0, 0);
    };
    attr("stVal", asNode(indication), IEC61850_BOOLEAN, IEC61850_FC_CF);
    auto* pickup = DataObject_create("Pickup", asNode(node), 0);
    auto* magnitude = attr("setMag", asNode(pickup), IEC61850_CONSTRUCTED, IEC61850_FC_SG);
    auto* picked = attr("f", asNode(magnitude), IEC61850_FLOAT32, IEC61850_FC_SG);
    auto* units = attr("units", asNode(pickup), IEC61850_CONSTRUCTED, IEC61850_FC_CF);
    auto* si = attr("SIUnit", asNode(units), IEC61850_ENUMERATED, IEC61850_FC_CF);
    auto* multiplier = attr("multiplier", asNode(units), IEC61850_ENUMERATED, IEC61850_FC_CF);
    auto* maximum = attr("maxVal", asNode(pickup), IEC61850_CONSTRUCTED, IEC61850_FC_CF);
    auto* upper = attr("f", asNode(maximum), IEC61850_FLOAT32, IEC61850_FC_CF);
    auto* minimum = attr("minVal", asNode(pickup), IEC61850_CONSTRUCTED, IEC61850_FC_CF);
    auto* lower = attr("f", asNode(minimum), IEC61850_FLOAT32, IEC61850_FC_CF);
    auto* description = attr("d", asNode(pickup), IEC61850_VISIBLE_STRING_255, IEC61850_FC_DC);
    auto* mode = DataObject_create("Mode", asNode(node), 0);
    auto* modeValue = attr("setVal", asNode(mode), IEC61850_ENUMERATED, IEC61850_FC_SP);
    auto* enable = DataObject_create("Enable", asNode(node), 0);
    attr("setVal", asNode(enable), IEC61850_BOOLEAN, IEC61850_FC_SP);
    readPeer.denied = DataObject_create("Denied", asNode(node), 0);
    attr("setVal", asNode(readPeer.denied), IEC61850_VISIBLE_STRING_255, IEC61850_FC_SP);
    auto* events = DataSet_create("Events", lln0);
    DataSetEntry_create(events, "GGIO1$ST$Ind1$stVal", -1, nullptr);
    readPeer.server = IedServer_create(readPeer.model);
    IedServer_setLocalIpAddress(readPeer.server, "127.0.0.1");
    IedServer_updateFloatAttributeValue(readPeer.server, picked, 2.5f);
    IedServer_updateFloatAttributeValue(readPeer.server, upper, 20.0f);
    IedServer_updateFloatAttributeValue(readPeer.server, lower, 0.5f);
    IedServer_updateInt32AttributeValue(readPeer.server, si, 5);
    IedServer_updateInt32AttributeValue(readPeer.server, multiplier, 0);
    IedServer_updateInt32AttributeValue(readPeer.server, modeValue, 1);
    char caption[] = "Online pickup caption";
    IedServer_updateVisibleStringAttributeValue(readPeer.server, description, caption);
    IedServer_setReadAccessHandler(readPeer.server, [](LogicalDevice*, LogicalNode*, DataObject* object,
        FunctionalConstraint fc, ClientConnection, void* context) {
        auto& peer = *static_cast<ReadPeer*>(context);
        ++peer.valueReads;
        if (object && QByteArray(object->name) == "Pickup" && fc == IEC61850_FC_SG)
            QThread::msleep(250);
        return object == peer.denied ? DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED : DATA_ACCESS_ERROR_SUCCESS;
    }, &readPeer);
    const auto port = peer.serverPort();
    peer.close();
    IedServer_start(readPeer.server, port);
    QVERIFY(IedServer_isRunning(readPeer.server));
    target->setText("127.0.0.1");
    view->findChild<QSpinBox*>("ModelReadOnlineTimeout")->setValue(1800);
    QVERIFY(read && read->isEnabled());
    IedServer_setDataSetAccessHandler(readPeer.server, [](void*, ClientConnection,
        IedServer_DataSetOperation operation, const char*) {
        if (operation == DATASET_GET_DIRECTORY)
            QThread::msleep(850);
        return true;
    }, nullptr);
    SclAnalysisService settingsSource;
    settingsSource.Open(QStringLiteral(SCL_FIXTURE_DIR "/Task2Settings.scd"));
    QTRY_COMPARE(settingsSource.state(), SclAnalysisService::State::Ready);
    view->SetSclContext(settingsSource.snapshot(), false);
    read->click();
    QVERIFY(onlineService->Active());
    QVERIFY(ShellVisible(cancel) && !progress->isTextVisible());
    QVERIFY(!target->isEnabled() && !read->isEnabled());
    QTRY_VERIFY(onlineService->Current().progress.pagesReceived > 0);
    QVERIFY(phase->text().contains(QStringLiteral("模型目录与分类")));
    QVERIFY(counts->text().contains(QStringLiteral("模型记录")));
    capture("online-progress");
    const auto activeId = onlineService->Current().id;
    if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
        theme->ApplyLanguage("en");
        QTRY_VERIFY(phase->text().contains("Model directory and categories"));
        QCOMPARE(routeId(), QString("known-address"));
        QCOMPARE(onlineService->Current().id, activeId);
        QCOMPARE(target->text(), QString("127.0.0.1"));
        capture("online-progress-en");
        theme->ApplyLanguage("zh");
    }
    QTRY_VERIFY(onlineService->Active() && onlineService->Current().progress.phase == ModelReadPhase::Settings);
    QVERIFY(progress->maximum() > 0);
    capture("settings-progress");
    QTRY_VERIFY_WITH_TIMEOUT(!onlineService->Active(), 5000);
    QVERIFY(!ShellVisible(progress) && !ShellVisible(cancel));
    QVERIFY(onlineService->LastRead().model);
    QCOMPARE(routeId(), QString("settings"));
    auto* settingsTable = view->findChild<QTableWidget*>("ModelReadSettingsRecords");
    auto* settingTypes = view->findChild<QComboBox*>("ModelReadSettingsType");
    auto* settingNodes = view->findChild<QComboBox*>("ModelReadSettingsNode");
    auto* settingConstraints = view->findChild<QComboBox*>("ModelReadSettingsConstraint");
    QVERIFY(settingsTable && settingTypes && settingNodes && settingConstraints);
    QTRY_COMPARE(settingsTable->rowCount(), 4);
    QVERIFY(!settingsTable->isColumnHidden(5) && settingsTable->isColumnHidden(6) && settingsTable->isColumnHidden(7));
    QCOMPARE(settingsTable->horizontalHeaderItem(0)->text(), QStringLiteral("业务名称"));
    bool columnMenu = false;
    QTimer::singleShot(0, settingsTable, [&] {
        if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
            for (auto* action : menu->actions()) {
                if (action->text() == QStringLiteral("采集状态")) {
                    action->trigger();
                    columnMenu = true;
                    break;
                }
            }
            menu->close();
        }
    });
    emit settingsTable->horizontalHeader()->customContextMenuRequested(QPoint(12, 8));
    QVERIFY(columnMenu && !settingsTable->isColumnHidden(7));
    QVERIFY(settingNodes->findData("GGIO1") > 0);
    QCOMPARE(settingNodes->itemText(settingNodes->findData("GGIO1")), QStringLiteral("GGIO1  〔试验逻辑节点〕"));
    const auto* settingDomains = view->findChild<QComboBox*>("ModelReadSettingsDomain");
    QCOMPARE(settingDomains->itemText(settingDomains->findData("P2VIEWLD0")), QStringLiteral("P2VIEWLD0  〔试验逻辑设备〕"));
    QVERIFY(settingConstraints->findData("SG") > 0);
    settingConstraints->setCurrentIndex(settingConstraints->findData("SG"));
    QTRY_COMPARE(settingsTable->rowCount(), 1);
    settingConstraints->setCurrentIndex(0);
    QTRY_COMPARE(settingsTable->rowCount(), 4);
    QVERIFY(settingsTable->selectedItems().isEmpty());
    const auto settingsId = onlineService->LastRead().id;
    settingTypes->setCurrentIndex(1);
    QTRY_COMPARE(settingsTable->rowCount(), 1);
    QVERIFY(settingsTable->item(0, 0)->text().contains("Online pickup caption"));
    QCOMPARE(settingsTable->item(0, 5)->text(), QStringLiteral("P2VIEWLD0/GGIO1$SG$Pickup$setMag$f"));
    QCOMPARE(settingsTable->item(0, 1)->text(), QString("2.5"));
    QCOMPARE(settingsTable->item(0, 2)->text(), QString("A"));
    QCOMPARE(settingsTable->item(0, 3)->text(), QString("0.5"));
    QCOMPARE(settingsTable->item(0, 4)->text(), QString("20"));
    settingsTable->selectRow(0);
    QCOMPARE(view->Inspector()->findChild<QLabel*>("ModelReadIdentity")->text(), QString("P2VIEWLD0/GGIO1$SG$Pickup$setMag$f"));
    inspector->SetPage(InspectorPage::Evidence);
    const auto* evidenceBrowser = inspector->currentWidget()->findChild<QTextBrowser*>();
    QVERIFY(evidenceBrowser->toHtml().contains("<table"));
    const auto evidence = evidenceBrowser->toPlainText();
    QVERIFY(evidence.contains("File pickup title"));
    QVERIFY(evidence.contains("Task2Settings.scd"));
    QVERIFY(evidence.contains("SHA-256 " + QString::fromLatin1(settingsSource.snapshot()->analysis.sha256)));
    const bool openInspector = !ShellVisible(inspector);
    if (openInspector)
        module->ToggleInspector();
    QTRY_VERIFY(ShellVisible(inspector));
    capture("settings-evidence");
    if (openInspector)
        module->ToggleInspector();
    settingTypes->setCurrentIndex(2);
    QTRY_VERIFY(settingsTable->rowCount() == 1 && settingsTable->item(0, 1)->text().contains("On"));
    settingTypes->setCurrentIndex(3);
    QTRY_VERIFY(settingsTable->rowCount() == 1 && settingsTable->item(0, 1)->text().contains("false"));
    QCOMPARE(onlineService->LastRead().id, settingsId);
    QVERIFY(!onlineService->Active());
    settingTypes->setCurrentIndex(0);
    view->SetSclContext(settingsSource.snapshot(), true);
    QTRY_COMPARE(settingsTable->rowCount(), 4);
    QCOMPARE(settingNodes->itemText(settingNodes->findData("GGIO1")), QStringLiteral("GGIO1"));
    settingTypes->setCurrentIndex(2);
    QTRY_COMPARE(settingsTable->rowCount(), 0);
    QCOMPARE(onlineService->LastRead().id, settingsId);
    settingTypes->setCurrentIndex(0);
    view->SetSclContext(settingsSource.snapshot(), false);
    QTRY_COMPARE(settingsTable->rowCount(), 4);
    QVERIFY([&] {
        for (int i = 0; i < settingsTable->rowCount(); ++i)
            if (settingsTable->item(i, 5)->text().contains("$Denied$"))
                return settingsTable->item(i, 7)->text().contains(QStringLiteral("访问拒绝"));
        return false;
    }());
    capture("settings");
    const auto requestsBeforeExport = readPeer.valueReads.load();
    auto* saveSettings = view->findChild<QPushButton*>("ModelReadSettingsExportJson");
    auto* saveSettingsCsv = view->findChild<QPushButton*>("ModelReadSettingsExportCsv");
    auto* exportNotice = view->findChild<QLabel*>("ModelReadSettingsExportStatus");
    QVERIFY(saveSettings && saveSettingsCsv && exportNotice);
    settingTypes->setCurrentIndex(1);
    QTRY_COMPARE(settingsTable->rowCount(), 1);
    const auto pickExport = [&](QPushButton* button, const QString& path, int version = 2) {
        bool picked = false;
        QTimer pick;
        pick.setSingleShot(true);
        connect(&pick, &QTimer::timeout, view, [&] {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            if (version != 2) {
                for (const auto& filter : dialog->nameFilters())
                    if (filter.contains(QStringLiteral("v%1").arg(version)))
                        dialog->selectNameFilter(filter);
            }
            dialog->selectFile(path);
            QMetaObject::invokeMethod(dialog, "accept");
            picked = true;
        });
        pick.start(0);
        QTest::keyClick(button, Qt::Key_Space);
        QVERIFY(picked);
    };
    const auto readExport = [](const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
    };
    const auto jsonPath = temporary.filePath("snapshot.json");
    pickExport(saveSettings, jsonPath);
    QTRY_VERIFY(QFileInfo::exists(jsonPath));
    QTRY_VERIFY(saveSettings->isEnabled());
    const auto report = QJsonDocument::fromJson(readExport(jsonPath)).object();
    QCOMPARE(report["schemaVersion"].toInt(), 2);
    const auto exportRows = report["settings"].toObject()["rows"].toArray();
    QCOMPARE(exportRows.size(), 4);
    bool exportedPickup = false;
    for (const auto entry : exportRows) {
        const auto row = entry.toObject();
        if (row["item"].toString() != "GGIO1$SG$Pickup$setMag$f")
            continue;
        exportedPickup = true;
        const auto effective = row["effective"].toObject();
        QCOMPARE(effective["unit"].toObject()["value"].toString(), QString("A"));
        QCOMPARE(effective["unit"].toObject()["source"].toString(), QString("online-with-scl-enums"));
        QCOMPARE(effective["lower"].toObject()["value"].toString(), QString("0.5"));
        QCOMPARE(effective["upper"].toObject()["value"].toString(), QString("20"));
        QCOMPARE(effective["activeGroup"].toObject()["value"].toString(), QString("1"));
        QVERIFY(settingsTable->item(0, 2)->text().startsWith(effective["unit"].toObject()["value"].toString()));
        QCOMPARE(settingsTable->item(0, 3)->text(), effective["lower"].toObject()["value"].toString());
        QCOMPARE(settingsTable->item(0, 4)->text(), effective["upper"].toObject()["value"].toString());
    }
    QVERIFY(exportedPickup);
    const auto csvPath = temporary.filePath("snapshot.csv");
    pickExport(saveSettingsCsv, csvPath);
    QTRY_VERIFY(QFileInfo::exists(csvPath));
    QTRY_VERIFY(saveSettingsCsv->isEnabled());
    const auto csv = readExport(csvPath);
    QVERIFY(csv.contains("\"online-with-scl-enums\""));
    QVERIFY(csv.contains("\"scl-template\""));
    pickExport(saveSettingsCsv, csvPath);
    QTRY_VERIFY(exportNotice->text().contains(QStringLiteral("目标文件已存在")));
    QCOMPARE(readExport(csvPath), csv);
    const auto legacyPath = temporary.filePath("legacy.json");
    pickExport(saveSettings, legacyPath, 1);
    QTRY_VERIFY(QFileInfo::exists(legacyPath));
    QTRY_VERIFY(saveSettings->isEnabled());
    QCOMPARE(readExport(legacyPath), ModelReadConnectionService::ReadingReport(onlineService->LastRead()));
    const auto v3Path = temporary.filePath("snapshot-v3.json");
    pickExport(saveSettings, v3Path, 3);
    QTRY_VERIFY(QFileInfo::exists(v3Path));
    QTRY_VERIFY(saveSettings->isEnabled());
    const auto v3 = QJsonDocument::fromJson(readExport(v3Path)).object();
    QCOMPARE(v3["schemaVersion"].toInt(), 3);
    QCOMPARE(v3["settings"], report["settings"]);
    QVERIFY(!v3["collection"].toObject()["modelNames"].toArray().isEmpty());
    QCOMPARE(readPeer.valueReads.load(), requestsBeforeExport);
    QCOMPARE(onlineService->LastRead().id, settingsId);
    const auto artifactDirectory = qEnvironmentVariable("IEC61850_T125_OUTPUT");
    if (!artifactDirectory.isEmpty()) {
        const auto prefix = artifactDirectory + '/' + QString::number(size.width());
        QVERIFY(QFile::copy(jsonPath, prefix + "-report-v2.json"));
        QVERIFY(QFile::copy(legacyPath, prefix + "-report-v1.json"));
        QVERIFY(QFile::copy(v3Path, prefix + "-report-v3.json"));
        QVERIFY(QFile::copy(csvPath, prefix + "-settings.csv"));
    }
    capture("settings-export");
    selectRoute("mms-model");
    auto* records = view->findChild<QTableWidget*>("OnlineModelRecords");
    QVERIFY(records);
    QCOMPARE(routeId(), QString("mms-model"));
    QTRY_VERIFY(records->rowCount() > 3);
    auto* filter = view->findChild<QLineEdit*>("OnlineModelFilter");
    QVERIFY(filter);
    const auto setFilter = [&](const QString& text) {
        filter->setText(text);
        QTest::keyClick(filter, Qt::Key_Return);
    };
    const auto modelSource = [&](const QString& item) {
        for (int row = 0; row < records->rowCount(); ++row)
            if (records->item(row, 0)->text().endsWith('/' + item))
                return records->item(row, 1)->text();
        return QString();
    };
    const auto expectedReads = readPeer.valueReads.load();
    const auto settingsSnapshot = onlineService->LastRead().model;
    setFilter("GGIO1$SG$Pickup$setMag$f");
    QTRY_VERIFY(modelSource("GGIO1$SG$Pickup$setMag$f").contains("Online pickup caption"));
    setFilter("Online pickup caption");
    QTRY_VERIFY(modelSource("GGIO1$SG$Pickup$setMag$f").contains("Online pickup caption"));
    for (int i = 0; i < records->rowCount(); ++i)
        if (records->item(i, 0)->text().endsWith("/GGIO1$SG$Pickup$setMag$f"))
            records->setCurrentCell(i, 1);
    bool menuAction = false;
    QTimer::singleShot(0, records, [&] {
        if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
            for (auto* action : menu->actions())
                if (action->text() == QStringLiteral("查看依据")) {
                    action->trigger();
                    menuAction = true;
                    break;
                }
            menu->close();
        }
    });
    QTest::keyClick(records, Qt::Key_F10, Qt::ShiftModifier);
    QVERIFY(menuAction);
    QCOMPARE(inspector->CurrentPage(), InspectorPage::Evidence);
    const auto modelEvidence = inspector->currentWidget()->findChild<QTextBrowser*>()->toPlainText();
    QVERIFY(modelEvidence.contains("P2VIEWLD0/GGIO1$DC$Pickup$d"));
    QVERIFY(modelEvidence.contains("File pickup title"));
    QVERIFY(modelEvidence.contains("Task2Settings.scd"));
    const bool openModelInspector = !ShellVisible(inspector);
    if (openModelInspector)
        module->ToggleInspector();
    QTRY_VERIFY(ShellVisible(inspector));
    capture("online-model-evidence");
    if (openModelInspector)
        module->ToggleInspector();
    inspector->SetPage(InspectorPage::Source);
    QVERIFY(view->Inspector()->findChild<QPlainTextEdit*>()->toPlainText().contains("desc=\"File pickup title\""));

    setFilter("Ind1");
    QTRY_VERIFY(modelSource("GGIO1$ST$Ind1$stVal").contains("File indication state"));
    QVERIFY(modelSource("GGIO1$CF$Ind1$stVal").contains("File indication configuration"));
    QVERIFY(modelSource("GGIO1$ST$Ind1$q").contains("File quality instance"));
    const auto objectDescription = modelSource("GGIO1$ST$Ind1");
    QVERIFY2(objectDescription.contains("File indication object"), qPrintable(objectDescription));
    view->SetSclContext(settingsSource.snapshot(), true);
    QTRY_COMPARE(modelSource("GGIO1$ST$Ind1$stVal"), QStringLiteral("—"));
    view->SetSclContext(settingsSource.snapshot(), false);
    QTRY_VERIFY(modelSource("GGIO1$ST$Ind1$stVal").contains("File indication state"));
    if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
        theme->ApplyLanguage("en");
        QTRY_COMPARE(records->horizontalHeaderItem(1)->text(), QString("Business name"));
        QVERIFY(modelSource("GGIO1$ST$Ind1$stVal").contains("File indication state"));
        theme->ApplyLanguage("zh");
    }
    QCOMPARE(onlineService->LastRead().model, settingsSnapshot);
    QCOMPARE(readPeer.valueReads.load(), expectedReads);
    capture("online-model");
    filter->clear();
    selectRoute("data-sets");
    QTRY_COMPARE(records->rowCount(), 2);
    QVERIFY(!records->isColumnHidden(5));
    QCOMPARE(records->item(0, 5)->text(), QStringLiteral("试验事件·跳闸 & 告警"));
    QCOMPARE(records->item(1, 5)->text(), records->item(0, 5)->text());
    QVERIFY(records->item(1, 1)->text().contains("GGIO1$ST$Ind1$stVal"));
    records->selectRow(1);
    QVERIFY(view->Inspector()->findChild<QLabel*>("ModelReadIdentity")->text().contains("LLN0$Events"));
    inspector->SetPage(InspectorPage::Evidence);
    QVERIFY(evidenceBrowser->toPlainText().contains(QStringLiteral("试验事件·跳闸 & 告警")));
    capture("data-set-names");
    view->SetSclContext(settingsSource.snapshot(), true);
    QTRY_VERIFY(records->rowCount() == 2 && records->item(0, 5)->text() == QStringLiteral("Events"));
    view->SetSclContext(settingsSource.snapshot(), false);
    filter->setText(QStringLiteral("试验事件"));
    QTest::keyClick(filter, Qt::Key_Return);
    QTRY_VERIFY(records->rowCount() == 2 && records->item(1, 5)->text() == QStringLiteral("试验事件·跳闸 & 告警"));
    filter->setText("GGIO1");
    QTest::keyClick(filter, Qt::Key_Return);
    QTRY_COMPARE(records->rowCount(), 1);
    auto* exportOnline = view->findChild<QPushButton*>("OnlineModelExportJson");
    QVERIFY(exportOnline && exportOnline->isEnabled());
    if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
        theme->ApplyLanguage("en");
        QTRY_COMPARE(route("mms-model")->text(0), QString("MMS model"));
        QCOMPARE(routeId(), QString("data-sets"));
        QCOMPARE(filter->text(), QString("GGIO1"));
        QCOMPARE(records->rowCount(), 1);
        theme->ApplyLanguage("zh");
    }
    selectRoute("known-address");
    target->setText("127.0.0.2");
    selectRoute("mms-model");
    QCOMPARE(records->rowCount(), 0);
    QVERIFY(!exportOnline->isEnabled());
    QVERIFY(!view->findChild<QPushButton*>("OnlineModelExportCsv")->isEnabled());
    QCOMPARE(scl->snapshot(), sclSnapshot);

    selectRoute("discovery");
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
    QCOMPARE(routeId(), QString("known-address"));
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
    selectRoute("scl-comparison");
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
        QTRY_COMPARE(route("scl-comparison")->text(0), QString("SCL comparison"));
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

    selectRoute("known-address");
    read->click();
    QTRY_VERIFY(onlineService->Current().progress.pagesReceived > 0 && onlineService->Active());
    selectRoute("reports");
    QVERIFY(ShellVisible(progress) && ShellVisible(cancel));
    cancel->click();
    QTRY_VERIFY_WITH_TIMEOUT(!onlineService->Active(), 5000);
    QCOMPARE(onlineService->Current().state, ModelReadConnectState::Canceled);
    QVERIFY(onlineService->LastRead().model);
    QCOMPARE(onlineService->LastRead().model->status, OnlineStatus::Canceled);
    QVERIFY(onlineService->Current().progress.modelRecords > 0);
    QVERIFY(!ShellVisible(progress) && !ShellVisible(cancel));
    capture("online-canceled");

    auto* monitor = window.findChild<MonitoringService*>();
    auto* simulation = window.findChild<SimulationService*>();
    QVERIFY(monitor && simulation);
    const auto monitoringId = monitor->Create("Task2.1 MON", profileStore->Profiles().first());
    const auto simulationId = simulation->Create("Task2.1 SIM", SimulationService::DemoSeed());
    monitor->Start(monitoringId);
    simulation->Start(simulationId);
    QTRY_COMPARE(monitor->Find(monitoringId)->state, MonitoringState::Connected);
    QTRY_COMPARE(simulation->Find(simulationId)->state, SimulationState::Running);
    const auto monitorTick = monitor->Find(monitoringId)->tick;
    auto* tasks = window.findChild<UiTaskJournal*>();
    QVERIFY(tasks);
    const auto cancelled = std::find_if(tasks->Records().crbegin(), tasks->Records().crend(),
        [](const UiTaskRecord& record) { return !record.active && record.source == "MMS model read"; });
    QVERIFY(cancelled != tasks->Records().crend());
    const QString oldTask = cancelled->id;
    selectRoute("known-address");
    read->click();
    QVERIFY(onlineService->Active());
    const auto task = std::find_if(tasks->Records().cbegin(), tasks->Records().cend(),
        [](const UiTaskRecord& record) { return record.active && record.source == "MMS model read"; });
    QVERIFY(task != tasks->Records().cend());
    const QString readTask = task->id;
    QVERIFY(readTask != oldTask);
    QVERIFY(!tasks->Cancel(oldTask));
    window.findChild<QAction*>("ShowModuleMonitoring")->trigger();
    QVERIFY(!ShellVisible(progress));
    QVERIFY(tasks->Cancel(readTask));
    QTRY_VERIFY_WITH_TIMEOUT(!onlineService->Active(), 5000);
    QCOMPARE(onlineService->Current().state, ModelReadConnectState::Canceled);
    QTRY_VERIFY(monitor->Find(monitoringId)->tick > monitorTick);
    QCOMPARE(monitor->Find(monitoringId)->state, MonitoringState::Connected);
    QCOMPARE(simulation->Find(simulationId)->state, SimulationState::Running);
    window.findChild<QAction*>("ShowModuleModelRead")->trigger();
    QVERIFY(!ShellVisible(progress) && !ShellVisible(cancel));
#endif
    QCOMPARE(scl->snapshot(), sclSnapshot);
    QCOMPARE(profileStore->Profiles().size(), profileCount);
}
