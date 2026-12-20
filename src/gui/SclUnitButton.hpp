#pragma once
#include "SclUnitPresentation.hpp"
#include "SclReferenceMenu.hpp"
#include <QToolButton>

namespace iec61850sim {
class SclUnitButton final : public QToolButton {
    Q_OBJECT
public:
    explicit SclUnitButton(QWidget* parent = nullptr);
    void Set(std::shared_ptr<const SclSnapshot>, std::shared_ptr<const SclUnitPresentation>,
             QAbstractItemView* sourceView, std::function<bool()> current, bool allowRevision = true);
    void Clear();
signals:
    void OpenEvidence(int node, const QString& label);
    void OpenTrace(std::shared_ptr<const SclReferenceTraceSelection>);
    void Revise(std::shared_ptr<const SclSnapshot>, std::shared_ptr<const SclUnitEvidence>);
};
}
