#include "iedsim/IedSimRuntime.hpp"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <future>
#include <limits>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace iec61850sim;
using namespace iec61850sim::iedsim;

namespace {
const QString Fixture = QStringLiteral(IED_SIM_FIXTURE_DIR "/LabModel.scd");
const QString SceneFixture = QStringLiteral(IED_SIM_FIXTURE_DIR "/LabStartup.iedsim.json");
const QString Status = "LAB_DOMAIN/AGGIO1$ST$Ind1$stVal";
const QString Setpoint = "LAB_DOMAIN/AGGIO1$SP$Set1$setMag$f";
const QString Wide = "LAB_DOMAIN/AGGIO1$SP$Set1$wide";
const Target Primary{"LAB_IED", "AP2", {}};
const auto At = QDateTime::fromString(QStringLiteral("2026-12-17T08:00:00.000Z"), Qt::ISODateWithMs);

std::shared_ptr<const SclSnapshot> Open(const QString& path,
    SclAnalysisService::InputProfile profile = SclAnalysisService::InputProfile::Standard)
{
    SclAnalysisService service(nullptr, profile);
    QSignalSpy spy(&service, &SclAnalysisService::Changed);
    QElapsedTimer timer;
    timer.start();
    service.Open(path);
    while (service.state() == SclAnalysisService::State::Loading && timer.elapsed() < 20'000)
        spy.wait(500);
    return service.state() == SclAnalysisService::State::Ready ? service.snapshot() : nullptr;
}

QByteArray Bytes(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool Write(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
}

const Field& FieldAt(const Model& model, const QString& key)
{
    return model.fields.at(model.slotsByKey.value(key, NoSlot));
}

bool Has(const Model& model, const char* code)
{
    return std::any_of(model.diagnostics.cbegin(), model.diagnostics.cend(),
        [&](const Diagnostic& diag) { return diag.code == code; });
}

Edit Set(const QString& key, quint64 revision, const QString& text)
{
    Edit edit;
    edit.key = key;
    edit.expectedRevision = revision;
    edit.value = text;
    return edit;
}

QJsonObject Json(const QString& path)
{
    return QJsonDocument::fromJson(Bytes(path)).object();
}
}

class IedSimCoreTest : public QObject {
    Q_OBJECT
private slots:
    void CompileTargetsAndEvidence();
    void AmbiguityAndUnsupported();
    void RuntimeTransactions();
    void GeneratorAndIid();
    void ScenarioRoundTripAndConflicts();
    void LargeBoundedProjection();
};

void IedSimCoreTest::CompileTargetsAndEvidence()
{
    const auto snapshot = Open(Fixture);
    QVERIFY(snapshot);
    QCOMPARE(ListTargets(*snapshot).size(), 4);
    const auto primary = Compile(snapshot, Primary);
    QVERIFY(primary.model);
    if (primary.status != CompileResult::Status::Ready) {
        for (const auto& diag : primary.model->diagnostics)
            qWarning() << diag.code << diag.node;
    }
    QCOMPARE(primary.status, CompileResult::Status::Ready);
    const auto& model = *primary.model;
    QCOMPARE(model.fields.size(), 11);
    QCOMPARE(model.identity.sha256, snapshot->analysis.sha256);
    const auto side = Compile(snapshot, {"LAB_IED", "AP1", {}});
    QCOMPARE(side.status, CompileResult::Status::Ready);
    QCOMPARE(side.model->fields.size(), 1);
    QCOMPARE(side.model->fields.front().domain, QString("LAB_IEDLD1"));
    const auto alias = Compile(snapshot, {"LAB_IED", "Mirror", {}});
    QCOMPARE(alias.status, CompileResult::Status::Ready);
    QCOMPARE(alias.model->scope.server, model.scope.server);
    QVERIFY(!(alias.model->identity == model.identity));
    QVERIFY(alias.model->identity.target.serverPath.contains("/ServerAt[AP2]"));
    QCOMPARE(Compile(snapshot, {"LAB_IED", "AP2", alias.model->identity.target.serverPath}).status,
        CompileResult::Status::Rejected);

    const auto& status = FieldAt(model, Status);
    QVERIFY(status.dataChange);
    QCOMPARE(std::get<bool>(status.initial), false);
    QCOMPARE(status.initialSource, ValueSource::Instance);
    QCOMPARE(status.description, QString("Indication instance"));
    QVERIFY(status.initialNode != Scl::NoNode && snapshot->analysis.document->nodes[status.initialNode].source.line > 0);
    const auto& sp = FieldAt(model, Setpoint);
    QCOMPARE(sp.cdc, QString("ASG"));
    QCOMPARE(sp.attributePath, QString("setMag.f"));
    QVERIFY(sp.dataChange);
    QCOMPARE(std::get<float>(sp.initial), 2.0f);
    const auto& note = FieldAt(model, "LAB_DOMAIN/AGGIO1$DC$Ind1$note");
    QCOMPARE(note.initialSource, ValueSource::Template);
    QCOMPARE(std::get<QString>(note.initial), QString(""));
    QCOMPARE(FieldAt(model, "LAB_DOMAIN/AGGIO1$ST$Ind1$q").initialSource, ValueSource::Missing);
    QCOMPARE(std::get<qint64>(FieldAt(model, "LAB_DOMAIN/LLN0$ST$Mod$stVal").initial), qint64(1));
    QCOMPARE(std::get<qint64>(FieldAt(model, "LAB_DOMAIN/AGGIO1$SP$Set1$counter").initial),
        std::numeric_limits<qint64>::min());
    QCOMPARE(std::get<quint64>(FieldAt(model, Wide).initial), std::numeric_limits<quint64>::max());

    QCOMPARE(model.dataSets.size(), 1);
    const auto& set = model.dataSets.front();
    QVERIFY(set.complete);
    QCOMPARE(set.members.size(), 4);
    QCOMPARE(set.members[0].ordinal, 1);
    QCOMPARE(set.members[2].ordinal, 3);
    QCOMPARE(set.members[0].fields, set.members[2].fields);
    QCOMPARE(model.memberUses[set.members[0].fields.front()].size(), 2);
    QCOMPARE(set.members[1].fields.size(), 1);
    QCOMPARE(model.fields[set.members[1].fields.front()].key, Setpoint);
    const auto& array = model.fields[set.members[3].fields.front()];
    QCOMPARE(array.arrayIndex, 1);
    QCOMPARE(array.component, QString("i"));
    QCOMPARE(array.key, QString("LAB_DOMAIN/AGGIO1$MX$Array1$sample(1)$i"));
    QCOMPARE(std::get<qint64>(array.initial), qint64(18));
    QCOMPARE(std::get<qint64>(FieldAt(model, "LAB_DOMAIN/AGGIO1$MX$Array1$sample(0)$i").initial), qint64(5));
    QCOMPARE(std::count_if(model.blocks.cbegin(), model.blocks.cend(), [](const auto& b) { return b.eligible; }), 1);
}

void IedSimCoreTest::AmbiguityAndUnsupported()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto raw = Bytes(Fixture);
    QVERIFY(!raw.isEmpty());
    const auto compile = [&](const QString& file, QByteArray input, const Target& target = Primary) {
        const auto path = dir.filePath(file);
        if (!Write(path, input)) return CompileResult{CompileResult::Status::Rejected, {}, "test-write"};
        return Compile(Open(path), target);
    };

    const auto duplicate = compile("duplicate.scd",
        QByteArray(raw).replace("<AccessPoint name=\"AP2\">", "<AccessPoint name=\"AP2\"/><AccessPoint name=\"AP2\">"));
    QCOMPARE(duplicate.status, CompileResult::Status::Rejected);
    QVERIFY(!duplicate.model);

    const auto missing = compile("missing.scd",
        QByteArray(raw).replace("daName=\"stVal\" fc=\"ST\"", "daName=\"absent\" fc=\"ST\""));
    QCOMPARE(missing.status, CompileResult::Status::Rejected);
    QVERIFY(missing.model && Has(*missing.model, "dataset-member-unbound"));
    QCOMPARE(missing.model->dataSets[0].members[2].ordinal, 3);
    QVERIFY(!missing.model->dataSets[0].complete);

    const auto unknown = compile("unknown.scd", QByteArray(raw).replace("VisString32", "OtherType"));
    QVERIFY(unknown.model && Has(*unknown.model, "leaf-type-unsupported"));
    QCOMPARE(unknown.status, CompileResult::Status::Rejected);

    const auto multiple = compile("val.scd", QByteArray(raw).replace("<Val>2</Val>", "<Val>2</Val><Val>3</Val>"));
    QVERIFY(multiple.model && Has(*multiple.model, "initial-value-ambiguous"));
    QCOMPARE(FieldAt(*multiple.model, Setpoint).initialSource, ValueSource::Missing);

    const auto structure = compile("structure.scd", QByteArray(raw).replace("<DAType id=\"AnalogT\">",
        "<DAType id=\"AnalogT\"><BDA name=\"z\" bType=\"FLOAT32\"/>"));
    QCOMPARE(structure.status, CompileResult::Status::Ready);
    const auto& ordered = structure.model->dataSets[0].members[1].fields;
    QCOMPARE(ordered.size(), 2);
    QVERIFY(structure.model->fields[ordered[0]].key.endsWith("$z"));
    QCOMPARE(structure.model->fields[ordered[1]].key, Setpoint);

    for (const auto& type : {"icd", "cid"})
        QCOMPARE(compile(QString("model.") + type, raw).status, CompileResult::Status::Ready);
}

void IedSimCoreTest::GeneratorAndIid()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto iid = dir.filePath("Lab.iid");
    QVERIFY(QFile::copy(QStringLiteral(IED_SIM_FIXTURE_DIR "/LoopbackModel.scd"), iid));
    const auto target = Target{"LAB_IED", "AP1", {}};
    QVERIFY(!Open(iid));
    const auto compiled = Compile(Open(iid, SclAnalysisService::InputProfile::Simulation), target);
    QCOMPARE(compiled.status, CompileResult::Status::Ready);
    const auto key = QStringLiteral("LAB_DOMAIN/GGIO1$SP$Set1$counter");
    Scenario scene;
    scene.identity = compiled.model->identity;
    scene.sourceFile = iid;
    scene.name = "Generator";
    scene.favorites = {key};
    Generator generator{Generator::Mode::Periodic, -3, 9, 4, 17};
    QCOMPARE(generator.at(0), -3);
    QCOMPARE(generator.at(2), 9);
    QCOMPARE(generator.at(4), -3);
    generator.mode = Generator::Mode::Step;
    QCOMPARE(generator.at(3), -3);
    QCOMPARE(generator.at(4), 9);
    generator.mode = Generator::Mode::Increasing;
    QCOMPARE(generator.at(1), 1);
    QCOMPARE(generator.at(3), 9);
    generator.mode = Generator::Mode::Decreasing;
    QCOMPARE(generator.at(1), 5);
    QCOMPARE(generator.at(3), -3);
    generator.mode = Generator::Mode::Random;
    for (int i = 0; i < 100; ++i) {
        QVERIFY(generator.at(i) >= -3 && generator.at(i) <= 9);
        Generator replay = generator;
        QCOMPARE(generator.at(i), replay.at(i));
    }
    generator.mode = Generator::Mode::Increasing;
    scene.generators.insert(key, generator);
    const auto path = dir.filePath("run.iedsim.json");
    QVERIFY(SaveScenario(path, scene, *compiled.model).revision);
    const auto reopened = ReadScenario(path);
    QVERIFY2(reopened.scenario, qPrintable(reopened.error));
    QCOMPARE(reopened.scenario->generators.value(key).at(2), 5);
    Runtime runtime;
    QCOMPARE(runtime.Load(compiled.model, *reopened.scenario), QString());
    QVERIFY(runtime.Start());
    const auto run = runtime.revision().run;
    const auto first = runtime.Generate(run, key, 0, {At, 1});
    QCOMPARE(first.changes.size(), 1);
    QCOMPARE(first.changes[0].record.source, ValueSource::Generator);
    QCOMPARE(runtime.Generate(run, key, 0, {At, 2}).changes.size(), 0);
    const auto second = runtime.Generate(run, key, 1, {At, 3});
    QCOMPARE(second.changes.size(), 1);
    QCOMPARE(second.changes[0].record.value, ParseValue(FieldAt(*compiled.model, key).type, "1").value);
    runtime.Stop();
    QVERIFY(runtime.Start());
    QCOMPARE(runtime.Generate(run, key, 2, {At, 4}).error, QString("generator-denied-or-stale"));
    const auto restarted = runtime.Generate(runtime.revision().run, key, 2, {At, 5});
    QCOMPARE(restarted.changes.size(), 1);
    QCOMPARE(restarted.changes[0].record.value, first.changes[0].record.value);
    Edit force;
    force.key = key;
    force.expectedRevision = 3;
    force.forced = true;
    QCOMPARE(runtime.Submit(runtime.revision().run, {force}, {At, 6}).changes.size(), 1);
    const auto blocked = runtime.Generate(runtime.revision().run, key, 4, {At, 7});
    QCOMPARE(blocked.items.at(0).error, QString("forced"));
    QVERIFY(blocked.changes.isEmpty());
    force.expectedRevision = 4;
    force.forced = false;
    QCOMPARE(runtime.Submit(runtime.revision().run, {force}, {At, 8}).changes.size(), 1);
    const auto unlocked = runtime.Generate(runtime.revision().run, key, 5, {At, 9});
    QCOMPARE(unlocked.changes.at(0).record.value, second.changes.at(0).record.value);
    runtime.Stop();
    scene.fields[key].fixedEnabled = true;
    scene.fields[key].fixed = "10";
    QCOMPARE(runtime.Load(compiled.model, scene), QString("scene-generator-ineligible"));
    scene.fields.clear();
    scene.generators[key].high = -3;
    QVERIFY(!runtime.Load(compiled.model, scene).isEmpty());
    const auto missing = dir.filePath("Missing.iid");
    auto incomplete = Bytes(iid);
    incomplete.replace("<Server>", "<ServerMissing>").replace("</Server>", "</ServerMissing>");
    QVERIFY(Write(missing, incomplete));
    QVERIFY(Compile(Open(missing, SclAnalysisService::InputProfile::Simulation), target).status != CompileResult::Status::Ready);
}

