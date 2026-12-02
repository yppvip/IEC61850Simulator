#pragma once

namespace Task12Navigation {
using namespace iec61850sim;
inline QTreeWidgetItem* Entry(QTreeWidget* tree, const QString& key) {
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
        if ((*it)->data(0, Qt::UserRole + 2).toString() == key) return *it;
    return nullptr;
}
inline void Capture(QWidget& window, const QString& name) {
    const auto directory = qEnvironmentVariable("IEC61850_T123_OUTPUT");
    if (directory.isEmpty()) return;
    QDir().mkpath(directory);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    QTest::qWait(25);
    QVERIFY(window.grab().save(directory + '/' + name + ".png"));
}
inline bool Listed(SclMmsView* view, SclMmsQueryKind kind) {
    return view->Result() && view->Result()->request.kind == kind && view->Table()->isEnabled();
}
}

void MainWindowBaselineTest::NavigationStructure_data() {
    QTest::addColumn<bool>("categoryNavigation");
    QTest::newRow("category-leaves-members") << true;
    QTest::newRow("selection-discards-report-origin") << false;
}
void MainWindowBaselineTest::NavigationStructure() {
    if (!QCoreApplication::arguments().contains("NavigationStructure")) QSKIP("Separate T12.3 structure workflow");
    using namespace Task12Navigation;
    QFETCH(bool, categoryNavigation);
    QTemporaryDir temporary; QVERIFY(temporary.isValid()); IsolateSettings(temporary.path());
    MainWindow window; window.resize(1280,800); window.show();
    auto* service = window.findChild<SclAnalysisService*>();
    auto* mms = window.findChild<SclMmsView*>();
    auto* tree = window.findChild<QTreeWidget*>("SclTaskTree");
    auto* lens = window.findChild<QComboBox*>("SclNavigationKind");
    service->Open(QStringLiteral(SCL_FIXTURE_DIR "/Task7Navigation.scd"));
    QTRY_COMPARE(service->state(), SclAnalysisService::State::Ready);
    auto* scope = window.findChild<QComboBox*>("SclBrowseScope");
    const int publisher = scope->findText(QStringLiteral("Publisher"));
    QVERIFY(publisher >= 0); scope->setCurrentIndex(publisher);
    QVERIFY(QMetaObject::invokeMethod(scope,"activated",Q_ARG(int,publisher)));
    tree->setCurrentItem(Entry(tree,"report-list")); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Reports));
    mms->Table()->setCurrentIndex(mms->Table()->model()->index(1,0));
    QTRY_VERIFY(mms->Selected() && mms->Fields()->isEnabled());
    window.findChild<QPushButton*>("SclMmsOpen")->click(); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Members));
    mms->Table()->setCurrentIndex(mms->Table()->model()->index(0,0));
    QTRY_VERIFY(mms->Selected() && mms->Fields()->isEnabled());
    const auto member = mms->Selected()->node;
    lens->setCurrentIndex(1);
    auto* members = window.findChild<QTableView*>("SclMembers");
    QTRY_VERIFY(members->isVisible() && members->model()->rowCount() > 1);
    if (categoryNavigation) {
        // The category selector must perform the same scope cleanup as group navigation.
        auto* category = window.findChild<QComboBox*>("SclStructureCategory");
        category->setCurrentIndex(1);
        QVERIFY(QMetaObject::invokeMethod(category,"activated",Q_ARG(int,1)));
        QCOMPARE(members->model()->rowCount(),0);
        QVERIFY(!window.findChild<QTabWidget*>("SclTables")->isTabVisible(3));
        tree->setCurrentItem(Entry(tree,"members"));
        QTRY_VERIFY(window.findChild<QWidget*>("SclNavigationGuide")->isVisible());
    } else {
        // An explicit different selection breaks the pair, even if the user
        // subsequently returns to the original FCDA. It no longer has a report parent.
        const auto other = members->model()->index(1,0).data(Qt::UserRole).toInt();
        auto* structure = window.findChild<QTreeView*>("SclTree");
        structure->setCurrentIndex(Task7Acceptance::StructureIndex(structure,*service->snapshot(),other));
        structure->setCurrentIndex(Task7Acceptance::StructureIndex(structure,*service->snapshot(),member));
        lens->setCurrentIndex(0);
        QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Signals) && mms->isVisible());
        QCOMPARE(mms->CurrentLocation().request.target,member);
        QCOMPARE(mms->CurrentLocation().request.report,Scl::NoNode);
        QVERIFY(!mms->Selected());
    }
    Capture(window, categoryNavigation ? "category-members-cleared" : "structure-selection-unparented");
}

