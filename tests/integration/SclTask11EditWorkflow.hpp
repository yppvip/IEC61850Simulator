#pragma once

void MainWindowBaselineTest::SclTask11EditWorkflow_data()
{
    QTest::addColumn<QSize>("size");
    QTest::addColumn<bool>("missingValues");
    QTest::newRow("normal")<<QSize(1280,800)<<false;
    QTest::newRow("narrow")<<QSize(620,560)<<false;
    QTest::newRow("missing-normal")<<QSize(1280,800)<<true;
    QTest::newRow("missing-narrow")<<QSize(620,560)<<true;
}
void MainWindowBaselineTest::SclTask11EditWorkflow()
{
    if(!QCoreApplication::arguments().contains("SclTask11EditWorkflow")) QSKIP("Separate edit workflow");
    using namespace iec61850sim; using namespace Scl; using namespace Task8Acceptance;
    QFETCH(QSize,size);
    QFETCH(bool,missingValues);
    QTemporaryDir directory; QVERIFY(directory.isValid()); IsolateSettings(directory.path());
    QSettings settings(QSettings::IniFormat,QSettings::UserScope,"IEC61850Simulator","IEC61850Simulator");
    settings.setValue("SclWorkspace/TaskView",true);
    const auto external=qEnvironmentVariable("IEC61850_LOCAL_SCL");
    if(missingValues && !external.isEmpty()) QSKIP("Explicit real sample remains read-only; synthetic insertion rows run separately");
    QFile fixture(QStringLiteral(SCL_FIXTURE_DIR)+ (missingValues ? "/Task11UnitsMissingValues.scd" : "/Task11Units.scd"));
    QVERIFY(fixture.open(QIODevice::ReadOnly)); const auto bytes=fixture.readAll();
    const auto source=external.isEmpty() ? directory.filePath("source.scd") : external;
    if(external.isEmpty()) QVERIFY(WriteFile(source,bytes));
    QVERIFY(QDir().mkpath(directory.filePath("exports")));
    const auto digest=FileDigest(source);
    MainWindow window; window.resize(size); window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* service=window.findChild<SclAnalysisService*>(); auto* view=window.findChild<SclMmsView*>();
    auto* pages=window.findChild<SclTaskPages*>(); auto* scope=window.findChild<QComboBox*>("SclTaskIed");
    auto* inspector=window.findChild<iec61850sim::SclInspector*>("SclInspector"); auto* toggle=window.findChild<QToolButton*>("SclToggleDetails");
    auto* units=window.findChild<SclUnitButton*>("SclMmsUnits"); auto* edit=window.findChild<SclUnitEditView*>();
    QVERIFY(service && view && pages && scope && inspector && toggle && units && edit);
    service->Open(source); QTRY_COMPARE_WITH_TIMEOUT(service->state(),SclAnalysisService::State::Ready,90000);
    const auto original=service->snapshot(); const auto& doc=*original->analysis.document;
    NodeId ied=NoNode;
    for(auto n:original->browse.ieds) if(doc.attribute(n,"name")== (external.isEmpty() ? "UnitIED" : "PL2201A")) ied=n;
    QVERIFY(ied!=NoNode); scope->setCurrentIndex(scope->findData(ied));
    QVERIFY(QMetaObject::invokeMethod(scope,"activated",Q_ARG(int,scope->currentIndex())));
    pages->SetPage(SclTaskPages::Mms); if(!toggle->isChecked()) toggle->click(); inspector->SetPage(iec61850sim::InspectorPage::Properties);
    SclMmsRequest request; request.kind=SclMmsQueryKind::Signals; request.scope.ied=ied; request.presentation=true;
    request.text=external.isEmpty() ? "PhV.phsA" : "LinLenKm";
    auto future=QtConcurrent::run([original,request] { return QuerySclMms(*original,request,nullptr); });
    QTRY_VERIFY_WITH_TIMEOUT(future.isFinished(),15000);
    std::optional<SclMmsRow> object;
    for(const auto& row:future.result().rows) {
        if(external.isEmpty() && row.key.field=="PhV.phsA" && doc.attribute(doc.nodes[row.key.node].parent,"inst")=="LD0") object=row;
        if(!external.isEmpty() && doc.attribute(row.key.node,"lnClass")=="RFLO" && doc.attribute(row.key.node,"inst")=="1") object=row;
    }
    QVERIFY(object); SclMmsView::Location location; location.snapshot=original; location.viewIed=ied;
    location.request=request; location.selected=object->key; location.inspectorVisible=true; view->RestoreLocation(location);
    QTRY_VERIFY(units->isEnabled() && units->isVisible());
    auto* action=units->menu()->findChild<QAction*>("SclReviseUnit"); QVERIFY(action); action->trigger();
    QTRY_VERIFY(edit->isVisible());
    auto* si=edit->findChild<QComboBox*>("SclEditSIUnit"); auto* multiplier=edit->findChild<QComboBox*>("SclEditMultiplier");
    auto* reason=edit->findChild<QLineEdit*>("SclEditReason"); auto* basis=edit->findChild<QLineEdit*>("SclEditBasis");
    auto* validate=edit->findChild<QPushButton*>("SclEditValidate"); auto* exportButton=edit->findChild<QPushButton*>("SclEditExport");
    auto* proposal=edit->findChild<QPushButton*>("SclEditProposal"); auto* status=edit->findChild<QLabel*>("SclEditStatus");
    auto* back=edit->findChild<QPushButton*>("SclEditBack"); auto* open=edit->findChild<QPushButton*>("SclEditOpenCopy");
    QVERIFY(si && multiplier && reason && basis && validate && exportButton && proposal && status && back && open);
    // Close before preparation can deliver, then replace it with a fresh request.
    back->click(); QTRY_VERIFY(!edit->isVisible()); QVERIFY(!edit->Session()->preview());
    QTRY_VERIFY(units->isEnabled() && units->isVisible());
    action=units->menu()->findChild<QAction*>("SclReviseUnit"); QVERIFY(action); action->trigger(); QTRY_VERIFY(edit->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(validate->isEnabled(),15000);
    auto* scroll=edit->findChild<QScrollArea*>(); QVERIFY(scroll);
    scroll->ensureWidgetVisible(si); QTRY_VERIFY(!SclNavigationProbe::VisibleRect(si).isEmpty());
    QTRY_COMPARE(scroll->horizontalScrollBar()->maximum(),0);
    QCOMPARE(service->snapshot(),original); QVERIFY(!exportButton->isEnabled()); QVERIFY(!proposal->isEnabled());
    const auto choose=[&] {
        const auto desired=external.isEmpty() ? QStringLiteral("A") : QStringLiteral("m");
        si->setCurrentIndex(si->findData(desired));
        multiplier->setCurrentIndex(multiplier->findData(external.isEmpty() ? "m" : "k"));
        reason->setText(QStringLiteral("产品闭环验收，非真实工程纠错指令")); basis->setText(QStringLiteral("仅自建样本具有已冻结的工程约束"));
    };
    choose(); QVERIFY(si->currentIndex()>0 && multiplier->currentIndex()>0);
    scroll->ensureWidgetVisible(validate); QTRY_VERIFY(!SclNavigationProbe::VisibleRect(validate).isEmpty());
    validate->click(); QTRY_VERIFY_WITH_TIMEOUT(edit->Session()->preview(),30000); QTRY_VERIFY(proposal->isEnabled());
    auto preview=edit->Session()->preview(); QCOMPARE(preview->revision,edit->Session()->revision());
    QCOMPARE(service->snapshot(),original); QCOMPARE(FileDigest(source),digest);
    if(external.isEmpty()) {
        auto* evidence=edit->findChild<QTreeWidget*>("SclEditComparison"); QVERIFY(evidence);
        QTreeWidgetItem* sourceItem=nullptr;
        for(int i=0;i<evidence->topLevelItemCount();++i) if(evidence->topLevelItem(i)->data(0,Qt::UserRole).isValid()) { sourceItem=evidence->topLevelItem(i); break; }
        QVERIFY(sourceItem); emit evidence->itemDoubleClicked(sourceItem,0);
        auto* sourceText=window.findChild<QPlainTextEdit*>("SclSource"); QVERIFY(sourceText);
        QTRY_VERIFY(sourceText->isVisible() && sourceText->toPlainText().contains(missingValues ? "valImport=\"true\"/>" : "<Val>29</Val>"));
        QTRY_VERIFY(SclNavigationProbe::VisibleRect(sourceText->viewport()).intersects(sourceText->cursorRect()));
        const auto shot=qEnvironmentVariable("IEC61850_T114_SCREENSHOT");
        if(!shot.isEmpty()) { QTest::qWait(100); QVERIFY(window.grab().save(shot+"-"+QTest::currentDataTag()+".png")); }
    }
    // Any form edit invalidates export and proposal, even before revalidation.
    reason->setText(QStringLiteral("修改后的验收理由")); QVERIFY(!edit->Session()->preview()); QVERIFY(!exportButton->isEnabled()); QVERIFY(!proposal->isEnabled());
    validate->click(); QTRY_VERIFY_WITH_TIMEOUT(proposal->isEnabled(),30000);
    const auto proposalPath=directory.filePath("exports/proposal.json"); QVERIFY(edit->SaveProposal(proposalPath));
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("提案已保存")),15000);
    QFile json(proposalPath); QVERIFY(json.open(QIODevice::ReadOnly)); const auto saved=QJsonDocument::fromJson(json.readAll()).object();
    QCOMPARE(saved.value("revision").toString(),QString::number(edit->Session()->revision()));
    QCOMPARE(saved.value("sourceSha256").toString().toLatin1(),original->analysis.sha256);
    QVERIFY(edit->SaveProposal(proposalPath)); QTRY_VERIFY(status->text().contains(QStringLiteral("提案保存失败")));
    auto* undo=edit->findChild<QPushButton*>("SclEditUndo"); auto* redo=edit->findChild<QPushButton*>("SclEditRedo");
    undo->click(); QTRY_VERIFY_WITH_TIMEOUT(redo->isEnabled(),30000); redo->click(); QTRY_VERIFY_WITH_TIMEOUT(proposal->isEnabled(),30000);
