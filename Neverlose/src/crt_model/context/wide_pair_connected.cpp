// Generated from the pinned paired-buffer checkpoint by compose.py.
#include "locale.hpp"
#include "integer.hpp"
#include "fc/runtime_math_error_context_composed_source.hpp"
#include "fc/runtime_math_context_allocation_mode_native.hpp"
#include "fc/runtime_math_error_code_map_native.hpp"

namespace fc::text_detail {
namespace {
using Entry = WidePairEntry;

constexpr U back(U n) {
    return 0u - n;
}

// All children share this invocation's addressing and condition state.
// No external operand is ever cast to a host function or buffer pointer.
struct Engine : Integer {
    CandidateNativeFpState& fp;
    const Components& components;

    void run(Entry which, const Call& call) const {
        if (which == Entry::Filter)
            return filter_conversion_flags_4203d8ea_ordinary(call, cpu, flags, trace);
        enter(call);
        switch (which) {
            case Entry::Pair:
                return pair(call);
            case Entry::CodePage:
                return code_page(call);
            case Entry::Locale:
                return locale(call);
            case Entry::Allocate:
                return allocate(call);
            case Entry::Reserve:
                return reserve(call);
            case Entry::Release:
                return release(call);
            case Entry::Prepare:
                return prepare(call);
            case Entry::Convert:
                return convert(call);
            case Entry::Heap:
                return heap(call);
            case Entry::Translate:
                return translate(call);
            case Entry::SecondarySlot:
                return secondary_slot(call);
            case Entry::PropagateError:
                return propagate_error(call);
            default:
                throw Reject("unknown wide pair entry");
        }
    }

    void child(U site, Entry which) const {
        at(site);
        const auto call = cpu.begin_call(site, 5);
        run(which, call);
    }

    void runtime(U site, U target) const {
        at(site);
        const auto call = cpu.begin_call(site, 5);
        switch (target) {
            case 0x4203dc15:
                return resolve_runtime_math_context_4203dc15_ordinary(call, cpu, fp, flags, components);
            case 0x42026fb4:
                return resolve_runtime_math_error_slot_42026fb4_ordinary(call, cpu, fp, flags,
                                                                         components);
            case 0x4203d838:
                return apply_runtime_math_context_storage_release_4203d838_ordinary(call, cpu, fp, flags,
                                                                                    components);
            case 0x42025f67:
                return handle_runtime_math_allocation_42025f67_ordinary(call, cpu, fp, flags,
                                                                        components);
            case 0x4204c914:
                return query_runtime_math_allocation_mode_4204c914_ordinary(call, cpu, fp, flags);
            case 0x42026ffd:
                return map_runtime_math_error_code_42026ffd_ordinary(call, cpu, fp, flags);
            case 0x4203dac4:
            case 0x4203e0d3:
            case 0x4203e100:
            case 0x4203f902:
                return run_locale_ordinary(target, call, cpu, fp, flags, components, trace);
            default:
                throw Reject("unrecognized text runtime child");
        }
    }

    void indirect(U site, U table_slot) const {
        at(site);
        const U top = reg(sp), target = load(table_slot);
        const auto call = cpu.begin_call_with_captured_esp(site, 6, top);
        CandidateNativeOpaqueFpCall joint(call, cpu, fp, flags);
        components.actual_calls.unresolved_indirect_call(target, joint.context());
        joint.complete();
    }