void MainWindowBaselineTest::NavigationRoutes_data() {
    QTest::addColumn<QSize>("size");
    QTest::newRow("wide") << QSize(1600,1000);
    QTest::newRow("normal") << QSize(1280,800);
    QTest::newRow("short") << QSize(1000,640);
}
void MainWindowBaselineTest::NavigationRoutes() {
    if (!QCoreApplication::arguments().contains("NavigationRoutes")) QSKIP("Separate T12.3 navigation workflow");
    using namespace Task12Navigation;
    QFETCH(QSize,size);
    QTemporaryDir temporary; QVERIFY(temporary.isValid()); IsolateSettings(temporary.path());
    MainWindow window; window.resize(size); window.show();
    auto* service = window.findChild<SclAnalysisService*>();
    auto* tree = window.findChild<QTreeWidget*>("SclTaskTree");
    auto* lens = window.findChild<QComboBox*>("SclNavigationKind");
    auto* category = window.findChild<QComboBox*>("SclStructureCategory");
    auto* scope = window.findChild<QLabel*>("SclApplicableScope");
    auto* mms = window.findChild<SclMmsView*>();
    auto* guide = window.findChild<QWidget*>("SclNavigationGuide");
    auto* guideAction = window.findChild<QPushButton*>("SclNavigationGuideAction");
    auto* tabs = window.findChild<QTabWidget*>("SclTables");
    QVERIFY(tree && lens && category && scope && mms && guide && guideAction && tabs);
    QCOMPARE(tree->topLevelItemCount(),6); QVERIFY(!tree->isEnabled());
    service->Open(QStringLiteral(SCL_FIXTURE_DIR "/Task7Navigation.scd"));
    QTRY_COMPARE(service->state(),SclAnalysisService::State::Ready);
    const auto snapshot = service->snapshot();
    const auto open = [&](const QString& key) { auto* item = Entry(tree,key); QVERIFY(item); tree->setCurrentItem(item); };
    open("report-list"); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Reports));
    QVERIFY(!mms->Selected()); QVERIFY(!mms->Table()->currentIndex().isValid());
    Capture(window,QStringLiteral("%1-reports").arg(size.width()));
    open("instances"); QTRY_VERIFY(guide->isVisible());
    QVERIFY(window.findChild<QLabel*>("SclNavigationGuideText")->text().contains(QStringLiteral("请先")));
    QVERIFY(scope->text().contains(QStringLiteral("AP / Server 不适用")));
    guideAction->click(); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Reports) && mms->isVisible());
    mms->Table()->setCurrentIndex(mms->Table()->model()->index(1,0));
    QTRY_VERIFY(mms->Fields()->isEnabled() && mms->Selected());
    const auto report = mms->Selected()->node;
    open("instances"); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Instances));
    QCOMPARE(mms->CurrentLocation().request.report,report);
    // Every independent MMS entry is directly reachable, including old "more" routes.
    const QList<QPair<QString,SclMmsQueryKind>> routes {
        {"addresses",SclMmsQueryKind::Signals},{"attributes",SclMmsQueryKind::Attributes},
        {"endpoints",SclMmsQueryKind::Endpoints},{"servers",SclMmsQueryKind::Servers},
        {"capabilities",SclMmsQueryKind::Capabilities},{"reverse-clients",SclMmsQueryKind::ReverseClients},
        {"findings",SclMmsQueryKind::Findings}
    };
    for (const auto& route : routes) {
        open(route.first); QTRY_VERIFY(Listed(mms,route.second)); QVERIFY(!mms->Selected());
        QVERIFY(scope->text().contains(QStringLiteral("AP")));
    }
    // A real mouse hit produces one route/history transition; re-clicking the
    // same entry after a deeper page remains a working way back to its list.
    if (!tree->isVisible()) window.findChild<QToolButton*>("ModuleNavigation")->click();
    auto* endpoint = Entry(tree,"endpoints"); tree->scrollToItem(endpoint);
    QTRY_VERIFY(tree->viewport()->rect().intersects(tree->visualItemRect(endpoint)));
    QSignalSpy mouseRoute(mms,&SclMmsView::Navigated);
    QTest::mouseClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,tree->visualItemRect(endpoint).center());
    QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Endpoints)); QCOMPARE(mouseRoute.count(),1);
    open("attribute-reports"); QTRY_VERIFY(guide->isVisible());
    window.findChild<QPushButton*>("SclBack")->click(); QTRY_VERIFY(mms->isVisible());
    window.findChild<QPushButton*>("SclForward")->click(); QTRY_VERIFY(guide->isVisible());
    Capture(window,QStringLiteral("%1-guide").arg(size.width()));
    open("objects"); QTRY_VERIFY(tabs->isVisible());
    QVERIFY(tabs->tabBar()->isHidden()); QCOMPARE(category->count(),tabs->count());
    QCOMPARE(lens->currentIndex(),1); QVERIFY(!tree->isHidden());
    QVERIFY(!window.findChild<QTableView*>("SclObjects")->currentIndex().isValid());
    QVERIFY(scope->text().contains(QStringLiteral("不适用")));
    Capture(window,QStringLiteral("%1-structure").arg(size.width()));
    open("datasets"); QTRY_VERIFY(tabs->currentWidget()->objectName() == "SclDataSetPage");
    auto* sets = window.findChild<QTreeView*>("SclDataSets"); QTRY_VERIFY(sets->model()->rowCount() > 0);
    QVERIFY(!sets->currentIndex().isValid());
    QVERIFY(service->snapshot() == snapshot);
    service->Close(); QTRY_VERIFY(!tree->isEnabled()); QVERIFY(!guide->isVisible());
}

