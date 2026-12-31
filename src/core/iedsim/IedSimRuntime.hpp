#pragma once

#include "IedSimScenario.hpp"
#include <QUuid>
#include <QSet>
#include <functional>

namespace iec61850sim::iedsim {

struct RuntimeIdentity {
    QUuid instance;
    quint64 epoch = 0;
    bool operator==(const RuntimeIdentity& other) const {
        return instance == other.instance && epoch == other.epoch;
    }
};
struct ViewRevision {
    RuntimeIdentity run;
    quint64 commit = 0;
    bool operator==(const ViewRevision& other) const { return run == other.run && commit == other.commit; }
};

struct ValueRecord {
    Value value;
    ValueSource source = ValueSource::Missing;
    std::optional<Quality> quality;
    QDateTime sourceUtc;
    std::optional<qint64> observedMonotonicMs;
    quint64 revision = 0;
    bool forced = false;
};

struct Edit {
    QString key;
    quint64 expectedRevision = 0;
    std::optional<QString> value;
    std::optional<Quality> quality;
    std::optional<QDateTime> sourceTime;
    std::optional<bool> forced;
    bool overrideForced = false;
    bool confirmPrecision = false;
};

struct CommitClock {
    QDateTime utc;
    qint64 monotonicMs = -1;
};
struct EditResult {
    QString key, error;
};
struct Change {
    SlotId slot;
    ValueRecord record;
    bool valueChanged, qualityChanged, updated;
};
struct CommitResult {
    ViewRevision revision;
    QString error;
    QVector<EditResult> items;
    QVector<Change> changes;
};

struct Query {
    QString text, fc;
    int cursor = 0;
    int count = 100;
    int scanLimit = 4096;
    std::optional<ViewRevision> expected;
    QString exactKey, group;
    bool favoritesOnly = false;
};
struct Row {
    SlotId slot;
    ValueRecord value;
};
struct Page {
    ViewRevision revision;
    QVector<Row> rows;
    QString error;
    int next = 0;
    bool exhausted = false;
    bool stale = false;
};
struct FixedResult {
    CommitResult commit;
    int next = 0;
    bool exhausted = false;
};

// One owner thread. An immutable model may be read by workers. Values, edits,
// paging and fixed steps are confined to the owner; outputs are value DTOs.
class Runtime {
public:
    using ValueValidator = std::function<QString(SlotId, const Value&)>;
    QString Load(std::shared_ptr<const Model>, const Scenario&, Scl::TaskControl* = nullptr);
    bool Start();
    void SetCommitObserver(std::function<void(const CommitResult&, const CommitClock&)> observer) {
        m_observer = std::move(observer);
    }
    void Stop();
    bool running() const { return m_running; }
    ViewRevision revision() const { return {m_identity, m_commit}; }
    const std::shared_ptr<const Model>& model() const { return m_model; }
    const Scenario& scenario() const { return m_scenario; }

    Page QueryValues(const Query&, Scl::TaskControl* = nullptr) const;
    const ValueRecord* Record(SlotId slot) const;
    CommitResult Submit(RuntimeIdentity, const QVector<Edit>&, const CommitClock&, const ValueValidator& = {});
    CommitResult Generate(RuntimeIdentity, const QString& key, quint64 expectedRevision, const CommitClock&, const ValueValidator& = {});
    CommitResult SubmitMms(RuntimeIdentity, SlotId, const QString&, const CommitClock&, const ValueValidator&);
    CommitResult SubmitControl(RuntimeIdentity, const QString& controlKey, bool value, const CommitClock&, const ValueValidator&);
    FixedResult ApplyFixed(RuntimeIdentity, int cursor, int limit, const CommitClock&, const ValueValidator& = {});

private:
    static constexpr int BatchLimit = 200;
    bool ClockValid(const CommitClock&) const;
    CommitResult SubmitImpl(RuntimeIdentity, const QVector<Edit>&, const CommitClock&, ValueSource, const ValueValidator&);
    void Publish(CommitResult&, const CommitClock&);
    std::shared_ptr<const Model> m_model;
    Scenario m_scenario;
    QVector<ValueRecord> m_values;
    QVector<PreparedField> m_fixed;
    QSet<QString> m_favoriteKeys;
    QHash<QString, quint64> m_generatorSteps;
    QHash<QString, QSet<QString>> m_groupKeys;
    RuntimeIdentity m_identity;
    quint64 m_commit = 0;
    qint64 m_monotonic = -1;
    bool m_running = false;
    std::function<void(const CommitResult&, const CommitClock&)> m_observer;
};

} // namespace iec61850sim::iedsim
