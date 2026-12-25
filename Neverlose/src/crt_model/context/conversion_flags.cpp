#include "integer.hpp"

namespace fc::text_detail {
namespace {
struct FlagFilter : Integer {
    void run(const Call& call) const {
        enter(call);
        prologue(0x4203d8ea);
        at(0x4203d8ef);
        set(ax, slot(8));
        at(0x4203d8f2);
        set(cx, 0xdeac);
        at(0x4203d8f7);
        compare(reg(ax), reg(cx));
        at(0x4203d8f9);
        if (above()) {
            at(0x4203d941);
            set(cx, 0xdeb1);
            at(0x4203d946);
            compare(reg(ax), reg(cx));
            at(0x4203d948);
            if (above()) {
                at(0x4203d95d);
                sub(ax, 0xdeb2);
                at(0x4203d962);
                if (zero())
                    return no_flags(call);
                at(0x4203d964);
                sub(ax, 1);
                at(0x4203d967);
                if (zero())
                    return no_flags(call);
                at(0x4203d969);
                sub(ax, 0x1f35);
                at(0x4203d96e);
                if (zero())
                    return no_flags(call);
                at(0x4203d970);
                sub(ax, 1);
                at(0x4203d973);
                if (zero())
                    return only_bit_three(call);
                return requested(call);
            }
            at(0x4203d94a);
            if (zero())
                return no_flags(call);
            at(0x4203d94c);
            sub(ax, 0xdead);
            at(0x4203d951);
            if (zero())
                return no_flags(call);
            at(0x4203d953);
            sub(ax, 1);
            at(0x4203d956);
            if (zero())
                return no_flags(call);
            at(0x4203d958);
            sub(ax, 1);
            at(0x4203d95b);
            return final_compare(call);
        }

        at(0x4203d8fb);
        if (zero())
            return no_flags(call);
        at(0x4203d8fd);
        set(cx, 0xc433);
        at(0x4203d902);
        compare(reg(ax), reg(cx));
        at(0x4203d904);
        if (above()) {
            at(0x4203d927);
            sub(ax, 0xc435);
            at(0x4203d92c);
            if (zero())
                return no_flags(call);
            at(0x4203d92e);
            sub(ax, 0x1263);
            at(0x4203d933);
            if (zero())
                return only_bit_three(call);
            at(0x4203d935);
            sub(ax, 0x812);
            return final_compare(call);
        }
        at(0x4203d906);
        if (zero())
            return no_flags(call);
        at(0x4203d908);
        sub(ax, 42);
        at(0x4203d90b);
        if (zero())
            return no_flags(call);
        at(0x4203d90d);
        sub(ax, 0xc402);
        at(0x4203d912);
        if (zero())
            return no_flags(call);
        at(0x4203d914);
        sub(ax, 1);
        at(0x4203d917);
        if (zero())
            return no_flags(call);
        at(0x4203d919);
        sub(ax, 1);
        at(0x4203d91c);
        if (zero())
            return no_flags(call);
        at(0x4203d91e);
        sub(ax, 3);
        last_branch(call);
    }

    void final_compare(const Call& call) const {
        at(0x4203d93a);
        if (zero())
            return no_flags(call);
        at(0x4203d93c);
        sub(ax, 1);
        at(0x4203d93f);
        last_branch(call);
    }

    void last_branch(const Call& call) const {
        at(0x4203d921);
        if (!zero())
            return requested(call);
        no_flags(call);
    }

    void no_flags(const Call& call) const {
        at(0x4203d923);
        clear(ax);
        at(0x4203d925);
        pop(bp);
        at(0x4203d926);
        ret(call);
    }

    void requested(const Call& call) const {
        at(0x4203d975);
        set(ax, slot(12));
        at(0x4203d978);
        pop(bp);
        at(0x4203d979);
        ret(call);
    }

    void only_bit_three(const Call& call) const {
        at(0x4203d97a);
        set(ax, slot(12));
        at(0x4203d97d);
        set(ax, reg(ax) & 8);
        logical(reg(ax));
        at(0x4203d980);
        pop(bp);
        at(0x4203d981);
        ret(call);
    }
};
} // namespace
} // namespace fc::text_detail

namespace fc {
void filter_conversion_flags_4203d8ea_ordinary(const CandidateNativeCallBoundary& call,
                                               CandidateNativeAbiState& cpu,
                                               CandidateNativeConditionState& flags,
                                               WidePairTrace* trace) {
    text_detail::FlagFilter{{cpu, flags, trace}}.run(call);
}
} // namespace fc