void MainWindowBaselineTest::NavigationLenses() {
    if (!QCoreApplication::arguments().contains("NavigationLenses")) QSKIP("Separate T12.3 lens workflow");
    using namespace Task12Navigation;
    QTemporaryDir temporary; QVERIFY(temporary.isValid()); IsolateSettings(temporary.path());
    QFile fixture(QStringLiteral(SCL_FIXTURE_DIR "/Task7Navigation.scd")); QVERIFY(fixture.open(QIODevice::ReadOnly));
    auto bytes = fixture.readAll();
    const QByteArray member = "<FCDA ldInst='LD0' lnClass='GGIO' lnInst='1' doName='Ind1' daName='stVal' fc='ST'/>";
    const int end = bytes.indexOf("</DataSet>"); bytes.insert(end,member.repeated(220));
    const auto path = temporary.filePath("Lens.scd"); QVERIFY(WriteFile(path,bytes));
    MainWindow window; window.resize(1280,800); window.show();
    auto* service = window.findChild<SclAnalysisService*>(); auto* mms = window.findChild<SclMmsView*>();
    auto* tree = window.findChild<QTreeWidget*>("SclTaskTree"); auto* lens = window.findChild<QComboBox*>("SclNavigationKind");
    auto* back = window.findChild<QPushButton*>("SclBack");
    service->Open(path); QTRY_COMPARE(service->state(),SclAnalysisService::State::Ready);
    const auto snapshot = service->snapshot();
    tree->setCurrentItem(Entry(tree,"report-list")); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Reports));
    mms->Table()->setCurrentIndex(mms->Table()->model()->index(1,0));
    QTRY_VERIFY(mms->Selected() && mms->Fields()->isEnabled());
    const auto report = mms->Selected()->node;
    window.findChild<QPushButton*>("SclMmsOpen")->click(); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Members));
    QVERIFY(!mms->Selected());
    mms->Table()->setCurrentIndex(mms->Table()->model()->index(120,2));
    QTRY_VERIFY(mms->Selected() && mms->Selected()->ordinal == 121 && mms->Fields()->isEnabled());
    mms->Table()->scrollTo(mms->Table()->currentIndex(),QAbstractItemView::PositionAtCenter);
    QTest::qWait(80);
    const auto location = mms->CurrentLocation(); QVERIFY(location.top && location.top->ordinal > 1);
    lens->setCurrentIndex(1); QTRY_VERIFY(!mms->isVisible());
    auto* members = window.findChild<QTableView*>("SclMembers");
    QTRY_VERIFY(members->isVisible());
    QCOMPARE(members->currentIndex().data(Qt::UserRole).toInt(),location.selected->node);
    Capture(window,"members-structure");
    lens->setCurrentIndex(0); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Members) && mms->isVisible());
    QTRY_VERIFY(mms->Selected() == location.selected);
    QCOMPARE(mms->CurrentLocation().request.report,report);
    QCOMPARE(mms->CurrentLocation().column,location.column);
    QTRY_VERIFY(mms->CurrentLocation().top == location.top);
    QVERIFY(SclNavigationProbe::Visible(mms->Table()));
    Capture(window,"members-business-restored");
    // The paired restore must also use unified back/forward history.
    back->click(); QTRY_VERIFY(members->isVisible());
    window.findChild<QPushButton*>("SclForward")->click(); QTRY_VERIFY(mms->isVisible() && mms->Selected() == location.selected);
    auto* filter = window.findChild<QLineEdit*>("SclMmsFilter"); filter->setText("no-such-member");
    QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Members) && mms->Result()->rows.empty());
    QVERIFY(!mms->Table()->currentIndex().isValid()); QCOMPARE(mms->Selected(),location.selected);
    lens->setCurrentIndex(1); QTRY_VERIFY(members->isVisible()); lens->setCurrentIndex(0);
    QTRY_VERIFY(mms->isVisible() && Listed(mms,SclMmsQueryKind::Members) && mms->Result()->rows.empty());
    QCOMPARE(filter->text(),QStringLiteral("no-such-member")); QCOMPARE(mms->Selected(),location.selected);
    // New entry leaves the member scope, stale hidden queries cannot refill it.
    tree->setCurrentItem(Entry(tree,"objects"));
    QVERIFY(!window.findChild<QTabWidget*>("SclTables")->isTabVisible(3));
    QCOMPARE(members->model()->rowCount(),0);
    service->Close(); service->Open(QStringLiteral(SCL_FIXTURE_DIR "/Minimal.scd"));
    QTRY_VERIFY(service->state() == SclAnalysisService::State::Ready && service->snapshot() != snapshot);
    QTest::qWait(200); QCOMPARE(members->model()->rowCount(),0); QVERIFY(!mms->Selected());
}

