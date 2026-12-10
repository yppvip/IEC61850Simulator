#pragma once

#include "../../core/modelread/ModelReadConnectionService.hpp"

#include <functional>

namespace iec61850sim {

ModelReadConnectionEvidence RunMmsAssociation(
    ModelReadConnectionEvidence evidence, const std::atomic_bool& canceled, const OnlineReadLimits& limits,
    const std::function<void(const ModelReadConnectionEvidence&)>& progress, bool probeDirectory = false);

} // namespace iec61850sim
