void MainWindowBaselineTest::IedSimWorkflow_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("normal") << QSize(1280, 800);
    QTest::newRow("short") << QSize(1000, 650);
}

void MainWindowBaselineTest::IedSimWorkflow()
{
    if (!QCoreApplication::arguments().contains("IedSimWorkflow")) QSKIP("Dedicated Task4 workflow");
    using namespace iec61850sim;
    using namespace iedsim;
    QFETCH(QSize, size);
    QTemporaryDir temporary; QVERIFY(temporary.isValid()); IsolateSettings(temporary.path());
    MainWindow window; window.resize(size); window.show();
    window.findChild<QAction*>("ShowModuleSimulation")->trigger();
    auto* mode = window.findChild<QComboBox*>("SimulationMode"); QVERIFY(mode); QCOMPARE(mode->currentIndex(), 0);
    mode->setCurrentIndex(1);
    auto* view = window.findChild<IedSimWorkbench*>(); QVERIFY(view && view->isVisible());
    auto* session = view->Session();
    auto* module = window.findChild<WorkbenchModule*>("SimulationModule"); QVERIFY(module);
    const auto capture = [&](const QString& name) {
        const auto out = qEnvironmentVariable("IEC61850_T43_OUTPUT");
        if (out.isEmpty()) return;
        QVERIFY(QDir().mkpath(out)); QTest::qWait(50);
        const auto path = out + '/' + QString::number(size.width()) + '-' + name + ".png";
        QVERIFY(!QFileInfo::exists(path)); QVERIFY(window.grab().save(path));
    };
    const auto button = [&](const char* name) { return window.findChild<QPushButton*>(name); };
    auto* tabs = view->findChild<QTabWidget*>("IedSimPages"); QVERIFY(tabs && tabs->count() == 4);
    QVERIFY(!button("IedSimStart")->isEnabled()); capture("empty");
    const auto sourcePath = temporary.filePath("LoopbackModel.scd");
    QVERIFY(QFile::copy(QStringLiteral(IED_SIM_FIXTURE_DIR "/LoopbackModel.scd"), sourcePath));
    session->OpenScl(sourcePath);
    auto* targets = view->findChild<QComboBox*>("IedSimTargets");
    QTRY_VERIFY_WITH_TIMEOUT(!session->busy() && targets->count() > 1, 10000);
    QCOMPARE(targets->currentIndex(), 0); QVERIFY(!button("IedSimCompile")->isEnabled());
    targets->setCurrentIndex(1); button("IedSimCompile")->click();
    QTRY_VERIFY_WITH_TIMEOUT(session->model() && !session->busy(), 10000);
    QCOMPARE(session->model()->identity.target.ied, QString("LAB_IED"));
    QCOMPARE(session->model()->identity.target.accessPoint, QString("AP1"));
    capture("model");
    window.findChild<QAction*>("FindCurrent")->trigger(); QTRY_COMPARE(tabs->currentIndex(), 1);
    auto* table = view->findChild<QTableView*>("IedSimValues");
    auto* filter = view->findChild<QLineEdit*>("IedSimFilter");
    const QString key = "LAB_DOMAIN/GGIO1$SP$Set1$setMag$f";
    filter->setText(key); QTRY_COMPARE(table->model()->rowCount(), 1);
    QCOMPARE(table->model()->index(0, 0).data().toString(), key);
    QCOMPARE(table->model()->index(0, 4).data().toString(), QString("1.5"));
    table->setCurrentIndex(table->model()->index(0, 0));
    auto* permit = window.findChild<QCheckBox*>("IedSimAllowWrite"); QVERIFY(permit && permit->isEnabled());
    permit->setChecked(true); window.findChild<QCheckBox*>("IedSimFavorite")->setChecked(true);
    window.findChild<QLineEdit*>("IedSimGroup")->setText("Lab"); button("IedSimPolicy")->click();
    QTRY_VERIFY(!session->busy() && session->scenario().fields.value(key).allowWrite);
    QCOMPARE(session->scenario().groups.value("Lab"), QStringList{key});
    auto* scope = view->findChild<QComboBox*>("IedSimScope"); scope->setCurrentIndex(1);
    QTRY_COMPARE(table->model()->rowCount(), 1); scope->setCurrentIndex(scope->findData("Lab"));
    QTRY_COMPARE(table->model()->rowCount(), 1); scope->setCurrentIndex(0);
    tabs->setCurrentIndex(2);
    auto* reports = view->findChild<QTableView*>("IedSimReports"); QTRY_COMPARE(reports->model()->rowCount(), 2);
    const QString reportKey = "LAB_DOMAIN/LLN0$ReportControl$Events$1";
    int row = 0;
    while (row < reports->model()->rowCount() && reports->model()->index(row, 0).data().toString() != reportKey) ++row;
    QVERIFY(row < reports->model()->rowCount()); reports->setCurrentIndex(reports->model()->index(row, 0));
    button("IedSimReportPermit")->click(); QTRY_VERIFY(!session->busy() && session->scenario().reports.value(reportKey));
    module->Responsive()->Dismiss();
    capture("reports");

    QTcpServer occupant; QVERIFY(occupant.listen(QHostAddress::LocalHost, 0)); const auto port = occupant.serverPort();
    tabs->setCurrentIndex(0); view->findChild<QSpinBox*>("IedSimPort")->setValue(port); button("IedSimApplyScene")->click();
    QTRY_VERIFY(!session->busy() && session->scenario().loopbackPort == port);
    const auto scenePath = temporary.filePath("Test.iedsim.json");
    session->SaveScene(scenePath, false); QTRY_VERIFY(!session->busy() && session->sceneRevision().has_value());
    const auto oldModel = session->model(); const auto oldRevision = session->status().revision.run;
    const auto badPath = temporary.filePath("Bad.iedsim.json"); QVERIFY(WriteFile(badPath, "{bad"));
    session->OpenScene(badPath); QTRY_VERIFY(!session->busy()); QCOMPARE(session->model(), oldModel);
    QVERIFY(session->status().revision.run == oldRevision);
    QFile sceneFile(scenePath); QVERIFY(sceneFile.open(QIODevice::ReadOnly));
    auto wrong = QJsonDocument::fromJson(sceneFile.readAll()).object(); sceneFile.close();
    auto identity = wrong.value("model").toObject(); identity.insert("sha256", QString(64, '0')); wrong.insert("model", identity);
    const auto mismatchPath = temporary.filePath("Mismatch.iedsim.json"); QVERIFY(WriteFile(mismatchPath, QJsonDocument(wrong).toJson()));
    session->OpenScene(mismatchPath); QTRY_VERIFY(!session->busy()); QCOMPARE(session->model(), oldModel); QVERIFY(session->message().contains("scene-model-mismatch"));
    if (!session->available()) {
        QVERIFY(!button("IedSimCheck")->isEnabled() && !button("IedSimStart")->isEnabled());
        QCOMPARE(session->status().state, MmsServiceState::Unavailable); capture("unavailable");
        return;
    }
    button("IedSimCheck")->click(); QTRY_VERIFY(!session->busy()); QVERIFY(!session->checked());
    QVERIFY(session->message().contains("port-in-use")); capture("conflict"); occupant.close();
    button("IedSimCheck")->click(); QTRY_VERIFY(!session->busy() && session->checked()); capture("preflight");
    button("IedSimStart")->click(); QTRY_VERIFY(!session->busy() && session->running()); QVERIFY(session->status().listenerVerified);

    tabs->setCurrentIndex(1); QTRY_COMPARE(table->model()->rowCount(), 1);
    const auto java = qEnvironmentVariable("IED_SIM_CLIENT_JAVA"), classpath = qEnvironmentVariable("IED_SIM_CLIENT_CP");
    const bool independent = !java.isEmpty() && !classpath.isEmpty() && size.width() == 1280;
    QProcess client; QByteArray clientLog;
    if (independent) {
        client.setProcessChannelMode(QProcess::MergedChannels);
        client.start(java, {"-cp", classpath, "IedSimWorkbenchClient", QString::number(port)});
        QVERIFY(client.waitForStarted(3000));
        QTRY_VERIFY_WITH_TIMEOUT((clientLog += client.readAll()).contains("REMOTE_UPDATED"), 10000);
        QTRY_COMPARE(table->model()->index(0, 4).data().toString(), QString("2.5"));
        QCOMPARE(table->model()->index(0, 5).data().toString(), QString("MMS"));
    }
    table->setCurrentIndex(table->model()->index(0, 0)); button("IedSimReloadValue")->click();
    auto* input = window.findChild<QLineEdit*>("IedSimValue"); QVERIFY(input && input->isEnabled());
    input->setText("3.25"); QTest::qWait(220); QVERIFY(table->model()->index(0, 4).data().toString() != "3.25");
    QVERIFY(window.findChild<QLabel*>("IedSimPreview")->text().contains("3.25"));
    capture("edit-preview");
    if(auto* theme=qApp->findChild<ThemeManager*>("UiThemeManager")) {
        theme->ApplyLanguage("en"); QCOMPARE(input->text(), QString("3.25")); QCOMPARE(table->model()->headerData(4, Qt::Horizontal).toString(), UiText("值"));
        capture("english-draft"); theme->ApplyLanguage("zh");
    }
    button("IedSimSubmit")->click(); QTRY_COMPARE(table->model()->index(0, 4).data().toString(), QString("3.25"));
    if (independent) {
        QTRY_VERIFY_WITH_TIMEOUT((clientLog += client.readAll()).contains("LOCAL_CONFIRMED"), 10000);
        QTRY_VERIFY(session->status().reports[0].created + session->status().reports[1].created >= 3);
    }
    capture("running");
    module->Responsive()->Dismiss(); capture("running-table");
    auto changeLeaf = [&](const QString& reference, const QString& value) {
        filter->setText(reference); QTRY_COMPARE(table->model()->rowCount(), 1);
        QCOMPARE(table->model()->index(0, 0).data().toString(), reference);
        table->setCurrentIndex(table->model()->index(0, 0)); button("IedSimReloadValue")->click();
        input->setText(value); button("IedSimSubmit")->click(); QTRY_VERIFY(!session->busy());
    };
    changeLeaf("LAB_DOMAIN/GGIO1$ST$Ind1$q", "2");
    QTRY_COMPARE(table->model()->index(0, 4).data().toString(), QString("2"));
    if (independent) QTRY_VERIFY_WITH_TIMEOUT((clientLog += client.readAll()).contains("QUALITY_CONFIRMED"), 10000);
    changeLeaf("LAB_DOMAIN/GGIO1$ST$Ind1$t", "2026-12-17T08:00:01Z");
    QTRY_VERIFY(table->model()->index(0, 4).data().toString().startsWith("2026-12-17T08:00:01"));
    if (independent) QTRY_VERIFY_WITH_TIMEOUT((clientLog += client.readAll()).contains("TIMESTAMP_CONFIRMED"), 10000);
    filter->setText(key); QTRY_COMPARE(table->model()->rowCount(), 1); QTRY_COMPARE(table->model()->index(0,4).data().toString(), QString("3.25"));
    table->setCurrentIndex(table->model()->index(0,0)); button("IedSimReloadValue")->click();
    window.findChild<QCheckBox*>("IedSimForce")->setChecked(true); button("IedSimForceCommit")->click(); QTRY_VERIFY(!session->busy());
    QTRY_COMPARE(table->model()->index(0,8).data().toString(), UiText("是"));
    button("IedSimReloadValue")->click(); input->setText("4.5"); button("IedSimSubmit")->click();
    QTRY_VERIFY(!session->busy() && !session->result().items.isEmpty()); QCOMPARE(session->result().items.front().error, QString("forced"));
    QCOMPARE(table->model()->index(0,4).data().toString(), QString("3.25"));
    mode->setCurrentIndex(0); QTest::qWait(250); QVERIFY(session->running()); mode->setCurrentIndex(1);
    tabs->setCurrentIndex(3); capture("audit");
    auto* audit = view->findChild<QTableView*>("IedSimAudit");
    QTRY_VERIFY(audit->model()->rowCount() > 0); const int frozenRows = audit->model()->rowCount();
    view->findChild<QCheckBox*>("IedSimAuditFrozen")->setChecked(true);
    const auto exportPath = temporary.filePath("Audit.json"); session->ExportAudit(exportPath); QTRY_VERIFY(QFileInfo::exists(exportPath));
    QElapsedTimer stopElapsed; stopElapsed.start();
    if(size.width() == 1000) {
        auto* journal = window.findChild<UiTaskJournal*>(); QVERIFY(journal);
        QString id;
        for (const auto& record : journal->Records()) if (record.source == "IED SIM MMS" && record.active) id = record.id;
        QVERIFY(!id.isEmpty()); QVERIFY(journal->Cancel(id));
    } else button("IedSimStop")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!session->busy() && !session->running(), 2000);
    qInfo() << "Stop" << session->status().releaseVerified << session->status().error << "ms" << stopElapsed.elapsed();
    QVERIFY(stopElapsed.elapsed() <= 2000);
    QVERIFY2(session->status().releaseVerified, qPrintable(session->status().error));
    QCOMPARE(audit->model()->rowCount(), frozenRows); view->findChild<QCheckBox*>("IedSimAuditFrozen")->setChecked(false);
    if (independent) {
        QTRY_COMPARE_WITH_TIMEOUT(client.state(), QProcess::NotRunning, 10000);
        clientLog += client.readAll(); qInfo().noquote() << clientLog; QCOMPARE(client.exitCode(), 0); QVERIFY(clientLog.contains("ASSOCIATION_CLOSED"));
    }
    QVERIFY(occupant.listen(QHostAddress::LocalHost, port)); occupant.close();
    session->OpenScene(scenePath); QTRY_VERIFY(!session->busy() && session->status().revision.run.instance != oldRevision.instance);
    QVERIFY(!session->running()); QCOMPARE(session->scenario().fields.value(key).allowWrite, true);
    tabs->setCurrentIndex(1); filter->setText(key); QTRY_COMPARE(table->model()->rowCount(), 1);
    QTRY_COMPARE(table->model()->index(0, 4).data().toString(), QString("1.5")); capture("reopened");
    button("IedSimCheck")->click(); QTRY_VERIFY(session->checked()); button("IedSimStart")->click(); button("IedSimStop")->click();
    QTRY_VERIFY(!session->busy() && !session->running()); QVERIFY(occupant.listen(QHostAddress::LocalHost, port)); occupant.close();
    button("IedSimCheck")->click(); QTRY_VERIFY(session->checked()); button("IedSimStart")->click(); QTRY_VERIFY(session->running());
    stopElapsed.restart(); window.close(); QVERIFY(occupant.listen(QHostAddress::LocalHost, port));
    qInfo() << "Window close and socket reuse ms" << stopElapsed.elapsed(); QVERIFY(stopElapsed.elapsed() <= 2000);
}