void MainWindowBaselineTest::NavigationIdentity() {
    if (!QCoreApplication::arguments().contains("NavigationIdentity")) QSKIP("Separate T12.3 identity workflow");
    using namespace Task12Navigation;
    QTemporaryDir temporary; QVERIFY(temporary.isValid()); IsolateSettings(temporary.path());
    MainWindow window; window.resize(1280,800); window.show();
    auto* service = window.findChild<SclAnalysisService*>(); auto* mms = window.findChild<SclMmsView*>();
    auto* tree = window.findChild<QTreeWidget*>("SclTaskTree"); auto* lens = window.findChild<QComboBox*>("SclNavigationKind");
    service->Open(QStringLiteral(SCL_FIXTURE_DIR "/Task11Units.scd"));
    QTRY_COMPARE(service->state(),SclAnalysisService::State::Ready);
    const auto snapshot = service->snapshot();
    auto future = QtConcurrent::run([snapshot] {
        SclMmsRequest request; request.kind = SclMmsQueryKind::Attributes;
        return QuerySclMms(*snapshot,request,nullptr);
    });
    QTRY_VERIFY(future.isFinished()); const auto result = future.result();
    QVERIFY(!result.limited);
    tree->setCurrentItem(Entry(tree,"attributes")); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Attributes));
    QSet<QString> seen; QSet<int> aps; QSet<QString> fcs;
    for (const auto& row : result.rows) {
        if (!row.key.field.endsWith(".f") || row.key.kind != SclMmsRecordKind::Address) continue;
        const auto group = QStringLiteral("%1/%2").arg(row.addressScope.accessPoint).arg(row.fc);
        if (seen.contains(group)) continue;
        seen.insert(group); aps.insert(row.addressScope.accessPoint); fcs.insert(row.fc);
        mms->OpenCheckedTarget(row);
        QTRY_VERIFY(mms->Selected() == row.key && mms->Table()->isEnabled() && mms->ObjectEvidence());
        const auto before = mms->CurrentLocation();
        lens->setCurrentIndex(1); QTRY_VERIFY(!mms->isVisible());
        lens->setCurrentIndex(0); QTRY_VERIFY(mms->isVisible() && mms->Table()->isEnabled() && mms->Selected() == row.key);
        QCOMPARE(mms->CurrentLocation().request.scope,before.request.scope);
        QCOMPARE(mms->CurrentLocation().request.signal,before.request.signal);
        QCOMPARE(mms->CurrentLocation().request.key,before.request.key);
        QVERIFY(window.findChild<QLabel*>("SclApplicableScope")->text().contains(
            snapshot->analysis.document->attribute(row.addressScope.accessPoint,"name")));
    }
    QVERIFY(aps.size() >= 2); QVERIFY(fcs.contains("MX") && fcs.contains("SP"));
    // Selecting a different attribute on the same LN invalidates the paired
    // lens anchor. NodeId alone cannot identify an MMS property.
    const auto seed = std::find_if(result.rows.cbegin(),result.rows.cend(),[&](const auto& row) {
        return row.objectPath == "PhV.phsA" && row.key.field == "cVal.mag.f"
            && snapshot->analysis.document->attribute(row.addressScope.accessPoint,"name") == "AP1";
    });
    QVERIFY(seed != result.rows.cend());
    mms->OpenCheckedTarget(*seed); QTRY_VERIFY(mms->Selected() == seed->key && mms->ObjectEvidence());
    lens->setCurrentIndex(1); QTRY_VERIFY(!mms->isVisible());
    auto* structure = window.findChild<QTreeView*>("SclTree");
    structure->setCurrentIndex(Task7Acceptance::StructureIndex(structure,*snapshot,seed->key.node));
    lens->setCurrentIndex(0); QTRY_VERIFY(mms->isVisible() && Listed(mms,SclMmsQueryKind::Attributes));
    QModelIndex selected;
    for (int row = 0; row < int(mms->Result()->rows.size()); ++row)
        if (mms->Result()->rows[row].key == seed->key) selected = mms->Table()->model()->index(row,0);
    QVERIFY(selected.isValid()); mms->Table()->setCurrentIndex(selected);
    QTRY_VERIFY(mms->Selected() == seed->key && mms->ObjectEvidence());
    const auto mapped = mms->ObjectEvidence()->instance.target.node;
    QVERIFY(mapped != Scl::NoNode && mapped != seed->key.node);
    lens->setCurrentIndex(1); QTRY_VERIFY(!mms->isVisible());
    QCOMPARE(structure->currentIndex().data(Qt::UserRole).toInt(),mapped);
    // An array member entered directly retains its ordinal and has no invented report parent.
    service->Open(QStringLiteral(SCL_FIXTURE_DIR "/Task10Evidence.scd"));
    QTRY_VERIFY(service->state() == SclAnalysisService::State::Ready && service->snapshot() != snapshot);
    Scl::NodeId dataSet = Scl::NoNode;
    for (auto it = service->snapshot()->browse.dataSetMembers.cbegin(); it != service->snapshot()->browse.dataSetMembers.cend(); ++it)
        if (service->snapshot()->analysis.document->attribute(it.key(),"name") == "ArrayDs") dataSet = it.key();
    QVERIFY(dataSet != Scl::NoNode);
    tree->setCurrentItem(Entry(tree,"report-list")); QTRY_VERIFY(mms->isVisible());
    mms->OpenNode(dataSet); QTRY_VERIFY(Listed(mms,SclMmsQueryKind::Members));
    QCOMPARE(mms->Result()->rows.size(),size_t(2)); QVERIFY(!mms->Selected());
    mms->Table()->setCurrentIndex(mms->Table()->model()->index(1,0));
    QTRY_VERIFY(mms->Selected() && mms->Fields()->isEnabled()); const auto array = mms->CurrentLocation();
    QCOMPARE(array.request.report,Scl::NoNode); QCOMPARE(array.selected->ordinal,2);
    lens->setCurrentIndex(1); QTRY_VERIFY(!mms->isVisible()); lens->setCurrentIndex(0);
    QTRY_VERIFY(mms->isVisible() && mms->Selected() == array.selected);
    QCOMPARE(mms->CurrentLocation().request.report,Scl::NoNode);
    QCOMPARE(mms->CurrentLocation().request.target,dataSet);
    Capture(window,"array-direct-restored");
}
