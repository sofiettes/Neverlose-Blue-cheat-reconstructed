#pragma once
#include "fc/candidate_native_abi.hpp"
#include "fc/candidate_native_fp.hpp"

namespace fc {
class CandidateEntryCollectionEffects;
class CandidateEntryStateNativeData;
class CandidateResourceCrtNativeEffects;
class WrapperInstructionOperands;
class CandidateEntityHandleNativeEffects;
struct CandidateMovementTraceSharedNativeComponents;
struct CandidateAngleVectorsNativeComponents;
struct CandidateActorResourceNativeComponents;

class CandidateMovementSharedNativeEffects {
public:
    virtual ~CandidateMovementSharedNativeEffects() = default;
    virtual void entity_virtual0c_from_target(const CandidateNativePrimitiveEntry&,
                                              const CandidateNativeFpReadView&, std::uint32_t table,
                                              std::uint32_t target) = 0;
    virtual void actor_virtual278_from_target(const CandidateNativePrimitiveEntry&,
                                              const CandidateNativeFpReadView&, std::uint32_t table,
                                              std::uint32_t target) = 0;
    virtual void actor_index_virtual28_from_target(const CandidateNativePrimitiveEntry&,
                                                   const CandidateNativeFpReadView&,
                                                   std::uint32_t table, std::uint32_t target) = 0;
    virtual void surface_virtual10_from_target(const CandidateNativePrimitiveEntry&,
                                               const CandidateNativeFpReadView&, std::uint32_t table,
                                               std::uint32_t target) = 0;
    virtual void register_atexit_41da7e9b(const CandidateNativePrimitiveEntry&,
                                          const CandidateNativeFpReadView&) = 0;
};

struct CandidateMovementSharedNativeComponents {
    CandidateEntryCollectionEffects& common;
    CandidateEntryStateNativeData& data;
    CandidateResourceCrtNativeEffects& crt;
    CandidateMovementSharedNativeEffects& effects;
    WrapperInstructionOperands& operands;
    CandidateNativeFpInstructionBackend& numeric;
    CandidateMovementTraceSharedNativeComponents& trace;
    // Each real child has its independently supplied six FSTP origins.
    CandidateAngleVectorsNativeComponents& angles_4146bd47;
    CandidateAngleVectorsNativeComponents& angles_4146c3ca;
    CandidateEntityHandleNativeEffects& entity_handle;
    CandidateActorResourceNativeComponents& resource;
};

// Complete2479-row4146B2E0 selected successful-wrapper source, including all
// six cold property and shared-table initialization paths. ECX is the raw
// movement context, +4 the physical input pointer. Owns SUB180/SEH/FS0, all
// integer/SIMD bytes and conditions,10 explicit guard boundaries,95 effective
// NOP bytes,forced checksum JMP,all64 actual CALLs and current physical RET4.
// Trace/Angle/Entity/Resource/Property children are required direct source;
// remaining virtual/CRT algorithms receive exact native entry phases. No
// completed movement/trace/property result or synthetic child frame is used.
void move_candidate_4146b2e0_with_abi_ordinary(const CandidateNativeCallBoundary&,
                                               CandidateNativeAbiState&, CandidateNativeFpState&,
                                               CandidateNativeConditionState&,
                                               CandidateMovementSharedNativeComponents&);
}