void MainWindowBaselineTest::IedSimExtendedWorkflow()
{
    if (!QCoreApplication::arguments().contains("IedSimExtendedWorkflow")) QSKIP("Dedicated Task4 extended workflow");
    using namespace iec61850sim;
    using namespace iedsim;
    QTemporaryDir temporary; QVERIFY(temporary.isValid()); IsolateSettings(temporary.path());
    MainWindow window; window.resize(1280, 800); window.show();
    window.findChild<QAction*>("ShowModuleSimulation")->trigger();
    window.findChild<QComboBox*>("SimulationMode")->setCurrentIndex(1);
    auto* view = window.findChild<IedSimWorkbench*>(); QVERIFY(view);
    auto* session = view->Session();
    const auto button = [&](const char* name) { return window.findChild<QPushButton*>(name); };
    const auto path = temporary.filePath("ExtendedModel.scd");
    QVERIFY(QFile::copy(QStringLiteral(IED_SIM_FIXTURE_DIR "/ExtendedModel.scd"), path));
    session->OpenScl(path);
    QTRY_VERIFY(!session->busy() && !session->targets().isEmpty());
    view->findChild<QComboBox*>("IedSimTargets")->setCurrentIndex(1);
    button("IedSimCompile")->click(); QTRY_VERIFY(!session->busy() && session->model());
    QTcpServer occupant; QVERIFY(occupant.listen(QHostAddress::LocalHost, 0));
    const auto port = occupant.serverPort(); occupant.close();
    auto* clients = view->findChild<QSpinBox*>("IedSimMaxClients"); QVERIFY(clients);
    clients->setValue(2); view->findChild<QSpinBox*>("IedSimPort")->setValue(port);
    button("IedSimApplyScene")->click(); QTRY_VERIFY(!session->busy() && session->scenario().maxClients == 2);
    auto* tabs = view->findChild<QTabWidget*>("IedSimPages"); tabs->setCurrentIndex(1);
    auto* table = view->findChild<QTableView*>("IedSimValues");
    const QString control = "LAB_DOMAIN/GGIO1$CF$Ctl1$ctlModel", feedback = "LAB_DOMAIN/GGIO1$ST$Ind1$stVal";
    view->findChild<QLineEdit*>("IedSimFilter")->setText(control);
    QTRY_COMPARE(table->model()->rowCount(), 1);
    QCOMPARE(table->model()->index(0, 0).data().toString(), control);
    table->setCurrentIndex(table->model()->index(0, 0));
    auto* mapping = button("IedSimControlMapping"); QVERIFY(mapping && mapping->isEnabled());
    QTimer::singleShot(0, &window, [feedback] {
        if (auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
            dialog->setTextValue(feedback); dialog->accept();
        }
    });
    mapping->click(); QTRY_VERIFY(!session->busy() && session->scenario().controls.value(control) == feedback);
    tabs->setCurrentIndex(2);
    auto* reports = view->findChild<QTableView*>("IedSimReports"); QTRY_COMPARE(reports->model()->rowCount(), 4);
    const QString buffered = "LAB_DOMAIN/LLN0$ReportControl$Buffered$1";
    int row = 0;
    while (row < reports->model()->rowCount() && reports->model()->index(row, 0).data().toString() != buffered) ++row;
    QVERIFY(row < reports->model()->rowCount()); QCOMPARE(reports->model()->index(row, 11).data().toString(), QString("BRCB"));
    reports->setCurrentIndex(reports->model()->index(row, 0)); button("IedSimReportPermit")->click();
    QTRY_VERIFY(!session->busy() && session->scenario().reports.value(buffered));
    if (session->available()) {
        tabs->setCurrentIndex(0); button("IedSimCheck")->click(); QTRY_VERIFY(!session->busy());
        QVERIFY(session->message().contains("buffered-loopback-owner-requires-single-client"));
        clients->setValue(1); button("IedSimApplyScene")->click(); QTRY_VERIFY(!session->busy() && session->scenario().maxClients == 1);
        button("IedSimCheck")->click(); QTRY_VERIFY(!session->busy() && session->checked());
        button("IedSimStart")->click(); QTRY_VERIFY(!session->busy() && session->running());
        button("IedSimStop")->click(); QTRY_VERIFY(!session->busy() && !session->running());
        QVERIFY(session->status().releaseVerified);
    } else QVERIFY(!button("IedSimStart")->isEnabled());
    const auto scene = temporary.filePath("Extended.iedsim.json");
    session->SaveScene(scene, false); QTRY_VERIFY(!session->busy() && session->sceneRevision());
    session->OpenScene(scene); QTRY_VERIFY(!session->busy());
    QCOMPARE(session->scenario().controls.value(control), feedback);
    QVERIFY(session->scenario().reports.value(buffered) && !session->running());
    window.close();
}