void IedSimCoreTest::RuntimeTransactions()
{
    const auto built = Compile(Open(Fixture), Primary);
    QCOMPARE(built.status, CompileResult::Status::Ready);
    const auto draft = ReadScenario(SceneFixture);
    QVERIFY2(draft.scenario, qPrintable(draft.error));
    Runtime runtime;
    QCOMPARE(runtime.Load(built.model, *draft.scenario), QString());
    const auto before = runtime.revision();
    QVERIFY(!runtime.running());
    QVERIFY(runtime.QueryValues({}).stale);
    QVERIFY(runtime.Start());
    const auto run = runtime.revision().run;
    const auto clock = CommitClock{At, 1};
    QCOMPARE(runtime.Submit(before.run, {Set(Setpoint, 0, "3")}, clock).error, QString("stale-run"));
    const auto fixed = runtime.ApplyFixed(run, 0, 20, clock);
    QVERIFY(fixed.exhausted && fixed.commit.error.isEmpty());
    QCOMPARE(fixed.commit.changes.size(), 1);
    QCOMPARE(std::get<float>(fixed.commit.changes.front().record.value), 4.5f);
    QCOMPARE(fixed.commit.changes.front().record.source, ValueSource::Fixed);
    QVERIFY(runtime.ApplyFixed(run, 0, 20, clock).commit.changes.isEmpty());

    auto changed = Set(Status, 0, "true");
    changed.quality = Quality{2};
    changed.sourceTime = At.addSecs(-1);
    const auto batch = runtime.Submit(run, {changed, Set(Setpoint, 1, "0.1"),
        Set(Wide, 0, "18446744073709551615"), Set(Wide, 0, "1")}, {At, 2});
    QCOMPARE(batch.revision.commit, quint64(2));
    QCOMPARE(batch.items.size(), 4);
    QCOMPARE(batch.items[1].error, QString("precision-confirmation-required"));
    QCOMPARE(batch.items[3].error, QString("duplicate-edit"));
    QCOMPARE(batch.changes.size(), 2);
    QCOMPARE(std::get<bool>(batch.changes[0].record.value), true);
    QVERIFY(batch.changes[0].qualityChanged && batch.changes[0].valueChanged);
    QCOMPARE(batch.changes[0].record.quality->bits, quint16(2));
    QCOMPARE(batch.changes[0].record.sourceUtc, At.addSecs(-1));
    QCOMPARE(batch.changes[0].record.observedMonotonicMs.value(), qint64(2));
    QVERIFY(batch.changes[1].updated && !batch.changes[1].valueChanged);
    QCOMPARE(runtime.Submit(run, {Set(Wide, 1, "18446744073709551616")}, {At, 2}).items[0].error,
        QString("integer-out-of-range"));
    QCOMPARE(runtime.Submit(run, {Set(Status, 0, "false")}, {At, 2}).items[0].error,
        QString("stale-field-revision"));
    const auto q = QString("LAB_DOMAIN/AGGIO1$ST$Ind1$q");
    const auto t = QString("LAB_DOMAIN/AGGIO1$ST$Ind1$t");
    const auto typed = runtime.Submit(run, {Set(q, 0, "2"), Set(t, 0, "2026-12-17T16:00:00+08:00")}, {At, 2});
    QCOMPARE(typed.changes.size(), 2);
    QCOMPARE(std::get<Quality>(typed.changes[0].record.value).bits, quint16(2));
    QVERIFY(typed.changes[0].qualityChanged);
    QCOMPARE(std::get<QDateTime>(typed.changes[1].record.value), At);

    auto forced = Set(Setpoint, 1, "7");
    forced.forced = true;
    QCOMPARE(runtime.Submit(run, {forced}, {At, 3}).changes.size(), 1);
    QVERIFY(runtime.ApplyFixed(run, 0, 20, {At, 3}).commit.changes.isEmpty());
    QCOMPARE(runtime.Submit(run, {Set(Setpoint, 2, "8")}, {At, 3}).items[0].error, QString("forced"));
    runtime.Stop();
    QCOMPARE(runtime.Submit(run, {Set(Setpoint, 2, "8")}, {At, 3}).error, QString("stale-run"));
    auto statusPage = runtime.QueryValues({Setpoint});
    QVERIFY(statusPage.stale && statusPage.rows.size() == 1);
    QCOMPARE(std::get<float>(statusPage.rows[0].value.value), 7.0f);
    QCOMPARE(runtime.Load(built.model, *draft.scenario), QString());
    statusPage = runtime.QueryValues({Setpoint});
    QCOMPARE(std::get<float>(statusPage.rows[0].value.value), 3.5f);
    QVERIFY(!statusPage.rows[0].value.forced && !statusPage.rows[0].value.sourceUtc.isValid());
    QVERIFY(!(runtime.revision().run == run));
}

