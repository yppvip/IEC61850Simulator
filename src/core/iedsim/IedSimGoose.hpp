#pragma once

#include "IedSimRuntime.hpp"
#include "../../iec61850/goose/GooseFrame.hpp"

namespace iec61850sim::iedsim {

struct GooseStatus {
    GoosePlan plan;
    QString fault;
    bool checked = false, active = false;
    bool checkedTest = false, checkedSimulation = false;
    quint64 generation = 0, frames = 0, late = 0, failures = 0, commit = 0;
    GooseFrame frame;
    QByteArray latest;
};

// The owner thread drives the clock. The transport must return synchronously
// and cannot retain references to a frame or enter the runtime.
struct GooseTransport {
    std::function<bool()> available;
    std::function<bool(const QByteArray&)> send;
};

class GooseScheduler final {
public:
    GooseScheduler(Runtime& runtime, GooseTransport transport);
    void Load();
    QString Check(const QString& key, bool test, bool simulation);
    QString Start(const QString& key, quint64 generation, const CommitClock&);
    bool Stop(const QString& key, quint64 generation);
    void StopAll();
    bool active() const { return !m_running.isEmpty(); }
    void Pump(const CommitClock&);
    void Committed(const CommitResult&, const CommitClock&);
    const auto& states() const { return m_states; }
    bool limited() const { return m_limited; }

private:
    struct Stream {
        RuntimeIdentity run;
        qint64 due = 0;
        int interval = 0;
    };
    int Find(const QString&) const;
    void Fault(int index, const QString&);
    void EmitFrame(int index, const CommitClock&, bool changed);
    Runtime& m_runtime;
    GooseTransport m_transport;
    QVector<GooseStatus> m_states;
    QMap<int, Stream> m_running;
    QMap<int, ViewRevision> m_checks;
    quint64 m_generation = 0;
    bool m_limited = false;
};

} // namespace iec61850sim::iedsim