void MainWindowBaselineTest::IedSimGooseWorkflow()
{
    if (!QCoreApplication::arguments().contains("IedSimGooseWorkflow")) QSKIP("Dedicated GOOSE workflow");
    using namespace iec61850sim;
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    IsolateSettings(temporary.path());
    MainWindow window;
    window.resize(1000, 650);
    window.show();
    window.findChild<QAction*>("ShowModuleSimulation")->trigger();
    window.findChild<QComboBox*>("SimulationMode")->setCurrentIndex(1);
    auto* view = window.findChild<IedSimWorkbench*>();
    QVERIFY(view);
    auto* session = view->Session();
    auto* pages = view->findChild<QTabWidget*>("IedSimPages");
    auto* publications = view->findChild<QTabWidget*>("IedSimPublications");
    QVERIFY(pages && publications);
    pages->setCurrentIndex(2);
    publications->setCurrentIndex(1);
    auto* table = view->findChild<QTableView*>("IedSimGoose");
    auto* start = view->findChild<QPushButton*>("IedSimGooseStart");
    auto* check = view->findChild<QPushButton*>("IedSimGooseCheck");
    auto* stop = view->findChild<QPushButton*>("IedSimGooseStop");
    QVERIFY(table && start && check && stop);
    QVERIFY(!start->isEnabled() && !check->isEnabled());
    const auto path = temporary.filePath("GooseModel.scd");
    QVERIFY(QFile::copy(QStringLiteral(IED_SIM_FIXTURE_DIR "/GooseModel.scd"), path));
    session->OpenScl(path);
    QTRY_VERIFY(!session->busy() && !session->targets().isEmpty());
    view->findChild<QComboBox*>("IedSimTargets")->setCurrentIndex(1);
    view->findChild<QPushButton*>("IedSimCompile")->click();
    QTRY_VERIFY(!session->busy() && session->model());
    QTRY_COMPARE(table->model()->rowCount(), 3);
    QVERIFY(!table->currentIndex().isValid());
    table->setCurrentIndex(table->model()->index(2, 0));
    QVERIFY(!check->isEnabled());
    table->setCurrentIndex(table->model()->index(0, 0));
    QCOMPARE(table->model()->index(0, 3).data().toString(), QString("0042"));
    auto* test = view->findChild<QCheckBox*>("IedSimGooseTest");
    QVERIFY(test);
    test->setChecked(true);
    QVERIFY(check->isEnabled() && !start->isEnabled());
    check->click();
    QTRY_VERIFY(!session->busy() && start->isEnabled());
    test->setChecked(false);
    QVERIFY(!start->isEnabled());
    test->setChecked(true);
    start->click();
    QTRY_VERIFY(!session->busy() && session->status().goose[0].active);
    QVERIFY(!session->status().listenerVerified);
    QTRY_VERIFY(session->status().goose[0].frames > 1);
    table->setCurrentIndex(table->model()->index(1, 0));
    QVERIFY(!test->isChecked());
    check->click();
    QTRY_VERIFY(!session->busy() && start->isEnabled());
    start->click();
    QTRY_VERIFY(!session->busy() && session->status().goose[1].active);
    if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
        theme->ApplyLanguage("en");
        QCOMPARE(table->currentIndex().row(), 1);
        QVERIFY(session->status().goose[0].active && session->status().goose[1].active);
        theme->ApplyLanguage("zh");
    }
    stop->click();
    QTRY_VERIFY(!session->busy() && !session->status().goose[1].active);
    QVERIFY(session->status().goose[0].active);
    const auto frames = session->status().goose[0].frames;
    QTRY_VERIFY(session->status().goose[0].frames > frames);
    view->findChild<QPushButton*>("IedSimStop")->click();
    QTRY_VERIFY(!session->busy() && !session->running());
    QVERIFY(!session->status().gooseActive);
    window.close();
}