void IedSimCoreTest::ScenarioRoundTripAndConflicts()
{
    const auto built = Compile(Open(Fixture), Primary);
    QCOMPARE(built.status, CompileResult::Status::Ready);
    const auto source = Bytes(Fixture);
    const auto read = ReadScenario(SceneFixture);
    QVERIFY2(read.scenario, qPrintable(read.error));
    const auto& model = *built.model;
    Scenario scene = *read.scenario;
    scene.fields[Wide].initial = QString("18446744073709551615");
    const auto note = QString("LAB_DOMAIN/AGGIO1$DC$Ind1$note");
    scene.fields[note].initial = QStringLiteral("");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("run.iedsim.json");
    const auto first = SaveScenario(path, scene, model);
    QVERIFY2(first.revision, qPrintable(first.error));
    const auto reopened = ReadScenario(path);
    QVERIFY2(reopened.scenario, qPrintable(reopened.error));
    QCOMPARE(reopened.scenario->identity.sha256, scene.identity.sha256);
    QCOMPARE(reopened.scenario->fields.value(Wide).initial.value(), QString("18446744073709551615"));
    QCOMPARE(reopened.scenario->fields.value(note).initial.value(), QString(""));
    const auto original = Bytes(path);
    QCOMPARE(SaveScenario(path, scene, model).error, QString("scene-destination-exists"));
    QCOMPARE(Bytes(path), original);
    QCOMPARE(SaveScenario(Fixture, scene, model).error, QString("scene-path-invalid"));
    QCOMPARE(SaveScenario(dir.filePath("missing/run.iedsim.json"), scene, model).error, QString("scene-path-invalid"));

    QLockFile lock(path + ".lock");
    QVERIFY(lock.tryLock());
    QCOMPARE(SaveScenario(path, scene, model, first.revision).error, QString("scene-lock-busy"));
    lock.unlock();
    QCOMPARE(Bytes(path), original);
    scene.name = "Replacement";
    auto versionA = scene;
    versionA.name = "Writer A";
    auto writer = std::async(std::launch::async, [&] { return SaveScenario(path, versionA, model, first.revision); });
    const auto newB = SaveScenario(path, scene, model, first.revision);
    const auto newA = writer.get();
    QVERIFY(newA.revision.has_value() != newB.revision.has_value());
    QCOMPARE(SaveScenario(path, scene, model, first.revision).error, QString("scene-revision-conflict"));
    const auto winningName = newA.revision ? versionA.name : scene.name;
    QCOMPARE(ReadScenario(path).scenario->name, winningName);
    const auto winningRevision = newA.revision ? newA.revision : newB.revision;
#ifdef Q_OS_WIN
    const auto settledBytes = Bytes(path);
    const auto native = QDir::toNativeSeparators(path);
    const auto handle = CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()), GENERIC_READ,
        FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    QVERIFY(handle != INVALID_HANDLE_VALUE);
    const auto blocked = SaveScenario(path, scene, model, winningRevision);
    CloseHandle(handle);
    QCOMPARE(blocked.error, QString("scene-commit-failed"));
    QCOMPARE(Bytes(path), settledBytes);
