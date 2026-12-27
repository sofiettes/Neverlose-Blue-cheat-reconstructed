#pragma once

#include "fc/point_worker.hpp"
#include <array>
#include <functional>

struct WorkerFinalCase {
    std::uint32_t actor_index;
    std::array<std::uint32_t, 3> lookup_binding;
    std::uint32_t matrix;
};

// Keep the checked ABI and its fixture bindings alive for the entire worker.
void with_worker_final_inputs(
    fc::CandidateStorageEffects& storage, fc::CandidateEntryCollectionEffects& common,
    std::uint32_t stack,
    const std::function<void(fc::PointWorkerFinalInputs, fc::PointWorkerFinalInputs*)>& run,
    const WorkerFinalCase* full = nullptr);