void MainWindowBaselineTest::IedSimSvWorkflow()
{
    if (!QCoreApplication::arguments().contains("IedSimSvWorkflow")) QSKIP("Dedicated SV workflow");
    using namespace iec61850sim;
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    IsolateSettings(temporary.path());
    MainWindow window;
    window.resize(1000, 650);
    window.show();
    window.findChild<QAction*>("ShowModuleSimulation")->trigger();
    window.findChild<QComboBox*>("SimulationMode")->setCurrentIndex(1);
    auto* view = window.findChild<IedSimWorkbench*>();
    QVERIFY(view);
    auto* session = view->Session();
    view->findChild<QTabWidget*>("IedSimPages")->setCurrentIndex(2);
    view->findChild<QTabWidget*>("IedSimPublications")->setCurrentIndex(2);
    auto* table = view->findChild<QTableView*>("IedSimSv");
    auto* channels = view->findChild<QTableView*>("IedSimSvChannels");
    auto* configure = view->findChild<QPushButton*>("IedSimSvConfigure");
    auto* check = view->findChild<QPushButton*>("IedSimSvCheck");
    auto* start = view->findChild<QPushButton*>("IedSimSvStart");
    auto* step = view->findChild<QPushButton*>("IedSimSvStep");
    auto* cycle = view->findChild<QPushButton*>("IedSimSvCycle");
    auto* stop = view->findChild<QPushButton*>("IedSimSvStop");
    QVERIFY(table && channels && configure && check && start && step && cycle && stop);
    QVERIFY(!start->isEnabled() && !check->isEnabled());
    const auto path = temporary.filePath("SvModel.scd");
    QVERIFY(QFile::copy(QStringLiteral(IED_SIM_FIXTURE_DIR "/SvModel.scd"), path));
    session->OpenScl(path);
    QTRY_VERIFY(!session->busy() && !session->targets().isEmpty());
    view->findChild<QComboBox*>("IedSimTargets")->setCurrentIndex(1);
    view->findChild<QPushButton*>("IedSimCompile")->click();
    QTRY_VERIFY(!session->busy() && session->model());
    QTRY_COMPARE(table->model()->rowCount(), 2);
    QVERIFY(!table->currentIndex().isValid());
    table->setCurrentIndex(table->model()->index(0, 0));
    QCOMPARE(table->model()->index(0, 3).data().toString(), QString("4001"));
    QTRY_COMPARE(channels->model()->rowCount(), 4);
    check->click();
    QTRY_VERIFY(!session->busy() && session->message() == "sv-channel-unconfigured");
    QVERIFY(!start->isEnabled());
    for (int i = 0; i < 4; ++i) {
        channels->setCurrentIndex(channels->model()->index(i, 0));
        QVERIFY(configure->isEnabled());
        QTimer::singleShot(0, &window, [i] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            dialog->findChild<QComboBox*>("IedSimSvUnit")->setCurrentIndex(i == 3 ? 1 : 0);
            dialog->findChild<QComboBox*>("IedSimSvMode")->setCurrentIndex(i == 3 ? 0 : 2);
            dialog->findChild<QLineEdit*>("IedSimSvScale")->setText(i == 3 ? "0.01" : "0.001");
            dialog->findChild<QLineEdit*>("IedSimSvAmplitude")->setText(i == 3 ? "-123.45" : "100");
            dialog->findChild<QLineEdit*>("IedSimSvPhase")->setText(i == 1 ? "-120" : i == 2 ? "120" : "0");
            dialog->accept();
        });
        configure->click();
        QTRY_VERIFY(!session->busy() && session->scenario().sv.value("LAB_DOMAIN/LLN0$SampledValueControl$Primary").size() == i + 1);
    }
    check->click();
    QTRY_VERIFY(!session->busy() && start->isEnabled());
    start->click();
    QTRY_VERIFY(!session->busy() && session->status().svActive);
    QVERIFY(!session->status().listenerVerified && !configure->isEnabled());
    step->click();
    QTRY_COMPARE(session->status().sv[0].sampleIndex, 1u);
    cycle->click();
    QTRY_COMPARE(session->status().sv[0].sampleIndex, 81u);
    QCOMPARE(channels->model()->index(3, 9).data().toString(), QString("-12345"));
    QVERIFY(view->findChild<QLabel*>("IedSimSvInfo")->text().contains("smpSynch=0"));
    if (auto* theme = qApp->findChild<ThemeManager*>("UiThemeManager")) {
        theme->ApplyLanguage("en");
        QCOMPARE(table->currentIndex().row(), 0);
        QCOMPARE(session->status().sv[0].frames, 82u);
        theme->ApplyLanguage("zh");
    }
    stop->click();
    QTRY_VERIFY(!session->busy() && !session->running());
    const auto scene = temporary.filePath("Sv.iedsim.json");
    session->SaveScene(scene, false);
    QTRY_VERIFY(!session->busy() && session->sceneRevision());
    session->OpenScene(scene);
    QTRY_VERIFY(!session->busy() && !session->running());
    QCOMPARE(session->status().sv[0].frames, 0u);
    QCOMPARE(session->status().sv[0].plan.channels[1].waveform.phaseDegrees, -120.0);
    QVERIFY(!session->status().sv[0].checked);
    window.close();
}

