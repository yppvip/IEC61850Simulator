#include "IedSimMmsFixture.hpp"

#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

using namespace IedSimMmsFixture;
namespace {
const QString First = "LAB_DOMAIN/LLN0$SampledValueControl$Primary";
const QString Second = "LAB_DOMAIN/LLN0$SampledValueControl$Second";
const QString A = "LAB_DOMAIN/TCTR1$MX$Amp$instMag$i";
const QString B = "LAB_DOMAIN/TCTR2$MX$Amp$instMag$i";
const QString C = "LAB_DOMAIN/TCTR3$MX$Amp$instMag$i";
const QString V = "LAB_DOMAIN/TVTR1$MX$Vol$instMag$i";

Scenario Config(const Model& model)
{
    auto scene = Scene(model, 18102);
    using Mode = SvWaveform::Mode;
    const SvSettings settings{
        {A, {Mode::Rms, "A", .001, 100, 0, 0}},
        {B, {Mode::Rms, "A", .001, 100, -120, 0x800}},
        {C, {Mode::Rms, "A", .001, 100, 120, 0x1000}},
        {V, {Mode::Fixed, "V", .01, -123.45, 0, 1}}};
    scene.sv[First] = settings;
    scene.sv[Second] = settings;
    return scene;
}
}

class IedSimSvTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void Configuration();
    void FrameSequence();
    void DeadlineAndGeneration();
    void Lifecycle();
    void VirtualLoad();
private:
    std::shared_ptr<const Model> model;
};

void IedSimSvTest::initTestCase()
{
    const auto result = CompileFile(Root + "/SvModel.scd");
    QCOMPARE(result.status, CompileResult::Status::Ready);
    model = result.model;
}

void IedSimSvTest::Configuration()
{
    SvScheduler scheduler([](const QByteArray&) { return true; });
    scheduler.Load(*model, Scene(*model, 18102));
    QCOMPARE(scheduler.states().size(), 2);
    const auto& plan = scheduler.states()[0].plan;
    QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
    QCOMPARE(plan.channels.size(), 4);
    QCOMPARE(plan.channels[0].key, A);
    QCOMPARE(plan.channels[1].key, B);
    QCOMPARE(plan.channels[2].key, C);
    QCOMPARE(plan.channels[3].key, V);
    QCOMPARE(scheduler.Check(First), QString("sv-channel-unconfigured"));
    auto scene = Config(*model);
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto path = temp.filePath("samples.iedsim.json");
    const auto saved = SaveScenario(path, scene, *model);
    QVERIFY2(saved.error.isEmpty(), qPrintable(saved.error));
    const auto read = ReadScenario(path);
    QVERIFY(read.scenario);
    QCOMPARE(read.scenario->sv[First][B].phaseDegrees, -120.0);
    QCOMPARE(read.scenario->sv[Second][V].unitsPerCode, .01);
    QCOMPARE(read.scenario->sv[First][B].quality, 0x800);
    scheduler.Load(*model, *read.scenario);
    QVERIFY(!scheduler.active());
    QCOMPARE(scheduler.Check(First), QString());
    scene.sv[First][A].unitsPerCode = 0;
    QVERIFY(!PrepareScenario(scene, *model).error.isEmpty());
    scene = Config(*model);
    scene.sv[First][A].amplitude = std::numeric_limits<double>::infinity();
    QVERIFY(!PrepareScenario(scene, *model).error.isEmpty());
    scene = Config(*model);
    scene.sv[First][B].quality = 2;
    QVERIFY(!PrepareScenario(scene, *model).error.isEmpty());
    scene = Config(*model);
    scene.sv[First][StatusKey] = scene.sv[First][A];
    QCOMPARE(PrepareScenario(scene, *model).error, QString("scene-sv-channel-unbound"));
    QFile source(Root + "/SvModel.scd");
    QVERIFY(source.open(QIODevice::ReadOnly));
    const auto xml = source.readAll();
    for (const auto& substitution : QList<QPair<QByteArray, QByteArray>>{
            {"smpRate=\"80\"", "smpRate=\"96\""}, {"nofASDU=\"1\"", "nofASDU=\"2\""},
            {"4001", "3001"}, {"02A", "FFF"}, {"LAB_SV_2", "LAB_SV_1"},
            {"sampleRate=\"false\"", "sampleRate=\"true\""}, {"daName=\"q\"", "daName=\"instMag.i\""}}) {
        auto bad = xml;
        QFile input(temp.filePath("invalid.scd"));
        QVERIFY(input.open(QIODevice::WriteOnly));
        bad.replace(substitution.first, substitution.second);
        QCOMPARE(input.write(bad), bad.size());
        input.close();
        const auto compiled = CompileFile(input.fileName());
        QCOMPARE(compiled.status, CompileResult::Status::Ready);
        scheduler.Load(*compiled.model, Config(*compiled.model));
        QVERIFY(!scheduler.Check(First).isEmpty());
    }
}

