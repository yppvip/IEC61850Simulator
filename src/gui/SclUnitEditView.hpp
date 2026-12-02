#pragma once
#include "SclEditSession.hpp"
#include <QWidget>
#include <QFutureWatcher>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QHideEvent;

namespace iec61850sim {
class SclSheetHeader;
// All facts shown here belong to the locked original snapshot. The draft is
// consumed only as an edit preview and never published to browse models.
class SclUnitEditView final : public QWidget {
    Q_OBJECT
public:
    explicit SclUnitEditView(QWidget* parent=nullptr);
    ~SclUnitEditView() override;
    void Open(std::shared_ptr<const SclSnapshot>,std::shared_ptr<const SclUnitEvidence>);
    void Clear();
    bool SaveProposal(const QString& path);
    bool ExportCopy(const QString& path);
    SclEditSession* Session() { return &m_session; }
    QString CopyPath() const { return m_copyPath; }
signals:
    void ReturnToSource();
    void OpenCopy(const QString& path);
    void OpenEvidence(int node);
protected:
    void hideEvent(QHideEvent*) override;
private:
    void Prepare();
    void Invalidate();
    void Validate();
    void Render();
    void UpdateActions();
    void SetBusy(bool);
    SclEditSession m_session;
    SclSheetHeader* m_sheet;
    std::shared_ptr<const SclSnapshot> m_snapshot;
    std::shared_ptr<const SclUnitEvidence> m_evidence;
    std::shared_ptr<Scl::TaskControl> m_control;
    SclUnitEditTarget m_target;
    QFutureWatcher<SclUnitEditTarget>* m_prepare;
    quint64 m_epoch=0, m_preparingEpoch=0;
    bool m_pending=false, m_preparing=false, m_busy=false, m_prepared=false;
    int m_applied=0, m_total=0;
    QString m_copyPath, m_pendingCopy;
    QPlainTextEdit* m_targetLabel;
    QLabel* m_status;
    QComboBox *m_si, *m_multiplier;
    QLineEdit *m_reason, *m_basis;
    QTreeWidget* m_details;
    QPushButton *m_validate, *m_undo, *m_redo, *m_proposal, *m_export, *m_open;
};
}
