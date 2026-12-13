#include "modelread/ModelReadExport.hpp"
#include "modelread/ModelReadResultView.hpp"
#include "modelread/ModelReadSettingsView.hpp"
#include <QProxyStyle>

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
    const auto empty = add("Empty", "VISIBLE STRING", QStringLiteral("")).value;
    settings.samples[empty].item.replace(0, 5, QStringLiteral("TCTR1"));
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
    QVERIFY(!table->isColumnHidden(5));
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("—"));
    QCOMPARE(table->item(0, 5)->text(), QStringLiteral("SYNTHETIC/GGIO1$SP$Zero$setVal"));
    const auto* nodes = view.findChild<QComboBox*>("ModelReadSettingsNode");
    QCOMPARE(nodes->itemText(nodes->findData("TCTR1")), QStringLiteral("TCTR1  〔电流互感器〕"));
    QCOMPARE(nodes->itemText(nodes->findData("GGIO1")), QStringLiteral("GGIO1"));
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
    const bool nativeReview = qEnvironmentVariableIntValue("IEC61850_TASK3_P4_NATIVE") == 1;
    const auto output = qEnvironmentVariable("IEC61850_TASK3_P3_OUTPUT");
    QVERIFY(!output.isEmpty() && QDir(output).exists());
    QTemporaryDir preferences;
    QVERIFY(preferences.isValid());
    IsolateSettings(preferences.path());
    MainWindow window;
    window.resize(1280, 800);
    if (nativeReview) {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("windows"));
        class NoAnimationStyle final : public QProxyStyle {
        public:
            NoAnimationStyle() : QProxyStyle(QStringLiteral("Fusion")) {}
            int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                QStyleHintReturn* data) const override
            {
                return hint == SH_Widget_Animation_Duration ? 0 : QProxyStyle::styleHint(hint, option, widget, data);
            }
        };
        auto* style = new NoAnimationStyle;
        qApp->setStyle(style);
        QApplication::setEffectEnabled(Qt::UI_General, false);
        QCOMPARE(style->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, nullptr, nullptr), 0);
    }
    window.show();
    if (nativeReview)
        QVERIFY(window.winId() && window.windowHandle());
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
    if (nativeReview) {
        QVERIFY(engineering);
        Scl::TaskControl task;
        const auto fileScope = ResolveModelReadFileScope(*engineering, QStringLiteral("172.200.1.185"), {}, task.cancelled);
        const auto loopbackScope = ResolveModelReadFileScope(*engineering, QStringLiteral("127.0.0.1"), {}, task.cancelled);
        QVERIFY(fileScope.scope && fileScope.scope->iedName == "PL2201B" && fileScope.scope->apName == "S1");
        QVERIFY(!loopbackScope.scope);
        ModelReadSclEvidence file(*engineering, *fileScope.scope, task);
        const auto ct = file.Find("PL2201BPROT", "TCTR1$SP$ARtg$setMag$f", "SP");
        QVERIFY(ct.object);
        const auto description = file.Describe(*ct.object);
        const auto* title = description.ObjectTitle();
        QVERIFY(title);
        QCOMPARE(title->value, QStringLiteral("CT一次额定值"));
        qInfo().noquote() << "SCL scope" << fileScope.Label() << fileScope.scope->address
            << "CT line" << engineering->analysis.document->nodes[title->node].source.line;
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
    if (nativeReview) {
        QCOMPARE(online.state, ModelReadConnectState::ConnectedAndClosed);
        QVERIFY(!online.model->resumable && online.model->stop == ReadStop::None);
        qInfo() << "Read elapsed ms" << service->ElapsedMs() << "requests" << online.model->requests
            << "pages" << online.model->pages << "stop" << ReadStopKey(online.model->stop)
            << "peak working set bytes after read" << Memory().peakWorkingSet;
    }
    auto* filter = view->findChild<QLineEdit*>("ModelReadSettingsSearch");
    auto* table = view->findChild<QTableWidget*>("ModelReadSettingsRecords");
    QVERIFY(filter && table);
    filter->setText("PL2201BPROT/TCTR1$SP$ARtg$setMag$f");
    QTest::keyClick(filter, Qt::Key_Return);
    QTRY_COMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 5)->text(), filter->text());
    QVERIFY(!table->isColumnHidden(5) && !table->item(0, 0)->text().isEmpty());
    auto* nodes = view->findChild<QComboBox*>("ModelReadSettingsNode");
    QVERIFY(nodes && nodes->findData("TCTR1") > 0);
    nodes->setCurrentIndex(nodes->findData("TCTR1"));
    QTRY_COMPARE(table->rowCount(), 1);
    QCOMPARE(nodes->currentText(), QStringLiteral("TCTR1  〔电流互感器〕"));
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
    inspector->SetPage(InspectorPage::Evidence);
    const auto* evidence = inspector->currentWidget()->findChild<QTextBrowser*>();
    QVERIFY(evidence->toHtml().contains("<table"));
    QVERIFY(evidence->toPlainText().contains(QStringLiteral("IEC 61850-7-4:2010 §5.15.4 (TCTR)")));
    QVERIFY(window.grab().save(QDir(output).filePath("iedscout-settings.png")));

    if (nativeReview) {
        auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager");
        QVERIFY(theme);
        const std::array sizes{QSize(1600, 1000), QSize(1000, 640), QSize(1280, 800)};
        for (const auto size : sizes) {
            const bool english = size.width() == 1000;
            window.resize(size);
            theme->ApplyTheme(english ? QStringLiteral("light") : QStringLiteral("dark"));
            theme->ApplyLanguage(english ? QStringLiteral("en") : QStringLiteral("zh"));
            QTRY_COMPARE(table->horizontalHeaderItem(0)->text(),
                english ? QStringLiteral("Business name") : QStringLiteral("业务名称"));
            QCOMPARE(window.size(), size);
            QCOMPARE(table->item(0, 5)->text(), filter->text());
            QCOMPARE(table->item(0, 0)->text(), QStringLiteral("CT一次额定值"));
            QCOMPARE(nodes->currentData().toString(), QStringLiteral("TCTR1"));
            QVERIFY(evidence->toHtml().contains("<table"));
            QVERIFY(window.grab().save(QDir(output).filePath(QStringLiteral("native-%1.png").arg(size.width()))));
            qInfo() << "Native Qt" << size << qApp->property("UiTheme") << qApp->property("UiLanguage")
                << "DPR" << window.devicePixelRatioF();
        }
    } else {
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
    }
    auto* navigation = qobject_cast<QTreeWidget*>(view->Navigation());
    QTreeWidgetItem* modelRoute = nullptr;
    QTreeWidgetItem* dataSetRoute = nullptr;
    for (QTreeWidgetItemIterator item(navigation); *item; ++item) {
        if ((*item)->data(0, Qt::UserRole + 1).toString() == "mms-model")
            modelRoute = *item;
        if ((*item)->data(0, Qt::UserRole + 1).toString() == "data-sets")
            dataSetRoute = *item;
    }
    QVERIFY(modelRoute && dataSetRoute);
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
    navigation->setCurrentItem(dataSetRoute);
    modelFilter->setText("PL2201BLD0/LLN0$dsRelayDin");
    QTest::keyClick(modelFilter, Qt::Key_Return);
    QTRY_VERIFY(modelTable->rowCount() > 1);
    QCOMPARE(modelTable->item(0, 1)->text(), QStringLiteral("LLN0$dsRelayDin"));
    for (int i = 0; i < modelTable->rowCount(); ++i)
        QCOMPARE(modelTable->item(i, 5)->text(), QStringLiteral("dsRelayDin"));
    modelTable->selectRow(1);
    QVERIFY(evidence->toPlainText().contains(QStringLiteral("PL2201BLD0/LLN0$dsRelayDin")));
    QVERIFY(window.grab().save(QDir(output).filePath("iedscout-data-sets.png")));
    QCOMPARE(service->LastRead().model, online.model);
    qInfo("IEDScout batches=%d requests=%d, fields=%d/%d", online.progress.batches,
        online.model->requests, online.progress.settingsSucceeded, online.progress.settingsPlanned);
}