void IedSimSvTest::FrameSequence()
{
    QFile capture(qEnvironmentVariable("IED_SIM_SV_CAPTURE"));
    if (!capture.fileName().isEmpty()) QVERIFY(capture.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    SvScheduler scheduler([&](const QByteArray& bytes) {
        return !capture.isOpen() || capture.write(bytes) == bytes.size();
    });
    scheduler.Load(*model, Config(*model));
    const auto& state = scheduler.states()[0];
    QCOMPARE(scheduler.Check(First), QString());
    QCOMPARE(scheduler.Start(First, state.generation), QString());
    QCOMPARE(state.codes[0].value, 0);
    QCOMPARE(state.codes[1].value, -122474);
    QCOMPARE(state.codes[2].value, 122474);
    QCOMPARE(state.codes[3].value, -12345);
    QCOMPARE(state.codes[1].quality, 0x800u);
    const auto initial = state.latest;
    qInfo().noquote() << "SV_INITIAL" << initial.toHex();
    QCOMPARE(scheduler.Advance(First, state.generation, 20), QString());
    QCOMPARE(state.codes[0].value, 141421);
    QCOMPARE(scheduler.Advance(First, state.generation, 3980), QString());
    QCOMPARE(state.frames, 4001u);
    QCOMPARE(state.sampleIndex, 4000u);
    QCOMPARE(state.latest, initial);
    QCOMPARE(state.late, 0u);
    QCOMPARE(state.missed, 0u);
    capture.close();
    QCOMPARE(scheduler.Check(Second), QString());
    const auto& other = scheduler.states()[1];
    QCOMPARE(scheduler.Start(Second, other.generation), QString());
    qInfo().noquote() << "SV_UNTAGGED" << other.latest.toHex();
    QCOMPARE(other.latest.size(), initial.size() - 4);
    auto layout = state.plan.layout;
    layout.channels = 16;
    layout.svId = QByteArray(64, 'A');
    SvFrame frame;
    QVERIFY(frame.Prepare(layout));
    QVERIFY(frame.Encode(3999, QVector<SvCode>(16)));
    QVERIFY(!frame.Encode(4000, QVector<SvCode>(16)));
    QVERIFY(!frame.Encode(0, QVector<SvCode>(15)));
    QVERIFY(frame.bytes().contains(QByteArray::fromHex("878180")));
}

void IedSimSvTest::DeadlineAndGeneration()
{
    bool accepting = true;
    SvScheduler scheduler([&](const QByteArray&) { return accepting; });
    auto scene = Config(*model);
    scheduler.Load(*model, scene);
    const auto& state = scheduler.states()[0];
    QCOMPARE(scheduler.Check(First), QString());
    const auto token = state.generation;
    QCOMPARE(scheduler.Start(First, token), QString());
    QCOMPARE(scheduler.Tick(First, token, 249999), QString());
    QCOMPARE(state.frames, 1u);
    QCOMPARE(scheduler.Tick(First, token, 250100), QString());
    QCOMPARE(scheduler.Tick(First, token, 250100), QString());
    QCOMPARE(state.frames, 2u);
    QCOMPARE(state.maxLateNs, 100);
    auto next = scene.sv[First];
    next[A].mode = SvWaveform::Mode::Peak;
    next[A].amplitude = 200;
    next[A].phaseDegrees = 90;
    next[V].amplitude = 1e10;
    QCOMPARE(scheduler.Queue(First, token, next), QString());
    auto wrong = next;
    wrong[A].unitsPerCode = .1;
    QCOMPARE(scheduler.Queue(First, token, wrong), QString("sv-restart-required"));
    QCOMPARE(state.waveformRevision, 1u);
    QCOMPARE(scheduler.Tick(First, token, 1250100), QString());
    QCOMPARE(state.waveformRevision, 2u);
    QCOMPARE(state.frames, 3u);
    QCOMPARE(state.missed, 3u);
    QCOMPARE(state.sampleIndex, 5u);
    QCOMPARE(state.codes[0].value, 184776);
    QCOMPARE(state.codes[3].value, INT32_MAX);
    QCOMPARE(state.codes[3].quality, 5u);
    QCOMPARE(state.saturated, 1u);
    qInfo().noquote() << "SV_GAP" << state.latest.toHex();
    QCOMPARE(scheduler.Tick(First, token, 2000000), QString());
    QCOMPARE(scheduler.Tick(First, token, 3000000), QString("sv-overload"));
    QVERIFY(!state.active);
    QCOMPARE(state.frames, 4u);
    QCOMPARE(state.missed, 8u);
    QCOMPARE(scheduler.Check(First), QString());
    QCOMPARE(scheduler.Start(First, token), QString("sv-stale-check"));
    QCOMPARE(scheduler.Start(First, state.generation), QString());
    scheduler.Stop(First, token);
    QVERIFY(state.active);
    QCOMPARE(scheduler.Tick(First, token, 1000000), QString("sv-stale-run"));
    QCOMPARE(scheduler.Tick(First, state.generation, 250000), QString());
    QCOMPARE(scheduler.Tick(First, state.generation, 0), QString("sv-clock-regression"));
    QCOMPARE(scheduler.Check(First), QString());
    QCOMPARE(scheduler.Start(First, state.generation), QString());
    const auto previous = state.latest;
    const auto previousCode = state.codes[0].value;
    accepting = false;
    QCOMPARE(scheduler.Tick(First, state.generation, 250000), QString("sv-memory-failure"));
    QCOMPARE(state.latest, previous);
    QCOMPARE(state.codes[0].value, previousCode);
    QCOMPARE(state.frames, 1u);
    QVERIFY(!scheduler.active());
}

void IedSimSvTest::Lifecycle()
{
    MmsService service;
    const auto scene = Config(*model);
    QCOMPARE(service.Load(model, scene), QString());
    for (int i = 0; i < 100; ++i) {
        QCOMPARE(service.CheckSv(First), QString());
        const auto token = service.Status().sv[0].generation;
        QCOMPARE(service.StartSv(First, token), QString());
        QVERIFY(service.Status().svActive);
        QVERIFY(!service.Status().listenerVerified);
        QCOMPARE(service.Load(model, scene), QString("stop-before-loading"));
        QCOMPARE(service.AdvanceSv(First, token, 80), QString());
        QCOMPARE(service.Status().sv[0].frames, 81u);
        if (i % 2) service.StopSv(First, token); else service.Stop();
        QVERIFY(!service.Status().svActive);
        QCOMPARE(service.AdvanceSv(First, token, 1), QString("sv-stale-run"));
    }
    qInfo() << "SV_CYCLES" << 100 << "stop/restart checks";
    QCOMPARE(service.CheckSv(First), QString());
    QCOMPARE(service.StartSv(First, service.Status().sv[0].generation), QString());
    QCOMPARE(service.CheckSv(Second), QString());
    QCOMPARE(service.StartSv(Second, service.Status().sv[1].generation), QString());
    service.StopSv(First, service.Status().sv[0].generation);
    QVERIFY(service.Status().sv[1].active);
    Scl::TaskControl cancel;
    cancel.cancelled.store(true);
    QCOMPARE(service.AdvanceSv(Second, service.Status().sv[1].generation, 80, &cancel), QString("cancelled"));
    QCOMPARE(service.Status().sv[1].frames, 1u);
    service.Stop();
    QVERIFY(!service.Status().svActive);
}

void IedSimSvTest::VirtualLoad()
{
    for (int count : {1, 2}) {
        quint64 received = 0;
        SvScheduler scheduler([&](const QByteArray&) { ++received; return true; });
        scheduler.Load(*model, Config(*model));
        const auto& states = scheduler.states();
        for (int i = 0; i < count; ++i) {
            QCOMPARE(scheduler.Check(states[i].plan.key), QString());
            QCOMPARE(scheduler.Start(states[i].plan.key, states[i].generation), QString());
        }
        QElapsedTimer elapsed;
        elapsed.start();
        for (int second = 0; second < 600; ++second) {
            for (int i = 0; i < count; ++i)
                QCOMPARE(scheduler.Advance(states[i].plan.key, states[i].generation, 4000), QString());
        }
        for (int i = 0; i < count; ++i) {
            QCOMPARE(states[i].frames, 2400001u);
            QCOMPARE(states[i].missed, 0u);
            QCOMPARE(states[i].late, 0u);
            QCOMPARE(states[i].failures, 0u);
        }
        QCOMPARE(received, quint64(count * 2400001));
        qInfo() << "SV_VIRTUAL" << count << "frames" << received << "wallMs" << elapsed.elapsed();
        scheduler.StopAll();
        QVERIFY(!scheduler.active());
    }
}

QTEST_GUILESS_MAIN(IedSimSvTest)
#include "IedSimSvTest.moc"
