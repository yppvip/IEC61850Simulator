#include "IedSimScenario.hpp"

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
    const QJsonObject root{{"format", Format}, {"schemaVersion", 1}, {"modelVersion", ModelVersion},
        {"profile", ProtocolProfile}, {"name", scene.name}, {"model", model},
        {"network", QJsonObject{{"address", "127.0.0.1"}, {"port", int(scene.loopbackPort)}}},
        {"fields", fields}, {"groups", groups}, {"favorites", QJsonArray::fromStringList(scene.favorites)},
        {"reports", reports}};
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
    if (root["schemaVersion"] != 1 || root["modelVersion"] != ModelVersion || root["profile"] != ProtocolProfile)
        return QStringLiteral("scene-version-or-profile-unsupported");

    const auto model = root["model"].toObject();
    const auto network = root["network"].toObject();
    const int port = network["port"].toInt(-1);
    if (root.size() != 11 || model.size() != 5 || network.size() != 2 || network["address"] != "127.0.0.1" ||
        port < 1024 || port > 65535 || !root["fields"].isArray() || !root["groups"].isArray() ||
        !root["reports"].isArray() || !Members(root["favorites"], scene.favorites))
        return QStringLiteral("scene-invalid-shape");

    scene.name = root["name"].toString();
    scene.sourceFile = model["sourceFile"].toString();
    scene.identity = {model["sha256"].toString().toLatin1(),
                      {model["ied"].toString(), model["accessPoint"].toString(), model["serverPath"].toString()}};
    scene.loopbackPort = quint16(port);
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

PreparedScenario PrepareScenario(const Scenario& scene, const Model& model, Scl::TaskControl* task)
{
    Scl::checkpoint(task);
    if (!(scene.identity == model.identity)) return {QStringLiteral("scene-model-mismatch"), {}};
    if (!model.complete() || !HeaderValid(scene) || !ShapeValid(scene))
        return {QStringLiteral("scene-invalid-or-model-incomplete"), {}};
    PreparedScenario prepared;
    for (auto it = scene.fields.cbegin(); it != scene.fields.cend(); ++it) {
        Scl::checkpoint(task);
        const auto slot = model.slotsByKey.value(it.key(), NoSlot);
        if (slot == NoSlot) return {QStringLiteral("scene-field-unbound"), {}};
        const auto& field = model.fields[slot];
        const auto& policy = it.value();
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
