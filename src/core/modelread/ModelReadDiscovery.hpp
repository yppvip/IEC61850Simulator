#pragma once

#include "ModelReadConnectionService.hpp"

namespace iec61850sim {

struct DiscoveryTarget {
    ModelReadEndpoint endpoint;
    ModelReadConnectionEvidence evidence;
};

class ModelReadDiscovery final : public QObject {
    Q_OBJECT
public:
    explicit ModelReadDiscovery(QObject* parent = nullptr);
    ~ModelReadDiscovery() override;
    static constexpr int MaxTargets = 32;
    static QVector<DiscoveryTarget> Preview(const ModelReadEndpoint& source, const QString& low,
        const QString& high);
    bool Start(const ModelReadEndpoint& source, const QString& low, const QString& high);
    void Cancel();
    bool Active() const { return bool(m_cancel); }
    const QVector<DiscoveryTarget>& Results() const { return m_results; }
    bool Limited() const { return m_limited; }
    bool Canceled() const { return m_canceled; }

signals:
    void Changed();

private:
    struct Completion { QVector<DiscoveryTarget> targets; bool limited = false; };
    QFutureWatcher<Completion> m_worker;
    std::shared_ptr<std::atomic_bool> m_cancel;
    QVector<DiscoveryTarget> m_results;
    bool m_limited = false;
    bool m_canceled = false;
};

} // namespace iec61850sim
