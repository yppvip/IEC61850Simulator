#include "../../unit/IedSimMmsFixture.hpp"

#include <QTimer>
#include <cstdio>
#include <windows.h>
#include <psapi.h>

using namespace IedSimMmsFixture;

namespace {
void Require(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "FAILED %s\n", message);
        std::exit(1);
    }
}

void Measure(MmsService& service, qint64 elapsed)
{
    const auto status = service.Status();
    DWORD handles = 0;
    PROCESS_MEMORY_COUNTERS_EX memory{};
    Require(GetProcessHandleCount(GetCurrentProcess(), &handles), "handles");
    Require(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)), "memory");
    std::printf("SAMPLE ms=%lld handles=%lu working=%llu private=%llu clients=%d reads=%llu commits=%llu dropped=%llu goose=%llu sv=%llu\n",
        (long long)elapsed, (unsigned long)handles, (unsigned long long)memory.WorkingSetSize,
        (unsigned long long)memory.PrivateUsage, status.connections, (unsigned long long)status.readCallbacks,
        (unsigned long long)status.revision.commit, (unsigned long long)status.droppedAudit,
        status.goose.isEmpty() ? 0ull : (unsigned long long)status.goose.front().frames,
        status.sv.isEmpty() ? 0ull : (unsigned long long)status.sv.front().frames);
}
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Require(argc == 5, "fixture port clients seconds");
    const auto model = CompileFile(QString::fromLocal8Bit(argv[1]));
    Require(model.status == CompileResult::Status::Ready, "compile");
    std::printf("MODEL fields=%d\n", int(model.model->fields.size()));
    Require(model.model->fields.size() == 10000, "10k leaves");
    const auto port = QString::fromLatin1(argv[2]).toUShort();
    const auto clients = QString::fromLatin1(argv[3]).toInt();
    const auto duration = QString::fromLatin1(argv[4]).toInt();
    Require(port >= 1024 && clients >= 1 && clients <= 2 && duration >= 1 && duration <= 28800, "runtime bounds");
    auto scene = Scene(*model.model, port);
    scene.maxClients = clients;
    scene.reports[Report] = true;
    scene.fields[Setpoint].allowWrite = true;
    const bool mixed = clients == 2;
    if (mixed) {
        scene.reports["LAB_DOMAIN/LLN0$ReportControl$Disabled$1"] = true;
        scene.controls["LAB_DOMAIN/GGIO1$CF$Ctl1$ctlModel"] = StatusKey;
        for (const auto& block : model.model->blocks) {
            if (block.kind != ControlBlock::Kind::SampledValues) continue;
            auto& settings = scene.sv[block.key];
            for (int i = 1; i <= 3; ++i)
                settings["LAB_DOMAIN/TCTR" + QString::number(i) + "$MX$Amp$instMag$i"] =
                    {SvWaveform::Mode::Rms, "A", .001, 100, i == 1 ? 0. : i == 2 ? -120. : 120., 0};
            settings["LAB_DOMAIN/TVTR1$MX$Vol$instMag$i"] = {SvWaveform::Mode::Fixed, "V", .01, -123.45, 0, 1};
        }
    }
    MmsService service;
    Require(service.Load(model.model, scene).isEmpty(), "load");
    const auto preflight = service.CheckStart();
    if (!preflight.error.isEmpty()) std::fprintf(stderr, "PREFLIGHT %s %s\n", qPrintable(preflight.error), qPrintable(preflight.key));
    Require(preflight.error.isEmpty() && service.Start().isEmpty(), "start");
    auto status = service.Status();
    Require(status.listenerVerified, "listener");
    if (mixed) {
        for (const auto& state : status.goose) {
            if (!state.plan.error.isEmpty()) continue;
            const auto key = state.plan.key;
            Require(service.CheckGoose(key, false, false).isEmpty(), "GOOSE check");
            for (const auto& now : service.Status().goose)
                if (now.plan.key == key) Require(service.StartGoose(key, now.generation).isEmpty(), "GOOSE start");
        }
        for (int i = 0; i < status.sv.size(); ++i) {
            const auto key = status.sv[i].plan.key;
            Require(service.CheckSv(key).isEmpty(), "SV check");
            Require(service.StartSv(key, service.Status().sv[i].generation).isEmpty(), "SV start");
        }
    }
    std::printf("READY port=%u clients=%d fields=%d\n", port, clients, int(model.model->fields.size()));
    QElapsedTimer elapsed;
    elapsed.start();
    QTimer timer;
    timer.setTimerType(Qt::PreciseTimer);
    timer.setInterval(100);
    qint64 nextSample = 0;
    QObject::connect(&timer, &QTimer::timeout, &app, [&] {
        const auto ms = elapsed.elapsed();
        const auto state = service.Status();
        Require(state.state == MmsServiceState::Running, "unexpected MMS stop");
        if (mixed) {
            for (const auto& sv : state.sv)
                Require(service.AdvanceSv(sv.plan.key, sv.generation, 80).isEmpty(), "SV step");
            Require(state.goose[0].active && state.goose[1].active, "GOOSE active");
        }
        if (ms >= nextSample) {
            Measure(service, ms);
            nextSample = ms + 10000;
        }
        DWORD available = 0;
        if (ms >= qint64(duration + 120) * 1000 || !PeekNamedPipe(GetStdHandle(STD_INPUT_HANDLE), nullptr, 0, nullptr, &available, nullptr) || available) {
            timer.stop();
            Measure(service, ms);
            QElapsedTimer stop;
            stop.start();
            service.Stop();
            const auto end = service.Status();
            Require(end.releaseVerified && !end.svActive && !end.gooseActive && !end.connections, "release");
            std::printf("STOP ms=%lld\n", (long long)stop.elapsed());
            app.quit();
        }
    });
    timer.start();
    return app.exec();
}
