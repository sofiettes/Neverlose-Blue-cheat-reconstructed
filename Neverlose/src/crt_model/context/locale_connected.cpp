#include "context.hpp"
#include "fc/runtime_math_error_context_composed_source.hpp"
#include "fc/runtime_math_exception_frame_native.hpp"

namespace fc::text_detail {
void run_locale_ordinary(U entry, const Call& entered, CandidateNativeAbiState& cpu,
                         CandidateNativeFpState& fp, CandidateNativeConditionState& flags,
                         const Components& components, WidePairTrace* trace) {
    LocaleEngine{{cpu, flags, trace}, fp, components}.run(entry, entered);
}

void LocaleEngine::run(U entry, const Call& entered) const {
    enter(entered);
    switch (entry) {
        case 0x4203dac4:
            return get_required(entered);
        case 0x4203df67:
            return initialize_reference(entered);
        case 0x4203dfad:
            return finish_reference(entered);
        case 0x4203e0d3:
            return update_field(entered, true);
        case 0x4203e100:
            return update_field(entered, false);
        case 0x4203f902:
            return query_policy(entered);
        case 0x42040035:
            return lookup_policy(entered);
        case 0x420414a1:
            return secondary_wrapper(entered);
        case 0x4204cbe4:
            return primary_refresh(entered);
        case 0x420417d5:
            return secondary_refresh(entered);
        case 0x4204cc44:
            return unlock(entered, true);
        case 0x42041854:
            return unlock(entered, false);
        case 0x4204cc65:
            return replace_primary(entered);
        case 0x4204c91b:
            return adjust_block(entered, true);
        case 0x4204c998:
            return adjust_block(entered, false);
        case 0x4204cb61:
            return adjust_tail(entered, true);
        case 0x4204cb8a:
            return adjust_tail(entered, false);
        default:
            throw Reject("outside the selected locale entries");
    }
}

void LocaleEngine::child(U site, U target) const {
    at(site);
    const auto nested = cpu.begin_call(site, 5);
    run(target, nested);
}

void LocaleEngine::runtime(U site, U target) const {
    at(site);
    const auto nested = cpu.begin_call(site, 5);
    switch (target) {
        case 0x41e02a10:
            return apply_runtime_math_exception_frame_41e02a10_ordinary(nested, cpu, fp, flags);
        case 0x4203de01:
            return apply_runtime_math_context_fields_4203de01_ordinary(nested, cpu, fp, flags,
                                                                       components);
        case 0x4203d838:
            return apply_runtime_math_context_storage_release_4203d838_ordinary(nested, cpu, fp, flags,
                                                                                components);
        case 0x42040c56:
            return allocate_runtime_math_context_42040c56_ordinary(nested, cpu, fp, flags, components);
        case 0x4204ca19:
            return apply_runtime_math_context_nested_cleanup_4204ca19_ordinary(nested, cpu, fp, flags,
                                                                               components);
        case 0x4202a185:
            return apply_runtime_math_indexed_enter_4202a185_ordinary(nested, cpu, fp, flags,
                                                                      components);
        case 0x4202a19c:
            return apply_runtime_math_indexed_leave_4202a19c_ordinary(nested, cpu, fp, flags,
                                                                      components);
        case 0x4203fa50:
        case 0x4203fa8f:
            return run_storage(target, nested, cpu, fp, flags, components, trace);
        case 0x4203ffb0:
        case 0x4202f699:
            return external(nested, target, true);
        default:
            throw Reject("unrecognized locale runtime call");
    }
}

void LocaleEngine::external(const Call& call, U target, bool direct) const {
    CandidateNativeOpaqueFpCall joint(call, cpu, fp, flags);
    if (direct)
        components.actual_calls.unresolved_direct_call(target, joint.context());
    else
        components.actual_calls.unresolved_indirect_call(target, joint.context());
    joint.complete();
}

void LocaleEngine::indirect(U site, U address) const {
    at(site);
    const U top = reg(sp), target = load(address);
    const auto nested = cpu.begin_call_with_captured_esp(site, 6, top);
    external(nested, target, false);
}

void LocaleEngine::selected_policy() const {
    at(0x4203f918);
    const auto top_word = cpu.reg(sp), target_word = cpu.reg(si);
    const U top = top_word.read(), target = target_word.read();
    const auto nested = cpu.begin_call_with_captured_esp(0x4203f918, 2, top);
    external(nested, target, false);
}

[[noreturn]] void LocaleEngine::terminal(U site, U trap) const {
    runtime(site, 0x4202f699);
    at(trap);
    throw LocaleTrap{trap};
}

// Virtual single-thread semantics. A completed write publishes the result
// before register/flag updates. The backing has no cross-thread LOCK API.
void LocaleEngine::locked_increment(U address, bool increase) const {
    const U old = load(address);
    const U value = increase ? old + 1 : old - 1;
    store(address, value);
    arithmetic(old, 1, value, increase, true);
}

void LocaleEngine::locked_xadd(U address, R source) const {
    const U delta = reg(source), old = load(address), sum = old + delta;
    store(address, sum);
    set(source, old);
    arithmetic(old, delta, sum, true);
}

void LocaleEngine::negate(R dest) const {
    const U old = reg(dest);
    set(dest, 0u - old);
    arithmetic(0, old, 0u - old, false);
}

void LocaleEngine::borrow_mask(R dest) const {
    const bool borrow = (flags.read(cf) & cf) != 0;
    set(dest, borrow ? full : 0u);
    flags.apply({all, borrow ? (cf | af | pf | sf) : (zf | pf), 0});
}

void LocaleEngine::clear_local(U displacement) const {
    const U address = reg(bp) + displacement;
    (void)load(address, 4, true);
    store(address, 0, 4, true);
    logical(0);
}

void LocaleEngine::masked(U base, R mask) const {
    const U value = reg(mask);
    logical(load(base + 0x350) & value);
}

// The earlier nullable getter has different branch destinations and a
// different epilogue. This one calls a terminal helper on a null result.
void LocaleEngine::get_required(const Call& call) const {
    at(0x4203dac4);
    copy(di, di);
    at(0x4203dac6);
    push(bx);
    at(0x4203dac7);
    push(di);
    indirect(0x4203dac8, 0x421b8de8);
    at(0x4203dace);
    copy(di, ax);
    at(0x4203dad0);
    set(ax, load(0x424ae0d0));
    at(0x4203dad5);
    compare(reg(ax), full);
    at(0x4203dad8);
    if (!zero()) {
        at(0x4203dada);
        push(ax);
        runtime(0x4203dadb, 0x4203fa50);
        at(0x4203dae0);
        test(ax);
        at(0x4203dae2);
        if (!zero()) {
            at(0x4203dae4);
            set(bx, reg(ax) + 1);
            at(0x4203dae7);
            negate(bx);
            at(0x4203dae9);
            borrow_mask(bx);
            at(0x4203daeb);
            set(bx, reg(bx) & reg(ax));
            logical(reg(bx));
            at(0x4203daed);
            goto restore;
        }
        at(0x4203daef);
        set(ax, load(0x424ae0d0));
    }
    at(0x4203daf4);
    immediate(full);
    at(0x4203daf6);
    push(ax);
    runtime(0x4203daf7, 0x4203fa8f);
    at(0x4203dafc);
    test(ax);
    at(0x4203dafe);
    if (zero()) {
        at(0x4203db00);
        clear(bx);
        at(0x4203db02);
        goto restore;
    }
    at(0x4203db04);
    push(si);
    at(0x4203db05);
    immediate(0x364);
    at(0x4203db0a);
    immediate(1);
    runtime(0x4203db0c, 0x42040c56);
    at(0x4203db11);
    copy(si, ax);
    at(0x4203db13);
    pop(cx);
    at(0x4203db14);
    pop(cx);
    at(0x4203db15);
    test(si);
    at(0x4203db17);
    if (zero()) {
        at(0x4203db19);
        clear(bx);
        at(0x4203db1b);
        push(bx);
        at(0x4203db1c);
        push_absolute(0x424ae0d0);
        runtime(0x4203db22, 0x4203fa8f);
        at(0x4203db27);
        push(bx);
        at(0x4203db28);
        goto release;
    }
    at(0x4203db2a);
    push(si);
    at(0x4203db2b);
    push_absolute(0x424ae0d0);
    runtime(0x4203db31, 0x4203fa8f);
    at(0x4203db36);
    test(ax);
    at(0x4203db38);
    if (!zero()) {
        at(0x4203db51);
        immediate(0x4252870c);
        at(0x4203db56);
        push(si);
        runtime(0x4203db57, 0x4203de01);
        at(0x4203db5c);
        immediate(0);
        runtime(0x4203db5e, 0x4203d838);
        at(0x4203db63);
        add(sp, 12);
        at(0x4203db66);
        copy(bx, si);
        goto pop_saved;
    }
    at(0x4203db3a);
    clear(bx);
    at(0x4203db3c);
    push(bx);
    at(0x4203db3d);
    push_absolute(0x424ae0d0);
    runtime(0x4203db43, 0x4203fa8f);
    at(0x4203db48);
    push(si);
release:
    runtime(0x4203db49, 0x4203d838);
    at(0x4203db4e);
    pop(cx);
    at(0x4203db4f);
pop_saved:
    at(0x4203db68);
    pop(si);
restore:
    at(0x4203db69);
    push(di);
    indirect(0x4203db6a, 0x421b8f50);
    at(0x4203db70);
    test(bx);
    at(0x4203db72);
    if (zero())
        terminal(0x4203db79, 0x4203db7e);
    at(0x4203db74);
    pop(di);
    at(0x4203db75);
    copy(ax, bx);
    at(0x4203db77);
    pop(bx);
    at(0x4203db78);
    ret(call);
}

void LocaleEngine::update_field(const Call& call, bool primary) const {
    // Each function has the same layout up to its own call operand.
    const U base = primary ? 0x4203e0d3 : 0x4203e100;
    prologue(base);
    at(base + 5);
    push(si);
    at(base + 6);
    set(si, slot(12));
    at(base + 9);
    set(ax, load(reg(si)));
    at(base + 11);
    const U current = reg(ax);
    compare(current, load(primary ? 0x4252870c : 0x42528af4));
    at(base + 17);
    if (!zero()) {
        at(base + 19);
        set(cx, slot(8));
        at(base + 22);
        set(ax, load(0x424ae8b0));
        at(base + 27);
        masked(reg(cx), ax);
        at(base + 33);
        if (zero()) {
            if (primary)
                child(0x4203e0f6, 0x4204cbe4);
            else
                child(0x4203e123, 0x420414a1);
            at(base + 40);
            write_from(si, 0, ax);
        }
    }
    at(base + 42);
    pop(si);
    at(base + 43);
    pop(bp);
    at(base + 44);
    ret(call);
}

void LocaleEngine::query_policy(const Call& call) const {
    at(0x4203f902);
    copy(di, di);
    at(0x4203f904);
    push(si);
    child(0x4203f905, 0x42040035);
    at(0x4203f90a);
    copy(si, ax);
    at(0x4203f90c);
    test(si);
    at(0x4203f90e);
    if (zero()) {
        at(0x4203f91c);
        clear(ax);
        at(0x4203f91e);
        add(ax, 1, true);
        at(0x4203f91f);
        pop(si);
        at(0x4203f920);
        ret(call);
    } else {
        at(0x4203f910);
        copy(cx, si);
        indirect(0x4203f912, 0x42529000);
        selected_policy();
        at(0x4203f91a);
        pop(si);
        at(0x4203f91b);
        ret(call);
    }
}

void LocaleEngine::lookup_policy(const Call& call) const {
    at(0x42040035);
    immediate(0x42165f4c);
    at(0x4204003a);
    immediate(0x42165f48);
    at(0x4204003f);
    immediate(0x4219cc18);
    at(0x42040044);
    immediate(0);
    runtime(0x42040046, 0x4203ffb0);
    at(0x4204004b);
    add(sp, 16);
    at(0x4204004e);
    ret(call);
}

void LocaleEngine::secondary_wrapper(const Call& call) const {
    child(0x420414a1, 0x4203dac4);
    at(0x420414a6);
    immediate(0x42528af4);
    at(0x420414ab);
    push(ax);
    child(0x420414ac, 0x420417d5);
    at(0x420414b1);
    pop(cx);
    at(0x420414b2);
    pop(cx);
    at(0x420414b3);
    ret(call);
}
} // namespace fc::text_detail