void MainWindowBaselineTest::IedSimIntegratedWorkflow()
{
    using namespace iec61850sim;
    using namespace iedsim;
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    IsolateSettings(temporary.path());
    MainWindow window;
    window.resize(1280, 800);
    window.show();
    window.findChild<QAction*>("ShowModuleSimulation")->trigger();
    window.findChild<QComboBox*>("SimulationMode")->setCurrentIndex(1);
    auto* view = window.findChild<IedSimWorkbench*>();
    auto* session = view->Session();
    auto* observation = window.findChild<ObservationService*>();
    QVERIFY(observation);
    const auto path = temporary.filePath("Lab.iid");
    QVERIFY(QFile::copy(QStringLiteral(IED_SIM_FIXTURE_DIR "/LoopbackModel.scd"), path));
    session->OpenScl(path);
    QTRY_VERIFY(!session->busy() && !session->targets().isEmpty());
    session->ChooseTarget(0);
    QTRY_VERIFY(!session->busy() && session->model());
    const auto key = QStringLiteral("LAB_DOMAIN/GGIO1$SP$Set1$counter");
    view->findChild<QTabWidget*>("IedSimPages")->setCurrentIndex(1);
    auto* table = view->findChild<QTableView*>("IedSimValues");
    view->findChild<QLineEdit*>("IedSimFilter")->setText(key);
    QTRY_COMPARE(table->model()->rowCount(), 1);
    table->setCurrentIndex(table->model()->index(0, 0));
    window.findChild<QCheckBox*>("IedSimFavorite")->setChecked(true);
    window.findChild<QPushButton*>("IedSimPolicy")->click();
    QTRY_VERIFY(!session->busy() && session->scenario().favorites.contains(key));
    QTRY_VERIFY(table->model()->rowCount() == 1);
    table->setCurrentIndex(table->model()->index(0, 0));
    auto* generator = window.findChild<QPushButton*>("IedSimGenerator");
    QTRY_VERIFY(generator->isEnabled());
    QTimer::singleShot(0, &window, [] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        dialog->findChild<QComboBox*>("IedSimGeneratorMode")->setCurrentIndex(2);
        dialog->findChild<QSpinBox*>("IedSimGeneratorHigh")->setValue(10);
        dialog->accept();
    });
    generator->click();
    QTRY_VERIFY(!session->busy() && session->scenario().generators.contains(key));
    QTcpServer port;
    QVERIFY(port.listen(QHostAddress::LocalHost, 0));
    auto config = session->scenario();
    config.loopbackPort = port.serverPort();
    port.close();
    session->UpdateScenario(config);
    QTRY_VERIFY(!session->busy());
    ObservationBinding binding;
    for (const auto& variable : observation->Catalogue())
        if (variable.kind == "LAB" && variable.key == key) binding = observation->Binding(variable);
    QVERIFY(observation->Available(binding));
    QVERIFY(!observation->EditableField(binding).spec.writable);
    QVERIFY(!observation->AddCard(0, "numeric", {binding}).isNull());
    const auto scene = temporary.filePath("Lab.iedsim.json");
    session->SaveScene(scene, false);
    QTRY_VERIFY(!session->busy() && session->sceneRevision());
    if (session->available()) {
        session->CheckStart();
        QTRY_VERIFY(!session->busy() && session->checked());
        session->Start();
        QTRY_VERIFY(!session->busy() && session->mmsRunning());
        QTRY_COMPARE(table->model()->rowCount(), 1);
        table->setCurrentIndex(table->model()->index(0, 0));
        auto* generate = window.findChild<QPushButton*>("IedSimGenerate");
        QTRY_VERIFY(generate->isEnabled());
        generate->click();
        QTRY_COMPARE(table->model()->index(0, 4).data().toString(), QString("0"));
        for (const auto& variable : observation->Catalogue())
            if (variable.kind == "LAB" && variable.key == key) binding = observation->Binding(variable);
        const auto sample = [&] { return observation->Slice(binding, observation->Now(), 10000); };
        QTRY_COMPARE(sample().point.value, QString("0"));
        generate->click();
        QTRY_COMPARE(table->model()->index(0, 4).data().toString(), QString("10"));
        QTRY_COMPARE(sample().point.value, QString("10"));
        session->Stop();
        QTRY_VERIFY(!session->busy() && session->status().releaseVerified);
        QTRY_COMPARE(sample().status, QString("STALE"));
    }
    session->OpenScene(scene);
    QTRY_VERIFY(!session->busy() && session->scenario().generators.contains(key));
    QVERIFY(!session->running());
    QVERIFY(!observation->Available(binding));
    window.close();
}

