#pragma once

#include "SclMmsQuery.hpp"
#include "SclUnitEvidence.hpp"

namespace iec61850sim {
struct SclUnitRequest {
    // Only ObjectEvidence (canonical key) and NodeEvidence are accepted.
    // identityDocument is mandatory; all node/key identities are snapshot-local.
    SclMmsRequest target;
    int offset = 0, pageSize = 200, workLimit = 100000;
};
struct SclUnitResult {
    std::shared_ptr<const SclSnapshot> snapshot;
    SclUnitRequest request;
    quint64 requestId = 0;
    qint64 workerUs = 0;
    std::vector<SclUnitEvidence> rows;
    int total = 0, workUsed = 0; // Observed lower bound when limited.
    bool limited = false, hasMore = false;
    QString limitation;
    std::shared_ptr<const SclUnitPresentation> presentation;
};

// Worker-only, no I/O. Resolves targets through existing evidence/type indexes.
SclUnitResult QuerySclUnits(std::shared_ptr<const SclSnapshot>, SclUnitRequest, Scl::TaskControl*);
// Synchronous worker composition. Result does not own a snapshot; caller retains it.
SclUnitResult QuerySclUnits(const SclSnapshot&, SclUnitRequest, Scl::TaskControl*);

// Separate instances for list/selection/evidence/impact consumers. One worker
// and one latest pending request; callers Cancel on hide and clear context on close.
class SclUnitQuerySession final : public QObject {
    Q_OBJECT
public:
    explicit SclUnitQuerySession(QObject* parent = nullptr);
    ~SclUnitQuerySession() override;
    void SetContext(std::shared_ptr<const SclSnapshot>, SclMmsScope scope = {});
    quint64 Query(SclUnitRequest);
    void Cancel();
    std::shared_ptr<const SclUnitResult> result() const { return m_result; }
signals:
    void Ready();
private:
    void Start();
    std::shared_ptr<const SclSnapshot> m_snapshot;
    SclMmsScope m_scope;
    std::optional<SclUnitRequest> m_pending;
    std::shared_ptr<Scl::TaskControl> m_control;
    std::shared_ptr<const SclUnitResult> m_result;
    quint64 m_generation = 0;
};
}