#endif

    Runtime runtime;
    QCOMPARE(runtime.Load(built.model, *reopened.scenario), QString());
    const auto revision = runtime.revision();
    Scenario mismatch = scene;
    mismatch.identity.sha256 = QByteArray(64, '0');
    QCOMPARE(runtime.Load(built.model, mismatch), QString("scene-model-mismatch"));
    QVERIFY(runtime.revision() == revision);
    scene.fields[Status].allowWrite = true;
    QCOMPARE(SaveScenario(path, scene, model, winningRevision).error,
        QString("scene-write-policy-ineligible"));
    scene.fields.remove(Status);
    QCOMPARE(ReadScenario(path).scenario->name, winningName);
    auto invalid = Json(path);
    invalid.insert("schemaVersion", 99);
    const auto foreign = dir.filePath("future.iedsim.json");
    QVERIFY(Write(foreign, QJsonDocument(invalid).toJson()));
    QCOMPARE(ReadScenario(foreign).error, QString("scene-version-or-profile-unsupported"));
    QVERIFY(Write(foreign, "{bad json"));
    QVERIFY(!ReadScenario(foreign).revision);
    Scl::TaskControl task;
    task.cancelled = true;
    QCOMPARE(SaveScenario(dir.filePath("cancel.iedsim.json"), scene, model, {}, &task).error, QString("cancelled"));
    QVERIFY(!QFileInfo::exists(dir.filePath("cancel.iedsim.json")));
    QCOMPARE(Bytes(Fixture), source);
}

