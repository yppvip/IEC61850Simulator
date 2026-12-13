#pragma once

#include "ModelReadSclComparison.hpp"
#include "terminology/ModelReadTerminology.hpp"

namespace iec61850sim {

enum class ModelReadFileStatus { NoFile, Stale, Unmatched, Ambiguous, Matched, Limited };
struct ModelReadFileScope {
    ModelReadFileStatus status = ModelReadFileStatus::Unmatched;
    std::optional<ModelReadSclScope> scope;
    QString Label() const;
};

bool SameModelReadScope(const std::optional<ModelReadSclScope>& a, const std::optional<ModelReadSclScope>& b);
ModelReadFileScope ResolveModelReadFileScope(const SclSnapshot& snapshot, const QString& target,
    const std::optional<ModelReadSclScope>& selected, const std::atomic_bool& canceled);

class ModelReadSclEvidence {
public:
    struct WorkLimit {};
    struct Match {
        std::shared_ptr<const SclObjectEvidence> object;
        SclMmsDirectState direct = SclMmsDirectState::Unavailable;
        bool ambiguous = false;
    };

    ModelReadSclEvidence(const SclSnapshot& snapshot, const ModelReadSclScope& scope, Scl::TaskControl& task);
    Match Find(const QString& domain, const QString& item, const QString& fc);
    SclDescription Describe(const SclObjectEvidence& evidence);
    void Tick();

private:
    const SclSnapshot& m_snapshot;
    SclMmsScope m_scope;
    Scl::TaskControl& m_task;
    int m_workLeft = 300000;
};

enum class ModelDescriptionState { NotApplicable, Array, Unmatched, Ambiguous, Matched, Limited };
struct ModelReadDescription {
    // Indexes into this session's immutable settings samples.
    int description = OnlineSetting::Missing, unicodeDescription = OnlineSetting::Missing;
    ModelDescriptionState state = ModelDescriptionState::NotApplicable;
    SclDescription declared;
    ModelReadTerm standardName;
    ModelReadName name;
};

struct ModelReadDescriptionPage {
    ModelReadFileStatus fileStatus = ModelReadFileStatus::NoFile;
    QString scope;
    QHash<int, ModelReadDescription> records;
};

ModelReadDescriptionPage ProjectModelReadDescriptions(const ModelReadConnectionEvidence& online,
    const std::shared_ptr<const SclSnapshot>& snapshot, bool stale, const std::optional<ModelReadSclScope>& selected,
    const QVector<int>& records, Scl::TaskControl& task);

} // namespace iec61850sim
