#pragma once
#include <QWidgetAction>
#include <QPointer>
namespace Task12Inspector {
using namespace iec61850sim;
inline bool Requested(const QString& function) {
    for(const auto& arg:QCoreApplication::arguments()) if(arg==function || arg.startsWith(function+':')) return true;
    return false;
}
inline void Capture(QWidget& window,const QString& name) {
    const auto output=qEnvironmentVariable("IEC61850_T124_OUTPUT"); if(output.isEmpty()) return;
    QDir().mkpath(output); QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest); QTest::qWait(40);
    QVERIFY(window.grab().save(output+'/'+name+".png"));
}
inline bool Fixed(SclInspector* inspector) {
    if(!inspector || inspector->count()!=4) return false;
    for(int i=0;i<4;++i) if(!inspector->isTabVisible(i)) return false;
    return true;
}
inline QAction* Leaf(QMenu* menu) {
    for(auto* action:menu->actions()) {
        if(action->menu()) { if(auto* nested=Leaf(action->menu())) return nested; }
        else if(action->isEnabled() && !action->isSeparator() && !qobject_cast<QWidgetAction*>(action)) return action;
    }
    return nullptr;
}
}

void MainWindowBaselineTest::InspectorWorkflow_data() {
    QTest::addColumn<QSize>("size");
    QTest::newRow("wide") << QSize(1600,1000);
    QTest::newRow("normal") << QSize(1280,800);
    QTest::newRow("short") << QSize(1000,640);
}
void MainWindowBaselineTest::InspectorWorkflow() {
    if(!Task12Inspector::Requested("InspectorWorkflow")) QSKIP("Separate T12.4 inspector workflow");
    using namespace Task12Inspector;
    QFETCH(QSize,size);
    QTemporaryDir temporary; QVERIFY(temporary.isValid()); IsolateSettings(temporary.path());
    QFile fixture(QStringLiteral(SCL_FIXTURE_DIR "/Task7Navigation.scd")); QVERIFY(fixture.open(QIODevice::ReadOnly));
    auto bytes=fixture.readAll(); const auto full=QStringLiteral("完整引用-")+QString(700,'R');
    bytes.replace("SyntheticB",full.toUtf8()); const auto path=temporary.filePath("LongInspector.scd"); QVERIFY(WriteFile(path,bytes));
    MainWindow window; window.resize(size); window.show();
    auto* service=window.findChild<SclAnalysisService*>(); auto* mms=window.findChild<SclMmsView*>();
    auto* inspector=window.findChild<SclInspector*>(); auto* workspace=window.findChild<SclWorkspace*>();
    QVERIFY(Fixed(inspector));
    service->Open(path); QTRY_COMPARE(service->state(),SclAnalysisService::State::Ready);
    auto* tree=window.findChild<QTreeWidget*>("SclTaskTree");
    tree->setCurrentItem(Task12Navigation::Entry(tree,"report-list"));
    QTRY_VERIFY(Task12Navigation::Listed(mms,SclMmsQueryKind::Reports));
    QVERIFY(!mms->Selected()); mms->Table()->setCurrentIndex(mms->Table()->model()->index(1,0));
    QTRY_VERIFY(mms->Selected() && mms->Fields()->isEnabled());
    workspace->OpenInspector(); QTRY_VERIFY(mms->Inspector()->isVisible());
    const auto tabAccessible=[inspector] {
        const auto point=inspector->tabBar()->mapTo(inspector,inspector->tabBar()->tabRect(inspector->currentIndex()).center());
        auto* hit=inspector->childAt(point);
        return hit==inspector->tabBar() || inspector->tabBar()->isAncestorOf(hit);
    };
    QTRY_VERIFY(tabAccessible());
    const auto selected=mms->Selected(); auto* fields=mms->Fields();
    QModelIndex field;
    for(int i=0;i<fields->model()->rowCount();++i) if(fields->model()->index(i,0).data().toString()=="@rptID") field=fields->model()->index(i,1);
    QVERIFY(field.isValid()); fields->setCurrentIndex(field); fields->scrollTo(field);
    Capture(window,QString::number(size.width())+"-field-initial");
    qInfo()<<"Inspector field geometry"<<int(inspector->CurrentPage())<<fields->isVisible()<<fields->size()
        <<fields->viewport()->size()<<fields->visualRect(fields->currentIndex())<<SclNavigationProbe::VisibleRect(fields->viewport());
    QTRY_VERIFY(SclNavigationProbe::Visible(fields));
    QCOMPARE(field.data(SclTableInteraction::FullValueRole).toString(),full);
    const auto fieldKey=mms->CurrentLocation().field;
    QVERIFY(!fieldKey.isEmpty());
    Capture(window,QString::number(size.width())+"-properties");
    window.findChild<QPushButton*>("SclMmsSource")->click();
    QTRY_COMPARE(inspector->CurrentPage(),InspectorPage::Source);
    auto* source=window.findChild<QPlainTextEdit*>("SclSource");
    QTRY_VERIFY(!source->toPlainText().isEmpty() && SclNavigationProbe::VisibleRect(source->viewport()).intersects(source->cursorRect()));
    Capture(window,QString::number(size.width())+"-source");
    window.findChild<QPushButton*>("SclBack")->click();
    QTRY_COMPARE(inspector->CurrentPage(),InspectorPage::Properties);
    QTRY_VERIFY(mms->Selected()==selected && fields->isEnabled() && mms->CurrentLocation().field==fieldKey);
    QCOMPARE(fields->currentIndex().column(),1); QTRY_VERIFY(SclNavigationProbe::Visible(fields));
    QTest::qWait(100); QVERIFY(SclNavigationProbe::Visible(fields));
    inspector->SetPage(InspectorPage::Evidence); QTRY_VERIFY(mms->EvidencePanel()->isVisible());
    Capture(window,QString::number(size.width())+"-evidence");
    inspector->SetPage(InspectorPage::Units);
    QVERIFY(window.findChild<QTextBrowser*>("SclInspectorUnitDetails")->toPlainText().contains(QStringLiteral("不适用")));
    Capture(window,QString::number(size.width())+"-units");
    QCOMPARE(mms->Selected(),selected); QVERIFY(Fixed(inspector));
    if(auto* theme=qApp->findChild<ThemeManager*>("UiThemeManager")) {
        theme->ApplyLanguage("en"); QTRY_COMPARE(inspector->tabText(0),QStringLiteral("Properties"));
        QCOMPARE(inspector->CurrentPage(),InspectorPage::Units); QCOMPARE(mms->Selected(),selected);
        theme->ApplyLanguage("zh"); QTRY_COMPARE(inspector->tabText(0),QStringLiteral("属性"));
        QCOMPARE(mms->CurrentLocation().field,fieldKey);
    }
    inspector->SetPage(InspectorPage::Properties);
    auto* dock=window.findChild<ads::CDockWidget*>("SclInspectorDock"); QVERIFY(dock);
    if(auto* drawer=dock->autoHideDockContainer()) {
        if(drawer->isVisible()) QTest::keyClick(drawer,Qt::Key_Escape);
        mms->Table()->setFocus(); QTRY_VERIFY(mms->Table()->hasFocus());
        workspace->OpenInspector(); QTRY_VERIFY(drawer->isVisible());
        fields->setFocus(); QTest::keyClick(fields,Qt::Key_Escape);
        qInfo()<<"Inspector Esc focus"<<(qApp->focusWidget() ? qApp->focusWidget()->objectName() : QString());
        QTRY_VERIFY(!drawer->isVisible()); QTRY_VERIFY(mms->Table()->hasFocus());
        workspace->OpenInspector(); QTRY_VERIFY(drawer->isVisible());
        QCOMPARE(inspector->CurrentPage(),InspectorPage::Properties);
        QCOMPARE(mms->CurrentLocation().field,fieldKey); QTRY_VERIFY(SclNavigationProbe::Visible(fields));
    }
    service->Close(); QTRY_VERIFY(Fixed(inspector));
    QVERIFY(window.findChild<QLabel*>("SclInspectorIdentity")->text().contains(QStringLiteral("请选择")));
    inspector->SetPage(InspectorPage::Source); QTRY_VERIFY(source->toPlainText().isEmpty());
    QVERIFY(Fixed(inspector));
}

