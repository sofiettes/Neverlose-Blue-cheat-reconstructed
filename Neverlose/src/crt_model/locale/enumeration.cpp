#include "names.hpp"

namespace fc::text_detail {
// Only the ordinary return of the provider is modeled. The cleanup helper
// shares EBP with its caller. The adjacent unwind-only fragment is separate.
void NameEngine::enumerate_legacy(const Call& call) const {
    at(0x42040193);
    immediate(12);
    at(0x42040195);
    immediate(0x422382a0);
    LocaleEngine::runtime(0x4204019a, 0x41e02a10);
    at(0x4204019f);
    clear_local(0u - 28);
    at(0x420401a3);
    set(ax, slot(8));
    at(0x420401a6);
    push_data(ax, 0);
    LocaleEngine::runtime(0x420401a8, 0x4202a185);
    at(0x420401ad);
    pop(cx);
    at(0x420401ae);
    clear_local(0u - 4);
    at(0x420401b2);
    set(ax, slot(12));
    at(0x420401b5);
    set(ax, load(reg(ax)));
    at(0x420401b7);
    push_data(ax, 0);
    // Keep the registration result opaque. Only its lifetime and the normal
    // order of writes around the external enumeration are visible here.
    runtime(0x420401b9, 0x4200fb50);
    at(0x420401be);
    pop(cx);
    at(0x420401bf);
    store(0x425287f4, reg(ax));
    at(0x420401c4);
    immediate(1);
    at(0x420401c6);
    immediate(0x42040186);
    indirect(0x420401cb, 0x421b8d50);
    at(0x420401d1);
    copy(si, ax);
    at(0x420401d3);
    set(ax, load(0x42262700));
    at(0x420401d8);
    store(0x425287f4, reg(ax));
    at(0x420401dd);
    save(0u - 28, si);
    at(0x420401e0);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x420401e7, 0x42040203);
    at(0x420401ec);
    copy(ax, si);
    at(0x420401ee);
    set(cx, slot(0u - 16));
    at(0x420401f1);
    cpu.define_exception_chain_head(reg(cx));
    at(0x420401f8);
    pop(cx);
    at(0x420401f9);
    pop(di);
    at(0x420401fa);
    pop(si);
    at(0x420401fb);
    pop(bx);
    at(0x420401fc);
    leave();
    at(0x420401fd);
    ret(call, 12);
}

void NameEngine::enumeration_unlock(const Call& call) const {
    at(0x42040203);
    set(cx, slot(16));
    at(0x42040206);
    push_data(cx, 0);
    LocaleEngine::runtime(0x42040208, 0x4202a19c);
    at(0x4204020d);
    pop(cx);
    at(0x4204020e);
    ret(call);
}
} // namespace fc::text_detail
