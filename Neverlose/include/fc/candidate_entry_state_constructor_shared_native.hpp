#pragma once
#include "fc/candidate_native_abi.hpp"
#include "fc/candidate_native_fp.hpp"
#include "fc/candidate_resource_native.hpp"

namespace fc {
class CandidateEntryCollectionEffects;
class CandidateEntryStateNativeData;
class WrapperInstructionOperands;

class CandidateEntryStateConstructorSharedNativeEffects {
public:
    virtual ~CandidateEntryStateConstructorSharedNativeEffects() = default;
    virtual void engine_virtual174_from_target(const CandidateNativePrimitiveEntry&,
                                               const CandidateNativeFpReadView&, std::uint32_t table,
                                               std::uint32_t target) = 0;
    virtual void formatter_41bc0660(const CandidateNativePrimitiveEntry&,
                                    const CandidateNativeFpReadView&) = 0;
    virtual void register_atexit_41da7e9b(const CandidateNativePrimitiveEntry&,
                                          const CandidateNativeFpReadView&) = 0;
};

struct CandidateEntryStateConstructorSharedNativeComponents {
    CandidateEntryCollectionEffects& common;
    CandidateEntryStateNativeData& data;
    CandidateResourceCrtNativeEffects& crt;
    CandidateEntryStateConstructorSharedNativeEffects& effects;
    WrapperInstructionOperands& operands;
};

// Complete 1,206 successful-wrapper instructions: the documented 780 historical
// rows project to 798 after 25 NOP bytes; another 408 cold rows are also owned.
// Actual ECX is output; actor, time and raw option are physical formals. Owns
// the aligned frame, FS0, 48-byte output prefix, 59 CALLs, nine real property
// lookups, immutable virtual174 entry, current POPs and RET12. Every vector
// instruction moves or XORs exact bits, requiring no numerical FP backend.
// Current-player, PEB and property opaque alternatives reject at their guards.
void construct_candidate_entry_state_with_abi_baseline_ordinary(
    const CandidateNativeCallBoundary&, CandidateNativeAbiState&, CandidateNativeFpState&,
    CandidateNativeConditionState&, CandidateEntryStateConstructorSharedNativeComponents&);
}
