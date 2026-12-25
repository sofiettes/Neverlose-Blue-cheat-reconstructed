#pragma once
#include "fc/runtime_math_status_native.hpp"
#include "fc/runtime_math_status_clear_native.hpp"

namespace fc {
class RuntimeMathRecordReportNativeOrigins {
  public:
    virtual ~RuntimeMathRecordReportNativeOrigins() = default;
    // Pure metadata for the twelve reached parent FLD32/64 and FSTP32/64
    // sites. The child getter's optional WAIT mapping remains separate.
    virtual CandidateNativeFpInstructionOrigin
    origin_for_x87_instruction(std::uint32_t evidence_instruction) const = 0;
};

class RuntimeMathRecordReportNativeUnresolvedCallBindings {
  public:
    virtual ~RuntimeMathRecordReportNativeUnresolvedCallBindings() = default;
    // CALL6 at 420277F6 through the current DWORD at DS:421B8F14. The
    // captured target is machine data, never a host procedure pointer or a
    // guessed SDK identity. Actual pushed formals and returned state stay
    // in the checked joint CPU/FP/condition phase.
    virtual void call_420277f6(std::uint32_t captured_target,
                               const CandidateNativeMathReporterContext &actual_call) = 0;
};

struct RuntimeMathRecordReportNativeComponents {
    CandidateNativeFpInstructionBackend &numeric;
    const RuntimeMathRecordReportNativeOrigins &origins;
    // Required source routes for both status leaves. This separate backend
    // supplies their individual WAIT/FNSTSW/FNCLEX instructions only.
    const RuntimeMathStatusNativeComponents &status;
    RuntimeMathRecordReportNativeUnresolvedCallBindings &imported;
};

// Ordinary source entry: 269 selected rows /753 bytes. Seven physical
// DWORD formals at entryESP+4..+1Ch supply record P, mutable DWORD cell W,
// flags, selector, operand pointer A, result pointer B and scalar mode.
// SS formals and DS pointees retain current memory, aliasing and repeated
// loads. Source does not initialize P0, record format words or their holes.
// Status children enter real source; the one imported algorithm is unresolved.
// It supplies actual returned GP/FP/condition/stack data, with no assumed
// cleanup convention or register preservation. Full native/runtime behavior,
// caller adoption and the imported algorithm remain separate work.
void report_runtime_math_record_420275c9_ordinary(const CandidateNativeCallBoundary &,
                                                  CandidateNativeAbiState &, CandidateNativeFpState &,
                                                  CandidateNativeConditionState &,
                                                  RuntimeMathRecordReportNativeComponents &);
} // namespace fc
