#include "names.hpp"

namespace fc::text_detail {
void NameEngine::narrow_entry(const Call& call) const {
    prologue(0x42033444);
    at(0x42033449);
    sub(sp, 0x14);
    child(0x4203344c, 0x4203feae);
    // Retain references to both incoming arguments. The lock and unlock
    // helpers each read a separate copy of the lock index.
    at(0x42033451);
    set(ax, reg(bp) + 8);
    at(0x42033454);
    save(0u - 0x14, ax);
    at(0x42033457);
    set(cx, reg(bp) - 1);
    at(0x4203345a);
    immediate(4);
    at(0x4203345c);
    set(ax, reg(bp) + 12);
    at(0x4203345f);
    save(0u - 0x10, ax);
    at(0x42033462);
    pop(ax);
    at(0x42033463);
    save(0u - 8, ax);
    at(0x42033466);
    save(0u - 12, ax);
    at(0x42033469);
    set(ax, reg(bp) - 8);
    at(0x4203346c);
    push(ax);
    at(0x4203346d);
    set(ax, reg(bp) - 0x14);
    at(0x42033470);
    push(ax);
    at(0x42033471);
    set(ax, reg(bp) - 12);
    at(0x42033474);
    push(ax);
    child(0x42033475, 0x42033676);
    at(0x4203347a);
    leave();
    at(0x4203347b);
    ret(call);
}

void NameEngine::narrow_locked(const Call& call) const {
    at(0x42033676);
    immediate(12);
    at(0x42033678);
    immediate(0x42237f70);
    LocaleEngine::runtime(0x4203367d, 0x41e02a10);
    at(0x42033682);
    clear_local(0u - 0x1c);
    at(0x42033686);
    set(ax, slot(8));
    at(0x42033689);
    push_data(ax, 0);
    LocaleEngine::runtime(0x4203368b, 0x4202a185);
    at(0x42033690);
    pop(cx);
    at(0x42033691);
    clear_local(0u - 4);
    at(0x42033695);
    set(cx, slot(12));
    child(0x42033698, 0x42033517);
    at(0x4203369d);
    copy(si, ax);
    at(0x4203369f);
    save(0u - 0x1c, si);
    at(0x420336a2);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x420336a9, 0x420336c5);
    at(0x420336ae);
    copy(ax, si);
    at(0x420336b0);
    set(cx, slot(0u - 16));
    at(0x420336b3);
    cpu.define_exception_chain_head(reg(cx));
    at(0x420336ba);
    pop(cx);
    at(0x420336bb);
    pop(di);
    at(0x420336bc);
    pop(si);
    at(0x420336bd);
    pop(bx);
    at(0x420336be);
    leave();
    at(0x420336bf);
    ret(call, 12);
}

// The normal call goes directly to C5 with its parent's EBP intact.
void NameEngine::narrow_unlock(const Call& call) const {
    at(0x420336c5);
    set(ax, slot(16));
    at(0x420336c8);
    push_data(ax, 0);
    LocaleEngine::runtime(0x420336ca, 0x4202a19c);
    at(0x420336cf);
    pop(cx);
    at(0x420336d0);
    ret(call);
}
} // namespace fc::text_detail
