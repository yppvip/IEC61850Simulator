#include "IedSimMmsFixture.hpp"

#include <windows.h>
#include <QThreadPool>
#include <cstdio>

using namespace IedSimMmsFixture;

namespace {
void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAILED %s\n", message);
        std::exit(1);
    }
}

int Input()
{
    DWORD available = 0;
    const auto pipe = GetStdHandle(STD_INPUT_HANDLE);
    if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) return 'x';
    if (!available) return 0;
    unsigned char command;
    DWORD count = 0;
    return ReadFile(pipe, &command, 1, &count, nullptr) && count == 1 ? command : 'x';
}

ValueRecord ReadField(MmsService& service, const QString& key)
{
    const auto page = service.QueryValues({key});
    Check(page.rows.size() == 1 && page.error.isEmpty(), "field lookup");
    return page.rows.front().value;
}

void EditValue(MmsService& service, const QString& key, const std::optional<QString>& value, std::optional<bool> force = {})
{
    Edit edit;
    edit.key = key;
    edit.expectedRevision = ReadField(service, key).revision;
    edit.value = value;
    edit.forced = force;
    const auto result = service.Submit(service.Status().revision.run, {edit});
    Check(result.changes.size() == 1, "local commit");
}
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Check(argc == 2 || argc == 3, "port required");
    bool ok = false;
    const auto port = QString::fromLatin1(argv[1]).toUShort(&ok);
    Check(ok && port >= 1024 && MmsService::Available(), "invalid harness configuration");
    const QString profile = argc == 3 ? QString::fromLatin1(argv[2]) : QString();
    const auto fixture = profile.isEmpty() ? "/LoopbackModel.scd" :
        profile == "goose" ? "/GooseModel.scd" : "/ExtendedModel.scd";
    const auto compiled = CompileFile(Root + fixture);
    if (compiled.model) for (const auto& diag : compiled.model->diagnostics)
        if (diag.blocking) std::fprintf(stderr, "DIAG %s %d\n", qPrintable(diag.code), diag.node);
    Check(compiled.status == CompileResult::Status::Ready, "SCL compilation");
    // Finish the one-off SCL parser pool before measuring the server lifecycle.
    Check(QThreadPool::globalInstance()->waitForDone(5000), "SCL worker shutdown");
    auto scene = Scene(*compiled.model, port);
    scene.fields[Setpoint].allowWrite = true;
    for (const auto* name : {"counter", "enabled", "precise", "unsigned", "longVal", "small", "mode"})
        scene.fields[QStringLiteral("LAB_DOMAIN/GGIO1$SP$Set1$") + QString::fromLatin1(name)].allowWrite = true;
    scene.reports[Report] = true;
    if (!profile.isEmpty()) {
        scene.controls["LAB_DOMAIN/GGIO1$CF$Ctl1$ctlModel"] = StatusKey;
        scene.controls["LAB_DOMAIN/GGIO1$CF$Ctl2$ctlModel"] = "LAB_DOMAIN/GGIO1$ST$Ctl2$stVal";
        if (profile == "multi" || profile == "goose") {
            scene.maxClients = 2;
            scene.reports["LAB_DOMAIN/LLN0$ReportControl$Disabled$1"] = true;
            scene.reports["LAB_DOMAIN/LLN0$ReportControl$Updates$1"] = true;
        } else scene.reports["LAB_DOMAIN/LLN0$ReportControl$Buffered$1"] = true;
    }
    MmsService service;
    std::puts("READY");
    QTimer input;
    QTimer burst;
    burst.setTimerType(Qt::PreciseTimer);
    // Keep the 500 offline changes inside the 10 s resume window even on
    // Windows hosts with coarse timer scheduling.
    burst.setInterval(5);
    int pending = 0;
    QObject::connect(&burst, &QTimer::timeout, &app, [&] {
        EditValue(service, Setpoint, pending % 2 ? QStringLiteral("5.0") : QStringLiteral("6.0"));
        if (--pending == 0) { burst.stop(); std::puts("BURST"); }
    });
    input.setInterval(5);
    QObject::connect(&input, &QTimer::timeout, &app, [&] {
        switch (Input()) {
        case 's': {
            Check(service.Load(compiled.model, scene).isEmpty(), "load scene");
            const auto error = service.Start();
            const auto status = service.Status();
            if (!error.isEmpty()) std::printf("FAULT %s %s\n", qPrintable(error), qPrintable(status.errorKey));
            else {
                Check(status.listenerVerified, "verified listener");
                if (profile == "goose") {
                    for (int i = 0; i < 2; ++i) {
                        const auto key = status.goose[i].plan.key;
                        Check(service.CheckGoose(key, false, false).isEmpty(), "GOOSE preview check");
                        Check(service.StartGoose(key, service.Status().goose[i].generation).isEmpty(), "GOOSE preview start");
                    }
                }
                std::printf("START pid=%lu port=%u\n", (unsigned long)GetCurrentProcessId(), port);
            }
            break;
        }
        case 'q': {
            const auto observed = ReadField(service, Setpoint);
            Check(observed.source == ValueSource::Mms && std::get<float>(observed.value) == 2.5f, "same runtime remote readback");
            const auto timestampKey = QStringLiteral("LAB_DOMAIN/GGIO1$ST$Ind1$t");
            Edit quality, timestamp;
            quality.key = QualityKey;
            quality.value = QStringLiteral("2");
            quality.expectedRevision = ReadField(service, QualityKey).revision;
            timestamp.key = timestampKey;
            timestamp.value = QStringLiteral("2026-12-17T08:00:01Z");
            timestamp.expectedRevision = ReadField(service, timestampKey).revision;
            const auto committed = service.Submit(service.Status().revision.run, {quality, timestamp});
            Check(committed.changes.size() == 2, "quality and timestamp batch");
            Check(std::get<iec61850sim::iedsim::Quality>(ReadField(service, QualityKey).value).bits == 2, "runtime quality readback");
            std::puts("QUALITY runtime-set=2.5 remote-source=1");
            break;
        }
        case 'f':
            EditValue(service, Setpoint, {}, true);
            std::puts("FORCED");
            break;
        case 'u':
            EditValue(service, Setpoint, {}, false);
            std::puts("UNFORCED");
            break;
        case 'c': {
            const auto direct = ReadField(service, StatusKey);
            if (profile == "goose") {
                const auto status = service.Status();
                const auto& fast = status.goose[0];
                const auto& slow = status.goose[1];
                Check(direct.source == ValueSource::Control && fast.commit == slow.commit &&
                    fast.frame.stNum == 2 && slow.frame.stNum == 2 && fast.commit == 2, "control preview commit");
                bool found = false;
                for (const auto& event : status.audit)
                    if (event.action == "control-feedback" && event.revision.commit == fast.commit) found = true;
                Check(found, "matching control audit");
                service.StopGoose(fast.plan.key, fast.generation);
                Check(service.Status().goose[1].active && service.Status().listenerVerified, "independent stop");
                std::printf("GOOSE commit=%llu stNum=%u stopped=Fast active=Slow\n",
                    (unsigned long long)fast.commit, fast.frame.stNum);
            }
            const auto sbo = ReadField(service, "LAB_DOMAIN/GGIO1$ST$Ctl2$stVal");
            std::printf("CONTROL direct=%d sbo=%d directRev=%llu sboRev=%llu\n",
                int(std::get<bool>(direct.value)), int(std::get<bool>(sbo.value)),
                (unsigned long long)direct.revision, (unsigned long long)sbo.revision);
            break;
        }
        case 'b': {
            for (const auto& report : service.Status().reports)
                if (report.buffered) std::printf("BUFFER created=%llu overflow=%llu purge=%llu\n",
                    (unsigned long long)report.created,(unsigned long long)report.overflow,(unsigned long long)report.purged);
            break;
        }
        case 'v':
            EditValue(service, Setpoint, QStringLiteral("4.5"));
            std::puts("UPDATED");
            break;
        case 'n':
            pending = 500;
            burst.start();
            break;
        case 't': {
            const auto before = service.Status();
            QElapsedTimer elapsed;
            elapsed.start();
            service.Stop();
            const auto after = service.Status();
            DWORD immediateHandles = 0;
            Check(GetProcessHandleCount(GetCurrentProcess(), &immediateHandles), "handle count");
            const auto stopMs = elapsed.elapsed();
            Check(!after.gooseActive, "preview cleanup");
            Check(after.state == MmsServiceState::Stopped && after.releaseVerified, "stop verification");
            Check(!after.listenerVerified && after.connections == 0 && after.client.isEmpty(), "stop cleanup");
            const auto page = service.QueryValues({Setpoint});
            Check(page.stale && page.rows.size() == 1, "retained stopped state");
            quint64 gi = 0, created = 0;
            for (const auto& report : after.reports) {
                Check(!report.enabled && !report.reserved, "report cleanup");
                gi += report.gi;
                created += report.created;
            }
            // Let the process settle before collecting the resource baseline;
            // the release latency and immediate handle count remain separate evidence.
            QTimer::singleShot(150, &app, [=] {
                DWORD handles = 0;
                Check(GetProcessHandleCount(GetCurrentProcess(), &handles), "settled handle count");
                std::printf("STOP active=%d handles=%lu immediate=%lu ms=%lld accepted=%llu rejected=%llu rate=%llu reads=%llu gi=%llu created=%llu\n",
                    before.connections, (unsigned long)handles, (unsigned long)immediateHandles, (long long)stopMs,
                    (unsigned long long)after.acceptedWrites, (unsigned long long)after.rejectedCallbacks,
                    (unsigned long long)after.rateRejectedWrites, (unsigned long long)after.readCallbacks,
                    (unsigned long long)gi, (unsigned long long)created);
            });
            break;
        }
        case 'x':
            service.Stop();
            app.quit();
            break;
        }
    });
    input.start();
    return app.exec();
}
