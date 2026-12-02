#include "SimulationService.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>
using namespace iec61850sim;
namespace {
SimulationField Field(SimulationService& service,const QUuid& id,const QString& key){for(const auto& field:service.Find(id)->seed.fields)if(field.key==key)return field;return {};}
SimulationCommit Command(SimulationService& service,const QUuid& id,const QString& key,const QString& draft){return {key,draft,Field(service,id,key).revision};}
}
class SimulationServiceTest final:public QObject {
    Q_OBJECT
private slots:
    void Types_data() {
        QTest::addColumn<QString>("type");QTest::addColumn<QString>("input");QTest::addColumn<bool>("valid");
        const auto row=[](const char* name,const char* type,const char* input,bool valid){QTest::newRow(name)<<QString(type)<<QString(input)<<valid;};
        row("bool","BOOLEAN","true",true);row("bool-not-number","BOOLEAN","1",false);row("enum","ENUM","1",true);row("enum-no-guess","ENUM","on",false);
        row("int32-max","INT32","2147483647",true);row("int32-min","INT32","-2147483648",true);row("int32-over","INT32","2147483648",false);row("int32-under","INT32","-2147483649",false);
        row("int64-max","INT64","9223372036854775807",true);row("int64-over","INT64","9223372036854775808",false);row("int64-min","INT64","-9223372036854775808",true);
        row("uint64-max","UINT64","18446744073709551615",true);row("uint64-over","UINT64","18446744073709551616",false);row("uint-negative","UINT32","-1",false);
        row("float32","FLOAT32","142.5000000001",true);row("nan","FLOAT32","nan",false);row("infinity","FLOAT64","inf",false);row("overflow","FLOAT32","1e39",false);row("underflow","FLOAT32","1e-50",false);row("double-underflow","FLOAT64","1e-9999",false);
        row("intermediate","INT32","-",false);row("unknown","UNKNOWN","0",false);
        row("quality","QUALITY_DTO","{\"validity\":\"invalid\",\"test\":true,\"operatorBlocked\":false,\"oscillatory\":false}",true);
        row("quality-wrong-bool","QUALITY_DTO","{\"validity\":\"good\",\"test\":1,\"operatorBlocked\":false,\"oscillatory\":false}",false);
        row("timestamp","TIMESTAMP_DTO","2026-12-02T12:00:00.123+08:00",true);row("time-no-zone","TIMESTAMP_DTO","2026-12-02T12:00:00",false);row("time-invalid","TIMESTAMP_DTO","2026-02-30T00:00:00Z",false);
    }
    void Types(){QFETCH(QString,type);QFETCH(QString,input);QFETCH(bool,valid);TypedValueSpec spec;spec.bType=type;spec.writable=true;spec.enumValues={"0","1","2"};QCOMPARE(ValidateTypedValue(spec,input).valid,valid);}
    void ConfirmationAndRevision() {
        SimulationService service;const auto id=service.Create("Demo",SimulationService::DemoSeed());QVERIFY(!id.isNull());const auto original=service.Find(id);
        auto c=Command(service,id,"DEMO_VALUE","142.5000000001");const auto v=ValidateTypedValue(Field(service,id,c.key).spec,c.draft);QVERIFY(v.precisionChanged&&v.softExceeded);QCOMPARE(v.normalized,QString("142.5"));
        QVERIFY(!service.Commit(id,c).applied);c.confirmSoft=true;QVERIFY(!service.Commit(id,c).applied);c.confirmPrecision=true;QVERIFY(service.Commit(id,c).applied);
        QCOMPARE(Field(service,id,c.key).value,QString("142.5"));QVERIFY(!service.Commit(id,c).applied);QCOMPARE(original->seed.fields[3].value,QString("100"));
        auto forced=Command(service,id,"DEMO_BOOL","false");QVERIFY(!service.Commit(id,forced).applied);forced.overrideForced=true;QVERIFY(service.Commit(id,forced).applied);QVERIFY(Field(service,id,"DEMO_BOOL").forced);
        auto quality=Command(service,id,"DEMO_QUALITY","{\"validity\":\"invalid\",\"test\":true,\"operatorBlocked\":false,\"oscillatory\":false}");QVERIFY(service.Commit(id,quality).applied);
        QCOMPARE(Field(service,id,"DEMO_VALUE").quality,QString("good"));QVERIFY(Field(service,id,"DEMO_QUALITY").value.contains("invalid"));
    }
    void LifecycleAndClient() {
        SimulationService service;const auto id=service.Create("Demo",SimulationService::DemoSeed());QVERIFY(service.SetFaultScenario(id,true));QVERIFY(service.Start(id));
        QTRY_VERIFY(service.Find(id)->state==SimulationState::Faulted);QVERIFY(service.SetFaultScenario(id,false));QVERIFY(service.Start(id));QTRY_VERIFY(service.Find(id)->state==SimulationState::Running);
        auto client=Command(service,id,"DEMO_COUNTER","12");QVERIFY(!service.Commit(id,client,true).applied);QVERIFY(service.SetClientWrites(id,true));QVERIFY(service.Commit(id,client,true).applied);
        const auto copy=service.Duplicate(id);QVERIFY(copy!=id&&!copy.isNull());QVERIFY(service.Find(copy)->state==SimulationState::Stopped);QVERIFY(!service.Find(copy)->acceptClientWrites);
        QVERIFY(service.Commit(copy,Command(service,copy,"DEMO_COUNTER","20")).applied);QCOMPARE(Field(service,id,"DEMO_COUNTER").value,QString("12"));
        QVERIFY(service.SetBindings(id,2));QVERIFY(!service.Stop(id));QVERIFY(!service.Stop(id,1));QVERIFY(service.Stop(id,2));QTRY_VERIFY(service.Find(id)->state==SimulationState::Stopped);
        QCOMPARE(Field(service,id,"DEMO_COUNTER").value,QString("12"));QCOMPARE(Field(service,id,"DEMO_COUNTER").quality,QString("good"));
        QVERIFY(service.Restart(id,2));QTRY_VERIFY(service.Find(id)->state==SimulationState::Running);QCOMPARE(service.Find(id)->id,id);
        QVERIFY(service.Stop(id,2));QTRY_VERIFY(service.Find(id)->state==SimulationState::Stopped);QVERIFY(!service.Remove(id));QVERIFY(service.Remove(id,2));QVERIFY(!service.Find(id));
    }
    void BatchAndReplay() {
        SimulationService service;const auto id=service.Create("Demo",SimulationService::DemoSeed());
        const auto results=service.CommitBatch(id,{Command(service,id,"DEMO_COUNTER","10"),Command(service,id,"DEMO_VALUE","nan"),Command(service,id,"DEMO_UNKNOWN","0")});
        QCOMPARE(results.size(),3);QVERIFY(results[0].applied&&!results[1].applied&&!results[2].applied);
        QString error;QVERIFY(service.LoadReplay(id,"{\"schemaVersion\":1,\"source\":\"DEMO\",\"points\":[{\"offsetMs\":0,\"key\":\"DEMO_BOOL\",\"value\":\"false\"},{\"offsetMs\":250,\"key\":\"DEMO_COUNTER\",\"value\":\"30\"}]}",&error));
        QVERIFY(service.SetSource(id,SimulationValueSource::Replay));QVERIFY(service.Start(id));QTRY_COMPARE(Field(service,id,"DEMO_COUNTER").value,QString("30"));QCOMPARE(Field(service,id,"DEMO_BOOL").value,QString("true"));
        QVERIFY(service.SetSource(id,SimulationValueSource::Scan));QTRY_VERIFY(Field(service,id,"DEMO_COUNTER").value!="30");QCOMPARE(Field(service,id,"DEMO_BOOL").value,QString("true"));
        QVERIFY(service.SetForce(id,"DEMO_COUNTER",true));const auto locked=Field(service,id,"DEMO_COUNTER");QTest::qWait(550);QCOMPARE(Field(service,id,"DEMO_COUNTER").value,locked.value);
        QVERIFY(!service.LoadReplay(id,"{\"schemaVersion\":1,\"source\":\"DEMO\",\"points\":[{\"offsetMs\":0,\"key\":\"DEMO_VALUE\",\"value\":\"142.5000000001\"}]}",&error));
        QVERIFY(!service.LoadReplay(id,QByteArray(65537,'x'),&error));QVERIFY(service.Stop(id));
    }
    void StreamsLimitsAndLogs() {
        SimulationService service;const auto id=service.Create("Demo",SimulationService::DemoSeed());SimulationStreamConfig config;QString error;
        config.mac="00-00-00-00-00-01";QVERIFY(!service.ConfigureStream(id,false,config,&error));config.mac="01-0C-CD-01-00-01";config.appId=65536;QVERIFY(!service.ConfigureStream(id,false,config,&error));config.appId=1000;config.enabled=true;
        QVERIFY(service.ConfigureStream(id,false,config,&error));QVERIFY(service.ConfigureStream(id,true,config,&error));QVERIFY(service.Start(id));QTRY_VERIFY(service.Find(id)->gooseCount>0&&service.Find(id)->svCount>0);
        QVERIFY(service.Stop(id));QTRY_VERIFY(service.Find(id)->state==SimulationState::Stopped);const auto count=service.Find(id)->gooseCount;QTest::qWait(300);QCOMPARE(service.Find(id)->gooseCount,count);
        for(int i=0;i<7;++i)QVERIFY(!service.Duplicate(id).isNull());QVERIFY(service.Duplicate(id).isNull());QVERIFY(service.Create("overflow",SimulationService::DemoSeed()).isNull());
        for(int i=0;i<5010;++i)service.Commit(id,{"DEMO_COUNTER","invalid",0});QVERIFY(service.DroppedEvents()>0);QCOMPARE(service.Events(id,{},0).size(),100);
        const auto report=QJsonDocument::fromJson(service.ExportEvents(id,"rejected")).object();QCOMPARE(report["source"].toString(),QString("DEMO"));QVERIFY(!report["networkUsed"].toBool());
    }
};
QTEST_GUILESS_MAIN(SimulationServiceTest)
#include "SimulationServiceTest.moc"
