#pragma once

#include "../../core/modelread/ModelReadOnlineResult.hpp"
#include "iec61850_client.h"

#include <atomic>
#include <functional>
#include <memory>
#include <type_traits>

namespace iec61850sim {

using MmsReadClient = std::unique_ptr<std::remove_pointer_t<IedConnection>, decltype(&IedConnection_destroy)>;
class MmsReadTask;
std::shared_ptr<MmsReadTask> CreateMmsReadTask(QString domain, const OnlineReadLimits& limits);
std::shared_ptr<const ModelReadOnlineResult> ReadMmsBatch(MmsReadTask& task, MmsReadClient client,
    const std::atomic_bool& canceled, int timeout, int elapsedBudget,
    const std::function<void(const ModelReadProgress&)>& progress, bool& advance);
ModelReadOnlineResult ReadMmsModel(MmsReadClient client, const std::atomic_bool& canceled,
    int requestTimeoutMs, const OnlineReadLimits& limits,
    const std::function<void(const ModelReadProgress&)>& progress);
bool ConfirmIecDirectory(MmsReadClient client, const std::atomic_bool& canceled, int requestTimeoutMs);

} // namespace iec61850sim
