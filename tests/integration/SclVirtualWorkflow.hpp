#pragma once

namespace {
QByteArray VirtualFixture()
{
    QByteArray xml=R"(<SCL xmlns='http://www.iec.ch/61850/2003/SCL' version='2007' revision='B' release='4'>
<IED name='DemoP'><AccessPoint name='AP1'><Server><LDevice inst='LD1'><LN0 lnClass='LLN0' inst='' lnType='Z'>
<DataSet name='D'><FCDA ldInst='LD1' lnClass='GGIO' lnInst='1' doName='Ind' daName='stVal' fc='ST'/></DataSet>
<GSEControl name='C1' type='GOOSE' datSet='D' appID='DemoG'/><GSEControl name='C2' type='GOOSE' datSet='D' appID='DemoG2'/>
<SampledValueControl name='S1' datSet='D' smvID='DemoS'/></LN0><LN lnClass='GGIO' inst='1' lnType='T'/>
</LDevice></Server></AccessPoint></IED>
<IED name='DemoR1'><AccessPoint name='AP1'><Server><LDevice inst='RX'><LN0 lnClass='LLN0' inst='' lnType='Z'><Inputs>
)";
    const QByteArray source=" iedName='DemoP' ldInst='LD1' lnClass='GGIO' lnInst='1' doName='Ind' daName='stVal'";
    const QByteArray binding=" serviceType='GOOSE' srcLDInst='LD1' srcLNClass='LLN0' srcCBName='C1'";
    for(int i=0;i<105;++i)xml+="<ExtRef intAddr='"+(i==0?QByteArray("=SUM(1,2)"):QByteArray("input-")+QByteArray::number(i))+"'"+source+binding+"/>\n";
    xml+="<ExtRef intAddr='candidate'"+source+"/><ExtRef intAddr='external' iedName='Outside' ldInst='LD1' lnClass='GGIO' lnInst='1' doName='Ind'/></Inputs></LN0></LDevice></Server></AccessPoint></IED>\n";
    xml+="<IED name='DemoR2'><AccessPoint name='AP1'><Server><LDevice inst='RX'><LN0 lnClass='LLN0' inst='' lnType='Z'><Inputs><ExtRef intAddr='remote'"+source+binding+"/></Inputs></LN0></LDevice></Server></AccessPoint></IED>\n";
    return xml+R"(<DataTypeTemplates><LNodeType id='Z' lnClass='LLN0'/><LNodeType id='T' lnClass='GGIO'><DO name='Ind' type='P' desc='Synthetic status'/></LNodeType>
<DOType id='P' cdc='SPS'><DA name='stVal' bType='BOOLEAN' fc='ST'/></DOType></DataTypeTemplates></SCL>)";
}
bool VirtualListed(iec61850sim::SclVirtualCircuitView* view,iec61850sim::SclVirtualPageKind kind)
{
    return view->isVisible() && view->Result() && view->Result()->request.kind==kind;
}
void CaptureVirtual(QWidget& window,const QString& name)
{
    const auto dir=qEnvironmentVariable("IEC61850_T54_OUTPUT");if(dir.isEmpty())return;
    QDir().mkpath(dir);QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);QTest::qWait(40);
    QVERIFY(window.grab().save(dir+'/'+name+".png"));
}
}

void MainWindowBaselineTest::SclVirtualWorkflow_data()
{
    QTest::addColumn<QSize>("size");QTest::addColumn<QString>("theme");QTest::addColumn<QString>("language");
    QTest::newRow("desktop")<<QSize(1440,900)<<QString("light")<<QString("zh");
    QTest::newRow("normal")<<QSize(1280,800)<<QString("dark")<<QString("en");
    QTest::newRow("short")<<QSize(1000,640)<<QString("light")<<QString("zh");
}