    void pair(const Call&) const;
    void code_page(const Call&) const;
    void locale(const Call&) const;
    void allocate(const Call&) const;
    void reserve(const Call&) const;
    void release(const Call&) const;
    void prepare(const Call&) const;
    void convert(const Call&) const;
    void heap(const Call&) const;
    void translate(const Call&) const;
    void secondary_slot(const Call&) const;
    void propagate_error(const Call&) const;
};

void Engine::pair(const Call& call) const {
    prologue(0x42050bab);
    at(0x42050bb0);
    sub(sp, 48);
    at(0x42050bb3);
    push(bx);
    at(0x42050bb4);
    clear(bx);
    at(0x42050bb6);
    push(si);
    at(0x42050bb7);
    copy(si, bx);

    // The final three bytes in each descriptor retain their previous contents.
    at(0x42050bb9);
    save(back(48), bx);
    at(0x42050bbc);
    save(back(44), bx);
    at(0x42050bbf);
    save(back(40), bx);
    at(0x42050bc2);
    save(back(36), bx);
    at(0x42050bc5);
    save(back(32), bx);
    at(0x42050bc8);
    save(back(28), bx, 1);
    at(0x42050bcb);
    save(back(24), bx);
    at(0x42050bce);
    save(back(20), bx);
    at(0x42050bd1);
    save(back(16), si);
    at(0x42050bd4);
    save(back(12), bx);
    at(0x42050bd7);
    save(back(8), bx);
    at(0x42050bda);
    save(back(4), bx, 1);

    child(0x42050bdd, Entry::CodePage);
    at(0x42050be2);
    push(ax);
    at(0x42050be3);
    set(ax, reg(bp) - 48);
    at(0x42050be6);
    push(ax);
    at(0x42050be7);
    push_slot(8);
    child(0x42050bea, Entry::Prepare);
    at(0x42050bef);
    add(sp, 12);
    at(0x42050bf2);
    test(ax);
    at(0x42050bf4);
    if (zero()) {
        child(0x42050bf6, Entry::CodePage);
        at(0x42050bfb);
        push(ax);
        at(0x42050bfc);
        set(ax, reg(bp) - 24);
        at(0x42050bff);
        push(ax);
        at(0x42050c00);
        push_slot(12);
        child(0x42050c03, Entry::Prepare);
        at(0x42050c08);
        set(si, slot(back(16)));
        at(0x42050c0b);
        add(sp, 12);
        at(0x42050c0e);
        test(ax);
        at(0x42050c10);
        if (zero()) {
            at(0x42050c12);
            push(si);
            at(0x42050c13);
            push_slot(back(40));
            indirect(0x42050c16, 0x421b8f3c);
            at(0x42050c1c);
            copy(bx, ax);
        }
    }
    at(0x42050c1e);
    cmp_byte(slot(back(4), 1));
    at(0x42050c22);
    if (!zero()) {
        at(0x42050c24);
        push(si);
        runtime(0x42050c25, 0x4203d838);
        at(0x42050c2a);
        pop(cx);
    }
    at(0x42050c2b);
    cmp_byte(slot(back(28), 1));
    at(0x42050c2f);
    if (!zero()) {
        at(0x42050c31);
        push_slot(back(40));
        runtime(0x42050c34, 0x4203d838);
        at(0x42050c39);
        pop(cx);
    }
    at(0x42050c3a);
    pop(si);
    at(0x42050c3b);
    copy(ax, bx);
    at(0x42050c3d);
    pop(bx);
    at(0x42050c3e);
    leave();
    at(0x42050c3f);
    ret(call);
}

void Engine::code_page(const Call& call) const {
    prologue(0x4202baae);
    at(0x4202bab3);
    sub(sp, 16);
    at(0x4202bab6);
    immediate(0);
    at(0x4202bab8);
    set(cx, reg(bp) - 16);
    child(0x4202babb, Entry::Locale);
    at(0x4202bac0);
    set(ax, slot(back(12)));
    at(0x4202bac3);
    set(dx, 65001);
    at(0x4202bac8);
    compare_data_register(ax, 8, dx);
    at(0x4202bacb);
    if (!zero()) {
        runtime(0x4202bacd, 0x4203f902);
        at(0x4202bad2);
        clear(dx);
        at(0x4202bad4);
        test(ax);
        at(0x4202bad6);
        if (zero()) {
            at(0x4202bad8);
            add(dx, 1, true);
        }
    }
    at(0x4202bad9);
    cmp_byte(slot(back(4), 1));
    at(0x4202badd);
    if (!zero()) {
        at(0x4202badf);
        set(cx, slot(back(16)));
        at(0x4202bae2);
        and_data(reg(cx) + 0x350, 0xfffffffdu);
    }
    at(0x4202bae9);
    copy(ax, dx);
    at(0x4202baeb);
    leave();
    at(0x4202baec);
    ret(call);
}

void Engine::locale(const Call& call) const {
    prologue(0x4200d7bb);
    at(0x4200d7c0);
    push(bx);
    at(0x4200d7c1);
    push(di);
    at(0x4200d7c2);
    copy(di, cx);
    at(0x4200d7c4);
    set(cx, slot(8));
    at(0x4200d7c7);
    store(reg(di) + 12, 0, 1);
    at(0x4200d7cb);
    set(bx, reg(di) + 4);
    at(0x4200d7ce);
    test(cx);
    at(0x4200d7d0);
    bool dynamic = false;
    if (!zero()) {
        at(0x4200d7d2);
        set(ax, load(reg(cx)));
        at(0x4200d7d4);
        set(cx, load(reg(cx) + 4));
        at(0x4200d7d7);
    } else {
        at(0x4200d7d9);
        compare(load(0x42528708), 0);
        at(0x4200d7e0);
        dynamic = !zero();
        if (!dynamic) {
            at(0x4200d7e2);
            set(ax, load(0x424ae190));
            at(0x4200d7e7);
            set(cx, load(0x424ae194));
        }
    }
    if (dynamic) {
        at(0x4200d7f4);
        push(si);
        runtime(0x4200d7f5, 0x4203dac4);
        at(0x4200d7fa);
        write_from(di, 0, ax);
        at(0x4200d7fc);
        set(si, reg(di) + 8);
        at(0x4200d7ff);
        push(bx);
        at(0x4200d800);
        push(ax);
        at(0x4200d801);
        set(cx, load(reg(ax) + 0x4c));
        at(0x4200d804);
        write_from(bx, 0, cx);
        at(0x4200d806);
        set(cx, load(reg(ax) + 0x48));
        at(0x4200d809);
        write_from(si, 0, cx);
        runtime(0x4200d80b, 0x4203e0d3);
        at(0x4200d810);
        push(si);
        at(0x4200d811);
        push_data(di, 0);
        runtime(0x4200d813, 0x4203e100);
        at(0x4200d818);
        set(cx, load(reg(di)));
        at(0x4200d81a);
        add(sp, 16);
        at(0x4200d81d);
        set(ax, load(reg(cx) + 0x350));
        at(0x4200d823);
        pop(si);
        at(0x4200d824);
        logical(low(ax) & 2, 8);
        at(0x4200d826);
        if (zero()) {
            at(0x4200d828);
            set(ax, reg(ax) | 2);
            logical(reg(ax));
            at(0x4200d82b);
            write_from(cx, 0x350, ax);
            at(0x4200d831);
            store(reg(di) + 12, 1, 1);
        }
    } else {
        at(0x4200d7ed);
        write_from(bx, 0, ax);
        at(0x4200d7ef);
        write_from(bx, 4, cx);
        at(0x4200d7f2);
    }
    at(0x4200d835);
    copy(ax, di);
    at(0x4200d837);
    pop(di);
    at(0x4200d838);
    pop(bx);
    at(0x4200d839);
    pop(bp);
    at(0x4200d83a);
    ret(call, 4);
}

void Engine::heap(const Call& call) const {
    prologue(0x4203d872);
    at(0x4203d877);
    push(si);
    at(0x4203d878);
    set(si, slot(8));
    at(0x4203d87b);
    compare(reg(si), 0xffffffe0u);
    at(0x4203d87e);
    bool failed = above();
    if (!failed) {
        at(0x4203d880);
        test(si);
        at(0x4203d882);
        if (zero()) {
            at(0x4203d884);
            add(si, 1, true);
            at(0x4203d885);
        }
        for (;;) {
            at(0x4203d89b);
            push(si);
            at(0x4203d89c);
            immediate(0);
            at(0x4203d89e);
            push_absolute(0x425288c8);
            indirect(0x4203d8a4, 0x421b8e78);
            at(0x4203d8aa);
            test(ax);
            at(0x4203d8ac);
            if (!zero()) {
                at(0x4203d8ae);
                break;
            }
            runtime(0x4203d887, 0x4204c914);
            at(0x4203d88c);
            test(ax);
            at(0x4203d88e);
            if (zero()) {
                failed = true;
                break;
            }
            at(0x4203d890);
            push(si);
            runtime(0x4203d891, 0x42025f67);
            at(0x4203d896);
            pop(cx);
            at(0x4203d897);
            test(ax);
            at(0x4203d899);
            if (zero()) {
                failed = true;
                break;
            }
        }
    }
    if (failed) {
        runtime(0x4203d8b0, 0x42026fb4);
        at(0x4203d8b5);
        store(reg(ax), 12);
        at(0x4203d8bb);
        clear(ax);
    }
    at(0x4203d8bd);
    pop(si);
    at(0x4203d8be);
    pop(bp);
    at(0x4203d8bf);
    ret(call);
}

void Engine::allocate(const Call& call) const {
    prologue(0x4200d83d);
    at(0x4200d842);
    push_slot(12);
    child(0x4200d845, Entry::Heap);
    at(0x4200d84a);
    pop(cx);
    at(0x4200d84b);
    set(cx, slot(8));
    at(0x4200d84e);
    write_from(cx, 0, ax);
    at(0x4200d850);
    const U original = reg(ax);
    set(ax, 0u - original);
    arithmetic(0, original, reg(ax), false);
    // SBB EAX,EAX yields -CF, including the borrow from bit four.
    at(0x4200d852);
    const bool borrow = (flags.read(cf) & cf) != 0;
    set(ax, borrow ? full : 0u);
    flags.apply({all, borrow ? (cf | af | pf | sf) : (zf | pf), 0});
    at(0x4200d854);
    set(ax, reg(ax) & 0xfffffff4u);
    logical(reg(ax));
    at(0x4200d857);
    add(ax, 12);
    at(0x4200d85a);
    pop(bp);
    at(0x4200d85b);
    ret(call);
}

void Engine::reserve(const Call& call) const {
    prologue(0x4200d99b);
    at(0x4200d9a0);
    push(si);
    at(0x4200d9a1);
    push(di);
    at(0x4200d9a2);
    copy(si, cx);
    child(0x4200d9a4, Entry::Release);
    at(0x4200d9a9);
    set(di, slot(8));
    at(0x4200d9ac);
    push(si);
    at(0x4200d9ad);
    set(ax, reg(di) * 2u);
    at(0x4200d9b0);
    push(ax);
    at(0x4200d9b1);
    set(ax, reg(si) + 8);
    at(0x4200d9b4);
    push(ax);
    child(0x4200d9b5, Entry::Allocate);
    at(0x4200d9ba);
    add(sp, 12);
    at(0x4200d9bd);
    test(ax);
    at(0x4200d9bf);
    if (!zero()) {
        at(0x4200d9c1);
        and_data(reg(si) + 12, 0);
        at(0x4200d9c5);
        store(reg(si) + 20, 0, 1);
        at(0x4200d9c9);
    } else {
        at(0x4200d9cb);
        store(reg(si) + 20, 1, 1);
        at(0x4200d9cf);
        clear(ax);
        at(0x4200d9d1);
        write_from(si, 12, di);
    }
    at(0x4200d9d4);
    pop(di);
    at(0x4200d9d5);
    pop(si);
    at(0x4200d9d6);
    pop(bp);
    at(0x4200d9d7);
    ret(call, 4);
}

void Engine::release(const Call& call) const {
    at(0x4200d9da);
    copy(di, di);
    at(0x4200d9dc);
    push(si);
    at(0x4200d9dd);
    copy(si, cx);
    at(0x4200d9df);
    cmp_byte(load(reg(si) + 20, 1));
    at(0x4200d9e3);
    if (!zero()) {
        at(0x4200d9e5);
        push_data(si, 8);
        runtime(0x4200d9e8, 0x4203d838);
        at(0x4200d9ed);
        pop(cx);
        at(0x4200d9ee);
        store(reg(si) + 20, 0, 1);
    }
    at(0x4200d9f2);
    pop(si);
    at(0x4200d9f3);
    ret(call);
}

void Engine::secondary_slot(const Call& call) const {
    runtime(0x42026fc7, 0x4203dc15);
    at(0x42026fcc);
    test(ax);
    at(0x42026fce);
    if (zero()) {
        at(0x42026fd0);
        set(ax, 0x424adf24);
        at(0x42026fd5);
        ret(call);
    } else {
        at(0x42026fd6);
        add(ax, 20);
        at(0x42026fd9);
        ret(call);
    }
}

void Engine::propagate_error(const Call& call) const {
    prologue(0x42026fda);
    at(0x42026fdf);
    push(si);
    child(0x42026fe0, Entry::SecondarySlot);
    at(0x42026fe5);
    set(cx, slot(8));
    at(0x42026fe8);
    push(cx);
    at(0x42026fe9);
    write_from(ax, 0, cx);
    runtime(0x42026feb, 0x42026ffd);
    at(0x42026ff0);
    pop(cx);
    at(0x42026ff1);
    copy(si, ax);
    runtime(0x42026ff3, 0x42026fb4);
    at(0x42026ff8);
    write_from(ax, 0, si);
    at(0x42026ffa);
    pop(si);
    at(0x42026ffb);
    pop(bp);
    at(0x42026ffc);
    ret(call);
}

void Engine::prepare(const Call& call) const {
    prologue(0x4200d9f4);
    at(0x4200d9f9);
    push(cx);
    at(0x4200d9fa);
    push_slot(16);
    at(0x4200d9fd);
    set(ax, reg(bp) - 1);
    at(0x4200da00);
    push(ax);
    at(0x4200da01);
    push_slot(12);
    at(0x4200da04);
    push_slot(8);
    child(0x4200da07, Entry::Convert);
    at(0x4200da0c);
    add(sp, 16);
    at(0x4200da0f);
    leave();
    at(0x4200da10);
    ret(call);
}

void Engine::translate(const Call& call) const {
    prologue(0x4203d8c0);
    at(0x4203d8c5);
    push_slot(28);
    at(0x4203d8c8);
    push_slot(24);
    at(0x4203d8cb);
    push_slot(20);
    at(0x4203d8ce);
    push_slot(16);
    at(0x4203d8d1);
    push_slot(12);
    at(0x4203d8d4);
    push_slot(8);
    child(0x4203d8d7, Entry::Filter);
    at(0x4203d8dc);
    pop(cx);
    at(0x4203d8dd);
    pop(cx);
    at(0x4203d8de);
    push(ax);
    at(0x4203d8df);
    push_slot(8);
    indirect(0x4203d8e2, 0x421b8ef4);
    at(0x4203d8e8);
    pop(bp);
    at(0x4203d8e9);
    ret(call);
}

void Engine::convert(const Call& call) const {
    prologue(0x4200da69);
    at(0x4200da6e);
    push(si);
    at(0x4200da6f);
    set(si, slot(8));
    at(0x4200da72);
    push(di);
    at(0x4200da73);
    test(si);
    at(0x4200da75);
    if (!zero()) {
        at(0x4200da91);
        clear(di);
        at(0x4200da93);
        cmp_byte(load(reg(si), 1));
        at(0x4200da96);
        if (!zero())
            goto query;
        at(0x4200da98);
        set(si, slot(12));
        at(0x4200da9b);
        compare_data_register(si, 12, di);
        at(0x4200da9e);
        if (zero()) {
            at(0x4200daa0);
            immediate(1);
            at(0x4200daa2);
            copy(cx, si);
            child(0x4200daa4, Entry::Reserve);
            at(0x4200daa9);
            test(ax);
            at(0x4200daab);
            if (!zero())
                goto done;
        }
        at(0x4200daad);
        set(ax, load(reg(si) + 8));
        at(0x4200dab0);
        clear(cx);
        at(0x4200dab2);
        write_from(ax, 0, cx, 2);
        at(0x4200dab5);
    } else {
        at(0x4200da77);
        set(si, slot(12));
        at(0x4200da7a);
        copy(cx, si);
        child(0x4200da7c, Entry::Release);
        at(0x4200da81);
        clear(di);
        at(0x4200da83);
        write_from(si, 8, di);
        at(0x4200da86);
        write_from(si, 12, di);
    }
    at(0x4200da89);
    write_from(si, 16, di);
    at(0x4200da8c);
    goto success;

query:
    at(0x4200dab7);
    push(di);
    at(0x4200dab8);
    push(di);
    at(0x4200dab9);
    immediate(full);
    at(0x4200dabb);
    push(si);
    at(0x4200dabc);
    immediate(9);
    at(0x4200dabe);
    push_slot(20);
    child(0x4200dac1, Entry::Translate);
    at(0x4200dac6);
    add(sp, 24);
    at(0x4200dac9);
    test(ax);
    at(0x4200dacb);
    if (zero())
        goto conversion_error;
    at(0x4200dae3);
    set(di, slot(12));
    at(0x4200dae6);
    compare_register_data(ax, di, 12);
    at(0x4200dae9);
    if (above()) {
        at(0x4200daeb);
        push(ax);
        at(0x4200daec);
        copy(cx, di);
        child(0x4200daee, Entry::Reserve);
        at(0x4200daf3);
        test(ax);
        at(0x4200daf5);
        if (!zero())
            goto done;
    }
    at(0x4200daf7);
    push_data(di, 12);
    at(0x4200dafa);
    push_data(di, 8);
    at(0x4200dafd);
    immediate(full);
    at(0x4200daff);
    push(si);
    at(0x4200db00);
    immediate(9);
    at(0x4200db02);
    push_slot(20);
    child(0x4200db05, Entry::Translate);
    at(0x4200db0a);
    add(sp, 24);
    at(0x4200db0d);
    test(ax);
    at(0x4200db0f);
    if (zero())
        goto conversion_error;
    at(0x4200db11);
    sub(ax, 1, true);
    at(0x4200db12);
    write_from(di, 16, ax);

success:
    at(0x4200db15);
    clear(ax);
done:
    at(0x4200db17);
    pop(di);
    at(0x4200db18);
    pop(si);
    at(0x4200db19);
    pop(bp);
    at(0x4200db1a);
    ret(call);
    return;

conversion_error:
    indirect(0x4200dacd, 0x421b8de8);
    at(0x4200dad3);
    push(ax);
    child(0x4200dad4, Entry::PropagateError);
    at(0x4200dad9);
    pop(cx);
    runtime(0x4200dada, 0x42026fb4);
    at(0x4200dadf);
    set(ax, load(reg(ax)));
    at(0x4200dae1);
    goto done;
}
} // namespace
} // namespace fc::text_detail

namespace fc {
void run_wide_pair_ordinary(WidePairEntry which, const CandidateNativeCallBoundary& call,
                            CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                            CandidateNativeConditionState& flags,
                            const RuntimeMathErrorContextComposedSourceNativeComponents& components,
                            WidePairTrace* trace) {
    text_detail::Engine{{cpu, flags, trace}, fp, components}.run(which, call);
}
} // namespace fc