void IedSimCoreTest::LargeBoundedProjection()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QByteArray data = R"(<SCL xmlns="http://www.iec.ch/61850/2003/SCL" version="2007" revision="B" release="4">
        <IED name="BIG"><AccessPoint name="AP"><Server><LDevice inst="LD">)";
    for (int i = 1; i <= 100; ++i)
        data += R"(<LN lnClass="GGIO" inst=")" + QByteArray::number(i) + R"(" lnType="LN"/>)";
    data += R"(</LDevice></Server></AccessPoint></IED><DataTypeTemplates>
        <LNodeType id="LN" lnClass="GGIO"><DO name="A" type="D"/></LNodeType>
        <DOType id="D" cdc="SPS"><DA name="stVal" fc="ST" bType="BOOLEAN" count="1000"/></DOType>
        </DataTypeTemplates></SCL>)";
    const auto path = dir.filePath("large.scd");
    QVERIFY(Write(path, data));
    QElapsedTimer elapsed;
    elapsed.start();
    const auto snapshot = Open(path);
    QVERIFY(snapshot);
    const auto sclMs = elapsed.restart();
    const auto built = Compile(snapshot, {"BIG", "AP", {}});
    QCOMPARE(built.status, CompileResult::Status::Ready);
    QCOMPARE(built.model->fields.size(), 100'000);
    const auto compileMs = elapsed.restart();

    Scenario draft;
    draft.identity = built.model->identity;
    draft.sourceFile = path;
    draft.name = "Large";
    Runtime runtime;
    QCOMPARE(runtime.Load(built.model, draft), QString());
    Query query;
    query.cursor = 99'980;
    query.scanLimit = 7;
    query.count = 5;
    query.text = "(99";
    query.expected = runtime.revision();
    const auto page = runtime.QueryValues(query);
    QVERIFY(page.error.isEmpty());
    QCOMPARE(page.next, 99'987);
    QVERIFY(!page.exhausted);
    QCOMPARE(page.rows.size(), 0);
    query.text.clear();
    QCOMPARE(runtime.QueryValues(query).rows.size(), 5);
    QVERIFY(runtime.Start());
    QCOMPARE(runtime.QueryValues(query).error, QString("stale-view"));
    qInfo() << "100000 fields SCL ms" << sclMs << "compile ms" << compileMs
            << "tree nodes" << built.model->tree.size() << "projection estimate bytes" << built.model->estimatedBytes
            << "runtime and pages ms" << elapsed.elapsed();

    Scl::TaskControl task;
    task.cancelled = true;
    QCOMPARE(runtime.QueryValues({}, &task).error, QString("cancelled"));
    QCOMPARE(Compile(snapshot, {"BIG", "AP", {}}, &task).status, CompileResult::Status::Cancelled);
    CompileLimits limits;
    limits.fields = 1000;
    const auto limited = Compile(snapshot, {"BIG", "AP", {}}, nullptr, limits);
    QCOMPARE(limited.status, CompileResult::Status::Limited);
    QVERIFY(!limited.model);
    limits = {};
    limits.metadataBytes = 4096;
    const auto memory = Compile(snapshot, {"BIG", "AP", {}}, nullptr, limits);
    QCOMPARE(memory.status, CompileResult::Status::Limited);
    QVERIFY(!memory.model);
}

QTEST_GUILESS_MAIN(IedSimCoreTest)
#include "IedSimCoreTest.moc"