void MainWindowBaselineTest::SclVirtualWorkflow()
{
    using namespace iec61850sim;
    if(!QCoreApplication::arguments().contains("SclVirtualWorkflow")) QSKIP("Separate T5.4 virtual circuit workflow");
    QFETCH(QSize,size);QFETCH(QString,theme);QFETCH(QString,language);
    QTemporaryDir temporary;QVERIFY(temporary.isValid());IsolateSettings(temporary.path());
    const auto fixture=temporary.filePath("virtual-demo.scd");QVERIFY(WriteFile(fixture,VirtualFixture()));
    std::unique_ptr<AppSettings> ownSettings;std::unique_ptr<ThemeManager> ownTheme;
    auto* settings=qApp->findChild<AppSettings*>();if(!settings){ownSettings=std::make_unique<AppSettings>(qApp);settings=ownSettings.get();ownTheme=std::make_unique<ThemeManager>(*settings,qApp);}
    const auto previousTheme=settings->Theme(),previousLanguage=settings->Language();settings->SetTheme(theme);settings->SetLanguage(language);
    const auto restore=qScopeGuard([&]{if(settings){settings->SetTheme(previousTheme);settings->SetLanguage(previousLanguage);}});
    MainWindow window; window.resize(size);window.show();
    qInfo()<<"T5.4 platform / window / DPR"<<QGuiApplication::platformName()<<window.size()<<window.devicePixelRatioF()<<theme<<language;
    auto* service=window.findChild<SclAnalysisService*>(); auto* view=window.findChild<SclVirtualCircuitView*>();
    auto* tree=window.findChild<QTreeWidget*>("SclTaskTree");auto* scope=window.findChild<QComboBox*>("SclTaskIed");
    auto* inspector=window.findChild<SclInspector*>();auto* back=window.findChild<QPushButton*>("SclBack");auto* forward=window.findChild<QPushButton*>("SclForward");
    QVERIFY(service && view && tree && scope && inspector && back && forward);
    QCOMPARE(tree->topLevelItemCount(),6);service->Open(fixture);QTRY_COMPARE(service->state(),SclAnalysisService::State::Ready);
    QVERIFY(!view->Table());
    const auto snapshot=service->snapshot();const QString tag=QStringLiteral("%1-%2-%3").arg(size.width()).arg(theme,language);
    auto open=[&](const char* route){auto* entry=Task12Navigation::Entry(tree,QString::fromLatin1(route));QVERIFY(entry);tree->setCurrentItem(entry);};
    open("virtual-inputs");QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Inputs));
    auto* filter=view->findChild<QLineEdit*>("SclVirtualFilter");auto* table=view->Table();
    auto* trace=view->findChild<QPushButton*>("SclVirtualTrace");auto* graph=view->findChild<QGraphicsView*>("SclVirtualGraph");
    auto* source=view->findChild<QPushButton*>("SclVirtualSource");auto* next=view->findChild<QPushButton*>("SclVirtualNext");
    auto* graphButton=view->findChild<QPushButton*>("SclVirtualGraphToggle");
    QVERIFY(filter && table && trace && graph && source && next && graphButton);
    QCOMPARE(view->Result()->totalMatches,108);QCOMPARE(table->model()->rowCount(),100);
    QVERIFY(!table->currentIndex().isValid());QVERIFY(next->isEnabled());CaptureVirtual(window,tag+"-inputs");
    const auto expectedHeader=language=="en"?QStringLiteral("Receiver IED/AP/Server/LD/LN"):QStringLiteral("接收 IED/AP/Server/LD/LN");
    QTRY_COMPARE(table->model()->headerData(0,Qt::Horizontal).toString(),expectedHeader);
    auto* summary=view->findChild<QLabel*>("SclVirtualSummary");QVERIFY(summary);
    QVERIFY(QMetaObject::invokeMethod(summary,"linkActivated",Q_ARG(QString,QStringLiteral("candidate"))));
    QTRY_VERIFY(view->Result() && view->Result()->request.inputGroup==SclVirtualInputGroup::Candidates);QCOMPARE(view->Result()->totalMatches,1);
    back->click();QTRY_VERIFY(view->Result() && !view->Result()->request.inputGroup);QCOMPARE(view->Result()->totalMatches,108);
    next->click();QTRY_VERIFY(view->Result() && view->Result()->request.offset==100);QCOMPARE(table->model()->rowCount(),8);
    QVERIFY(!table->currentIndex().isValid());back->click();QTRY_VERIFY(view->Result() && view->Result()->request.offset==0);QCOMPARE(table->model()->rowCount(),100);
    filter->setText("=SUM");QTRY_VERIFY(view->Result() && view->Result()->totalMatches==1 && view->Result()->request.text=="=SUM");
    table->setCurrentIndex(table->model()->index(0,1));QVERIFY(view->HasSelection());const auto original=view->CurrentLocation().selected;
    QVERIFY(original && original->terminal.input!=Scl::NoNode);QVERIFY(!view->SelectionTitle().isEmpty());
    auto* props=qobject_cast<QTextBrowser*>(view->Inspector());QVERIFY(props && props->toPlainText().contains("=SUM(1,2)"));
    source->click();QTRY_COMPARE(inspector->CurrentPage(),InspectorPage::Source);QCOMPARE(view->OpenedSource(),original->terminal.input);
    CaptureVirtual(window,tag+"-source");
    QSignalSpy exported(view,&SclVirtualCircuitView::ExportFinished);
    const auto csv=temporary.filePath("current.csv"); view->ExportTo(csv,false);QTRY_COMPARE(exported.size(),1);QVERIFY(exported.takeFirst().front().toString().isEmpty());
    QFile output(csv);QVERIFY(output.open(QIODevice::ReadOnly));const auto bytes=output.readAll();output.close();
    QVERIFY(bytes.contains("'=SUM(1,2)"));QVERIFY(bytes.contains(snapshot->analysis.sha256));QVERIFY(bytes.contains("keyInputPath"));
    QVERIFY(bytes.contains("virtual-circuit-csv-1") && bytes.contains("uiLocale") && bytes.contains("displayOffset") && bytes.contains("serviceCode"));
    view->ExportTo(csv,false);QTRY_COMPARE(exported.size(),1);QVERIFY(!exported.takeFirst().front().toString().isEmpty());
    QVERIFY(output.open(QIODevice::ReadOnly));QCOMPARE(output.readAll(),bytes);output.close();
    trace->click();QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Relations));QCOMPARE(view->Result()->totalMatches,1);
    QCOMPARE(view->Result()->relations.front().key.input,original->terminal.input);QVERIFY(!view->HasSelection());
    table->setCurrentIndex(table->model()->index(0,0));QVERIFY(view->HasSelection());graphButton->click();QTRY_VERIFY(!graph->scene()->items().isEmpty());
    CaptureVirtual(window,tag+"-signal-graph");back->click();QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Relations));
    back->click();QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Inputs));QTRY_VERIFY(view->CurrentLocation().selected==original);
    QCOMPARE(filter->text(),QString("=SUM"));QCOMPARE(view->OpenedSource(),original->terminal.input);QCOMPARE(inspector->CurrentPage(),InspectorPage::Source);
    forward->click();QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Relations));
    open("virtual-outputs");QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Outputs));QCOMPARE(view->Result()->totalMatches,3);
    table->setCurrentIndex(table->model()->index(0,0));const auto member=view->CurrentLocation().selected;QVERIFY(member);
    QTRY_VERIFY(view->Units() && !view->Units()->editTargets.empty());
    QCOMPARE(view->Units()->editTargets.front()->sourceMember,member->terminal.member);
    QVERIFY(window.findChild<SclUnitButton*>("SclInspectorUnitActions")->menu()->findChildren<QAction*>("SclReviseUnit").isEmpty());
    CaptureVirtual(window,tag+"-outputs");
    auto* same=view->findChild<QPushButton*>("SclVirtualSameSignal");QVERIFY(same && same->isEnabled());same->click();
    QTRY_VERIFY(view->Result() && view->Result()->request.signal.has_value());QCOMPARE(view->Result()->totalMatches,3);
    table->setCurrentIndex(table->model()->index(0,0));trace->click();QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Relations));
    QCOMPARE(view->Result()->totalMatches,107);QCOMPARE(view->Result()->request.key.member,member->terminal.member);
    const auto all=temporary.filePath("all.csv");view->ExportTo(all,true);QTRY_COMPARE(exported.size(),1);QVERIFY(exported.takeFirst().front().toString().isEmpty());
    QFile allFile(all);QVERIFY(allFile.open(QIODevice::ReadOnly));const auto allBytes=allFile.readAll();QCOMPARE(allBytes.count("\r\n"),108);allFile.close();
    const int publisher=scope->findText("DemoP",Qt::MatchStartsWith);QVERIFY(publisher>=0);scope->setCurrentIndex(publisher);
    QVERIFY(QMetaObject::invokeMethod(scope,"activated",Q_ARG(int,publisher)));
    open("virtual-outputs");QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Outputs));
    auto* advanced=view->findChild<QPushButton*>("SclVirtualAdvanced");QVERIFY(advanced);if(!advanced->isChecked())advanced->click();
    auto* ap=view->findChild<QComboBox*>("SclVirtualAp");auto* server=view->findChild<QComboBox*>("SclVirtualServer");
    auto* ld=view->findChild<QComboBox*>("SclVirtualLd");auto* ln=view->findChild<QComboBox*>("SclVirtualLn");
    for(auto* combo:{ap,server,ld}){QVERIFY(combo && combo->count()>1);combo->setCurrentIndex(1);QVERIFY(QMetaObject::invokeMethod(combo,"activated",Q_ARG(int,1)));}
    const int signalLn=ln->findText("GGIO1");QVERIFY(signalLn>0);ln->setCurrentIndex(signalLn);QVERIFY(QMetaObject::invokeMethod(ln,"activated",Q_ARG(int,signalLn)));
    QTRY_VERIFY(view->Result() && view->Result()->request.focus.logicalNode!=Scl::NoNode);QCOMPARE(view->Result()->totalMatches,3);QVERIFY(advanced->isChecked());
    open("virtual-graph");QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Devices));QCOMPARE(view->Result()->totalMatches,3);
    QTRY_VERIFY(!graph->scene()->items().isEmpty());bool dashed=false,solid=false;
    for(auto* item:graph->scene()->items()) if(auto* pathItem=qgraphicsitem_cast<QGraphicsPathItem*>(item)){dashed|=pathItem->pen().style()==Qt::DashLine;solid|=pathItem->pen().style()==Qt::SolidLine;}
    QVERIFY(dashed && solid); CaptureVirtual(window,tag+"-device-graph");
    if(size.width()==1280){
        Scl::NodeId peer=Scl::NoNode;for(auto node:snapshot->browse.ieds)if(snapshot->analysis.document->attribute(node,"name")=="DemoR1")peer=node;
        QVERIFY(peer!=Scl::NoNode);QGraphicsItem* target=nullptr;for(auto* item:graph->scene()->items())if(item->data(1).isValid() && item->data(1).toInt()==peer){target=item;break;}
        QVERIFY(target);const auto point=graph->mapFromScene(target->sceneBoundingRect().center());QVERIFY(graph->viewport()->rect().contains(point));
        QTest::mouseDClick(graph->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Devices) && view->Result()->request.focus.ied==peer);QCOMPARE(view->Result()->totalMatches,2);
        back->click();QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Devices) && view->Result()->request.focus.ied!=peer);QCOMPARE(view->Result()->totalMatches,3);
    }
    for(auto* item:graph->scene()->items()) if(item->data(0).isValid() && item->flags().testFlag(QGraphicsItem::ItemIsSelectable)){item->setSelected(true);break;}
    QTRY_VERIFY(view->HasSelection());trace->click();QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Relations));
    QVERIFY(view->Result()->request.sender.ied!=Scl::NoNode && view->Result()->request.receiver.ied!=Scl::NoNode);
    open("virtual-issues");QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Issues));QVERIFY(view->Result()->totalMatches>0);
    QCOMPARE(view->Result()->ruleCoverage.size(),11);CaptureVirtual(window,tag+"-issues");
    if(settings){const auto before=view->Result();settings->SetLanguage(language=="zh"?"en":"zh");settings->SetTheme(theme=="dark"?"light":"dark");
        QTRY_VERIFY(view->Result()==before);QCOMPARE(service->snapshot(),snapshot);CaptureVirtual(window,tag+"-retranslated");}
    scope->setCurrentIndex(0);QVERIFY(QMetaObject::invokeMethod(scope,"activated",Q_ARG(int,0)));
    QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Issues));filter->setText("VC001");QTRY_VERIFY(view->Result() && view->Result()->totalMatches==1);
    table->setCurrentIndex(table->model()->index(0,0));const auto issue=view->CurrentLocation().selected;QVERIFY(issue);
    auto* evidence=qobject_cast<QTextBrowser*>(view->EvidencePanel());QVERIFY(evidence && evidence->toHtml().contains("base-rule"));
    QVERIFY(QMetaObject::invokeMethod(evidence,"anchorClicked",Q_ARG(QUrl,QUrl("base-rule"))));
    auto* mms=window.findChild<SclMmsView*>();QTRY_VERIFY(mms->isVisible() && mms->Result() && mms->Result()->request.kind==SclMmsQueryKind::Findings && mms->Result()->request.text=="REF004");
    back->click();QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Issues));QTRY_VERIFY(view->CurrentLocation().selected==issue);
    filter->setText("rapid query");service->Close();QTRY_VERIFY(!view->Result());QVERIFY(!view->HasSelection());
    service->Open(fixture);QTRY_COMPARE(service->state(),SclAnalysisService::State::Ready);QVERIFY(service->snapshot()!=snapshot);
    open("virtual-inputs");QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Inputs));QCOMPARE(view->Result()->sha256,service->snapshot()->analysis.sha256);
    QVERIFY(view->Result()->document!=snapshot->analysis.document);QCOMPARE(view->Result()->totalMatches,108);QVERIFY(!view->HasSelection());
}

