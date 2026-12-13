#include "modelread/ModelReadExport.hpp"
#include "modelread/ModelReadResultView.hpp"
#include "modelread/ModelReadSettingsView.hpp"

void MainWindowBaselineTest::Task3ModelReadPresentation()
{
    if (!QCoreApplication::arguments().contains("Task3ModelReadPresentation"))
        QSKIP("Dedicated Task3 presentation workflow");
    using namespace iec61850sim;
    ModelReadConnectionEvidence online;
    online.fullRead = true;
    online.id = QUuid::createUuid();
    online.finishedUtc = QDateTime::currentDateTimeUtc();
    auto snapshot = std::make_shared<ModelReadOnlineResult>();
    auto& settings = snapshot->settings;
    settings.directoryComplete = true;
    online.model = snapshot;
    const auto sample = [&](const QString& item, const QString& type, const QString& value, OnlineStatus status) {
        OnlineRecord row{"SYNTHETIC", item, "setting-field", item.section('$', 1, 1), type};
        row.status = status;
        if (status == OnlineStatus::Available)
            row.fields.append({{}, type, value});
        settings.samples.append(row);
        return int(settings.samples.size()) - 1;
    };
    const auto add = [&](const QString& name, const QString& type, const QString& value,
                         OnlineStatus status = OnlineStatus::Available) -> OnlineSetting& {
        settings.rows.append(OnlineSetting{sample("GGIO1$SP$" + name + "$setVal", type, value, status)});
        return settings.rows.back();
    };
    auto& zero = add("Zero", "INTEGER", "0");
    zero.lower = sample("GGIO1$CF$Zero$minVal", "INTEGER", "0", OnlineStatus::Available);
    zero.upper = sample("GGIO1$CF$Zero$maxVal", "INTEGER", "0", OnlineStatus::Available);
    auto& single = add("Single", "INTEGER", "-3");
    single.upper = sample("GGIO1$CF$Single$maxVal", "INTEGER", "7", OnlineStatus::Available);
    add("Switch", "BOOLEAN", "false");
    add("Empty", "VISIBLE STRING", QStringLiteral(""));
    add("Pending", "INTEGER", {}, OnlineStatus::Unread);
    add("Failed", "INTEGER", {}, OnlineStatus::Denied);
    auto& names = snapshot->categories[int(OnlineCategory::Model)].records;
    names.append({"SYNTHETIC", "LLN0$ST$Mod$stVal", "data-component", "ST", "INTEGER"});

    ModelReadSettingsView view;
    view.resize(960, 480);
    view.show();
    view.SetOnline(online);
    auto* table = view.findChild<QTableWidget*>("ModelReadSettingsRecords");
    QVERIFY(table);
    QTRY_COMPARE(table->rowCount(), 6);
    QCOMPARE(table->item(0, 1)->text(), QStringLiteral("0"));
    QCOMPARE(table->item(0, 3)->text(), QStringLiteral("—"));
    QCOMPARE(table->item(0, 4)->text(), QStringLiteral("—"));
    QVERIFY(table->item(0, 3)->toolTip().contains(QStringLiteral("上下限顺序或相等范围未确认")));
    QVERIFY(table->item(0, 1)->textAlignment() & Qt::AlignRight);
    QCOMPARE(table->item(1, 3)->text(), QStringLiteral("—"));
    QCOMPARE(table->item(1, 4)->text(), QStringLiteral("7"));
    QCOMPARE(table->item(2, 1)->text(), QStringLiteral("false"));
    QVERIFY(table->item(2, 3)->toolTip().contains(QStringLiteral("不适用")));
    QCOMPARE(table->item(3, 1)->text(), QStringLiteral("\"\""));
    QCOMPARE(table->item(4, 1)->text(), QStringLiteral("—"));
    QVERIFY(view.findChild<QLabel*>("ModelReadSettingsSummary")->text().contains(QStringLiteral("未选用 SCL 工程")));
    QVERIFY(table->isColumnHidden(7));
    auto* status = view.findChild<QComboBox*>("ModelReadSettingsStatus");
    status->setCurrentIndex(2);
    QTRY_COMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 5)->text(), QStringLiteral("SYNTHETIC/GGIO1$SP$Pending$setVal"));
    status->setCurrentIndex(3);
    QTRY_COMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 5)->text(), QStringLiteral("SYNTHETIC/GGIO1$SP$Failed$setVal"));

    ModelReadResultView model;
    model.resize(960, 480);
    model.show();
    model.SetEvidence(online);
    auto* records = model.findChild<QTableWidget*>("OnlineModelRecords");
    QTRY_COMPARE(records->rowCount(), 1);
    QCOMPARE(records->item(0, 1)->text(), QStringLiteral("—"));
    QVERIFY(records->item(0, 1)->toolTip().contains(QStringLiteral("术语上下文待确认")));
}