void MainWindowBaselineTest::InspectorUnitsAndSheets_data() {
    QTest::addColumn<QSize>("size");
    QTest::newRow("normal") << QSize(1280,800);
    QTest::newRow("narrow") << QSize(620,560);
}
void MainWindowBaselineTest::InspectorUnitsAndSheets() {
    if(!Task12Inspector::Requested("InspectorUnitsAndSheets")) QSKIP("Separate T12.4 unit/sheet workflow");
    using namespace Task12Inspector;
    QFETCH(QSize,size);
    QTemporaryDir temporary; QVERIFY(temporary.isValid()); IsolateSettings(temporary.path());
    const auto oldClipboard=QApplication::clipboard()->text();
    const auto restoreClipboard=qScopeGuard([oldClipboard] { QApplication::clipboard()->setText(oldClipboard); });
    MainWindow window; window.resize(size); window.show();
    auto* service=window.findChild<SclAnalysisService*>(); auto* mms=window.findChild<SclMmsView*>();
    auto* inspector=window.findChild<SclInspector*>();
    service->Open(QStringLiteral(SCL_FIXTURE_DIR "/Task11Units.scd")); QTRY_COMPARE(service->state(),SclAnalysisService::State::Ready);
    const auto snapshot=service->snapshot();
    auto future=QtConcurrent::run([snapshot] { SclMmsRequest r; r.kind=SclMmsQueryKind::Attributes; r.presentation=true; return QuerySclMms(*snapshot,r,nullptr); });
    QTRY_VERIFY(future.isFinished()); std::optional<SclMmsRow> amplitude,angle;
    for(const auto& row:future.result().rows) {
        if(row.objectPath!="PhV.phsA" || snapshot->analysis.document->attribute(row.addressScope.accessPoint,"name")!="AP1") continue;
        if(row.key.field=="cVal.mag.f" && row.units && row.units->summary=="kV") amplitude=row;
        if(row.key.field=="cVal.ang.f" && row.units && row.units->summary!="kV") angle=row;
    }
    QVERIFY(amplitude && angle);
    auto* navigation=window.findChild<QTreeWidget*>("SclTaskTree");
    navigation->setCurrentItem(Task12Navigation::Entry(navigation,"addresses"));
    QTRY_VERIFY(Task12Navigation::Listed(mms,SclMmsQueryKind::Signals));
    mms->OpenCheckedTarget(*amplitude);
    window.findChild<SclWorkspace*>()->OpenInspector();
    QTRY_VERIFY(mms->Selected()==amplitude->key && mms->Units()); inspector->SetPage(InspectorPage::Units);
    auto* units=window.findChild<SclUnitButton*>("SclInspectorUnitActions"); auto* detail=window.findChild<QTextBrowser*>("SclInspectorUnitDetails");
    QTRY_VERIFY(units->isVisible() && units->isEnabled() && detail->toPlainText().startsWith("kV"));
    QVERIFY(window.findChild<QLabel*>("SclInspectorIdentity")->text().contains("PhV.phsA"));
    Capture(window,QString::number(size.width())+"-unit-evidence");
    auto* traceAction=units->menu()->findChild<QAction*>("SclUnitComposition"); QVERIFY(traceAction); traceAction->trigger();
    auto* trace=window.findChild<QWidget*>("SclReferenceTrace"); QTRY_VERIFY(trace->isVisible());
    auto* traceHeader=trace->findChild<QWidget*>("SclSheetHeader"); QVERIFY(traceHeader && traceHeader->isVisible());
    QVERIFY(traceHeader->findChild<QLabel*>("SclSheetSource")->text().contains("Task11Units.scd"));
    Capture(window,QString::number(size.width())+"-trace-sheet");
    window.findChild<QPushButton*>("SclTraceBack")->click();
    QTRY_VERIFY(mms->isVisible() && mms->Units() && units->isEnabled()); QCOMPARE(inspector->CurrentPage(),InspectorPage::Units);
    auto* revise=units->menu()->findChild<QAction*>("SclReviseUnit"); QVERIFY(revise); revise->trigger();
    auto* edit=window.findChild<SclUnitEditView*>(); QTRY_VERIFY(edit->isVisible());
    auto* editHeader=edit->findChild<QWidget*>("SclSheetHeader"); QVERIFY(editHeader && editHeader->isVisible());
    QVERIFY(editHeader->findChild<QLabel*>("SclSheetSource")->text().contains("Task11Units.scd"));
    auto* target=edit->findChild<QPlainTextEdit*>("SclEditTarget"); QTRY_VERIFY(!target->toPlainText().isEmpty());
    const auto locked=target->toPlainText();
    if(auto* theme=qApp->findChild<ThemeManager*>("UiThemeManager")) {
        theme->ApplyLanguage("en");
        QTRY_COMPARE(editHeader->findChild<QLabel*>("SclSheetTitle")->text(),QStringLiteral("Unit revision"));
        QCOMPARE(target->toPlainText(),locked); QCOMPARE(service->snapshot(),snapshot);
        theme->ApplyLanguage("zh");
    }
    Capture(window,QString::number(size.width())+"-edit-sheet");
    window.findChild<QPushButton*>("SclEditBack")->click();
    QTRY_VERIFY(mms->isVisible() && mms->Units() && units->isEnabled());
    QCOMPARE(inspector->CurrentPage(),InspectorPage::Units);
    QPointer<QAction> stale=Leaf(units->menu()); QVERIFY(stale);
    mms->OpenCheckedTarget(*angle); QTRY_VERIFY(mms->Selected()==angle->key && mms->Units() && detail->toPlainText().startsWith(mms->Units()->summary));
    QVERIFY(!mms->Units()->summary.startsWith("kV")); QVERIFY(!units->text().startsWith(QStringLiteral("单位：kV")));
    QApplication::clipboard()->setText("unit-menu-sentinel"); if(stale) stale->trigger();
    QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("unit-menu-sentinel"));
    window.findChild<QPushButton*>("SclOpenOfflineCheck")->click();
    auto* check=window.findChild<SclOfflineCheckView*>(); QTRY_VERIFY(check->isVisible());
    auto* checkHeader=check->findChild<QWidget*>("SclSheetHeader"); QVERIFY(checkHeader && checkHeader->isVisible());
    QVERIFY(!checkHeader->findChild<QLabel*>("SclSheetStatus")->text().isEmpty());
    Capture(window,QString::number(size.width())+"-check-sheet");
    window.findChild<QPushButton*>("SclCheckBack")->click(); QTRY_VERIFY(mms->isVisible());
    QCOMPARE(service->snapshot(),snapshot); QVERIFY(Fixed(inspector));
    QTRY_VERIFY(mms->Units() && units->isEnabled()); QPointer<QAction> reloadMenu=Leaf(units->menu()); QVERIFY(reloadMenu);
    service->Open(QStringLiteral(SCL_FIXTURE_DIR "/Minimal.scd"));
    QTRY_VERIFY(service->state()==SclAnalysisService::State::Ready && service->snapshot()!=snapshot);
    QApplication::clipboard()->setText("reload-menu-sentinel"); if(reloadMenu) reloadMenu->trigger();
    QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("reload-menu-sentinel")); QVERIFY(Fixed(inspector));
}
