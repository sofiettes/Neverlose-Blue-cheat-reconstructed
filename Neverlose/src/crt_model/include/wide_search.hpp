#pragma once
#include "fc/candidate_native_fp.hpp"

namespace fc {
struct WideSearchTrace {
    virtual ~WideSearchTrace() = default;
    virtual void instruction(std::uint32_t address) = 0;
};

// Two physical argument slots, plain RET. EAX receives a 32-bit pointer
// into the caller's current memory, or zero. The target is a 16-bit unit.
void find_wide_unit_42050afc_ordinary(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                                      CandidateNativeFpState&, CandidateNativeConditionState&,
                                      WideSearchTrace* trace = nullptr);
} // namespace fc
