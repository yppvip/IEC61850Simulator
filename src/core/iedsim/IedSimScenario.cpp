#include "IedSimScenario.hpp"
#include "IedSimSv.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryFile>
#include <algorithm>

namespace iec61850sim::iedsim {
namespace {
constexpr int FileLimit = 16 * 1024 * 1024;
constexpr int DraftLimit = 20'000;
constexpr auto Format = "IEC61850Simulator.iedsim";

bool Text(const QString& text, int limit)
{
    return !text.isNull() && !text.trimmed().isEmpty() && text.size() <= limit && !text.contains(QChar::Null);
}

bool HeaderValid(const Scenario& scene)
{
    static const QRegularExpression hash(QStringLiteral("^[a-f0-9]{64}$"));
    return Text(scene.name, 128) && Text(scene.sourceFile, 4096) && scene.loopbackPort >= 1024 &&
           Text(scene.identity.target.ied, 128) && Text(scene.identity.target.accessPoint, 128) &&
           Text(scene.identity.target.serverPath, 4096) &&
           hash.match(QString::fromLatin1(scene.identity.sha256)).hasMatch();
}

bool ShapeValid(const Scenario& scene)
{
    if (scene.generators.size() > 200) return false;
    for (auto it = scene.generators.cbegin(); it != scene.generators.cend(); ++it)
        if (!Text(it.key(), 2048) || !it->valid()) return false;
    if (scene.sv.size() > 64) return false;
    for (auto stream = scene.sv.cbegin(); stream != scene.sv.cend(); ++stream) {
        if (!Text(stream.key(), 2048) || stream->isEmpty() || stream->size() > 16) return false;
        for (auto channel = stream->cbegin(); channel != stream->cend(); ++channel)
            if (!Text(channel.key(), 2048) || !channel->valid()) return false;
    }
    if (scene.maxClients < 1 || scene.maxClients > 2 || scene.controls.size() > 128) return false;
    for (auto it = scene.controls.cbegin(); it != scene.controls.cend(); ++it)
        if (!Text(it.key(), 2048) || !Text(it.value(), 2048)) return false;
    if (scene.fields.size() > DraftLimit || scene.favorites.size() > DraftLimit ||
        scene.reports.size() > DraftLimit || scene.groups.size() > 256)
        return false;
    for (auto it = scene.fields.cbegin(); it != scene.fields.cend(); ++it) {
        const auto& p = it.value();
        if (!Text(it.key(), 2048) || (p.initial && (p.initial->isNull() || p.initial->size() > 2048)) ||
            (p.fixed && (p.fixed->isNull() || p.fixed->size() > 2048)) || (p.fixedEnabled && !p.fixed))
            return false;
    }
    const auto keys = [](const QStringList& entries) {
        QSet<QString> seen;
        for (const auto& entry : entries) {
            if (!Text(entry, 2048) || seen.contains(entry)) return false;
            seen.insert(entry);
        }
        return true;
    };
    int memberships = 0;
    for (auto it = scene.groups.cbegin(); it != scene.groups.cend(); ++it) {
        if (!Text(it.key(), 128) || it.value().size() > DraftLimit) return false;
        memberships += int(it.value().size());
        if (memberships > DraftLimit || !keys(it.value())) return false;
    }
    for (auto it = scene.reports.cbegin(); it != scene.reports.cend(); ++it)
        if (!Text(it.key(), 2048)) return false;
    return keys(scene.favorites);
}

QByteArray Encode(const Scenario& scene)
{
    QJsonArray fields, groups, reports;
    for (auto it = scene.fields.cbegin(); it != scene.fields.cend(); ++it) {
        const auto& policy = it.value();
        QJsonObject field{{"key", it.key()}, {"fixedEnabled", policy.fixedEnabled},
            {"allowWrite", policy.allowWrite}, {"confirmPrecision", policy.confirmPrecision}};
        if (policy.initial) field.insert("initial", *policy.initial);
        if (policy.fixed) field.insert("fixed", *policy.fixed);
        fields.append(field);
    }
    for (auto it = scene.groups.cbegin(); it != scene.groups.cend(); ++it)
        groups.append(QJsonObject{{"name", it.key()}, {"members", QJsonArray::fromStringList(it.value())}});
    for (auto it = scene.reports.cbegin(); it != scene.reports.cend(); ++it)
        reports.append(QJsonObject{{"key", it.key()}, {"enabled", it.value()}});
    const auto& identity = scene.identity;
    const QJsonObject model{{"sourceFile", scene.sourceFile}, {"sha256", QString::fromLatin1(identity.sha256)},
        {"ied", identity.target.ied}, {"accessPoint", identity.target.accessPoint}, {"serverPath", identity.target.serverPath}};
    QJsonObject network{{"address", "127.0.0.1"}, {"port", int(scene.loopbackPort)}};
    const int version = !scene.generators.isEmpty() ? 4 : !scene.sv.isEmpty() ? 3 :
        scene.maxClients != 1 || !scene.controls.isEmpty() ? 2 : 1;
    const bool extended = version >= 2;
    if (extended) network.insert("maxClients", scene.maxClients);
    QJsonObject root{{"format", Format}, {"schemaVersion", version}, {"modelVersion", ModelVersion},
        {"profile", ProtocolProfile}, {"name", scene.name}, {"model", model},
        {"network", network},
        {"fields", fields}, {"groups", groups}, {"favorites", QJsonArray::fromStringList(scene.favorites)},
        {"reports", reports}};
    if (extended) {
        QJsonArray controls;
        for (auto it = scene.controls.cbegin(); it != scene.controls.cend(); ++it)
            controls.append(QJsonObject{{"control", it.key()}, {"feedback", it.value()}});
        root.insert("controls", controls);
    }
    if (!scene.sv.isEmpty()) {
        QJsonArray streams;
        for (auto stream = scene.sv.cbegin(); stream != scene.sv.cend(); ++stream) {
            QJsonArray channels;
            for (auto it = stream->cbegin(); it != stream->cend(); ++it) {
                const auto& wave = it.value();
                const auto mode = wave.mode == SvWaveform::Mode::Fixed ? "fixed" :
                    wave.mode == SvWaveform::Mode::Peak ? "peak" : "rms";
                channels.append(QJsonObject{{"key", it.key()}, {"mode", mode}, {"unit", wave.unit},
                    {"unitsPerCode", wave.unitsPerCode}, {"amplitude", wave.amplitude},
                    {"phaseDegrees", wave.phaseDegrees}, {"quality", wave.quality}});
            }
            streams.append(QJsonObject{{"key", stream.key()}, {"channels", channels}});
        }
        root.insert("sv", QJsonObject{{"frequencyHz", SvScheduler::FrequencyHz},
            {"samplesPerSecond", SvScheduler::SamplesPerSecond}, {"asduPerFrame", 1}, {"streams", streams}});
    }
    if (version == 4) {
        QJsonArray generators;
        for (auto it = scene.generators.cbegin(); it != scene.generators.cend(); ++it)
            generators.append(QJsonObject{{"key", it.key()}, {"mode", int(it->mode)}, {"low", it->low},
                {"high", it->high}, {"steps", it->steps}, {"seed", double(it->seed)}});
        root.insert("generators", generators);
    }
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool Members(const QJsonValue& array, QStringList& out)
{
    if (!array.isArray() || array.toArray().size() > DraftLimit) return false;
    for (const auto& item : array.toArray()) {
        if (!item.isString()) return false;
        out.push_back(item.toString());
    }
    return true;
}

QString Decode(const QByteArray& bytes, Scenario& scene, Scl::TaskControl* task)
{
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    const auto root = document.object();
    if (error.error != QJsonParseError::NoError || !document.isObject() || root["format"] != Format)
        return QStringLiteral("scene-invalid-json-or-format");
    const int version = root["schemaVersion"].toInt();
    if ((version < 1 || version > 4) || root["modelVersion"] != ModelVersion || root["profile"] != ProtocolProfile)
        return QStringLiteral("scene-version-or-profile-unsupported");

    const auto model = root["model"].toObject();
    const auto network = root["network"].toObject();
    const int port = network["port"].toInt(-1);
    const int expectedSize = version == 4 && !root.contains("sv") ? 13 : 10 + version;
    if (root.size() != expectedSize || (version >= 2 && !root["controls"].isArray()) ||
        model.size() != 5 || network.size() != (version == 1 ? 2 : 3) || network["address"] != "127.0.0.1" ||
        port < 1024 || port > 65535 || !root["fields"].isArray() || !root["groups"].isArray() ||
        !root["reports"].isArray() || !Members(root["favorites"], scene.favorites))
        return QStringLiteral("scene-invalid-shape");

    scene.name = root["name"].toString();
    scene.sourceFile = model["sourceFile"].toString();
    scene.identity = {model["sha256"].toString().toLatin1(),
                      {model["ied"].toString(), model["accessPoint"].toString(), model["serverPath"].toString()}};
    scene.loopbackPort = quint16(port);
    scene.maxClients = version == 1 ? 1 : network["maxClients"].toInt(-1);
    if (!HeaderValid(scene)) return QStringLiteral("scene-invalid-header");

    const auto fields = root["fields"].toArray();
    const auto groups = root["groups"].toArray();
    const auto reports = root["reports"].toArray();
    if (fields.size() > DraftLimit || reports.size() > DraftLimit || groups.size() > 256)
        return QStringLiteral("scene-budget");
    for (const auto& value : fields) {
        Scl::checkpoint(task);
        const auto obj = value.toObject();
        const auto key = obj["key"].toString();
        const bool initial = obj.contains("initial"), fixed = obj.contains("fixed");
        if (obj.size() != 4 + int(initial) + int(fixed) || scene.fields.contains(key) ||
            !obj["fixedEnabled"].isBool() || !obj["allowWrite"].isBool() || !obj["confirmPrecision"].isBool() ||
            (initial && !obj["initial"].isString()) || (fixed && !obj["fixed"].isString()))
            return QStringLiteral("scene-invalid-field");
        FieldPolicy policy;
        if (initial) policy.initial = obj["initial"].toString();
        if (fixed) policy.fixed = obj["fixed"].toString();
        policy.fixedEnabled = obj["fixedEnabled"].toBool();
        policy.allowWrite = obj["allowWrite"].toBool();
        policy.confirmPrecision = obj["confirmPrecision"].toBool();
        scene.fields.insert(key, std::move(policy));
    }
    for (const auto& value : groups) {
        Scl::checkpoint(task);
        const auto obj = value.toObject();
        const auto name = obj["name"].toString();
        QStringList members;
        if (obj.size() != 2 || scene.groups.contains(name) || !Members(obj["members"], members))
            return QStringLiteral("scene-invalid-group");
        scene.groups.insert(name, std::move(members));
    }
    for (const auto& value : reports) {
        Scl::checkpoint(task);
        const auto obj = value.toObject();
        const auto key = obj["key"].toString();
        if (obj.size() != 2 || scene.reports.contains(key) || !obj["enabled"].isBool())
            return QStringLiteral("scene-invalid-report");
        scene.reports.insert(key, obj["enabled"].toBool());
    }
    const auto controls = root["controls"].toArray();
    if (controls.size() > 128) return QStringLiteral("scene-control-budget");
    for (const auto& value : controls) {
        const auto obj = value.toObject();
        const auto key = obj["control"].toString();
        if (obj.size() != 2 || scene.controls.contains(key)) return QStringLiteral("scene-invalid-control");
        scene.controls.insert(key, obj["feedback"].toString());
    }
    if (version == 3 || (version == 4 && root.contains("sv"))) {
        const auto sv = root["sv"].toObject();
        const auto streams = sv["streams"].toArray();
        if (sv.size() != 4 || sv["frequencyHz"] != SvScheduler::FrequencyHz ||
            sv["samplesPerSecond"] != SvScheduler::SamplesPerSecond || sv["asduPerFrame"] != 1 ||
            streams.isEmpty() || streams.size() > 64) return "scene-sv-profile";
        for (const auto& entry : streams) {
            Scl::checkpoint(task);
            const auto stream = entry.toObject();
            const auto key = stream["key"].toString();
            const auto channels = stream["channels"].toArray();
            if (stream.size() != 2 || scene.sv.contains(key) || channels.isEmpty() || channels.size() > 16)
                return "scene-sv-stream";
            auto& settings = scene.sv[key];
            for (const auto& item : channels) {
                const auto obj = item.toObject();
                const auto member = obj["key"].toString();
                const auto mode = obj["mode"].toString();
                if (obj.size() != 7 || settings.contains(member) || !obj["amplitude"].isDouble() ||
                    !obj["phaseDegrees"].isDouble() || !obj["unitsPerCode"].isDouble() ||
                    (mode != "fixed" && mode != "peak" && mode != "rms")) return "scene-sv-channel";
                const auto kind = mode == "fixed" ? SvWaveform::Mode::Fixed :
                    mode == "peak" ? SvWaveform::Mode::Peak : SvWaveform::Mode::Rms;
                settings.insert(member, {kind, obj["unit"].toString(), obj["unitsPerCode"].toDouble(),
                    obj["amplitude"].toDouble(), obj["phaseDegrees"].toDouble(), obj["quality"].toInt(-1)});
            }
        }
    }
    if (version == 4) {
        const auto generators = root["generators"].toArray();
        if (generators.isEmpty() || generators.size() > 200) return "scene-generators";
        for (const auto& entry : generators) {
            const auto obj = entry.toObject();
            const auto key = obj["key"].toString();
            const auto seed = obj["seed"].toDouble(-1);
            const int low = obj["low"].toInt(), high = obj["high"].toInt();
            if (obj.size() != 6 || scene.generators.contains(key) || obj["low"] != low ||
                obj["high"] != high || seed < 0 || seed > UINT32_MAX || seed != quint32(seed))
                return "scene-generator-shape";
            scene.generators.insert(key, {Generator::Mode(obj["mode"].toInt(-1)), low, high,
                obj["steps"].toInt(-1), quint32(seed)});
        }
    }
    return ShapeValid(scene) ? QString() : QStringLiteral("scene-invalid-shape");
}

QString CanonicalPath(const QString& path)
{
    if (path.isEmpty()) return {};
    const QFileInfo info(path);
    if (!info.fileName().endsWith(SceneSuffix, Qt::CaseInsensitive) ||
        info.fileName().contains(':') || info.isSymLink()) return {};
    const auto directory = QFileInfo(info.absolutePath()).canonicalFilePath();
    return directory.isEmpty() ? QString() : QDir(directory).filePath(info.fileName());
}

QByteArray Hash(const QByteArray& bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}

ReadSceneResult Read(const QString& path, Scl::TaskControl* task)
{
    Scl::checkpoint(task);
    QFile file(path);
    if (!QFileInfo(file).isFile() || !file.open(QIODevice::ReadOnly)) return {QStringLiteral("scene-open-failed"), {}, {}};
    if (file.size() > FileLimit) return {QStringLiteral("scene-byte-budget"), {}, {}};
    const auto bytes = file.read(FileLimit + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > FileLimit || !file.atEnd())
        return {QStringLiteral("scene-read-failed-or-limited"), {}, {}};
    Scenario scene;
    const auto error = Decode(bytes, scene, task);
    Scl::checkpoint(task);
    if (!error.isEmpty()) return {error, {}, {}};
    return {{}, std::move(scene), SceneRevision{path, Hash(bytes)}};
}
} // namespace

bool Generator::valid() const
{
    return int(mode) >= 0 && int(mode) <= int(Mode::Random) && seed <= INT32_MAX && low < high && steps >= 2 && steps <= 10000;
}

qint32 Generator::at(quint64 index) const
{
    const auto position = qint64(index % steps);
    const auto span = qint64(high) - low;
    switch (mode) {
    case Mode::Periodic: return position < steps / 2 ? low : high;
    case Mode::Step: return index < quint64(steps) ? low : high;
    case Mode::Increasing: return low + span * position / (steps - 1);
    case Mode::Decreasing: return high - span * position / (steps - 1);
    case Mode::Random: {
        // A counter-based sequence gives the same sample after replay or restart.
        quint32 word = seed + quint32(index) * 0x9e3779b9u;
        word ^= word >> 16;
        word *= 0x7feb352du;
        word ^= word >> 15;
        return low + qint64(quint64(word) % (quint64(span) + 1));
    }
    }
    return low;
}

PreparedScenario PrepareScenario(const Scenario& scene, const Model& model, Scl::TaskControl* task)
{
    Scl::checkpoint(task);
    if (!(scene.identity == model.identity)) return {QStringLiteral("scene-model-mismatch"), {}};
    if (!model.complete() || !HeaderValid(scene) || !ShapeValid(scene))
        return {QStringLiteral("scene-invalid-or-model-incomplete"), {}};
    if (!scene.sv.isEmpty()) {
        SvScheduler check({});
        check.Load(model, scene);
        for (auto it = scene.sv.cbegin(); it != scene.sv.cend(); ++it) {
            Scl::checkpoint(task);
            const auto& states = check.states();
            const auto found = std::find_if(states.begin(), states.end(), [&](const auto& s) { return s.plan.key == it.key(); });
            if (found == states.end() || !found->plan.error.isEmpty()) return {"scene-sv-stream-unbound", {}};
            for (auto channel = it->cbegin(); channel != it->cend(); ++channel) {
                const auto& members = found->plan.channels;
                if (std::none_of(members.begin(), members.end(), [&](const auto& c) { return c.key == channel.key(); }))
                    return {"scene-sv-channel-unbound", {}};
            }
        }
    }
    for (auto it = scene.generators.cbegin(); it != scene.generators.cend(); ++it) {
        Scl::checkpoint(task);
        const auto slot = model.slotsByKey.value(it.key(), NoSlot);
        if (slot < 0) return {"scene-generator-unbound", {}};
        const auto& field = model.fields[slot];
        if (field.basicType != "INT32" || field.protocolOwned || !QStringList{"SP","ST","MX"}.contains(field.fc) ||
            scene.fields.value(it.key()).fixedEnabled) return {"scene-generator-ineligible", {}};
    }
    PreparedScenario prepared;
    for (auto it = scene.fields.cbegin(); it != scene.fields.cend(); ++it) {
        Scl::checkpoint(task);
        const auto slot = model.slotsByKey.value(it.key(), NoSlot);
        if (slot == NoSlot) return {QStringLiteral("scene-field-unbound"), {}};
        const auto& field = model.fields[slot];
        const auto& policy = it.value();
        if ((field.protocolOwned || (field.cdc == "SPC" && field.fc == "CF")) &&
            (policy.initial || policy.fixed || policy.allowWrite || policy.fixedEnabled))
            return {QStringLiteral("scene-protocol-owned-field"), {}};
        if (policy.allowWrite && (field.fc != "SP" || field.type.kind == ValueKind::Unsupported))
            return {QStringLiteral("scene-write-policy-ineligible"), {}};
        PreparedField entry;
        entry.slot = slot;
        entry.fixedEnabled = policy.fixedEnabled;
        const auto parse = [&](const std::optional<QString>& input, std::optional<Value>& output) {
            if (!input) return true;
            auto typed = ParseValue(field.type, *input);
            if (!typed.error.isEmpty() || (typed.precisionChanged && !policy.confirmPrecision)) return false;
            output = std::move(typed.value);
            return true;
        };
        if (!parse(policy.initial, entry.initial) || !parse(policy.fixed, entry.fixed))
            return {QStringLiteral("scene-policy-invalid-value"), {}};
        prepared.fields.push_back(std::move(entry));
    }
    const auto bound = [&](const QStringList& keys) {
        for (const auto& key : keys) {
            Scl::checkpoint(task);
            if (!model.slotsByKey.contains(key)) return false;
        }
        return true;
    };
    if (!bound(scene.favorites)) return {QStringLiteral("scene-favorite-unbound"), {}};
    for (const auto& group : scene.groups)
        if (!bound(group)) return {QStringLiteral("scene-group-unbound"), {}};
    QHash<QString, bool> reports;
    if (!scene.reports.isEmpty()) {
        for (const auto& block : model.blocks) {
            Scl::checkpoint(task);
            if (block.kind == ControlBlock::Kind::Report && block.instanceOrdinal)
                reports.insert(block.key, block.eligible);
        }
    }
    for (auto it = scene.reports.cbegin(); it != scene.reports.cend(); ++it) {
        Scl::checkpoint(task);
        if (!reports.contains(it.key()) || (it.value() && !reports.value(it.key())))
            return {QStringLiteral("scene-report-ineligible"), {}};
    }
    QSet<QString> feedbacks;
    for (auto it = scene.controls.cbegin(); it != scene.controls.cend(); ++it) {
        Scl::checkpoint(task);
        const auto control = model.slotsByKey.value(it.key(), NoSlot);
        const auto feedback = model.slotsByKey.value(it.value(), NoSlot);
        if (control < 0 || feedback < 0 || feedbacks.contains(it.value())) return {QStringLiteral("scene-control-unbound-or-conflict"), {}};
        const auto& c = model.fields[control];
        const auto& f = model.fields[feedback];
        if (c.cdc != "SPC" || c.fc != "CF" || c.attributePath != "ctlModel" ||
            f.fc != "ST" || f.type.kind != ValueKind::Boolean || f.arrayIndex >= 0)
            return {QStringLiteral("scene-control-ineligible"), {}};
        feedbacks.insert(it.value());
    }
    return prepared;
}

ReadSceneResult ReadScenario(const QString& path, Scl::TaskControl* task)
{
    try {
        const auto canonical = CanonicalPath(path);
        return canonical.isEmpty() ? ReadSceneResult{QStringLiteral("scene-path-invalid"), {}, {}} : Read(canonical, task);
    } catch (const Scl::TaskCancelled&) {
        return {QStringLiteral("cancelled"), {}, {}};
    }
}

ReadSceneResult SaveScenario(const QString& path, const Scenario& scene, const Model& model,
                             const std::optional<SceneRevision>& expected, Scl::TaskControl* task)
{
    const auto fail = [](const QString& code) { return ReadSceneResult{code, {}, {}}; };
    try {
        Scl::checkpoint(task);
        const auto canonical = CanonicalPath(path);
        if (canonical.isEmpty()) return fail(QStringLiteral("scene-path-invalid"));
        const auto prepared = PrepareScenario(scene, model, task);
        if (!prepared.error.isEmpty()) return fail(prepared.error);
        const auto bytes = Encode(scene);
        if (bytes.size() > FileLimit) return fail(QStringLiteral("scene-byte-budget"));
        QLockFile lock(canonical + QStringLiteral(".lock"));
        if (!lock.tryLock(0)) return fail(QStringLiteral("scene-lock-busy"));

        if (expected) {
            const auto current = ReadScenario(canonical, task);
            if (!current.revision || expected->path != canonical || current.revision->sha256 != expected->sha256)
                return fail(current.error == "cancelled" ? current.error : QStringLiteral("scene-revision-conflict"));
            QSaveFile file(canonical);
            file.setDirectWriteFallback(false);
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
                return fail(QStringLiteral("scene-stage-failed"));
            const auto beforeCommit = ReadScenario(canonical, task);
            if (!beforeCommit.revision || beforeCommit.revision->sha256 != expected->sha256)
                return fail(beforeCommit.error == "cancelled" ? beforeCommit.error : QStringLiteral("scene-revision-conflict"));
            Scl::checkpoint(task);
            if (!file.commit()) return fail(QStringLiteral("scene-commit-failed"));
        } else {
            if (QFileInfo::exists(canonical) || QFileInfo(canonical).isSymLink())
                return fail(QStringLiteral("scene-destination-exists"));
            QTemporaryFile file(QFileInfo(canonical).absoluteDir().filePath(QStringLiteral(".iedsim-XXXXXX")));
            if (!file.open() || file.write(bytes) != bytes.size() || !file.flush())
                return fail(QStringLiteral("scene-stage-failed"));
            Scl::checkpoint(task);
            if (!file.rename(canonical))
                return fail(QFileInfo::exists(canonical) ? QStringLiteral("scene-destination-exists") :
                    QStringLiteral("scene-commit-failed"));
            file.setAutoRemove(false);
        }
        return {{}, scene, SceneRevision{canonical, Hash(bytes)}};
    } catch (const Scl::TaskCancelled&) {
        return fail(QStringLiteral("cancelled"));
    }
}

} // namespace iec61850sim::iedsim
