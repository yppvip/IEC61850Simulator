#pragma once
#include "SimulationService.hpp"
#include "SclAnalysisService.hpp"
#include <atomic>
namespace iec61850sim {
// Bounded read-only projection of existing snapshot catalogue, not a new parser.
SimulationSeed BuildSclSimulationSeed(const std::shared_ptr<const SclSnapshot>&,Scl::NodeId,
    const std::shared_ptr<std::atomic_bool>& canceled);
}
