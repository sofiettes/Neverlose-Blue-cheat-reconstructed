#include "context.hpp"
#include "fc/runtime_math_error_context_composed_source.hpp"
#include <bit>
#include <limits>

namespace fc::text_detail {
void run_context(U entry, const Call& entered, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                 CandidateNativeConditionState& flags, const Components& components,
                 WidePairTrace* trace) {
    ContextEngine{{{cpu, flags, trace}, fp, components}}.invoke(entry, entered);
}

void ContextEngine::invoke(U entry, const Call& entered) const {
    enter(entered);
    switch (entry) {
        case 0x4203db7f:
            return get_direct(entered);
        case 0x4203dcc6:
            return clear_current(entered);
        case 0x4203dcf2:
            return get_indexed(entered);
        case 0x4203dd95:
            return destroy(entered);
        case 0x4203de9a:
            return clear_fields(entered);
        case 0x4203e013:
            return drop_reference(entered, false);
        case 0x4203e07e:
            return drop_reference(entered, true);
        case 0x4203e072:
            return finish_drop(entered, false);
        case 0x4203e0c7:
            return finish_drop(entered, true);
        case 0x4203fa50:
        case 0x4203fa8f:
            return run_storage(entry, entered, cpu, fp, flags, components, trace);
        default:
            throw Reject("outside the selected context routines");
    }
}

void ContextEngine::child(U site, U target) const {
    at(site);
    const auto nested = cpu.begin_call(site, 5);
    invoke(target, nested);
}

void ContextEngine::runtime(U site, U target) const {
    if (target != 0x4203ddb6)
        return LocaleEngine::runtime(site, target);
    at(site);
    const auto nested = cpu.begin_call(site, 5);
    apply_runtime_math_context_link_4203ddb6_ordinary(nested, cpu, fp, flags, components);
}

// Unlike the earlier required getter, this body never saves the external
// error value and has a single required-context failure destination.
void ContextEngine::get_direct(const Call& call) const {
    at(0x4203db7f);
    set(ax, load(0x424ae0d0));
    at(0x4203db84);
    push(si);
    at(0x4203db85);
    compare(reg(ax), full);
    at(0x4203db88);
    if (!zero()) {
        at(0x4203db8a);
        push(ax);
        child(0x4203db8b, 0x4203fa50);
        at(0x4203db90);
        copy(si, ax);
        at(0x4203db92);
        test(si);
        at(0x4203db94);
        if (!zero()) {
            at(0x4203db96);
            compare(reg(si), full);
            at(0x4203db99);
            if (zero())
                goto failure;
            at(0x4203db9b);
            goto success;
        }
        at(0x4203db9d);
        set(ax, load(0x424ae0d0));
    }
    at(0x4203dba2);
    immediate(full);
    at(0x4203dba4);
    push(ax);
    child(0x4203dba5, 0x4203fa8f);
    at(0x4203dbaa);
    test(ax);
    at(0x4203dbac);
    if (zero())
        goto failure;
    at(0x4203dbae);
    immediate(0x364);
    at(0x4203dbb3);
    immediate(1);
    runtime(0x4203dbb5, 0x42040c56);
    at(0x4203dbba);
    copy(si, ax);
    at(0x4203dbbc);
    pop(cx);
    at(0x4203dbbd);
    pop(cx);
    at(0x4203dbbe);
    test(si);
    at(0x4203dbc0);
    if (zero()) {
        at(0x4203dbc2);
        push(ax);
        at(0x4203dbc3);
        push_absolute(0x424ae0d0);
        child(0x4203dbc9, 0x4203fa8f);
        at(0x4203dbce);
        push(si);
        goto release;
    }
    at(0x4203dbd7);
    push(si);
    at(0x4203dbd8);
    push_absolute(0x424ae0d0);
    child(0x4203dbde, 0x4203fa8f);
    at(0x4203dbe3);
    test(ax);
    at(0x4203dbe5);
    if (!zero()) {
        at(0x4203dbf6);
        immediate(0x4252870c);
        at(0x4203dbfb);
        push(si);
        runtime(0x4203dbfc, 0x4203de01);
        at(0x4203dc01);
        immediate(0);
        runtime(0x4203dc03, 0x4203d838);
        at(0x4203dc08);
        add(sp, 12);
        goto success;
    }
    at(0x4203dbe7);
    push(ax);
    at(0x4203dbe8);
    push_absolute(0x424ae0d0);
    child(0x4203dbee, 0x4203fa8f);
    at(0x4203dbf3);
    push(si);
    at(0x4203dbf4);
release:
    runtime(0x4203dbcf, 0x4203d838);
    at(0x4203dbd4);
    pop(cx);
    at(0x4203dbd5);
failure:
    terminal(0x4203dc0f, 0x4203dc14);
success:
    at(0x4203dc0b);
    copy(ax, si);
    at(0x4203dc0d);
    pop(si);
    at(0x4203dc0e);
    ret(call);
}

void ContextEngine::clear_current(const Call& call) const {
    at(0x4203dcc6);
    set(ax, load(0x424ae0d0));
    at(0x4203dccb);
    compare(reg(ax), full);
    at(0x4203dcce);
    if (!zero()) {
        at(0x4203dcd0);
        push(si);
        at(0x4203dcd1);
        push(ax);
        child(0x4203dcd2, 0x4203fa50);
        at(0x4203dcd7);
        copy(si, ax);
        at(0x4203dcd9);
        test(si);
        at(0x4203dcdb);
        if (!zero()) {
            at(0x4203dcdd);
            immediate(0);
            at(0x4203dcdf);
            push_absolute(0x424ae0d0);
            child(0x4203dce5, 0x4203fa8f);
            at(0x4203dcea);
            push(si);
            child(0x4203dceb, 0x4203dd95);
        }
        at(0x4203dcf0);
        pop(si);
    }
    at(0x4203dcf1);
    ret(call);
}

void ContextEngine::get_indexed(const Call& call) const {
    prologue(0x4203dcf2);
    at(0x4203dcf7);
    set(ax, load(0x424ae0d0));
    at(0x4203dcfc);
    push(si);
    at(0x4203dcfd);
    push(di);
    at(0x4203dcfe);
    clear(di);
    at(0x4203dd00);
    compare(reg(ax), full);
    at(0x4203dd03);
    if (!zero()) {
        at(0x4203dd05);
        push(ax);
        child(0x4203dd06, 0x4203fa50);
        at(0x4203dd0b);
        copy(si, ax);
        at(0x4203dd0d);
        test(si);
        at(0x4203dd0f);
        if (!zero()) {
            at(0x4203dd11);
            compare(reg(si), full);
            at(0x4203dd14);
            if (zero())
                goto finish;
            at(0x4203dd16);
            goto indexed;
        }
        at(0x4203dd18);
        set(ax, load(0x424ae0d0));
    }
    at(0x4203dd1d);
    immediate(full);
    at(0x4203dd1f);
    push(ax);
    child(0x4203dd20, 0x4203fa8f);
    at(0x4203dd25);
    test(ax);
    at(0x4203dd27);
    if (zero())
        goto finish;
    at(0x4203dd29);
    immediate(0x364);
    at(0x4203dd2e);
    immediate(1);
    runtime(0x4203dd30, 0x42040c56);
    at(0x4203dd35);
    copy(si, ax);
    at(0x4203dd37);
    pop(cx);
    at(0x4203dd38);
    pop(cx);
    at(0x4203dd39);
    test(si);
    at(0x4203dd3b);
    if (zero()) {
        at(0x4203dd3d);
        push(di);
        at(0x4203dd3e);
        push_absolute(0x424ae0d0);
        child(0x4203dd44, 0x4203fa8f);
        at(0x4203dd49);
        push(di);
        goto release;
    }
    at(0x4203dd52);
    push(si);
    at(0x4203dd53);
    push_absolute(0x424ae0d0);
    child(0x4203dd59, 0x4203fa8f);
    at(0x4203dd5e);
    test(ax);
    at(0x4203dd60);
    if (zero()) {
        at(0x4203dd62);
        push(di);
        at(0x4203dd63);
        push_absolute(0x424ae0d0);
        child(0x4203dd69, 0x4203fa8f);
        at(0x4203dd6e);
        push(si);
        at(0x4203dd6f);
    release:
        runtime(0x4203dd4a, 0x4203d838);
        at(0x4203dd4f);
        pop(cx);
        at(0x4203dd50);
        goto finish;
    }
    at(0x4203dd71);
    immediate(0x4252870c);
    at(0x4203dd76);
    push(si);
    runtime(0x4203dd77, 0x4203de01);
    at(0x4203dd7c);
    immediate(0);
    runtime(0x4203dd7e, 0x4203d838);
    at(0x4203dd83);
    add(sp, 12);
indexed:
    at(0x4203dd86);
    {
        const auto input = std::bit_cast<std::int32_t>(slot(12));
        const auto product = std::int64_t(input) * 0x364;
        const bool overflow = product < std::numeric_limits<std::int32_t>::min() ||
                              product > std::numeric_limits<std::int32_t>::max();
        set(di, static_cast<U>(product));
        flags.apply({cf | of, overflow ? cf | of : 0u, all & ~(cf | of)});
    }
    at(0x4203dd8d);
    add(di, reg(si));
finish:
    at(0x4203dd8f);
    copy(ax, di);
    at(0x4203dd91);
    pop(di);
    at(0x4203dd92);
    pop(si);
    at(0x4203dd93);
    pop(bp);
    at(0x4203dd94);
    ret(call);
}
} // namespace fc::text_detail
