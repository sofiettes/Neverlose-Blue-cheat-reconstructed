#include "context.hpp"

namespace fc::text_detail {
namespace {
struct StorageBindings final : RuntimeMathContextApiWrappersNativeUnresolvedCallBindings {
    const Components& components;
    WidePairTrace* trace;

    StorageBindings(const Components& supplied, WidePairTrace* observation)
        : components(supplied), trace(observation) {}

    void unresolved_direct_call(RuntimeMathContextApiWrappersNativeEvidenceCallee direct,
                                const CandidateNativeMathReporterContext& actual) override {
        if (direct != RuntimeMathContextApiWrappersNativeEvidenceCallee::Direct4203ffb0)
            throw Reject("storage wrapper lookup differs");
        components.actual_calls.unresolved_direct_call(0x4203ffb0, actual);
    }

    void unresolved_indirect_call(U target, const CandidateNativeMathReporterContext& actual) override {
        components.actual_calls.unresolved_indirect_call(target, actual);
    }
};

void observe_storage(RuntimeMathContextApiWrappersNativeUnresolvedCallBindings& bindings, U site) {
    auto* active = dynamic_cast<StorageBindings*>(&bindings);
    if (active && active->trace)
        active->trace->instruction(site);
}
} // namespace
} // namespace fc::text_detail

// The trace observer uses the current binding, with no global invocation state.
#define FC_RUNTIME_MATH_CONTEXT_API_WRAPPERS_TRACE(pc, cpu, fp, conditions) \
    ::fc::text_detail::observe_storage(unresolved,pc)
#include "storage_wrappers.inc"
#undef FC_RUNTIME_MATH_CONTEXT_API_WRAPPERS_TRACE

namespace fc::text_detail {
void run_storage(U entry, const Call& entered, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                 CandidateNativeConditionState& flags, const Components& components,
                 WidePairTrace* trace) {
    if (entry != 0x4203fa50 && entry != 0x4203fa8f)
        throw Reject("unrecognized storage entry");
    StorageBindings bindings(components, trace);
    const auto result =
        entry == 0x4203fa50
            ? invoke_runtime_math_context_api_4203fa50_until_exit(entered, cpu, fp, flags, bindings)
            : invoke_runtime_math_context_api_4203fa8f_until_exit(entered, cpu, fp, flags, bindings);
    // Stop all enclosing source code at the boundary. The original owner is
    // still topmost, with no fabricated CALL, RET or phase after the JMP.
    if (const auto* edge = std::get_if<RuntimeMathContextApiTailFrontier>(&result))
        throw *edge;
}
} // namespace fc::text_detail
