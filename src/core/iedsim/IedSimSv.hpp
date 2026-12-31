#pragma once

#include "IedSimScenario.hpp"
#include "../../iec61850/sv/SvFrame.hpp"
#include <functional>

namespace iec61850sim::iedsim {

struct SvChannel {
    QString key, qualityKey;
    SvWaveform waveform;
};

struct SvPlan {
    QString key, dataSet, error;
    SvLayout layout;
    QVector<SvChannel> channels;
};

struct SvStatus {
    SvPlan plan;
    QString fault;
    bool checked = false, active = false, pending = false;
    quint64 generation = 0, waveformRevision = 0, frames = 0, missed = 0;
    quint64 late = 0, saturated = 0, failures = 0, sampleIndex = 0;
    qint64 maxLateNs = 0;
    QVector<SvCode> codes;
    QByteArray latest;
};

class SvScheduler final {
public:
    static constexpr int FrequencyHz = 50;
    static constexpr int SamplesPerSecond = 4000;
    static constexpr int SamplesPerCycle = SamplesPerSecond / FrequencyHz;
    static constexpr qint64 PeriodNs = 1000000000 / SamplesPerSecond;
    using Sink = std::function<bool(const QByteArray&)>;
    explicit SvScheduler(Sink sink);
    void Load(const Model&, const Scenario&);
    QString Check(const QString& key);
    QString Start(const QString& key, quint64 generation);
    QString Queue(const QString& key, quint64 generation, const SvSettings&);
    QString Tick(const QString& key, quint64 generation, qint64 nowNs);
    QString Advance(const QString& key, quint64 generation, int count, Scl::TaskControl* = nullptr);
    bool Stop(const QString& key, quint64 generation);
    void StopAll();
    const auto& states() const { return m_states; }
    bool active() const { return !m_streams.isEmpty(); }
    bool limited() const { return m_limited; }

private:
    struct Stream {
        SvFrame frame;
        QVector<SvCode> codes;
        QVector<SvWaveform> pending;
        qint64 lastNs = -1;
        int consecutiveSkips = 0;
    };
    int Find(const QString& key) const;
    QString Sample(int index, qint64 nowNs);
    QString Fault(int index, const QString& error);
    Sink m_sink;
    QVector<SvStatus> m_states;
    QMap<int, Stream> m_streams;
    quint64 m_generation = 0;
    bool m_limited = false;
};

} // namespace iec61850sim::iedsim