void MainWindowBaselineTest::SclVirtualLocal()
{
    using namespace iec61850sim;
    const auto path=qEnvironmentVariable("IEC61850_RELATION_SCL");
    if(path.isEmpty() || !QCoreApplication::arguments().contains("SclVirtualLocal")) QSKIP("Explicit local read-only T5.4 native acceptance");
    QCOMPARE(QGuiApplication::platformName(),QStringLiteral("windows"));
    QTemporaryDir temporary;QVERIFY(temporary.isValid());IsolateSettings(temporary.path());MainWindow window;window.resize(1280,800);window.show();
    qInfo()<<"T5.4 local platform / window / DPR"<<QGuiApplication::platformName()<<window.size()<<window.devicePixelRatioF();
    auto* service=window.findChild<SclAnalysisService*>();auto* view=window.findChild<SclVirtualCircuitView*>();auto* tree=window.findChild<QTreeWidget*>("SclTaskTree");
    service->Open(path);QTRY_VERIFY_WITH_TIMEOUT(service->state()==SclAnalysisService::State::Ready,30000);
    tree->setCurrentItem(Task12Navigation::Entry(tree,"virtual-inputs"));QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Inputs));QCOMPARE(view->Result()->totalMatches,190);
    auto* table=view->Table();table->setCurrentIndex(table->model()->index(0,0));const auto first=view->CurrentLocation().selected;QVERIFY(first);
    view->findChild<QPushButton*>("SclVirtualTrace")->click();QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Relations));QCOMPARE(view->Result()->totalMatches,1);
    QCOMPARE(view->Result()->relations.front().state,SclVirtualState::UniqueCandidate);QCOMPARE(view->Result()->relations.front().key.input,first->terminal.input);
    table->setCurrentIndex(table->model()->index(0,0));view->findChild<QPushButton*>("SclVirtualSource")->click();QTRY_COMPARE(window.findChild<SclInspector*>()->CurrentPage(),InspectorPage::Source);
    tree->setCurrentItem(Task12Navigation::Entry(tree,"virtual-outputs"));QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Outputs));QCOMPARE(view->Result()->totalMatches,1759);
    tree->setCurrentItem(Task12Navigation::Entry(tree,"virtual-devices"));QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Devices));QCOMPARE(view->Result()->totalMatches,42);
    tree->setCurrentItem(Task12Navigation::Entry(tree,"virtual-issues"));QTRY_VERIFY(VirtualListed(view,SclVirtualPageKind::Issues));QVERIFY(view->Result()->totalMatches>=190);
    CaptureVirtual(window,"local-scd-issues");
}
