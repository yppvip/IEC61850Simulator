#pragma once

#include "SclAnalysisService.hpp"
#include "modelread/ModelReadConnectionService.hpp"
#include <QHash>
#include <QSet>

namespace iec61850sim {

struct ModelReadSclScope {
    Scl::NodeId ied = Scl::NoNode;
    Scl::NodeId accessPoint = Scl::NoNode;
    Scl::NodeId server = Scl::NoNode;
    Scl::NodeId connectedAp = Scl::NoNode;
    QString iedName, apName, serverPath, subnet, address;
    bool unique = false;
};

struct ModelReadSclCandidates {
    QVector<ModelReadSclScope> scopes;
    bool limited = false;
};

enum class ModelReadDifference { Same, Different, OnlineOnly, FileOnly, Incomparable };
enum class ModelReadComparisonReason { None, Scope, Identity, FileCoverage, OnlineCoverage, InvalidValue, UnpairedField };

struct ModelReadComparisonRow {
    OnlineCategory category;
    QString reference, field, declared, observed;
    Scl::NodeId node;
    ModelReadDifference difference;
    ModelReadComparisonReason reason;
    OnlineStatus onlineStatus;
};

struct ModelReadComparison {
    QVector<ModelReadComparisonRow> rows;
    bool scopeMatched = false;
    bool limited = false;
};

ModelReadSclCandidates ListModelReadSclScopes(const SclSnapshot& snapshot, const std::atomic_bool& canceled);
using ModelReadDataSetKey = QPair<QString, QString>;
QHash<ModelReadDataSetKey, Scl::NodeId> FindModelReadDataSetDeclarations(const SclSnapshot& snapshot,
    const ModelReadSclScope& scope, const QSet<ModelReadDataSetKey>& wanted, const std::atomic_bool& canceled);
ModelReadComparison CompareModelRead(const SclSnapshot& snapshot, const ModelReadConnectionEvidence& online,
    const ModelReadSclScope& scope, const std::atomic_bool& canceled, int rowLimit = 100000);

} // namespace iec61850sim
