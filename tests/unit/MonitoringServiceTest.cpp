#include "MonitoringService.hpp"
#include "MonitoringQuery.hpp"
#include "ConnectionProfileStore.hpp"
#include "ModelReadService.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSet>
#include <QtTest>
using namespace iec61850sim;
class MonitoringServiceTest final:public QObject {
    Q_OBJECT
private slots:
    void SharedConfigurationIndependentSessions(){
        ConnectionProfileStore profiles;MonitoringService monitor;ModelReadService reader;const auto p=profiles.Profiles().first();const auto id=monitor.Create("A",p);QVERIFY(!id.isNull());QVERIFY(monitor.Start(id));QVERIFY(reader.Start(p,ModelReadScenario::Success));QTRY_VERIFY(monitor.Find(id)->state==MonitoringState::Connected);QTRY_VERIFY(reader.Current()->state==ModelReadState::Reading);reader.Pause();const auto paused=reader.Current();
        QCOMPARE(monitor.Find(id)->profile.id,paused->profile.id);QVERIFY(monitor.Find(id)->id!=paused->id);QVERIFY(monitor.Disconnect(id));QCOMPARE(reader.Current(),paused);QVERIFY(monitor.Reconnect(id));QTRY_VERIFY(monitor.Find(id)->state==MonitoringState::Connected);reader.Cancel();QTRY_VERIFY(reader.Current()->state==ModelReadState::Canceled);QVERIFY(monitor.Find(id)->state==MonitoringState::Connected);
        auto newProfile=p;newProfile.name="another";const auto added=profiles.Add(newProfile);QVERIFY(!added.isNull()&&added!=p.id);QCOMPARE(monitor.Find(id)->profile.name,p.name);for(int i=3;i<16;++i)QVERIFY(!profiles.Add(newProfile).isNull());QVERIFY(profiles.Add(newProfile).isNull());
    }
    void FreezeCoalescingAndFreshness(){
        ConnectionProfileStore profiles;MonitoringService monitor;const auto id=monitor.Create("freeze",profiles.Profiles().first());monitor.Start(id);QTRY_VERIFY(monitor.Find(id)->tick>0);const auto before=monitor.Find(id);QVERIFY(monitor.SetFrozen(id,true));const auto frozen=monitor.DisplaySnapshot(id);QTest::qWait(1400);const auto live=monitor.Find(id);QVERIFY(live->tick>before->tick);QCOMPARE(monitor.DisplaySnapshot(id),frozen);QCOMPARE(live->frozenFrames.size(),4);QVERIFY(live->frozenDropped>0);QVERIFY(monitor.SetFrozen(id,false));QVERIFY(monitor.Find(id)->resumeMerged>0&&monitor.Find(id)->resumeDropped>0);QCOMPARE(monitor.Find(id)->resumeDelivered,quint64(MonitoringService::CatalogueSize));
        const auto value=MonitoringService::Signal(monitor.Find(id),0);monitor.Disconnect(id);QTest::qWait(300);const auto stale=MonitoringService::Signal(monitor.Find(id),0);QCOMPARE(stale.value,value.value);QCOMPARE(stale.quality,value.quality);QCOMPARE(stale.receivedUtc,value.receivedUtc);QCOMPARE(before->tick,frozen->tick);
    }
    void ReconnectionReportsAndStreams(){
        ConnectionProfileStore profiles;MonitoringService monitor;const auto id=monitor.Create("scenario",profiles.Profiles().first());monitor.SetScenario(id,true,false);monitor.Start(id);QTRY_VERIFY(monitor.Find(id)->state==MonitoringState::Faulted);monitor.Reconnect(id);QTRY_VERIFY(monitor.Find(id)->reason=="demo-reconnect-exhausted");QCOMPARE(monitor.Find(id)->reconnectAttempts,3);monitor.SetScenario(id,false,true);monitor.Reconnect(id);QTRY_VERIFY(monitor.Find(id)->state==MonitoringState::Connected);QCOMPARE(monitor.Find(id)->reconnectTotal,4);
        QVERIFY(monitor.Subscribe(id,0,true,true));QVERIFY(!monitor.Find(id)->reports[0].subscribed);QVERIFY(monitor.Subscribe(id,0,true));QTRY_VERIFY(monitor.Find(id)->reports[0].notifications>0);QVERIFY(monitor.Overflow(id));QCOMPARE(monitor.Find(id)->reportBuffer.size(),16);QVERIFY(monitor.Find(id)->reportDropped>0);QVERIFY(monitor.Subscribe(id,0,false));QVERIFY(!monitor.Subscribe(id,-1,true));
        QVERIFY(monitor.StreamOutage(id,0,true));const auto stream=monitor.Find(id)->streams[0];QTRY_VERIFY(monitor.Find(id)->streams[0].lost>stream.lost);QCOMPARE(monitor.Find(id)->streams[0].sequence,stream.sequence);QCOMPARE(monitor.Find(id)->streams[0].quality,stream.quality);monitor.StreamOutage(id,0,false);QTRY_VERIFY(monitor.Find(id)->streams[0].sequence>stream.sequence);
        QVERIFY(!monitor.RequestWrite(id,MonitoringService::SignalKey(1),"22"));
    }
    void WholeCatalogueAndCancellation(){
        ConnectionProfileStore profiles;MonitoringService monitor;const auto id=monitor.Create("directory",profiles.Profiles().first());auto cancel=std::make_shared<std::atomic_bool>(false);QSet<QString> keys;
        for(int page=0;page<41;++page){const auto result=MonitoringQuery::Build(monitor.Find(id),{},page,cancel);QCOMPARE(result.total,2048);QVERIFY(result.rows.size()<=50);for(const auto& row:result.rows){keys.insert(row.key);QCOMPARE(MonitoringService::RowForKey(row.key),row.row);QVERIFY(row.value.isEmpty());}}QCOMPARE(keys.size(),2048);
        QCOMPARE(MonitoringService::Signal(monitor.Find(id),0).reference,MonitoringService::Signal(monitor.Find(id),1024).reference);QVERIFY(MonitoringService::SignalKey(0)!=MonitoringService::SignalKey(1024));QCOMPARE(MonitoringQuery::Build(monitor.Find(id),"DEMO_IED_B",0,cancel).total,1024);cancel->store(true);const auto canceled=MonitoringQuery::Build(monitor.Find(id),{},0,cancel);QVERIFY(canceled.canceled&&canceled.rows.isEmpty());QCOMPARE(MonitoringService::RowForKey("DEMO_IED_C/AP1/Server/LD0/LLN0.DEMO0000.value[ST]"),-1);
    }
    void LatestQueryAndClose(){
        ConnectionProfileStore profiles;MonitoringService monitor;const auto a=monitor.Create("A",profiles.Profiles()[0]);const auto b=monitor.Create("B",profiles.Profiles()[0]);MonitoringQuery query;int delivered=0;MonitoringPage last;connect(&query,&MonitoringQuery::Ready,this,[&](const MonitoringPage& p){++delivered;last=p;});query.Submit(monitor.Find(a),{},0);query.Submit(monitor.Find(b),"DEMO_IED_B",1);QTRY_COMPARE(delivered,1);QCOMPARE(last.source->id,b);QCOMPARE(last.filter,QString("DEMO_IED_B"));query.Submit(monitor.Find(a),{},0);query.Cancel();QTest::qWait(100);QCOMPARE(delivered,1);
    }
    void DraftIdentityAndBudgets(){
        ConnectionProfileStore profiles;MonitoringService monitor;const auto id=monitor.Create("drafts",profiles.Profiles().first());const auto a=monitor.AddDraft(id,MonitoringService::SignalKey(0),2,"trend");const auto b=monitor.AddDraft(id,MonitoringService::SignalKey(1024),2,"trend");QVERIFY(!a.isNull()&&!b.isNull()&&a!=b);QVERIFY(monitor.Drafts()[0].ied!=monitor.Drafts()[1].ied);QCOMPARE(monitor.Drafts()[0].state,QString("PendingCanvas"));QVERIFY(monitor.AddDraft(id,MonitoringService::SignalKey(0),6,"trend").isNull());QVERIFY(monitor.AddDraft(id,"bad",0,"trend").isNull());for(int i=2;i<64;++i)QVERIFY(!monitor.AddDraft(id,MonitoringService::SignalKey(i),0,"table").isNull());QVERIFY(monitor.AddDraft(id,MonitoringService::SignalKey(0),0,"table").isNull());
        QVERIFY(monitor.Remove(id));QCOMPARE(monitor.Drafts()[0].state,QString("SourceUnavailable"));const auto report=QJsonDocument::fromJson(monitor.Export({})).object();QVERIFY(!report["networkUsed"].toBool());QVERIFY(!report["cardsCreated"].toBool());QCOMPARE(report["drafts"].toArray().size(),64);
        for(int i=0;i<8;++i)QVERIFY(!monitor.Create("bounded",profiles.Profiles().first()).isNull());QVERIFY(monitor.Create("overflow",profiles.Profiles().first()).isNull());
    }
    void EventBoundAndExport(){ConnectionProfileStore profiles;MonitoringService monitor;const auto id=monitor.Create("events",profiles.Profiles().first());for(int i=0;i<5010;++i)monitor.RequestWrite(id,"read-only","x");QVERIFY(monitor.DroppedEvents()>0);QCOMPARE(monitor.Events(id,{},0).size(),100);const auto report=QJsonDocument::fromJson(monitor.Export(id)).object();QCOMPARE(report["source"].toString(),QString("DEMO_MONITOR"));QCOMPARE(report["events"].toArray().size(),5000);QVERIFY(!report["networkUsed"].toBool());}
};
QTEST_GUILESS_MAIN(MonitoringServiceTest)
#include "MonitoringServiceTest.moc"