void MainWindowBaselineTest::IedSimLoadedScale()
{
    using namespace iec61850sim;
    using namespace iedsim;
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    IsolateSettings(temporary.path());
    QFile fixture(QStringLiteral(IED_SIM_FIXTURE_DIR "/GooseModel.scd"));
    QVERIFY(fixture.open(QIODevice::ReadOnly));
    auto data = fixture.readAll();
    const auto base = temporary.filePath("Base.scd");
    QVERIFY(WriteFile(base, data));
    MainWindow window;
    window.resize(1280, 800);
    window.show();
    window.findChild<QAction*>("ShowModuleSimulation")->trigger();
    window.findChild<QComboBox*>("SimulationMode")->setCurrentIndex(1);
    auto* view = window.findChild<IedSimWorkbench*>();
    auto* session = view->Session();
    session->OpenScl(base);
    QTRY_VERIFY(!session->busy() && !session->targets().isEmpty());
    session->ChooseTarget(0);
    QTRY_VERIFY(!session->busy() && session->model());
    const int extra = 100000 - session->model()->fields.size();
    QByteArray declarations, types;
    for (int i = 0; i <= extra / 1000; ++i)
        declarations += "<LN lnClass=\"GGIO\" inst=\"" + QByteArray::number(i + 2) +
                        (i < extra / 1000 ? "\" lnType=\"Bulk\"/>" : "\" lnType=\"Tail\"/>");
    for (const auto& type : {QByteArray("Bulk"), QByteArray("Tail")}) {
        const auto count = type == "Bulk" ? 1000 : extra % 1000;
        types += "<LNodeType id=\"" + type + "\" lnClass=\"GGIO\"><DO name=\"A\" type=\"" + type + "D\"/></LNodeType>";
        types += "<DOType id=\"" + type + "D\" cdc=\"SPS\"><DA name=\"stVal\" fc=\"ST\" bType=\"BOOLEAN\" count=\"" +
                 QByteArray::number(count) + "\"/></DOType>";
    }
    data.replace("</LDevice>", declarations + "</LDevice>");
    data.replace("</DataTypeTemplates>", types + "</DataTypeTemplates>");
    const auto path = temporary.filePath("Loaded.scd");
    QVERIFY(WriteFile(path, data));
    session->OpenScl(path);
    QTRY_VERIFY(!session->busy() && !session->targets().isEmpty());
    session->ChooseTarget(0);
    QTRY_VERIFY_WITH_TIMEOUT(!session->busy() && session->model()->fields.size() == 100000, 20000);
    auto* table = view->findChild<QTableView*>("IedSimValues");
    view->findChild<QTabWidget*>("IedSimPages")->setCurrentIndex(1);
    QVERIFY(!session->status().goose.isEmpty());
    const auto key = session->status().goose.first().plan.key;
    session->CheckGoose(key, false, false);
    QTRY_VERIFY(!session->busy() && session->status().goose.first().checked);
    session->StartGoose(key, session->status().goose.first().generation);
    QTRY_VERIFY(!session->busy() && session->runtimeRunning());
    const auto run = session->status().revision.run;
    if (QGuiApplication::platformName() == "windows") {
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTRY_VERIFY(view->isVisible());
    }
    QVector<Edit> edits;
    for (const auto& field : session->model()->fields) {
        if (field.basicType != "BOOLEAN" || field.fc != "ST" || field.key.contains("GGIO1$")) continue;
        Edit edit;
        edit.key = field.key;
        edits.append(edit);
        if (edits.size() == 200) break;
    }
    QCOMPARE(edits.size(), 200);
    QElapsedTimer clock;
    clock.start();
    QTimer update;
    update.setTimerType(Qt::PreciseTimer);
    int submitted = 0, missed = 0;
    connect(&update, &QTimer::timeout, this, [&] {
        if (session->busy()) { ++missed; return; }
        for (auto& edit : edits) {
            edit.expectedRevision = submitted;
            edit.value = submitted % 2 ? "false" : "true";
        }
        session->Submit(run, edits);
        ++submitted;
    });
    update.start(200);
    auto* filter = view->findChild<QLineEdit*>("IedSimFilter");
    QVector<qint64> timings;
    QTimer diagnostic;
    diagnostic.setSingleShot(true);
    connect(&diagnostic, &QTimer::timeout, this, [&] {
        const auto& page = session->page();
        qWarning() << "Delayed page" << timings.size() << "visible" << view->isVisible()
                   << "table rows" << table->model()->rowCount() << "page rows" << page.rows.size()
                   << "cursor" << page.next << "error" << page.error << "busy" << session->busy()
                   << "commit" << session->status().revision.commit << "submitted" << submitted
                   << "filter" << filter->text() << "popup" << QApplication::activePopupWidget()
                   << "window state" << window.windowState() << "active" << window.isActiveWindow();
        for (auto* parent = static_cast<QWidget*>(view); parent; parent = parent->parentWidget())
            if (parent->isHidden()) qWarning() << "Hidden widget" << parent->metaObject()->className() << parent->objectName();
    });
    for (int i = 0; i < 100; ++i) {
        diagnostic.start(500);
        const auto start = clock.elapsed();
        if (i % 3 == 0) {
            filter->setText("GGIO2");
            QTRY_VERIFY_WITH_TIMEOUT(table->model()->rowCount() == 100 &&
                table->model()->index(0, 0).data().toString().contains("GGIO2"), 3000);
        } else if (i % 3 == 1) {
            Query query;
            query.exactKey = edits[i].key;
            session->SetQuery(query);
            QTRY_VERIFY_WITH_TIMEOUT(table->model()->rowCount() == 1 &&
                table->model()->index(0, 0).data().toString() == query.exactKey, 3000);
        } else {
            filter->clear();
            QTRY_COMPARE(table->model()->rowCount(), 100);
            table->scrollToBottom();
        }
        table->viewport()->repaint();
        diagnostic.stop();
        timings.append(clock.elapsed() - start);
        QTest::qWait(100);
    }
    update.stop();
    QTRY_VERIFY(!session->busy());
    const auto duration = clock.elapsed();
    const auto commits = session->status().revision.commit;
    QCOMPARE(commits, quint64(submitted));
    QCOMPARE(session->result().changes.size(), 200);
    const auto output = qEnvironmentVariable("IEC61850_T47_OUTPUT");
    if (!output.isEmpty()) QVERIFY(window.grab().save(output + "/loaded.png"));
    const auto dispatch = clock.elapsed();
    window.findChild<QPushButton*>("IedSimStop")->click();
    const auto dispatchMs = clock.elapsed() - dispatch;
    QTRY_VERIFY(!session->busy() && !session->running());
    std::sort(timings.begin(), timings.end());
    qInfo() << "Loaded scale DPI" << window.devicePixelRatioF() << "elapsed" << duration << "commits" << commits
            << "missed" << missed << "updates/s" << 200000. * commits / duration << "p95" << timings[94]
            << "max" << timings.last() << "stop dispatch" << dispatchMs;
    window.close();
}

