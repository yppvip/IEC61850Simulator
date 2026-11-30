#pragma once
#include "SclAnalysisService.hpp"
#include "SclUnitQuerySession.hpp"
#include "SclSourcePatch.hpp"
#include <QJsonObject>
#include <QMutex>
#include <optional>

namespace iec61850sim {
// Supplied engineering constraints are separate from XML valImport. The prototype
// CLI never supplies these for external projects. Tests use self-authored evidence.
struct SclEditDeviceConstraints {
    std::shared_ptr<const Scl::Document> document;
    QByteArray sha256;
    SclMmsScope scope;
    QString evidence;
    QStringList siLiterals, multiplierLiterals;
};
struct SclUnitEditCommand {
    std::shared_ptr<const Scl::Document> identityDocument;
    QByteArray sha256;
    SclMmsRequest target;
    std::optional<QString> siLiteral, multiplierLiteral;
    QString reason, basis;
    // Only restricts output. A non-instance suggestion cannot become an importable edit.
    QString proposalOnlyReason, proposalContext;
};
struct SclUnitEditTarget {
    SclUnitEditCommand command;
    SclEditDeviceConstraints constraints;
    SclUnitEvidence unit;
    QString label;
    QStringList siOptions, multiplierOptions;
    QString error;
};
// Worker-only. Canonicalizes an evidenced object, bounded to 100,000 visits.
SclUnitEditTarget PrepareSclUnitEditTarget(const std::shared_ptr<const SclSnapshot>&,
    const SclUnitEvidence&, Scl::TaskControl*);
struct SclEditImpact {
    bool complete = false;
    int workUsed = 0;
    QList<Scl::NodeId> changedValues, members, controls, manualReview, templateUsers;
    QList<Scl::NodeId> insertionParents; // Existing DAI identities; no original Val exists.
    QHash<Scl::NodeId,QString> labels;
    QStringList limitations;
};
struct SclEditPreview {
    quint64 revision = 0;
    SclUnitEditCommand command;
    std::optional<SclUnitEvidence> before, after;
    SclEditImpact impact;
    std::vector<Scl::SourcePatch> patches;
    std::shared_ptr<const SclSnapshot> draft;
    QStringList blockers;
    bool validated = false, changed = false;
    qint64 impactUs = 0, draftUs = 0;
    QJsonObject proposal;
};
struct SclEditLease { QMutex mutex; bool cancelled = false; };
struct SclEditExport {
    quint64 revision = 0;
    bool sclWritten = false, recordWritten = false;
    QByteArray sha256;
    QString error;
    qint64 workerUs = 0;
};
// Deterministic I/O seams for the isolated prototype's failure/race tests only.
struct SclEditIoProbe {
    enum Stage { BeforeStageWrite, DuringStageWrite, AfterStageWrite, BeforeSourceCheck, BeforePublish, AfterDestinationCheck, BeforeRecord };
    std::function<bool(Stage)> proceed;
};
std::shared_ptr<const SclSnapshot> BuildSclEditSnapshot(QByteArray,const QString& path,Scl::TaskControl* = nullptr);
SclEditPreview BuildSclUnitEdit(const std::shared_ptr<const SclSnapshot>&,const SclUnitEditCommand&,
    const SclEditDeviceConstraints&,quint64 revision,Scl::TaskControl*,int workLimit = 100000);
SclUnitEditCommand ImportSclUnitProposal(const SclSnapshot&,const QJsonObject&,Scl::TaskControl* = nullptr,int workLimit = 100000);
// Worker-only. It revalidates the complete draft/permissions/impact, not just a flag.
SclEditExport ExportSclUnitEdit(const std::shared_ptr<const SclSnapshot>&,const SclEditPreview&,
    const SclEditDeviceConstraints&,const std::shared_ptr<SclEditLease>&,
    const QString& sclPath,const QString& recordPath,Scl::TaskControl* = nullptr,const SclEditIoProbe& = {});
bool SaveSclUnitProposal(const QString& path,const QJsonObject&,QString& error);

// Owner event-loop thread. One worker plus one latest pending build. Original and
// one delivered draft only; undo history holds commands, never old large drafts.
class SclEditSession final : public QObject {
    Q_OBJECT
public:
    explicit SclEditSession(QObject* parent = nullptr);
    ~SclEditSession() override;
    void SetContext(std::shared_ptr<const SclSnapshot>,SclEditDeviceConstraints = {});
    bool Apply(SclUnitEditCommand, bool completeCommand = false);
    bool Undo();
    bool Redo();
    void Cancel();
    bool Export(const QString& sclPath,const QString& recordPath);
    bool SaveProposal(const QString& path);
    quint64 revision() const { return m_revision; }
    std::shared_ptr<const SclEditPreview> preview() const { return m_preview; }
    const SclEditExport& exportResult() const { return m_export; }
signals:
    void Ready();
    void Exported();
    void ProposalSaved(const QString& error);
private:
    void Invalidate();
    void Schedule();
    void Start();
    std::shared_ptr<const SclSnapshot> m_snapshot;
    SclEditDeviceConstraints m_constraints;
    std::vector<SclUnitEditCommand> m_history;
    int m_cursor = 0;
    quint64 m_revision = 0;
    bool m_running = false, m_pending = false;
    std::shared_ptr<Scl::TaskControl> m_control;
    std::shared_ptr<SclEditLease> m_lease;
    std::shared_ptr<const SclEditPreview> m_preview;
    SclEditExport m_export;
};
}
