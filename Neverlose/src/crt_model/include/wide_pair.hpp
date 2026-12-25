#pragma once
#include "fc/candidate_native_fp.hpp"
#include "fc/runtime_math_error_context_composed_source_components.hpp"

namespace fc {
struct WidePairTrace {
    virtual ~WidePairTrace() = default;
    virtual void instruction(std::uint32_t pc) = 0;
};

// Two input DWORDs and a plain return. Flags come from the second
// physical slot only on the routes which actually read that argument.
void filter_conversion_flags_4203d8ea_ordinary(const CandidateNativeCallBoundary&,
                                               CandidateNativeAbiState&, CandidateNativeConditionState&,
                                               WidePairTrace* trace = nullptr);

// The value is an evidence address. Each entry runs on the same virtual
// stack and owns its precise physical return and argument cleanup.
enum class WidePairEntry : std::uint32_t {
    Pair = 0x42050bab,
    CodePage = 0x4202baae,
    Locale = 0x4200d7bb,
    Allocate = 0x4200d83d,
    Reserve = 0x4200d99b,
    Release = 0x4200d9da,
    Prepare = 0x4200d9f4,
    Convert = 0x4200da69,
    Heap = 0x4203d872,
    Translate = 0x4203d8c0,
    Filter = 0x4203d8ea,
    SecondarySlot = 0x42026fc7,
    PropagateError = 0x42026fda
};
void run_wide_pair_ordinary(WidePairEntry, const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                            CandidateNativeFpState&, CandidateNativeConditionState&,
                            const RuntimeMathErrorContextComposedSourceNativeComponents&,
                            WidePairTrace* trace = nullptr);
} // namespace fc
