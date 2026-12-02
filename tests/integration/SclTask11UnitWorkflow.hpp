#pragma once

void MainWindowBaselineTest::SclTask11UnitWorkflow_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("normal") << QSize(1280,800);
    QTest::newRow("narrow") << QSize(620,560);
}

void MainWindowBaselineTest::SclTask11UnitWorkflow()
{
    if (!QCoreApplication::arguments().contains("SclTask11UnitWorkflow")) QSKIP("Separate unit workflow");
    using namespace iec61850sim;
    using namespace Scl;
    using namespace Task8Acceptance;
    QFETCH(QSize,size);
    QTemporaryDir directory; QVERIFY(directory.isValid()); IsolateSettings(directory.path());
    QSettings settings(QSettings::IniFormat,QSettings::UserScope,"IEC61850Simulator","IEC61850Simulator");
    settings.setValue("SclWorkspace/TaskView",true);
    const auto oldClipboard = QApplication::clipboard()->text();
    const auto restore = qScopeGuard([oldClipboard] { QApplication::clipboard()->setText(oldClipboard); });
    const auto external = qEnvironmentVariable("IEC61850_LOCAL_SCL");
    const auto path = external.isEmpty() ? QStringLiteral(SCL_FIXTURE_DIR "/Task11Units.scd") : external;
    const auto digest = FileDigest(path);
    MainWindow window; window.resize(size); window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* service = window.findChild<SclAnalysisService*>();
    auto* view = window.findChild<SclMmsView*>();
    auto* pages = window.findChild<SclTaskPages*>();
    auto* browser = window.findChild<SclTaskBrowser*>();
    auto* scope = window.findChild<QComboBox*>("SclTaskIed");
    auto* inspector = window.findChild<iec61850sim::SclInspector*>("SclInspector");
    auto* toggle = window.findChild<QToolButton*>("SclToggleDetails");
    auto* units = window.findChild<SclUnitButton*>("SclMmsUnits");
    auto* signalUnits = window.findChild<SclUnitButton*>("SclSignalUnits");
    auto* sourceLabel = window.findChild<QLabel*>("SclSourceLabel");
    auto* source = window.findChild<QPlainTextEdit*>("SclSource");
    auto* trace = window.findChild<QWidget*>("SclReferenceTrace");
    auto* choices = window.findChild<QComboBox*>("SclTraceChoices");
    auto* tree = window.findChild<QTreeWidget*>("SclTraceTree");
    auto* traceBack = window.findChild<QPushButton*>("SclTraceBack");
    auto* back = window.findChild<QPushButton*>("SclBack");
    QVERIFY(service && view && pages && browser && scope && inspector && toggle && units && signalUnits
        && sourceLabel && source && trace && choices && tree && traceBack && back);
    service->Open(path); QTRY_COMPARE_WITH_TIMEOUT(service->state(),SclAnalysisService::State::Ready,90000);
    const auto snapshot = service->snapshot(); const auto& doc = *snapshot->analysis.document;
    auto ied = NoNode;
    for (const auto n : snapshot->browse.ieds)
        if (doc.attribute(n,"name") == (external.isEmpty() ? "UnitIED" : "PL2201A")) ied = n;
    QVERIFY(ied != NoNode);
    scope->setCurrentIndex(scope->findData(ied));
    QVERIFY(QMetaObject::invokeMethod(scope,"activated",Q_ARG(int,scope->currentIndex())));
    pages->SetPage(SclTaskPages::Mms);
    if (!toggle->isChecked()) toggle->click();
    inspector->SetPage(iec61850sim::InspectorPage::Properties);
    const auto query = [snapshot](SclMmsRequest r) {
        r.presentation = true;
        return QtConcurrent::run([snapshot,r] { return QuerySclMms(*snapshot,r,nullptr); });
    };
    SclMmsRequest objects; objects.kind = SclMmsQueryKind::Signals; objects.scope.ied = ied;
    objects.text = external.isEmpty() ? "PhV.phsA" : "LinLenKm";
    auto catalogue = query(objects); QTRY_VERIFY_WITH_TIMEOUT(catalogue.isFinished(),15000);
    std::optional<SclMmsRow> object;
    for (const auto& row : catalogue.result().rows) {
        if (external.isEmpty() && row.key.field == "PhV.phsA" && doc.attribute(doc.nodes[row.key.node].parent,"inst") == "LD0") object = row;
        if (!external.isEmpty() && doc.attribute(row.key.node,"lnClass") == "RFLO" && doc.attribute(row.key.node,"inst") == "1") object = row;
    }
    QVERIFY(object); QVERIFY(object->units);
    const auto expected = external.isEmpty() ? QStringLiteral("kV") : QStringLiteral("km");
    QCOMPARE(object->units->summary,expected);
    SclMmsRequest addresses; addresses.kind = SclMmsQueryKind::Addresses; addresses.scope = objects.scope;
    addresses.signal = object->key.record;
    auto attributes = query(addresses); QTRY_VERIFY_WITH_TIMEOUT(attributes.isFinished(),15000);
    std::optional<SclMmsRow> amplitude,angle;
    for (const auto& row : attributes.result().rows) {
        if (row.units && row.units->summary == expected && row.key.field.endsWith(".f")) amplitude = row;
        if (row.key.field == "cVal.ang.f") angle = row;
    }
    QVERIFY(amplitude);
    if (angle) { QVERIFY(angle->units); QVERIFY(angle->units->summary != expected); }
    const auto key = amplitude->key;
    SclMmsView::Location location; location.snapshot = snapshot; location.viewIed = ied;
    location.request = addresses; location.selected = key; location.inspectorVisible = true;
    QElapsedTimer detailTimer; detailTimer.start();
    view->RestoreLocation(location);
    QTRY_VERIFY(view->Selected() == key && view->Fields()->isEnabled() && units->isEnabled());
    QTRY_VERIFY(units->text().contains(expected));
    QTRY_VERIFY(!SclNavigationProbe::VisibleRect(units).isEmpty());
    auto* table = view->Table(); auto* fields = view->Fields();
    const auto unitField = [fields] {
        for (int i=0; i<fields->model()->rowCount(); ++i)
            if (fields->model()->index(i,0).data().toString() == QStringLiteral("组合单位")) return fields->model()->index(i,1);
        return QModelIndex{};
    };
    QTRY_VERIFY(unitField().isValid()); QCOMPARE(unitField().data().toString(),expected);
    fields->setCurrentIndex(unitField()); fields->scrollTo(unitField());
    const auto screenshot = qEnvironmentVariable("IEC61850_T112_SCREENSHOT");
    if (external.isEmpty() && !screenshot.isEmpty()) {
        QTest::qWait(150);
        qInfo() << "unit geometry" << window.size() << view->Inspector()->size() << fields->size()
            << fields->viewport()->size() << SclNavigationProbe::VisibleRect(fields->viewport()) << fields->visualRect(fields->currentIndex());
        QVERIFY(window.grab().save(screenshot+QStringLiteral("-%1x%2.png").arg(size.width()).arg(size.height())));
    }
    QTRY_VERIFY(SclNavigationProbe::Visible(fields));
    const auto detailVisibleUs = detailTimer.nsecsElapsed()/1000;
    QVERIFY(ChooseMenu(fields,unitField(),QStringLiteral("组合单位"),Gesture::Keyboard).dispatched);
    QCOMPARE(QApplication::clipboard()->text(),expected);
    QCOMPARE(table->model()->headerData(table->model()->columnCount()-1,Qt::Horizontal).toString(),QStringLiteral("单位"));
    QCOMPARE(table->model()->index(table->currentIndex().row(),table->model()->columnCount()-1).data().toString(),expected);
    const auto beforeSource = sourceLabel->text(); const auto before = view->CurrentLocation();
    auto* copies = units->menu()->actions()[1]->menu(); QVERIFY(copies);
    auto* copy = copies->actions().front()->menu()->actions().front(); copy->trigger();
    QCOMPARE(QApplication::clipboard()->text(),expected); QCOMPARE(view->Selected(),before.selected);
    QCOMPARE(sourceLabel->text(),beforeSource); QVERIFY(!trace->isVisible());
    // The detail menu and relation page share a full value; neither uses rendered text.
    auto* composition = units->menu()->findChild<QAction*>("SclUnitComposition"); QVERIFY(composition);
    QElapsedTimer graphTimer; graphTimer.start(); composition->trigger();
    QTRY_VERIFY(trace->isVisible() && choices->count() > 1); choices->setCurrentIndex(1);
    QTRY_VERIFY(tree->topLevelItemCount() == 1 && tree->topLevelItem(0)->childCount() > 1);
    QCOMPARE(tree->topLevelItem(0)->text(1),expected);
    const auto graphVisibleUs = graphTimer.nsecsElapsed()/1000;
    QCOMPARE(QApplication::clipboard()->text(),expected);
    QElapsedTimer returnTimer; returnTimer.start(); traceBack->click();
    QTRY_VERIFY(table->isVisible() && view->Selected() == key && units->isEnabled());
    QTRY_VERIFY(SclNavigationProbe::Visible(table) && SclNavigationProbe::Visible(fields));
    const auto returnVisibleUs = returnTimer.nsecsElapsed()/1000;
    QCOMPARE(view->CurrentLocation().field,before.field);
    inspector->SetPage(iec61850sim::InspectorPage::Properties);
    auto* sources = units->menu()->actions()[2]->menu(); QVERIFY(sources && !sources->actions().isEmpty());
    QSignalSpy opened(units,&SclUnitButton::OpenEvidence);
    sources->actions().front()->trigger(); QTRY_COMPARE(opened.size(),1);
    const auto sourceNode = opened.front()[0].toInt(); QVERIFY(sourceNode != NoNode);
    QTRY_VERIFY(sourceLabel->text().contains(QStringLiteral("第 %1 行（").arg(doc.nodes[sourceNode].source.line)));
    QTRY_VERIFY(SclNavigationProbe::VisibleRect(source->viewport()).intersects(source->cursorRect()));
    back->click(); QTRY_VERIFY(view->Selected() == key && units->isEnabled());
    QTRY_VERIFY(SclNavigationProbe::Visible(table) && SclNavigationProbe::Visible(fields));
    // Signal catalogue summary is fetched only for visible rows, and uses the same projection.
    SclTaskBrowser::Location signal; signal.page = SclTaskPages::Signals; signal.filter = objects.text;
    signal.row = SclTaskRow{SclTaskKind::Signal,object->key.record};
    QElapsedTimer summaryTimer; summaryTimer.start(); browser->RestoreLocation(signal);
    QTRY_VERIFY(pages->Table()->currentIndex().isValid() && browser->Units());
    pages->Table()->scrollTo(pages->Table()->currentIndex());
    QTRY_COMPARE(pages->Table()->currentIndex().siblingAtColumn(6).data().toString(),expected);
    QCOMPARE(browser->Units()->summary,expected);
    const auto summaryVisibleUs = summaryTimer.nsecsElapsed()/1000;
    // Retained actions fail closed when their source identity is no longer current.
    SclUnitButton guarded(&window); guarded.show(); bool current = true;
    const auto owners = snapshot.use_count();
    guarded.Set(snapshot,object->units,nullptr,[&current] { return current; });
    auto* staleCopy = guarded.menu()->actions()[1]->menu()->actions().front()->menu()->actions().front();
    QApplication::clipboard()->setText("unchanged"); current = false; staleCopy->trigger();
    QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("unchanged"));
    guarded.Clear(); QCOMPARE(snapshot.use_count(),owners);
    if (external.isEmpty()) {
        // An object FCDA remains one declaration, with applicability shown separately.
        NodeId objectDs = NoNode, leafDs = NoNode;
        for (NodeId n = 0; n < int(doc.nodes.size()); ++n) {
            if (doc.nodes[n].name != "DataSet" || !doc.nodes[n].isScl()) continue;
            if (doc.attribute(n,"name") == "ObjectDs") objectDs = n;
            if (doc.attribute(n,"name") == "LeafDs") leafDs = n;
        }
        QVERIFY(objectDs != NoNode && leafDs != NoNode);
        SclMmsRequest members; members.kind = SclMmsQueryKind::Members; members.target = objectDs; members.scope.ied = ied;
        auto memberPage = query(members); QTRY_VERIFY(memberPage.isFinished()); QCOMPARE(memberPage.result().rows.size(),size_t(1));
        const auto& member = memberPage.result().rows.front(); QVERIFY(member.units); QCOMPARE(member.units->summary,expected);
        for (const auto& ref : member.units->references) QVERIFY(ref.unit && ref.unit->attributePath.isEmpty());
        auto* switchView = window.findChild<QPushButton*>("SclTaskViewSwitch");
        auto* structure = window.findChild<QTreeView*>("SclTree");
        auto* sets = window.findChild<QTreeView*>("SclDataSets");
        QVERIFY(switchView && structure && sets); switchView->click();
        structure->setCurrentIndex(Task7Acceptance::StructureIndex(structure,*snapshot,leafDs));
        QTRY_VERIFY(sets->isVisible() && sets->currentIndex().data(Qt::UserRole).toInt() == leafDs);
        const auto parent = sets->currentIndex().siblingAtColumn(0); sets->expand(parent);
        QTRY_COMPARE(sets->model()->rowCount(parent),3);
        const auto row = sets->model()->index(1,0,parent); sets->setCurrentIndex(row); sets->scrollTo(row);
        QTRY_COMPARE(row.siblingAtColumn(12).data().toString(),expected);
        const auto original = row.data(Qt::UserRole).toInt();
        QVERIFY(ChooseMenu(sets,row,QStringLiteral("组合单位"),Gesture::Keyboard,{},QStringLiteral("查看关系")).dispatched);
        QTRY_VERIFY(trace->isVisible() && tree->topLevelItemCount() == 1);
        QCOMPARE(tree->topLevelItem(0)->text(1),expected);
        traceBack->click();
        QTRY_VERIFY(sets->isVisible() && sets->currentIndex().data(Qt::UserRole).toInt() == original);
        QTRY_VERIFY(SclNavigationProbe::VisibleRect(sets->viewport()).intersects(sets->visualRect(sets->currentIndex())));
        switchView->click();
        QTRY_VERIFY(pages->Table()->isVisible() && browser->CurrentLocation().row
            && browser->CurrentLocation().row->index == signal.row->index);
        QTRY_VERIFY(SclNavigationProbe::Visible(pages->Table()));
    }
    QCOMPARE(FileDigest(path),digest);
    qInfo().noquote() << QJsonDocument(QJsonObject{{"sha256",QString::fromLatin1(snapshot->analysis.sha256)},
        {"windowWidth",size.width()},{"windowHeight",size.height()},{"scale",qEnvironmentVariable("QT_SCALE_FACTOR")},
        {"detailVisibleUs",detailVisibleUs},{"graphVisibleUs",graphVisibleUs},{"returnVisibleUs",returnVisibleUs},
        {"summaryVisibleUs",summaryVisibleUs},{"local",!external.isEmpty()}}).toJson(QJsonDocument::Compact);
    qInfo().noquote() << "T11.2 unit copy/source/trace/history/visible-summary passed; local=" << !external.isEmpty();
}
