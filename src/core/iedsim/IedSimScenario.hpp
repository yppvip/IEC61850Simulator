#pragma once

#include "IedSimModel.hpp"
#include "IedSimSvWaveform.hpp"
#include <optional>

namespace iec61850sim::iedsim {

inline constexpr auto SceneSuffix = ".iedsim.json";

struct FieldPolicy {
    std::optional<QString> initial, fixed;
    bool fixedEnabled = false;
    bool allowWrite = false; // Persisted SP intent, checked against the active MMS service profile.
    bool confirmPrecision = false;
};

struct Generator {
    enum class Mode { Periodic, Step, Increasing, Decreasing, Random };
    Mode mode = Mode::Periodic;
    qint32 low = 0, high = 1;
    int steps = 2;
    quint32 seed = 0;
    bool valid() const;
    qint32 at(quint64 index) const;
};

struct Scenario {
    ModelIdentity identity;
    QString sourceFile;
    QString name;
    quint16 loopbackPort = 18102;
    int maxClients = 1;
    QMap<QString, FieldPolicy> fields;
    QMap<QString, QStringList> groups;
    QStringList favorites;
    QMap<QString, bool> reports;
    QMap<QString, SvSettings> sv;
    QMap<QString, Generator> generators;
    QMap<QString, QString> controls; // Exact CF ctlModel key -> explicit Boolean ST feedback key.
};

struct PreparedField {
    SlotId slot = NoSlot;
    std::optional<Value> initial, fixed;
    bool fixedEnabled = false;
};

struct PreparedScenario {
    QString error;
    QVector<PreparedField> fields;
};

// Worker-only validation and persistence. Successful reads return a token for
// an explicitly requested replacement. A different path uses exclusive Save As.
PreparedScenario PrepareScenario(const Scenario&, const Model&, Scl::TaskControl* = nullptr);

struct SceneRevision {
    QString path;
    QByteArray sha256;
};
struct ReadSceneResult {
    QString error;
    std::optional<Scenario> scenario;
    std::optional<SceneRevision> revision;
};
ReadSceneResult ReadScenario(const QString&, Scl::TaskControl* = nullptr);
ReadSceneResult SaveScenario(const QString&, const Scenario&, const Model&,
                            const std::optional<SceneRevision>& expected = {},
                            Scl::TaskControl* = nullptr);

} // namespace iec61850sim::iedsim
