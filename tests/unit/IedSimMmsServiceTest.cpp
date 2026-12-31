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
    void MixedLifecycle();
    void Unsupported();
    void ExtendedScenario();
    void GoosePreview();
    void GooseLifecycle();
    void GooseLimits();
};

void IedSimMmsServiceTest::MixedLifecycle()
{
    if (!MmsService::Available()) QSKIP("MMS disabled");
    const auto compiled = CompileFile(Root + "/MixedModel.scd");
    QCOMPARE(compiled.status, CompileResult::Status::Ready);
    QTcpServer socket;
    QVERIFY(socket.listen(QHostAddress::LocalHost, 0));
    const auto port = socket.serverPort();
    socket.close();
    auto scene = Scene(*compiled.model, port);
    scene.maxClients = 2;
    scene.reports[Report] = true;
    scene.controls["LAB_DOMAIN/GGIO1$CF$Ctl1$ctlModel"] = StatusKey;
    const auto counter = QStringLiteral("LAB_DOMAIN/GGIO1$SP$Set1$counter");
    scene.favorites = {counter};
    scene.generators[counter] = {Generator::Mode::Increasing, 0, 10, 3, 0};
    for (const auto& block : compiled.model->blocks) {
        if (block.kind != ControlBlock::Kind::SampledValues) continue;
        auto& settings = scene.sv[block.key];
        for (int i = 1; i <= 3; ++i)
            settings["LAB_DOMAIN/TCTR" + QString::number(i) + "$MX$Amp$instMag$i"] =
                {SvWaveform::Mode::Rms, "A", .001, 100, i == 1 ? 0. : i == 2 ? -120. : 120., 0};
        settings["LAB_DOMAIN/TVTR1$MX$Vol$instMag$i"] = {SvWaveform::Mode::Fixed, "V", .01, -123.45, 0, 1};
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("mixed.iedsim.json");
    QVERIFY(SaveScenario(path, scene, *compiled.model).revision);
    const auto reopened = ReadScenario(path);
    QVERIFY2(reopened.scenario, qPrintable(reopened.error));
    MmsService service;
    QCOMPARE(service.Load(compiled.model, *reopened.scenario), QString());
    QCOMPARE(service.Start(), QString());
    const auto initial = service.Status();
    QCOMPARE(initial.sv.size(), 2);
    for (int i = 0; i < initial.sv.size(); ++i) {
        const auto& sv = initial.sv[i];
        QCOMPARE(service.CheckSv(sv.plan.key), QString());
        const auto generation = service.Status().sv[i].generation;
        QCOMPARE(service.StartSv(sv.plan.key, generation), QString());
    }
    for (int i = 0; i < 2; ++i) {
        const auto key = initial.goose.at(i).plan.key;
        QCOMPARE(service.CheckGoose(key, false, false), QString());
        QCOMPARE(service.StartGoose(key, service.Status().goose.at(i).generation), QString());
    }
    const auto active = service.Status();
    const auto sv = active.sv[0];
    const auto goose = active.goose[0];
    QCOMPARE(service.Generate(active.revision.run, counter, 0).changes.size(), 1);
    QCOMPARE(service.Status().observedFavorites.first().value.source, ValueSource::Generator);
    QCOMPARE(service.AdvanceSv(sv.plan.key, sv.generation, 80), QString());
    service.StopMms();
    QVERIFY(service.Status().releaseVerified);
    QVERIFY(service.Status().gooseActive && service.Status().svActive);
    QVERIFY(socket.listen(QHostAddress::LocalHost, port));
    QCOMPARE(service.Start(), QString("port-in-use"));
    QCOMPARE(service.AdvanceSv(sv.plan.key, sv.generation, 80), QString());
    socket.close();
    QCOMPARE(service.Start(), QString());
    QCOMPARE(service.Status().revision.run, active.revision.run);
    service.StopGoose(goose.plan.key, goose.generation);
    service.StopSv(sv.plan.key, sv.generation);
    const auto remaining = service.Status();
    QVERIFY(remaining.listenerVerified && remaining.goose[1].active && remaining.sv[1].active);
    QCOMPARE(service.AdvanceSv(remaining.sv[1].plan.key, remaining.sv[1].generation, 80), QString());
    QVERIFY(!service.AdvanceSv(sv.plan.key, sv.generation, 1).isEmpty());
    service.Stop();
    const auto stopped = service.Status();
    QVERIFY(stopped.releaseVerified && !stopped.gooseActive && !stopped.svActive);
    QVERIFY(socket.listen(QHostAddress::LocalHost, port));
}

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

void IedSimMmsServiceTest::GoosePreview()
{
    const auto compiled = CompileFile(Root + "/GooseModel.scd");
    QCOMPARE(compiled.status, CompileResult::Status::Ready);
    auto scene = Scene(*compiled.model, 18102);
    const QString control = "LAB_DOMAIN/GGIO1$CF$Ctl1$ctlModel";
    scene.controls[control] = StatusKey;
    Runtime runtime;
    QCOMPARE(runtime.Load(compiled.model, scene), QString());
    bool linked = true, accept = true;
    QVector<QByteArray> frames;
    GooseScheduler goose(runtime, {[&] { return linked; }, [&](const QByteArray& data) {
        if (!accept) return false;
        frames.append(data);
        return true;
    }});
    runtime.SetCommitObserver([&](const CommitResult& result, const CommitClock& clock) {
        goose.Committed(result, clock);
    });
    goose.Load();
    QCOMPARE(goose.states().size(), 3);
    const auto& fast = goose.states()[0];
    const auto& slow = goose.states()[1];
    const auto& invalid = goose.states()[2];
    QVERIFY2(fast.plan.error.isEmpty(), qPrintable(fast.plan.error));
    QVERIFY2(slow.plan.error.isEmpty(), qPrintable(slow.plan.error));
    QCOMPARE(invalid.plan.error, QString("goose-member-ambiguous"));
    QCOMPARE(goose.Check(invalid.plan.key, false, false), invalid.plan.error);
    const auto clock = [](qint64 ms) {
        return CommitClock{QDateTime::fromMSecsSinceEpoch(1700000000000LL + ms).toUTC(), ms};
    };
    QCOMPARE(goose.Start(fast.plan.key, 0, clock(0)), QString("goose-stale-check"));
    QCOMPARE(goose.Check(fast.plan.key, true, false), QString());
    const auto initial = fast.generation;
    QCOMPARE(goose.Start(fast.plan.key, initial, clock(0)), QString());
    QCOMPARE(fast.frame.stNum, 1u);
    QCOMPARE(fast.frame.sqNum, 0u);
    QCOMPARE(fast.frame.ttl, 20u);
    QCOMPARE(fast.frame.data.toHex(), QByteArray("8301008705083fc000008403030000"));
    qInfo().noquote() << "FRAME initial" << frames.last().toHex();
    goose.Pump(clock(9));
    QCOMPARE(frames.size(), 1);
    goose.Pump(clock(10));
    QCOMPARE(fast.frame.sqNum, 1u);
    QCOMPARE(fast.frame.ttl, 40u);
    qInfo().noquote() << "FRAME repeat" << frames.last().toHex();
    QCOMPARE(goose.Check(slow.plan.key, false, true), QString());
    QCOMPARE(goose.Start(slow.plan.key, slow.generation, clock(11)), QString());
    qInfo().noquote() << "FRAME slow" << frames.last().toHex();
    const auto run = runtime.revision().run;
    Edit a, b;
    a.key = StatusKey; a.value = "true";
    b.key = Setpoint; b.value = "2.5";
    const auto commit = runtime.Submit(run, {a, b}, clock(12));
    QCOMPARE(commit.changes.size(), 2);
    QCOMPARE(fast.frame.stNum, 2u);
    QCOMPARE(fast.frame.sqNum, 0u);
    QCOMPARE(fast.commit, commit.revision.commit);
    QCOMPARE(slow.commit, fast.commit);
    QCOMPARE(fast.frames, 3u);
    QCOMPARE(slow.frames, 2u);
    qInfo().noquote() << "FRAME event" << fast.latest.toHex();
    goose.Committed(commit, clock(12)); // A replayed result must have no effect.
    QCOMPARE(fast.frames, 3u);
    a.expectedRevision = 1;
    QCOMPARE(runtime.Submit(run, {a}, clock(13)).changes.size(), 1);
    QCOMPARE(fast.frames, 3u);
    QCOMPARE(runtime.SubmitControl(run, control, false, clock(14), {}).changes.size(), 1);
    QCOMPARE(fast.frame.stNum, 3u);
    QCOMPARE(fast.commit, runtime.revision().commit);
    QCOMPARE(slow.commit, fast.commit);
    goose.Pump(clock(24));
    goose.Pump(clock(44));
    goose.Pump(clock(84));
    QCOMPARE(fast.frame.ttl, 160u);
    const auto time = fast.frame.changedUtc;
    const auto data = fast.frame.data;
    goose.Pump(clock(170));
    QCOMPARE(fast.late, 1u);
    QCOMPARE(fast.frame.changedUtc, time);
    QCOMPARE(fast.frame.data, data);
    goose.Stop(fast.plan.key, initial);
    const auto stopped = fast.frames;
    const auto other = slow.frames;
    goose.Pump(clock(420));
    QCOMPARE(fast.frames, stopped);
    QVERIFY(slow.frames > other);
    QCOMPARE(goose.Check(fast.plan.key, false, false), QString());
    QCOMPARE(goose.Start(fast.plan.key, initial, clock(421)), QString("goose-stale-check"));
    QCOMPARE(goose.Start(fast.plan.key, fast.generation, clock(421)), QString());
    goose.Stop(fast.plan.key, initial);
    QVERIFY(fast.active);
    linked = false;
    goose.Pump(clock(422));
    QVERIFY(!goose.active());
    QCOMPARE(slow.fault, QString("goose-interface-lost"));
    QCOMPARE(fast.fault, slow.fault);
    linked = true;
    goose.Pump(clock(1000));
    QVERIFY(!goose.active());
    QCOMPARE(goose.Check(fast.plan.key, false, false), QString());
    accept = false;
    QCOMPARE(goose.Start(fast.plan.key, fast.generation, clock(1001)), QString("goose-transport-failure"));
    QVERIFY(!fast.active);
    QCOMPARE(fast.failures, 1u);
}

void IedSimMmsServiceTest::GooseLifecycle()
{
    const auto compiled = CompileFile(Root + "/GooseModel.scd");
    QCOMPARE(compiled.status, CompileResult::Status::Ready);
    QTcpServer probe;
    QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
    const auto port = probe.serverPort();
    probe.close();
    MmsService service;
    QCOMPARE(service.Load(compiled.model, Scene(*compiled.model, port)), QString());
    const auto key = service.Status().goose[0].plan.key;
    QCOMPARE(service.CheckGoose(key, false, false), QString());
    const auto token = service.Status().goose[0].generation;
    QCOMPARE(service.StartGoose(key, token), QString());
    QVERIFY(service.Status().gooseActive);
    QVERIFY(!service.Status().listenerVerified);
    Edit edit;
    edit.key = StatusKey;
    edit.value = "true";
    QCOMPARE(service.Submit(service.Status().revision.run, {edit}).changes.size(), 1);
    QCOMPARE(service.Status().goose[0].frame.stNum, 2u);
    if (MmsService::Available()) {
        QCOMPARE(service.CheckStart().error, QString());
        QCOMPARE(service.Start(), QString());
        QVERIFY(service.Status().listenerVerified);
        service.StopMms();
        QVERIFY(service.Status().releaseVerified && service.Status().gooseActive);
        QVERIFY(probe.listen(QHostAddress::LocalHost, port));
        probe.close();
    }
    const auto before = service.Status().goose[0].frames;
    QTRY_VERIFY(service.Status().goose[0].frames > before);
    service.Stop();
    const auto stopped = service.Status().goose[0].frames;
    QTest::qWait(250);
    QCOMPARE(service.Status().goose[0].frames, stopped);
    QVERIFY(!service.Status().gooseActive);
    QCOMPARE(service.StartGoose(key, token), QString("goose-stale-check"));
    QVERIFY(service.QueryValues({StatusKey}).stale);
}

void IedSimMmsServiceTest::GooseLimits()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QFile file(Root + "/GooseModel.scd");
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto original = file.readAll();
    const auto compile = [&](const QByteArray& xml) {
        QFile variant(temp.filePath("variant.scd"));
        if (!variant.open(QIODevice::WriteOnly) || variant.write(xml) != xml.size()) return CompileResult{};
        variant.close();
        return CompileFile(variant.fileName());
    };
    for (const auto& replacement : QList<QPair<QByteArray, QByteArray>>{
            {"0042", "4000"}, {"02A", "FFF"}, {"01-0C-CD-01-00-01", "01-0C-CD-02-00-01"},
            {">10</MinTime>", ">9</MinTime>"}, {"confRev=\"7\"", "confRev=\"0\""},
            {"type=\"VLAN-ID\"", "type=\"APPID\""}}) {
        auto xml = original;
        const auto result = compile(xml.replace(replacement.first, replacement.second));
        QCOMPARE(result.status, CompileResult::Status::Ready);
        MmsService service;
        QCOMPARE(service.Load(result.model, Scene(*result.model, 18102)), QString());
        const auto state = service.Status().goose.first();
        QVERIFY(!state.plan.error.isEmpty());
        QCOMPARE(service.CheckGoose(state.plan.key, false, false), state.plan.error);
    }
    auto collision = original;
    collision.replace("0043", "0042").replace("01-0C-CD-01-00-02", "01-0C-CD-01-00-01");
    collision.replace("<P type=\"APPID\">0042</P>\n        </Address>",
        "<P type=\"APPID\">0042</P><P type=\"VLAN-ID\">02A</P><P type=\"VLAN-PRIORITY\">4</P>\n        </Address>");
    const auto conflicting = compile(collision);
    QCOMPARE(conflicting.status, CompileResult::Status::Ready);
    MmsService conflict;
    QCOMPARE(conflict.Load(conflicting.model, Scene(*conflicting.model, 18102)), QString());
    QCOMPARE(conflict.Status().goose[0].plan.error, QString("goose-address-conflict"));
    QCOMPARE(conflict.Status().goose[1].plan.error, QString("goose-address-conflict"));

    auto xml = original;
    const auto endpoint = xml.mid(xml.indexOf("<GSE ldInst="), xml.indexOf("</GSE>") + 6 - xml.indexOf("<GSE ldInst="));
    const auto control = xml.mid(xml.indexOf("<GSEControl name=\"Fast\""), xml.indexOf("/>", xml.indexOf("<GSEControl name=\"Fast\"")) + 2 -
        xml.indexOf("<GSEControl name=\"Fast\""));
    for (int i = 0; i < 3; ++i) {
        const auto name = QByteArray("Extra") + QByteArray::number(i);
        auto address = endpoint;
        address.replace("Fast", name).replace("0042", QByteArray::number(50 + i).rightJustified(4, '0')).replace("00-01", "00-1" + QByteArray::number(i));
        auto block = control;
        block.replace("Fast", name).replace("LAB_FAST", name);
        xml.insert(xml.indexOf("</ConnectedAP>"), address);
        xml.insert(xml.indexOf("</LN0>"), block);
    }
    const auto result = compile(xml);
    QCOMPARE(result.status, CompileResult::Status::Ready);
    for (int count : {1, 4}) {
        Runtime runtime;
        QCOMPARE(runtime.Load(result.model, Scene(*result.model, 18102)), QString());
        GooseScheduler goose(runtime, {[] { return true; }, [](const QByteArray&) { return true; }});
        runtime.SetCommitObserver([&](const CommitResult& commit, const CommitClock& now) { goose.Committed(commit, now); });
        goose.Load();
        const auto now = [](int ms) { return CommitClock{QDateTime::fromMSecsSinceEpoch(1700000000000LL + ms).toUTC(), ms}; };
        const auto& states = goose.states();
        QCOMPARE(states.size(), 6);
        for (int index : {0, 1, 3, 4}) {
            if (count == 1 && index != 0) break;
            QCOMPARE(goose.Check(states[index].plan.key, false, false), QString());
            QCOMPARE(goose.Start(states[index].plan.key, states[index].generation, now(0)), QString());
        }
        if (count == 4) QCOMPARE(goose.Check(states[5].plan.key, false, false), QString("goose-active-budget"));
        Edit edit;
        edit.key = StatusKey;
        QElapsedTimer elapsed;
        elapsed.start();
        for (int tick = 1; tick <= 90000; ++tick) {
            const auto time = now(10 * tick);
            if (tick % 10 == 0) {
                edit.value = tick % 20 == 0 ? "false" : "true";
                const auto commit = runtime.Submit(runtime.revision().run, {edit}, time);
                QCOMPARE(commit.changes.size(), 1);
                ++edit.expectedRevision;
            }
            goose.Pump(time);
        }
        QCOMPARE(states[0].frames, 36001u);
        QCOMPARE(states[0].frame.stNum, 9001u);
        if (count == 4) QCOMPARE(states[1].frames, 27001u);
        quint64 total = 0;
        for (const auto& state : states) {
            QCOMPARE(state.failures, 0u);
            QCOMPARE(state.late, 0u);
            total += state.frames;
        }
        qInfo() << "VIRTUAL_LOAD streams" << count << "events" << edit.expectedRevision << "frames" << total << "wallMs" << elapsed.elapsed();
        goose.StopAll();
        QVERIFY(!goose.active());
    }
}

QTEST_GUILESS_MAIN(IedSimMmsServiceTest)
#include "IedSimMmsServiceTest.moc"
