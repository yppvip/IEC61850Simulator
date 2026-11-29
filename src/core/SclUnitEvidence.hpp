#pragma once

#include "SclObjectEvidence.hpp"
#include "SclUnitRules.hpp"
#include <optional>

namespace iec61850sim {
enum class SclUnitState { Missing, Resolved, Compatible, Ambiguous, Invalid, Blocked, Unsupported, RuleDefault, NotApplicable };
enum class SclUnitOrigin { Missing, Instance, Template, RuleDefault };
enum class SclUnitImport { Unknown, DeclaredTrue, DeclaredFalse, Conflict };

struct SclUnitEnumCandidate {
    SclEvidenceSource source;
    QString literal, rawOrdinal;
    std::optional<int> ordinal;
};
struct SclUnitField {
    SclUnitState state = SclUnitState::Missing;
    SclUnitOrigin origin = SclUnitOrigin::Missing;
    bool rawPresent = false, literalMatched = false, ordinalCompatibility = false, candidatesLimited = false;
    QString raw, literal, factor, limitation;
    std::optional<int> ordinal, exponent;
    SclEvidenceSource declaration, instance, value, enumType;
    QList<SclUnitEnumCandidate> candidates;
    QList<SclEvidenceSource> typeLinks, permissionSources, unresolvedSources;
    SclUnitImport importState = SclUnitImport::Unknown;
};
struct SclUnitApplication {
    QString attributePath, fc, rule;
    Scl::UnitValueKind kind = Scl::UnitValueKind::Unsupported;
    bool usesObjectUnits = false; // Angle has its own rule; never adopts amplitude units.
    QList<SclEvidenceSource> declarations;
};
struct SclUnitEvidence {
    QByteArray sha256;
    std::shared_ptr<const Scl::Document> document;
    QString ruleVersion = QStringLiteral("unit-0.1");
    Scl::UnitProfile profile = Scl::UnitProfile::Unconfirmed;
    Scl::UnitValueKind kind = Scl::UnitValueKind::Unsupported;
    SclUnitState state = SclUnitState::Missing;
    Scl::NodeId logicalNode = Scl::NoNode, objectType = Scl::NoNode;
    Scl::NodeId ied = Scl::NoNode, accessPoint = Scl::NoNode, server = Scl::NoNode, logicalDevice = Scl::NoNode;
    Scl::NodeId arrayDeclaration = Scl::NoNode, sourceMember = Scl::NoNode, parentReport = Scl::NoNode;
    QList<Scl::NodeId> sourceReportCandidates;
    Scl::LinkState sourceReportState = Scl::LinkState::Unbound;
    int arrayIndex = -1, memberOrdinal = 0;
    QString objectPath, attributePath, valueFc, unitFc, cdc;
    QString combined, formula, rule, limitation;
    SclUnitField siUnit, multiplier;
    QList<SclEvidenceSource> declarations, typeLinks, relatedScaling, versionSources, unresolvedSources;
    QList<SclUnitApplication> applications;
    bool applicationsComplete = true; // Completeness of the supported unit-0.1 branches only.
    bool versionConfirmed = false, templateOnly = false;
    bool writable = false; // No edit capability is implemented by T11.1.
};

// Worker-only. A caller supplies a single shared budget for target resolution
// and this projection. Never reads disk, modifies a snapshot or constructs XML.
SclUnitEvidence ProjectSclUnitEvidence(const SclSnapshot&, const SclObjectEvidence&,
                                     const std::function<void()>& tick);
}
