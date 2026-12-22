#include "IedSimMmsFixture.hpp"

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

using namespace IedSimMmsFixture;

class IedSimMmsServiceTest : public QObject {
    Q_OBJECT
private slots:
    void Lifecycle();
    void Unsupported();
    void ExtendedScenario();
};

void IedSimMmsServiceTest::Lifecycle()
{
    const auto compiled = CompileFile(Root + "/LoopbackModel.scd");
    QCOMPARE(compiled.status, CompileResult::Status::Ready);
    QTcpServer occupant;
    QVERIFY(occupant.listen(QHostAddress::LocalHost, 0));
    const auto scene = Scene(*compiled.model, occupant.serverPort());
    MmsService service;
    QCOMPARE(service.Load(compiled.model, scene), QString());
    if (!MmsService::Available()) {
        QCOMPARE(service.Status().state, MmsServiceState::Unavailable);
        QCOMPARE(service.Start(), QString("mms-server-unavailable"));
        QCOMPARE(service.QueryValues({Setpoint}).rows.size(), 1);
        return;
    }
    QCOMPARE(service.Start(), QString("port-in-use"));
    QCOMPARE(service.Status().state, MmsServiceState::Faulted);
    QVERIFY(!service.Status().listenerVerified);
    QVERIFY(occupant.isListening());
    occupant.close();
    const auto error = service.Start();
    QVERIFY2(error.isEmpty(), qPrintable(error + '/' + service.Status().errorKey));
    const auto running = service.Status();
    QVERIFY(running.listenerVerified);
    QCOMPARE(running.address, QString("127.0.0.1"));
    QCOMPARE(running.reports.size(), 2);
    QVERIFY(!running.reports[0].permitted && !running.reports[1].permitted);
    MmsService another;
    QCOMPARE(another.Load(compiled.model, scene), QString());
    QCOMPARE(another.Start(), QString("server-instance-limit"));

    QTcpSocket silent;
    silent.connectToHost(QHostAddress::LocalHost, scene.loopbackPort);
    QVERIFY(silent.waitForConnected(1000));
    QTRY_COMPARE_WITH_TIMEOUT(service.Status().connections, 1, 1000);
    QElapsedTimer elapsed;
    elapsed.start();
    service.Stop();
    QVERIFY(elapsed.elapsed() <= 2000);
    QCOMPARE(service.Status().state, MmsServiceState::Stopped);
    QVERIFY(service.Status().releaseVerified);
    QCOMPARE(service.Status().connections, 0);
    QVERIFY(service.Status().client.isEmpty());
    QTRY_COMPARE_WITH_TIMEOUT(silent.state(), QAbstractSocket::UnconnectedState, 1200);
    QCOMPARE(service.Submit(running.revision.run, {}).error, QString("stale-run"));
    QCOMPARE(service.Start(), QString());
    service.Stop();
    QVERIFY(service.Status().releaseVerified);
}

void IedSimMmsServiceTest::Unsupported()
{
    if (!MmsService::Available()) QSKIP("server disabled");
    const auto model = CompileFile(Root + "/LabModel.scd", {"LAB_IED", "AP2", {}});
    QCOMPARE(model.status, CompileResult::Status::Ready);
    MmsService service;
    QCOMPARE(service.Load(model.model, Scene(*model.model, 18102)), QString());
    const auto error = service.Start();
    QVERIFY(!error.isEmpty());
    QVERIFY(!service.Status().errorKey.isEmpty());
    QCOMPARE(service.Status().state, MmsServiceState::Faulted);
    QVERIFY(!service.Status().listenerVerified);
}

void IedSimMmsServiceTest::ExtendedScenario()
{
    const auto compiled = CompileFile(Root + "/ExtendedModel.scd");
    QCOMPARE(compiled.status, CompileResult::Status::Ready);
    QTcpServer portProbe;
    QVERIFY(portProbe.listen(QHostAddress::LocalHost, 0));
    const auto port = portProbe.serverPort();
    portProbe.close();
    const QString control = "LAB_DOMAIN/GGIO1$CF$Ctl1$ctlModel";
    const QString buffered = "LAB_DOMAIN/LLN0$ReportControl$Buffered$1";
    auto scene = Scene(*compiled.model, port);
    scene.maxClients = 2;
    scene.controls[control] = StatusKey;
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("extended.iedsim.json");
    const auto saved = SaveScenario(path, scene, *compiled.model);
    QVERIFY2(saved.error.isEmpty(), qPrintable(saved.error));
    const auto reopened = ReadScenario(path);
    QVERIFY(reopened.scenario);
    QCOMPARE(reopened.scenario->maxClients, 2);
    QCOMPARE(reopened.scenario->controls, scene.controls);
    MmsService service;
    QCOMPARE(service.Load(compiled.model, *reopened.scenario), QString());
    QCOMPARE(service.Status().maxClients, 2);
    auto invalid = scene;
    invalid.controls[control] = Setpoint;
    QVERIFY(!service.Load(compiled.model, invalid).isEmpty());
    if (!MmsService::Available()) return;
    QCOMPARE(service.CheckStart().error, QString());
    QCOMPARE(service.Start(), QString());
    QTcpSocket first, second, third;
    first.connectToHost(QHostAddress::LocalHost, port);
    second.connectToHost(QHostAddress::LocalHost, port);
    QVERIFY(first.waitForConnected(1000) && second.waitForConnected(1000));
    QTRY_COMPARE_WITH_TIMEOUT(service.Status().connections, 2, 1000);
    third.connectToHost(QHostAddress::LocalHost, port);
    QVERIFY(third.waitForConnected(1000));
    QTRY_COMPARE_WITH_TIMEOUT(third.state(), QAbstractSocket::UnconnectedState, 1200);
    QCOMPARE(service.Status().connections, 2);
    service.Stop();
    QVERIFY(service.Status().releaseVerified);
    QTRY_COMPARE_WITH_TIMEOUT(first.state(), QAbstractSocket::UnconnectedState, 1200);
    QTRY_COMPARE_WITH_TIMEOUT(second.state(), QAbstractSocket::UnconnectedState, 1200);
    scene.reports[buffered] = true;
    QCOMPARE(service.Load(compiled.model, scene), QString());
    QVERIFY(!service.CheckStart().error.isEmpty());
    scene.maxClients = 1;
    QCOMPARE(service.Load(compiled.model, scene), QString());
    QCOMPARE(service.CheckStart().error, QString());
}

QTEST_GUILESS_MAIN(IedSimMmsServiceTest)
#include "IedSimMmsServiceTest.moc"