void MainWindowBaselineTest::IedSimScale_data()
{
    QTest::addColumn<int>("leaves");
    QTest::newRow("1k") << 1000;
    QTest::newRow("10k") << 10000;
    QTest::newRow("100k") << 100000;
    if (qEnvironmentVariableIsSet("IEC61850_T47_OUTPUT")) {
        QTest::newRow("warm-1k") << 1000;
        QTest::newRow("warm-10k") << 10000;
        QTest::newRow("warm-100k") << 100000;
    }
}

void MainWindowBaselineTest::IedSimScale()
{
    if (!QCoreApplication::arguments().contains("IedSimScale")) QSKIP("Dedicated Task4 scale workflow");
    using namespace iec61850sim;
    using namespace iedsim;
    QFETCH(int, leaves);
    QTemporaryDir temporary; QVERIFY(temporary.isValid()); IsolateSettings(temporary.path());
    QByteArray data = R"(<SCL xmlns="http://www.iec.ch/61850/2003/SCL" version="2007" revision="B" release="4"><IED name="BIG"><AccessPoint name="AP"><Server><LDevice inst="LD">)";
    for (int i = 1; i <= leaves / 1000; ++i) data += R"(<LN lnClass="GGIO" inst=")" + QByteArray::number(i) + R"(" lnType="LN"/>)";
    data += R"(</LDevice></Server></AccessPoint></IED><DataTypeTemplates><LNodeType id="LN" lnClass="GGIO"><DO name="A" type="D"/></LNodeType><DOType id="D" cdc="SPS"><DA name="stVal" fc="ST" bType="BOOLEAN" count="1000"/></DOType></DataTypeTemplates></SCL>)";
    const auto path = temporary.filePath("Large.scd"); QVERIFY(WriteFile(path, data));
    MainWindow window; window.resize(1280,800); window.show(); window.findChild<QAction*>("ShowModuleSimulation")->trigger();
    window.findChild<QComboBox*>("SimulationMode")->setCurrentIndex(1);
    auto* view = window.findChild<IedSimWorkbench*>(); QVERIFY(view);
    auto* session = view->Session();
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS baseline{};
    baseline.cb = sizeof(baseline);
    QVERIFY(GetProcessMemoryInfo(GetCurrentProcess(), &baseline, sizeof(baseline)));
    qInfo() << "Scale base" << leaves << "bytes" << baseline.WorkingSetSize << "DPI" << window.devicePixelRatioF()
            << "SHA256" << QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
#endif
    QElapsedTimer elapsed, heartbeat; elapsed.start(); heartbeat.start();
    qint64 maxGap = 0; QTimer timer;
    connect(&timer, &QTimer::timeout, this, [&] { maxGap = qMax(maxGap, heartbeat.restart()); }); timer.start(20);
    session->OpenScl(path); QTRY_VERIFY_WITH_TIMEOUT(!session->busy() && !session->targets().isEmpty(), 15000);
    const auto parsed = elapsed.restart();
    auto* targets = view->findChild<QComboBox*>("IedSimTargets"); targets->setCurrentIndex(1);
    view->findChild<QPushButton*>("IedSimCompile")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!session->busy() && session->model(), 20000);
    const auto compile = elapsed.restart(); QCOMPARE(session->model()->fields.size(), leaves);
    auto* tabs = view->findChild<QTabWidget*>("IedSimPages"); tabs->setCurrentIndex(1);
    auto* table = view->findChild<QTableView*>("IedSimValues"); QTRY_COMPARE(table->model()->rowCount(), 100);
    const auto firstPage = elapsed.restart();
    // Sparse searches must advance the scan cursor even when no rows match.
    view->findChild<QLineEdit*>("IedSimFilter")->setText("no-such-field"); QTRY_COMPARE(table->model()->rowCount(), 0);
    QTRY_VERIFY(session->page().next > 0);
    if (leaves > 4096) { QVERIFY(!session->page().exhausted); QVERIFY(view->findChild<QPushButton*>("IedSimNext")->isEnabled()); }
    Query query; query.exactKey = session->model()->fields.last().key; session->SetQuery(query);
    QTRY_COMPARE(table->model()->rowCount(), 1); QCOMPARE(table->model()->index(0,0).data().toString(), query.exactKey);
    const auto filtered = elapsed.elapsed();
    const auto previous = session->model(); session->OpenScl(path); session->Cancel();
    QTRY_VERIFY(!session->busy()); QCOMPARE(session->model(), previous);
    timer.stop();
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS counters{}; counters.cb = sizeof(counters);
    QVERIFY(GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)));
    qInfo() << "Scale" << leaves << "SCL ms" << parsed << "compile/load ms" << compile << "page ms" << firstPage
        << "search/locate ms" << filtered << "max GUI heartbeat gap ms" << maxGap << "working set bytes" << counters.WorkingSetSize
        << "delta" << qint64(counters.WorkingSetSize) - qint64(baseline.WorkingSetSize)
        << "process peak" << counters.PeakWorkingSetSize;
#endif
    window.close();
}
