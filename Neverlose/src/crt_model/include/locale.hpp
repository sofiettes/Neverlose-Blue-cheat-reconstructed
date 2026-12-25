#pragma once
#include "integer.hpp"

namespace fc::text_detail {
// The three terminal edges call a separate, unresolved runtime routine.
// Only an authored normal return reaches the following breakpoint byte.
struct LocaleTrap {
    U instruction;
};

// Ordinary virtual execution on the caller's checked ABI state. Data values
// and effective addresses are 32-bit tokens, never host pointers.
struct LocaleEngine : Integer {
    CandidateNativeFpState& fp;
    const Components& components;

    void run(U entry, const Call& entered) const;
    void child(U site, U target) const;
    void runtime(U site, U target) const;
    void indirect(U site, U address) const;
    void selected_policy() const;
    void external(const Call&, U target, bool direct) const;
    [[noreturn]] void terminal(U site, U trap) const;

    void locked_increment(U address, bool increase) const;
    void locked_xadd(U address, R source) const;
    void clear_local(U displacement) const;
    void masked(U base, R mask) const;
    void negate(R dest) const;
    void borrow_mask(R dest) const;

    void get_required(const Call&) const;
    void initialize_reference(const Call&) const;
    void finish_reference(const Call&) const;
    void update_field(const Call&, bool primary) const;
    void query_policy(const Call&) const;
    void lookup_policy(const Call&) const;
    void secondary_wrapper(const Call&) const;
    void primary_refresh(const Call&) const;
    void secondary_refresh(const Call&) const;
    void unlock(const Call&, bool primary) const;
    void replace_primary(const Call&) const;
    void adjust_block(const Call&, bool retain) const;
    void adjust_tail(const Call&, bool retain) const;
};

void run_locale_ordinary(U entry, const Call& entered, CandidateNativeAbiState&, CandidateNativeFpState&,
                         CandidateNativeConditionState&, const Components&,
                         WidePairTrace* trace = nullptr);
} // namespace fc::text_detail
