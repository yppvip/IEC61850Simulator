#pragma once
#include "SclUnitEvidence.hpp"
#include "SclMmsQuery.hpp"
#include "SclReferenceTrace.hpp"

namespace iec61850sim {
struct SclUnitPresentation {
    QString summary, status;
    std::vector<SclMmsDetailField> fields;
    std::vector<SclReferenceValue> references;
    std::vector<std::shared_ptr<const SclUnitEvidence>> editTargets; // Also retained when no Val/reference value exists.
    bool limited = false;
};
QString SclUnitStateText(SclUnitState);
std::shared_ptr<const SclUnitPresentation> PresentSclUnits(const SclSnapshot&,
    const std::vector<SclUnitEvidence>&, bool limited, const QString&, Scl::TaskControl*);
std::shared_ptr<const SclUnitPresentation> DescribeSclUnits(const SclSnapshot&, SclMmsRequest,
    Scl::TaskControl*, int& remainingWork);
SclReferenceTrace TraceSclUnit(const SclSnapshot&, const SclReferenceValue&, Scl::TaskControl*);
}