void MainWindowBaselineTest::Task3IedScoutReadOnly()
{
    if (!QCoreApplication::arguments().contains("Task3IedScoutReadOnly"))
        QSKIP("Explicit local Task3 IEDScout verification only");
    using namespace iec61850sim;
    QVERIFY(ModelReadConnectionService::Available());
    const auto output = qEnvironmentVariable("IEC61850_TASK3_P3_OUTPUT");
    QVERIFY(!output.isEmpty() && QDir(output).exists());
    QTemporaryDir preferences;
    QVERIFY(preferences.isValid());
    IsolateSettings(preferences.path());
    MainWindow window;
    window.resize(1280, 800);
    window.show();
    std::shared_ptr<const SclSnapshot> engineering;
    const auto sclPath = qEnvironmentVariable("IEC61850_TASK3_P3_SCL");
    if (!sclPath.isEmpty()) {
        auto* analysis = window.findChild<SclAnalysisService*>();
        QVERIFY(analysis && QFileInfo::exists(sclPath));
        analysis->Open(sclPath);
        QTRY_COMPARE_WITH_TIMEOUT(analysis->state(), SclAnalysisService::State::Ready, 18000);
        engineering = analysis->snapshot();
        QVERIFY(engineering);
    }
    window.findChild<QAction*>("ShowModuleModelRead")->trigger();
    auto* view = window.findChild<ModelReadView*>();
    QVERIFY(view);
    auto* service = view->findChild<ModelReadConnectionService*>();
    QVERIFY(service);
    auto* adapter = view->findChild<QComboBox*>("ModelReadOnlineInterface");
    auto* target = view->findChild<QLineEdit*>("ModelReadOnlineTarget");
    auto* read = view->findChild<QPushButton*>("ModelReadOnlineRead");
    QVERIFY(adapter && target && read);
    int loopback = -1;
    for (int i = 0; i < adapter->count(); ++i)
        if (adapter->itemText(i).contains("127.0.0.1"))
            loopback = i;
    QVERIFY(loopback >= 0);
    adapter->setCurrentIndex(loopback);
    target->setText("127.0.0.1");
    view->findChild<QSpinBox*>("ModelReadOnlinePort")->setValue(102);
    QVERIFY(read->isEnabled());
    read->click();
    QVERIFY(service->Active());
    QTRY_VERIFY_WITH_TIMEOUT(!service->Active(), 55000);
    const auto online = service->LastRead();
    QVERIFY(online.model && online.endpoint.target == "127.0.0.1" && online.endpoint.port == 102);
    QCOMPARE(online.progress.settingsSucceeded, online.progress.settingsPlanned);
    QVERIFY(online.progress.settingsPlanned > 0);
    auto* filter = view->findChild<QLineEdit*>("ModelReadSettingsSearch");
    auto* table = view->findChild<QTableWidget*>("ModelReadSettingsRecords");
    QVERIFY(filter && table);
    filter->setText("PL2201BPROT/TCTR1$SP$ARtg$setMag$f");
    QTest::keyClick(filter, Qt::Key_Return);
    QTRY_COMPARE(table->rowCount(), 1);
    if (engineering)
        QVERIFY(view->findChild<QLabel*>("ModelReadSettingsSummary")->text().contains(QStringLiteral("SCL 与在线范围未匹配")));
    const QStringList cells{table->item(0, 1)->text(), table->item(0, 2)->text(),
        table->item(0, 3)->text(), table->item(0, 4)->text()};
    table->setCurrentCell(0, 0);
    auto* inspector = view->Inspector()->findChild<SclInspector*>();
    auto* module = window.findChild<WorkbenchModule*>("ModelReadModule");
    QVERIFY(inspector && module);
    module->OpenInspector();
    inspector->SetPage(InspectorPage::Properties);
    const auto properties = inspector->currentWidget()->findChild<QTextBrowser*>()->toPlainText();
    for (const auto& expected : {QStringLiteral("值 · ") + cells[0], QStringLiteral("下限 · ") + cells[2], QStringLiteral("上限 · ") + cells[3]})
        QVERIFY2(properties.contains(expected), qPrintable(properties));
    QVERIFY(window.grab().save(QDir(output).filePath("iedscout-settings.png")));

    ModelReadExportContext context;
    context.online = online;
    context.snapshot = engineering;
    for (const auto [format, name] : std::array{
             std::pair{ModelReadExportFormat::LegacyReport, "iedscout-v1.json"},
             std::pair{ModelReadExportFormat::ReportV2, "iedscout-v2.json"},
             std::pair{ModelReadExportFormat::Report, "iedscout-v3.json"},
             std::pair{ModelReadExportFormat::SettingsCsv, "iedscout-settings.csv"},
             std::pair{ModelReadExportFormat::CategoryCsv, "iedscout-model.csv"}})
        QCOMPARE(ExportModelRead(context, format, OnlineCategory::Model, QDir(output).filePath(name)), QString());
    QFile source(QDir(output).filePath("iedscout-v3.json"));
    QVERIFY(source.open(QIODevice::ReadOnly));
    const auto rows = QJsonDocument::fromJson(source.readAll()).object()["settings"].toObject()["rows"].toArray();
    bool matched = false;
    for (const auto entry : rows) {
        const auto row = entry.toObject();
        if (row["domain"] != "PL2201BPROT" || row["item"] != "TCTR1$SP$ARtg$setMag$f")
            continue;
        const auto effective = row["effective"].toObject();
        const std::array<const char*, 4> fields{"value", "unit", "lower", "upper"};
        for (int i = 0; i < int(fields.size()); ++i) {
            const auto part = effective[fields[i]].toObject();
            QCOMPARE(cells[i], part.contains("value") ? part["value"].toString() : QStringLiteral("—"));
        }
        matched = true;
    }
    QVERIFY(matched);
    auto* navigation = qobject_cast<QTreeWidget*>(view->Navigation());
    QTreeWidgetItem* modelRoute = nullptr;
    for (QTreeWidgetItemIterator item(navigation); *item; ++item)
        if ((*item)->data(0, Qt::UserRole + 1).toString() == "mms-model")
            modelRoute = *item;
    QVERIFY(modelRoute);
    navigation->setCurrentItem(modelRoute);
    auto* modelFilter = view->findChild<QLineEdit*>("OnlineModelFilter");
    auto* modelTable = view->findChild<QTableWidget*>("OnlineModelRecords");
    QVERIFY(modelFilter && modelTable);
    modelFilter->setText("PL2201BPROT/TCTR1$SP$ARtg$setMag$f");
    QTest::keyClick(modelFilter, Qt::Key_Return);
    QTRY_COMPARE(modelTable->rowCount(), 1);
    QCOMPARE(modelTable->item(0, 0)->text(), QStringLiteral("PL2201BPROT/TCTR1$SP$ARtg$setMag$f"));
    QCOMPARE(modelTable->item(0, 2)->text(), QStringLiteral("SP"));
    QCOMPARE(modelTable->item(0, 3)->text(), QStringLiteral("FLOAT"));
    QCOMPARE(modelTable->item(0, 4)->text(), QStringLiteral("类型已读取"));
    QVERIFY(window.grab().save(QDir(output).filePath("iedscout-mms.png")));
    QCOMPARE(service->LastRead().model, online.model);
    qInfo("IEDScout batches=%d requests=%d, fields=%d/%d", online.progress.batches,
        online.model->requests, online.progress.settingsSucceeded, online.progress.settingsPlanned);
}
