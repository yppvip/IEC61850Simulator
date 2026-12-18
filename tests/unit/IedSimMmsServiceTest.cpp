#include "IedSimMmsFixture.hpp"

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

using namespace IedSimMmsFixture;

class IedSimMmsServiceTest : public QObject {
    Q_OBJECT
private slots:
    void Lifecycle();
    void Unsupported();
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

QTEST_GUILESS_MAIN(IedSimMmsServiceTest)
#include "IedSimMmsServiceTest.moc"
