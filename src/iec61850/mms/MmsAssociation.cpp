#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include "MmsAssociation.hpp"
#include "MmsModelReader.hpp"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QThread>

namespace iec61850sim {
namespace {

struct RouteCheck {
    bool valid = false;
    int error = 0;
};

struct TcpProbeSocket {
    SOCKET handle = INVALID_SOCKET;
    bool initialized = false;
    ~TcpProbeSocket()
    {
        if (handle != INVALID_SOCKET)
            closesocket(handle);
        if (initialized)
            WSACleanup();
    }
};

sockaddr_in Ipv4Endpoint(const QString& address, int port)
{
    sockaddr_in endpoint{};
    endpoint.sin_family = AF_INET;
    endpoint.sin_port = htons(u_short(port));
    endpoint.sin_addr.s_addr = htonl(QHostAddress(address).toIPv4Address());
    return endpoint;
}

RouteCheck CheckRoute(const ModelReadEndpoint& endpoint)
{
    const QHostAddress source(endpoint.source), target(endpoint.target);
    const auto networkInterface = QNetworkInterface::interfaceFromIndex(endpoint.interfaceIndex);
    if (!networkInterface.flags().testFlag(QNetworkInterface::IsUp))
        return {};
    bool foundSource = false;
    for (const auto& entry : networkInterface.addressEntries()) {
        if (entry.ip() == source && target != entry.broadcast())
            foundSource = true;
    }
    if (!foundSource)
        return {};

    SOCKADDR_INET destination{}, preferred{}, bestSource{};
    preferred.Ipv4 = Ipv4Endpoint(endpoint.source, 0);
    destination.Ipv4 = Ipv4Endpoint(endpoint.target, 0);
    MIB_IPFORWARD_ROW2 route{};
    const auto error = GetBestRoute2(nullptr, NET_IFINDEX(endpoint.interfaceIndex),
        &preferred, &destination, 0, &route, &bestSource);
    return {
        error == NO_ERROR && route.InterfaceIndex == NET_IFINDEX(endpoint.interfaceIndex)
            && bestSource.Ipv4.sin_addr.s_addr == preferred.Ipv4.sin_addr.s_addr
            && route.DestinationPrefix.PrefixLength > 0,
        int(error)
    };
}

ModelReadConnectState TestTcp(const ModelReadEndpoint& endpoint, const std::atomic_bool& canceled,
    qint64& elapsed, int& error)
{
    using State = ModelReadConnectState;
    TcpProbeSocket probe;
    WSADATA wsa{};
    error = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (error != 0)
        return State::TcpFailed;
    probe.initialized = true;
    auto& socket = probe.handle;
    socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    const auto source = Ipv4Endpoint(endpoint.source, 0);
    u_long nonblocking = 1;
    if (socket == INVALID_SOCKET
        || bind(socket, reinterpret_cast<const sockaddr*>(&source), sizeof(source)) == SOCKET_ERROR
        || ioctlsocket(socket, FIONBIO, &nonblocking) == SOCKET_ERROR) {
        error = WSAGetLastError();
        return State::TcpFailed;
    }

    QElapsedTimer clock;
    clock.start();
    if (canceled.load())
        return State::Canceled;
    const auto target = Ipv4Endpoint(endpoint.target, endpoint.port);
    if (::connect(socket, reinterpret_cast<const sockaddr*>(&target), sizeof(target)) == 0) {
        elapsed = clock.elapsed();
        return State::TestingMms;
    }
    error = WSAGetLastError();
    if (error == WSAEWOULDBLOCK) {
        error = 0;
        for (qint64 remaining = endpoint.timeoutMs; remaining > 0 && !canceled.load();
             remaining = endpoint.timeoutMs - clock.elapsed()) {
            fd_set writable, failed;
            FD_ZERO(&writable);
            FD_ZERO(&failed);
            FD_SET(socket, &writable);
            FD_SET(socket, &failed);
            timeval wait{0, long(qMin<qint64>(10, remaining) * 1000)};
            const auto ready = select(0, nullptr, &writable, &failed, &wait);
            if (ready == SOCKET_ERROR) {
                error = WSAGetLastError();
                break;
            }
            if (ready > 0) {
                int size = sizeof(error);
                if (getsockopt(socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size) == SOCKET_ERROR)
                    error = WSAGetLastError();
                if (error == 0) {
                    elapsed = clock.elapsed();
                    return State::TestingMms;
                }
                break;
            }
        }
    }
    if (canceled.load())
        return State::Canceled;
    if (error == 0 || error == WSAETIMEDOUT)
        return State::TcpTimeout;
    return error == WSAECONNREFUSED ? State::TcpRefused : State::TcpFailed;
}

ModelReadConnectState AssociateMms(MmsReadClient& client, const ModelReadEndpoint& endpoint,
    const std::atomic_bool& canceled, int& detail)
{
    using State = ModelReadConnectState;
    if (!client)
        return State::MmsFailed;

    IedConnection_setLocalAddress(client.get(), endpoint.source.toLatin1().constData(), 0);
    // libIEC61850 uses the coarse Windows tick count for both handshake timers.
    // Keep them behind our monotonic deadline so a silent peer is reported as a timeout.
    constexpr int HandshakeTimerMarginMs = 50;
    const auto libraryTimeout = endpoint.timeoutMs + HandshakeTimerMarginMs;
    IedConnection_setConnectTimeout(client.get(), libraryTimeout);
    IedConnection_setRequestTimeout(client.get(), libraryTimeout);
    IedClientError error = IED_ERROR_OK;
    QElapsedTimer clock;
    clock.start();
    IedConnection_connectAsync(client.get(), &error, endpoint.target.toLatin1().constData(), endpoint.port);
    if (error != IED_ERROR_OK) {
        detail = error;
        return State::MmsFailed;
    }
    while (!canceled.load() && clock.elapsed() < endpoint.timeoutMs) {
        IedConnection_tick(client.get());
        if (clock.elapsed() >= endpoint.timeoutMs)
            break;
        const auto state = IedConnection_getState(client.get());
        if (state == IED_STATE_CONNECTED) {
            IedConnection_setRequestTimeout(client.get(), endpoint.timeoutMs);
            return State::ConnectedAndClosed; // The caller closes the session before returning terminal evidence.
        }
        if (state == IED_STATE_CLOSED) {
            detail = state;
            return State::MmsFailed;
        }
        QThread::msleep(2);
    }
    return canceled.load() ? State::Canceled : State::MmsTimeout;
}

} // namespace

ModelReadConnectionEvidence RunMmsAssociation(ModelReadConnectionEvidence evidence,
    const std::atomic_bool& canceled, const OnlineReadLimits& limits,
    const std::function<void(const ModelReadConnectionEvidence&)>& progress, bool probeDirectory,
    MmsReadTask* task, int batchBudgetMs, bool* advance)
{
    using State = ModelReadConnectState;
    const auto& endpoint = evidence.endpoint;
    const auto finish = [&](State state) {
        evidence.state = state;
        evidence.finishedUtc = QDateTime::currentDateTimeUtc();
        return evidence;
    };
    if (canceled.load())
        return finish(State::Canceled);
    auto route = CheckRoute(endpoint);
    if (!route.valid) {
        evidence.errorCode = route.error;
        return finish(State::InvalidRoute);
    }

    evidence.state = TestTcp(endpoint, canceled, evidence.tcpMs, evidence.errorCode);
    if (evidence.state != State::TestingMms)
        return finish(evidence.state);
    if (canceled.load())
        return finish(State::Canceled);
    progress(evidence);
    route = CheckRoute(endpoint);
    if (!route.valid) {
        evidence.errorCode = route.error;
        return finish(State::InvalidRoute);
    }
    QElapsedTimer clock;
    clock.start();
    MmsReadClient client(IedConnection_createEx(nullptr, false), IedConnection_destroy);
    const auto state = AssociateMms(client, endpoint, canceled, evidence.errorCode);
    evidence.mmsMs = clock.elapsed();
    if (state == State::ConnectedAndClosed && evidence.readModel) {
        evidence.state = State::ReadingModel;
        const auto report = [&](const ModelReadProgress& snapshot) {
            evidence.progress = snapshot;
            progress(evidence);
        };
        evidence.model = task ? ReadMmsBatch(*task, std::move(client), canceled, endpoint.timeoutMs, batchBudgetMs, report, *advance)
            : std::make_shared<ModelReadOnlineResult>(ReadMmsModel(std::move(client), canceled, endpoint.timeoutMs, limits, report));
        return finish(canceled.load() ? State::Canceled : state);
    }
    if (state == State::ConnectedAndClosed && probeDirectory)
        evidence.directoryConfirmed = ConfirmIecDirectory(std::move(client), canceled, endpoint.timeoutMs);
    client.reset();
    return finish(canceled.load() ? State::Canceled : state);
}

ModelReadConnectionEvidence RunMmsTask(ModelReadConnectionEvidence evidence, MmsReadTask& task,
    const std::atomic_bool& canceled, const OnlineReadLimits& limits,
    const std::function<void(const ModelReadConnectionEvidence&)>& progress)
{
    constexpr int MaxBatchesPerRun = 12;
    constexpr int MaxBatchesPerTask = 64;
    constexpr int RunTimeoutMs = 180000;
    QElapsedTimer clock;
    clock.start();
    ReadStop stop = ReadStop::None;
    bool advance = false;
    for (int i = 0; i < MaxBatchesPerRun; ++i) {
        const auto remaining = RunTimeoutMs - clock.elapsed();
        if (canceled.load() || remaining <= 200 || evidence.progress.batches >= MaxBatchesPerTask) {
            stop = canceled.load() ? ReadStop::Canceled :
                evidence.progress.batches >= MaxBatchesPerTask ? ReadStop::Batches : ReadStop::Time;
            break;
        }
        auto initial = evidence;
        initial.endpoint.timeoutMs = qMin<int>(initial.endpoint.timeoutMs, int(remaining / 3));
        initial.state = ModelReadConnectState::TestingTcp;
        initial.finishedUtc = {};
        initial.tcpMs = initial.mmsMs = -1;
        initial.errorCode = 0;
        initial.model.reset();
        advance = false;
        auto next = RunMmsAssociation(initial, canceled, limits, [&](auto update) {
            update.endpoint = evidence.endpoint;
            progress(update);
        }, false, &task, qMin<int>(limits.totalTimeoutMs, int(remaining / 3)), &advance);
        next.endpoint = evidence.endpoint;
        if (!next.model) {
            next.model = evidence.model;
            if (next.model) {
                stop = next.state == ModelReadConnectState::Canceled ? ReadStop::Canceled :
                    next.state == ModelReadConnectState::MmsTimeout || next.state == ModelReadConnectState::TcpTimeout
                        ? ReadStop::Timeout : ReadStop::Disconnected;
            }
        }
        evidence = std::move(next);
        if (!advance)
            break;
        progress(evidence); // Publish the closed batch before opening the next association.
        QThread::msleep(25);
    }
    if (advance && stop == ReadStop::None)
        stop = ReadStop::Batches;
    if (stop != ReadStop::None && evidence.model) {
        auto partial = std::make_shared<ModelReadOnlineResult>(*evidence.model);
        partial->stop = stop;
        partial->resumable = evidence.progress.batches < MaxBatchesPerTask;
        const auto status = stop == ReadStop::Canceled ? OnlineStatus::Canceled :
            stop == ReadStop::Timeout ? OnlineStatus::Timeout :
            stop == ReadStop::Disconnected ? OnlineStatus::Disconnected : OnlineStatus::Limited;
        partial->status = partial->settings.status = status;
        evidence.model = std::move(partial);
    }
    if (canceled.load())
        evidence.state = ModelReadConnectState::Canceled;
    evidence.finishedUtc = QDateTime::currentDateTimeUtc();
    return evidence;
}

} // namespace iec61850sim