#ifdef IEC61850_ENABLE_SCL_UNIT_EXPORT
    if(external.isEmpty()) {
        QVERIFY2(exportButton->isEnabled(),qPrintable(status->text()));
        scroll->ensureWidgetVisible(exportButton); QTRY_VERIFY(!SclNavigationProbe::VisibleRect(exportButton).isEmpty());
        QVERIFY(edit->Session()->preview()->validated); QCOMPARE(edit->Session()->preview()->after->combined,QStringLiteral("mA"));
        QVERIFY(edit->ExportCopy(source)); QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("导出失败")),15000);
        QCOMPARE(FileDigest(source),digest); QVERIFY(edit->CopyPath().isEmpty());
        const auto destination=directory.filePath("exports/copy.scd");
        QVERIFY(edit->ExportCopy(destination)); QTRY_VERIFY_WITH_TIMEOUT(open->isEnabled(),15000);
        QVERIFY(QFile::exists(destination+".unit-change.json")); QCOMPARE(FileDigest(source),digest); QCOMPARE(service->snapshot(),original);
        QFile output(destination); QVERIFY(output.open(QIODevice::ReadOnly)); auto expected=bytes;
        if(missingValues) {
            expected.replace("<DAI name=\"SIUnit\" valKind=\"RO\" valImport=\"true\"/>","<DAI name=\"SIUnit\" valKind=\"RO\" valImport=\"true\"><Val>A</Val></DAI>");
            expected.replace("<DAI name=\"multiplier\" valKind=\"RO\" valImport=\"true\"/>","<DAI name=\"multiplier\" valKind=\"RO\" valImport=\"true\"><Val>m</Val></DAI>");
            QCOMPARE(edit->Session()->preview()->impact.insertionParents.size(),2);
        } else { expected.replace("<Val>29</Val>","<Val>A</Val>"); expected.replace("<Val>3</Val>","<Val>m</Val>"); }
        QCOMPARE(output.readAll(),expected);
        open->click(); QTRY_COMPARE_WITH_TIMEOUT(service->state(),SclAnalysisService::State::Ready,30000);
        QVERIFY(service->snapshot()!=original); QVERIFY(service->snapshot()->analysis.document!=original->analysis.document);
        QVERIFY(!edit->Session()->preview()); QVERIFY(edit->CopyPath().isEmpty()); QCOMPARE(FileDigest(source),digest);
    } else
#endif
    {
        QVERIFY(!exportButton->isEnabled()); QVERIFY(!edit->ExportCopy(directory.filePath("exports/forbidden.scd")));
        QVERIFY(!QFile::exists(directory.filePath("exports/forbidden.scd"))); QVERIFY(!saved.value("blockers").toArray().isEmpty());
        service->Reload(); QTRY_VERIFY(!edit->isVisible());
        QTRY_COMPARE_WITH_TIMEOUT(service->state(),SclAnalysisService::State::Ready,30000);
        QVERIFY(service->snapshot()!=original); QVERIFY(!edit->Session()->preview());
    }
    // Selection and cancellation remain tied to the original, not the draft.
    QCOMPARE(FileDigest(source),digest); service->Open(source); QTRY_COMPARE_WITH_TIMEOUT(service->state(),SclAnalysisService::State::Ready,30000);
    service->Close(); QTRY_VERIFY(!service->snapshot()); QVERIFY(!edit->Session()->preview()); QVERIFY(!exportButton->isEnabled());
}
