#include "names.hpp"

namespace fc::text_detail {
void NameEngine::validate_name(const Call& call) const {
    prologue(0x4203fc75);
    at(0x4203fc7a);
    push(si);
    child(0x4203fc7b, 0x420400eb);
    at(0x4203fc80);
    copy(si, ax);
    at(0x4203fc82);
    test(si);
    at(0x4203fc84);
    if (!zero()) {
        at(0x4203fc86);
        push_slot(8);
        at(0x4203fc89);
        copy(cx, si);
        indirect(0x4203fc8b, 0x42529000);
        // The indirect call reads the current ESI after the preceding call.
        at(0x4203fc91);
        const auto top = cpu.reg(sp), address = cpu.reg(si);
        const U before = top.read(), target = address.read();
        const auto nested = cpu.begin_call_with_captured_esp(0x4203fc91, 2, before);
        external(nested, target, false);
        at(0x4203fc93);
    } else {
        at(0x4203fc95);
        immediate(1);
        at(0x4203fc97);
        immediate(0);
        at(0x4203fc99);
        push_slot(8);
        child(0x4203fc9c, 0x4203fd49);
        at(0x4203fca1);
        push(ax);
        indirect(0x4203fca2, 0x421b8eb0);
    }
    at(0x4203fca8);
    pop(si);
    at(0x4203fca9);
    pop(bp);
    at(0x4203fcaa);
    ret(call, 4);
}

void NameEngine::has_modern(const Call& call) const {
    child(0x4203fea3, 0x4204004f);
    at(0x4203fea8);
    test(ax);
    at(0x4203feaa);
    part(ax, zero() ? 0u : 1u, 8);
    at(0x4203fead);
    ret(call);
}

void NameEngine::lookup_modern(const Call& call) const {
    at(0x4204004f);
    immediate(0x42165f54);
    at(0x42040054);
    immediate(0x42165f4c);
    at(0x42040059);
    immediate(0x421812d8);
    at(0x4204005e);
    immediate(1);
    runtime(0x42040060, 0x4203ffb0);
    at(0x42040065);
    add(sp, 16);
    at(0x42040068);
    ret(call);
}

void NameEngine::lookup_valid(const Call& call) const {
    at(0x420400eb);
    immediate(0x42165f94);
    at(0x420400f0);
    immediate(0x42165f8c);
    at(0x420400f5);
    immediate(0x42194494);
    at(0x420400fa);
    immediate(0x10);
    runtime(0x420400fc, 0x4203ffb0);
    at(0x42040101);
    add(sp, 16);
    at(0x42040104);
    ret(call);
}
} // namespace fc::text_detail
