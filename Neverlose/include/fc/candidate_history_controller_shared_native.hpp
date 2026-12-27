#pragma once
#include "fc/candidate_native_abi.hpp"
#include "fc/candidate_native_fp.hpp"
#include "fc/candidate_actor_resource_native.hpp"
#include <array>

namespace fc {
class CandidateEntryCollectionEffects;
class CandidateEntryStateNativeData;
class WrapperInstructionOperands;

// Actual issued engine/CRT algorithms only. Returned state belongs to each
// physical CALL phase; floating results remain actual ST0, not typed values.
class CandidateHistoryControllerSharedNativeEffects {
public:
    virtual ~CandidateHistoryControllerSharedNativeEffects() = default;
    virtual void cvar_virtual40_from_target(const CandidateNativePrimitiveEntry&,
                                            const CandidateNativeFpReadView&, std::uint32_t table,
                                            std::uint32_t target) = 0;
    virtual void float_virtual30_from_target(const CandidateNativePrimitiveEntry&,
                                             const CandidateNativeFpReadView&, std::uint32_t table,
                                             std::uint32_t target) = 0;
    virtual void register_atexit_41da7e9b(const CandidateNativePrimitiveEntry&,
                                          const CandidateNativeFpReadView&) = 0;
};

struct CandidateHistoryControllerSharedNativeComponents {
    CandidateEntryCollectionEffects& common;
    CandidateEntryStateNativeData& data;
    CandidateResourceCrtNativeEffects& crt;
    CandidateActorResourceNativeComponents& resource;
    CandidateHistoryControllerSharedNativeEffects& effects;
    WrapperInstructionOperands& operands;
    CandidateNativeFpInstructionBackend& numeric;
    // Genuine runtime metadata for FSTP32 at 414E21BB and 414E2243.
    // Source supplies the reached evidence address and current memory token.
    std::array<CandidateNativeFpInstructionOrigin, 2> result_stores{};
};

// Complete ordinary source: controller165, predicate142 and tick359 rows.
// All cold initializers are included. Property92 and actor-resource133 enter
// recovered source with this same CPU/FP/condition state. Unsupported local,
// property and PEB alternatives reject at their reached native branches.
void candidate_history_controller_with_abi_baseline_ordinary(
    const CandidateNativeCallBoundary&, CandidateNativeAbiState&, CandidateNativeFpState&,
    CandidateNativeConditionState&, CandidateHistoryControllerSharedNativeComponents&);
void candidate_history_resource_predicate_with_abi_baseline_ordinary(
    const CandidateNativeCallBoundary&, CandidateNativeAbiState&, CandidateNativeFpState&,
    CandidateNativeConditionState&, CandidateHistoryControllerSharedNativeComponents&);
void candidate_history_tick_with_abi_baseline_ordinary(
    const CandidateNativeCallBoundary&, CandidateNativeAbiState&, CandidateNativeFpState&,
    CandidateNativeConditionState&, CandidateHistoryControllerSharedNativeComponents&);
}
