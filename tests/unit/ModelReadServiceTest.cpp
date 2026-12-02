#include "ModelReadService.hpp"
#include "SclReader.hpp"
#include "SclReferenceResolver.hpp"
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>
using namespace iec61850sim;
class ModelReadServiceTest final:public QObject {
    Q_OBJECT
private slots:
    void Scenarios_data() {
        QTest::addColumn<int>("scenario");QTest::addColumn<int>("terminal");
        QTest::newRow("success")<<0<<int(ModelReadState::Disconnected);
        QTest::newRow("rejected")<<1<<int(ModelReadState::Failed);
        QTest::newRow("timeout")<<2<<int(ModelReadState::Failed);
        QTest::newRow("partial")<<3<<int(ModelReadState::Partial);
        QTest::newRow("difference")<<4<<int(ModelReadState::Disconnected);
    }
    void Scenarios() {
        QFETCH(int,scenario);QFETCH(int,terminal);ModelReadService service;
        QVector<ModelReadState> states;
        connect(&service,&ModelReadService::Changed,this,[&]{states.append(service.Current()->state);});
        ConnectionProfile profile;profile.name="Test";profile.host="demo.invalid";
        QVERIFY(service.Start(profile,ModelReadScenario(scenario)));const auto connecting=service.Current();
        QVERIFY(connecting->state==ModelReadState::Connecting);
        QTRY_COMPARE(int(service.Current()->state),terminal);
        const auto result=service.Current();QVERIFY(!result->connected);QVERIFY(!service.Active());
        QCOMPARE(result->profile.id,profile.id);QCOMPARE(service.History().size(),1);
        QVERIFY(result->finishedUtc.isValid());QVERIFY(connecting->nodes.isEmpty());
        QCOMPARE(result->complete,scenario==0||scenario==4);
        if(result->complete){QVERIFY(states.contains(ModelReadState::Completed));QCOMPARE(result->steps.size(),7);for(const auto& step:result->steps)QCOMPARE(step.state,QString("done"));}
        QCOMPARE(ModelReadService::Preview(result,{}).allowed,result->complete);
        if(scenario==3){QVERIFY(!result->nodes.isEmpty());QCOMPARE(result->steps[4].state,QString("not-acquired"));}
        if(scenario==4){QCOMPARE(result->differences.size(),4);QCOMPARE(result->differences[3].kind,QString("incomparable"));}
        const auto report=QJsonDocument::fromJson(ModelReadService::Report(result)).object();
        QCOMPARE(report["source"].toString(),QString("DEMO"));QVERIFY(!report["networkUsed"].toBool());QVERIFY(!report["sclSnapshotPublished"].toBool());
    }
    void PauseCancelRetry() {
        ModelReadService service;ConnectionProfile profile;profile.name="Pause";profile.host="127.0.0.1";
        QVERIFY(service.Start(profile,ModelReadScenario::Success));
        QTRY_VERIFY(service.Current()->nodes.size()>0);
        service.Pause();QVERIFY(service.Current()->state==ModelReadState::Paused);const auto paused=service.Current();
        QTest::qWait(400);QCOMPARE(service.Current(),paused);QVERIFY(!service.Start(profile,ModelReadScenario::Timeout));
        service.Resume();QTRY_VERIFY(service.Current()->nodes.size()>paused->nodes.size());
        service.Cancel();QVERIFY(service.Current()->state==ModelReadState::Cancelling);
        QTRY_VERIFY(service.Current()->state==ModelReadState::Canceled);
        const auto canceled=service.Current();QVERIFY(!canceled->complete);QVERIFY(!canceled->nodes.isEmpty());
        QVERIFY(!ModelReadService::Preview(canceled,{}).allowed);QVERIFY(service.Retry());
        QVERIFY(service.Current()->id!=canceled->id);QCOMPARE(service.Current()->profile.id,canceled->profile.id);
        QVERIFY(service.Current()->nodes.isEmpty());service.Cancel();QTRY_VERIFY(service.Current()->state==ModelReadState::Canceled);
        QCOMPARE(service.History().size(),2);QCOMPARE(canceled->state,ModelReadState::Canceled);
    }
    void IndependentSessionsAndNoNetwork() {
        QTcpServer listener;QVERIFY(listener.listen(QHostAddress::LocalHost,0));
        ConnectionProfile profile;profile.name="Shared profile";profile.host="127.0.0.1";profile.port=listener.serverPort();
        ModelReadService reader,otherConsumer;
        QVERIFY(reader.Start(profile,ModelReadScenario::Success));QVERIFY(otherConsumer.Start(profile,ModelReadScenario::Success));
        QVERIFY(reader.Current()->id!=otherConsumer.Current()->id);reader.Cancel();
        QTRY_VERIFY(reader.Current()->state==ModelReadState::Canceled);
        QTRY_VERIFY(otherConsumer.Current()->state==ModelReadState::Disconnected);
        QVERIFY(otherConsumer.Current()->complete);QVERIFY(!listener.hasPendingConnections());
        QVERIFY(!listener.waitForNewConnection(20));QVERIFY(reader.Current()->state==ModelReadState::Canceled);
        profile.host.clear();QVERIFY(!reader.Start(profile,ModelReadScenario::Success));
    }
    void ExportFencesAndSample() {
        ModelReadService service;ConnectionProfile profile;profile.name="Export";profile.host="demo.invalid";
        QVERIFY(service.Start(profile,ModelReadScenario::Difference));QTRY_VERIFY(service.Current()->state==ModelReadState::Disconnected);
        const auto result=service.Current();const auto preview=ModelReadService::Preview(result,{});
        QVERIFY(preview.allowed);QCOMPARE(preview.sha256,QByteArray("55824251e4e55f663364c0713c6e83e69ef629310ebc77d6de8a9c8310cdac64"));
        const auto parsed=Scl::Reader::readBytes(preview.bytes);QVERIFY2(parsed.document,qPrintable(parsed.diagnostic.detail));
        const auto references=Scl::ReferenceResolver::analyze(parsed);
        QVERIFY(!references.references.empty());
        for(const auto& reference:references.references)QVERIFY2(reference.state==Scl::LinkState::Resolved,qPrintable(reference.detail));
        QCOMPARE(int(parsed.document->nodes.size()),preview.nodes);QVERIFY(preview.bytes.contains("IEC61850Simulator.DEMO"));
        QTemporaryDir directory;QVERIFY(directory.isValid());QString error;const auto path=directory.filePath("DEMO.icd");
        QVERIFY(ModelReadService::ExportSample(result,{},path,&error));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),preview.bytes);file.close();
        QVERIFY(!ModelReadService::ExportSample(result,{},path,&error));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),preview.bytes);file.close();
        for(int option=0;option<5;++option) {
            ModelReadExportOptions options;
            if(option==0)options.edition="2003/A";if(option==1)options.namespaceUri="urn:unsupported";
            if(option==2)options.structure=false;if(option==3)options.dataSets=false;if(option==4)options.reports=false;
            QVERIFY(!ModelReadService::Preview(result,options).allowed);
            QVERIFY(!ModelReadService::ExportSample(result,options,directory.filePath(QString::number(option)+".icd"),&error));
            QVERIFY(!QFile::exists(directory.filePath(QString::number(option)+".icd")));
        }
        QVERIFY(!ModelReadService::ExportSample(result,{},directory.filePath("bad.scd"),&error));
        QVERIFY(!ModelReadService::ExportSample(result,{},directory.filePath("missing/DEMO.icd"),&error));
        QVERIFY(ModelReadService::ExportReport(result,directory.filePath("DEMO.json"),&error));
        QVERIFY(service.Start(profile,ModelReadScenario::Partial));QTRY_VERIFY(service.Current()->state==ModelReadState::Partial);
        QVERIFY(!ModelReadService::ExportSample(service.Current(),{},directory.filePath("partial.icd"),&error));
        QVERIFY(ModelReadService::ExportReport(service.Current(),directory.filePath("partial.json"),&error));
        for(int i=0;i<9;++i){QVERIFY(service.Start(profile,ModelReadScenario::Rejected));QTRY_VERIFY(service.Current()->state==ModelReadState::Failed);}
        QCOMPARE(service.History().size(),8);QVERIFY(result->complete);
    }
};
QTEST_GUILESS_MAIN(ModelReadServiceTest)
#include "ModelReadServiceTest.moc"
