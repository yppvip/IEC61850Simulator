#include "modelread/ModelReadConnectionService.hpp"
#include "iec61850_dynamic_model.h"
#include "iec61850_server.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTextStream>

using namespace iec61850sim;
using State = ModelReadConnectState;

namespace {
ModelReadEndpoint LocalPeer(quint16 port)
{
    for (const auto& adapter : ModelReadConnectionService::Interfaces()) {
        if (adapter.ipv4 == "127.0.0.1")
            return {adapter.index, adapter.ipv4, adapter.ipv4, port, 300};
    }
    return {};
}

struct SyntheticIed {
    IedModel* model = IedModel_create("P1LAB");
    IedServer server = nullptr;
    SyntheticIed()
    {
        LogicalNode_create("LLN0", LogicalDevice_create("LD0", model));
        server = IedServer_create(model);
        IedServer_setLocalIpAddress(server, "127.0.0.1");
    }
    ~SyntheticIed()
    {
        IedServer_stop(server);
        IedServer_destroy(server);
        IedModel_destroy(model);
    }
};

int AuthorizedLabCheck(const QStringList& args)
{
    QTextStream output(stdout);
    if (args.size() != 5) {
        output << "Usage: --authorized-lab-check SOURCE_IPV4 TARGET_IPV4 PORT\n";
        return 2;
    }
    ModelReadEndpoint endpoint;
    for (const auto& adapter : ModelReadConnectionService::Interfaces()) {
        if (adapter.ipv4 != args[2])
            continue;
        if (endpoint.interfaceIndex != 0) {
            output << "Source IPv4 is present on multiple interfaces.\n";
            return 2;
        }
        endpoint = {adapter.index, adapter.ipv4, args[3], args[4].toInt(), 2500};
    }
    ModelReadConnectionService service;
    QObject::connect(&service, &ModelReadConnectionService::Changed, &service, [&] {
        if (service.Active())
            return;
        const auto result = service.Current();
        output << "source=" << result.endpoint.source << " interface=" << result.endpoint.interfaceIndex
               << " target=" << result.endpoint.target << ':' << result.endpoint.port
               << " UTC=" << result.finishedUtc.toString(Qt::ISODateWithMs)
               << " tcp_ms=" << result.tcpMs << " mms_ms=" << result.mmsMs
               << " state=" << int(result.state) << " diagnostic=" << result.errorCode << '\n';
        output.flush();
        QCoreApplication::exit(result.state == State::ConnectedAndClosed ? 0 : 1);
    });
    if (!service.Start(endpoint)) {
        output << "Invalid source or exact endpoint. No network request started.\n";
        return 2;
    }
    return QCoreApplication::exec();
}
} // namespace

class ModelReadConnectionTest final : public QObject {
    Q_OBJECT
private slots:
    void InvalidTarget()
    {
        auto endpoint = LocalPeer(102);
        QVERIFY(ModelReadConnectionService::Valid(endpoint));
        ModelReadConnectionService service;
        for (const auto* target : {"localhost", "127.0.0.1/24", "127.1", "255.255.255.255", "239.0.0.1"}) {
            endpoint.target = target;
            QVERIFY(!service.Start(endpoint));
        }
        endpoint.target = "127.0.0.1";
        endpoint.interfaceIndex = 99999;
        QVERIFY(service.Start(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 2000);
        QCOMPARE(service.Current().state, State::InvalidRoute);
        QCOMPARE(service.Current().tcpMs, -1);
    }

    void TcpRefusal()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        auto endpoint = LocalPeer(reservation.serverPort());
        endpoint.timeoutMs = 2500; // Windows may report a loopback refusal after retrying the SYN.
        reservation.close();
        ModelReadConnectionService service;
        QVERIFY(service.Start(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 3500);
        QCOMPARE(service.Current().state, State::TcpRefused);
        QCOMPARE(service.Current().mmsMs, -1);
    }

    void SilentTcpPeer()
    {
        QTcpServer peer;
        QVERIFY(peer.listen(QHostAddress::LocalHost));
        ModelReadConnectionService service;
        QVERIFY(service.Start(LocalPeer(peer.serverPort())));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 2000);
        QCOMPARE(service.Current().state, State::MmsTimeout);
        QVERIFY(service.Current().tcpMs >= 0);
        QVERIFY(service.Current().mmsMs >= 300);
    }

    void ClosedTcpPeer()
    {
        QTcpServer peer;
        QVERIFY(peer.listen(QHostAddress::LocalHost));
        connect(&peer, &QTcpServer::newConnection, &peer, [&] {
            auto* socket = peer.nextPendingConnection();
            socket->abort();
            socket->deleteLater();
        });
        ModelReadConnectionService service;
        QVERIFY(service.Start(LocalPeer(peer.serverPort())));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 2000);
        QCOMPARE(service.Current().state, State::MmsFailed);
        QVERIFY(service.Current().tcpMs >= 0);
    }

    void CancelAndDestroy()
    {
        QTcpServer peer;
        QVERIFY(peer.listen(QHostAddress::LocalHost));
        auto endpoint = LocalPeer(peer.serverPort());
        endpoint.timeoutMs = 60000;
        auto service = std::make_unique<ModelReadConnectionService>();
        QVERIFY(service->Start(endpoint));
        QTRY_COMPARE_WITH_TIMEOUT(service->Current().state, State::TestingMms, 1500);
        QVERIFY(!service->Start(endpoint));
        service->Cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!service->Active(), 1500);
        QCOMPARE(service->Current().state, State::Canceled);
        QVERIFY(service->Start(endpoint));
        QTRY_COMPARE_WITH_TIMEOUT(service->Current().state, State::TestingMms, 1500);
        QElapsedTimer clock;
        clock.start();
        service.reset();
        QVERIFY(clock.elapsed() < 1500);
    }

    void AssociateAndClose()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        const auto endpoint = LocalPeer(reservation.serverPort());
        reservation.close();
        SyntheticIed peer;
        IedServer_start(peer.server, endpoint.port);
        QVERIFY(IedServer_isRunning(peer.server));
        ModelReadConnectionService service;
        QVERIFY(service.Start(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 2000);
        QCOMPARE(service.Current().state, State::ConnectedAndClosed);
        QVERIFY(service.Current().tcpMs >= 0);
        QVERIFY(service.Current().mmsMs >= 0);
        QVERIFY(service.Current().finishedUtc.isValid());
        QTRY_COMPARE_WITH_TIMEOUT(IedServer_getNumberOfOpenConnections(peer.server), 0, 1500);
    }
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.value(1) == "--authorized-lab-check")
        return AuthorizedLabCheck(args);
    ModelReadConnectionTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "ModelReadConnectionTest.moc"
