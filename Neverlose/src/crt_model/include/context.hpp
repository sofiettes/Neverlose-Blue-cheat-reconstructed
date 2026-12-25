#pragma once
#include "locale.hpp"
#include "fc/runtime_math_context_api_wrappers_native.hpp"

namespace fc::text_detail {
// An indirect transfer reports the observed tail through the wrapper
// result type. The current call remains live. No return state is supplied.
void run_storage(U entry, const Call&, CandidateNativeAbiState&, CandidateNativeFpState&,
                 CandidateNativeConditionState&, const Components&, WidePairTrace* trace = nullptr);

struct ContextEngine : LocaleEngine {
    void invoke(U entry, const Call& entered) const;
    void child(U site, U target) const;
    void runtime(U site, U target) const;
    void get_direct(const Call&) const;
    void get_indexed(const Call&) const;
    void clear_current(const Call&) const;
    void destroy(const Call&) const;
    void clear_fields(const Call&) const;
    void drop_reference(const Call&, bool primary) const;
    void finish_drop(const Call&, bool primary) const;
};

void run_context(U entry, const Call&, CandidateNativeAbiState&, CandidateNativeFpState&,
                 CandidateNativeConditionState&, const Components&, WidePairTrace* trace = nullptr);
} // namespace fc::text_detail
