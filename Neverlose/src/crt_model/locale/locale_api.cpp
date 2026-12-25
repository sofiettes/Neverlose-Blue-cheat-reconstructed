#include "names.hpp"

namespace fc::text_detail {
namespace {
// Read the current ESI after the preceding indirect call. That call may
// change either the target or the argument stack.
void call_current_esi(const NameEngine& m, U site) {
    m.at(site);
    const auto top = m.cpu.reg(sp), address = m.cpu.reg(si);
    const U before = top.read(), target = address.read();
    const auto nested = m.cpu.begin_call_with_captured_esp(site, 2, before);
    m.external(nested, target, false);
}
} // namespace

void NameEngine::enumerate(const Call& call) const {
    prologue(0x4203f97e);
    at(0x4203f983);
    sub(sp, 0x10);
    at(0x4203f986);
    push(si);
    child(0x4203f987, 0x42040069);
    at(0x4203f98c);
    copy(si, ax);
    at(0x4203f98e);
    test(si);
    at(0x4203f990);
    if (!zero()) {
        at(0x4203f992);
        push_slot(0x14);
        at(0x4203f995);
        copy(cx, si);
        at(0x4203f997);
        push_slot(0x10);
        at(0x4203f99a);
        push_slot(0xc);
        at(0x4203f99d);
        push_slot(8);
        indirect(0x4203f9a0, 0x42529000);
        call_current_esi(*this, 0x4203f9a6);
        at(0x4203f9a8);
    } else {
        // The fallback receives three addresses into this frame. Its
        // middle parameter points to a pointer to the incoming formals.
        at(0x4203f9aa);
        immediate(4);
        at(0x4203f9ac);
        set(ax, reg(bp) + 8);
        at(0x4203f9af);
        save(0u - 0xc, ax);
        at(0x4203f9b2);
        set(cx, reg(bp) - 1);
        at(0x4203f9b5);
        pop(ax);
        at(0x4203f9b6);
        save(0u - 8, ax);
        at(0x4203f9b9);
        save(0u - 0x10, ax);
        at(0x4203f9bc);
        set(ax, reg(bp) - 8);
        at(0x4203f9bf);
        push(ax);
        at(0x4203f9c0);
        set(ax, reg(bp) - 0xc);
        at(0x4203f9c3);
        push(ax);
        at(0x4203f9c4);
        set(ax, reg(bp) - 0x10);
        at(0x4203f9c7);
        push(ax);
        child(0x4203f9c8, 0x42040193);
    }
    at(0x4203f9cd);
    pop(si);
    at(0x4203f9ce);
    leave();
    at(0x4203f9cf);
    ret(call, 0x10);
}

void NameEngine::get_default(const Call& call) const {
    prologue(0x4203fbee);
    at(0x4203fbf3);
    push(si);
    child(0x4203fbf4, 0x420400d1);
    at(0x4203fbf9);
    copy(si, ax);
    at(0x4203fbfb);
    test(si);
    at(0x4203fbfd);
    if (!zero()) {
        at(0x4203fbff);
        push_slot(0xc);
        at(0x4203fc02);
        copy(cx, si);
        at(0x4203fc04);
        push_slot(8);
        indirect(0x4203fc07, 0x42529000);
        call_current_esi(*this, 0x4203fc0d);
        at(0x4203fc0f);
    } else {
        at(0x4203fc11);
        immediate(0);
        at(0x4203fc13);
        push_slot(0xc);
        at(0x4203fc16);
        push_slot(8);
        indirect(0x4203fc19, 0x421b8e54);
        at(0x4203fc1f);
        push(ax);
        child(0x4203fc20, 0x4203fd0a);
    }
    at(0x4203fc25);
    pop(si);
    at(0x4203fc26);
    pop(bp);
    at(0x4203fc27);
    ret(call, 8);
}

void NameEngine::lookup_enum(const Call& call) const {
    at(0x42040069);
    immediate(0x42165f5c);
    at(0x4204006e);
    immediate(0x42165f54);
    at(0x42040073);
    immediate(0x42181288);
    at(0x42040078);
    immediate(2);
    runtime(0x4204007a, 0x4203ffb0);
    at(0x4204007f);
    add(sp, 0x10);
    at(0x42040082);
    ret(call);
}

void NameEngine::lookup_info(const Call& call) const {
    at(0x4204009d);
    immediate(0x42165f74);
    at(0x420400a2);
    immediate(0x42165f6c);
    at(0x420400a7);
    immediate(0x4218129c);
    at(0x420400ac);
    immediate(8);
    runtime(0x420400ae, 0x4203ffb0);
    at(0x420400b3);
    add(sp, 0x10);
    at(0x420400b6);
    ret(call);
}

void NameEngine::lookup_default(const Call& call) const {
    at(0x420400d1);
    immediate(0x42165f84);
    at(0x420400d6);
    immediate(0x42165f7c);
    at(0x420400db);
    immediate(0x42194464);
    at(0x420400e0);
    immediate(0xc);
    runtime(0x420400e2, 0x4203ffb0);
    at(0x420400e7);
    add(sp, 0x10);
    at(0x420400ea);
    ret(call);
}
} // namespace fc::text_detail
