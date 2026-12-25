#include "names.hpp"

namespace fc::text_detail {
void NameEngine::map_counted(const Call& call) const {
    prologue(0x4204c4b4);
    at(0x4204c4b9);
    push(si);
    at(0x4204c4ba);
    set(si, slot(20));
    at(0x4204c4bd);
    test(si);
    at(0x4204c4bf);
    if (!signed_le()) {
        // Keep the terminating unit only if it lies within the specified span.
        at(0x4204c4c1);
        push(si);
        at(0x4204c4c2);
        push_slot(16);
        child(0x4204c4c5, 0x42034fb2);
        at(0x4204c4ca);
        pop(cx);
        at(0x4204c4cb);
        const auto count = cpu.reg(ax), maximum = cpu.reg(si);
        const U a = count.read(), b = maximum.read();
        compare(a, b);
        at(0x4204c4cd);
        pop(cx);
        at(0x4204c4ce);
        set(si, reg(ax) + 1);
        at(0x4204c4d1);
        const U f = flags.read(sf | of);
        if (bool(f & sf) == bool(f & of)) {
            at(0x4204c4d3);
            copy(si, ax);
        }
    }
    at(0x4204c4d5);
    clear(ax);
    at(0x4204c4d7);
    push(ax);
    at(0x4204c4d8);
    push(ax);
    at(0x4204c4d9);
    push(ax);
    at(0x4204c4da);
    push_slot(28);
    at(0x4204c4dd);
    push_slot(24);
    at(0x4204c4e0);
    push(si);
    at(0x4204c4e1);
    push_slot(16);
    at(0x4204c4e4);
    push_slot(12);
    at(0x4204c4e7);
    push_slot(8);
    child(0x4204c4ea, 0x4203fcad);
    at(0x4204c4ef);
    pop(si);
    at(0x4204c4f0);
    pop(bp);
    at(0x4204c4f1);
    ret(call);
}

void NameEngine::map_wide(const Call& call) const {
    prologue(0x4203fcad);
    at(0x4203fcb2);
    push(si);
    child(0x4203fcb3, 0x42040105);
    at(0x4203fcb8);
    copy(si, ax);
    at(0x4203fcba);
    test(si);
    at(0x4203fcbc);
    if (!zero()) {
        at(0x4203fcbe);
        push_slot(40);
        at(0x4203fcc1);
        copy(cx, si);
        at(0x4203fcc3);
        push_slot(36);
        at(0x4203fcc6);
        push_slot(32);
        at(0x4203fcc9);
        push_slot(28);
        at(0x4203fccc);
        push_slot(24);
        at(0x4203fccf);
        push_slot(20);
        at(0x4203fcd2);
        push_slot(16);
        at(0x4203fcd5);
        push_slot(12);
        at(0x4203fcd8);
        push_slot(8);
        indirect(0x4203fcdb, 0x42529000);
        // The intermediate provider can update ESI. Resolve the token from
        // the new phase, just as the other locale conversion wrappers do.
        at(0x4203fce1);
        const auto top = cpu.reg(sp), target = cpu.reg(si);
        const U before = top.read(), address = target.read();
        const auto nested = cpu.begin_call_with_captured_esp(0x4203fce1, 2, before);
        external(nested, address, false);
        at(0x4203fce3);
    } else {
        at(0x4203fce5);
        push_slot(28);
        at(0x4203fce8);
        push_slot(24);
        at(0x4203fceb);
        push_slot(20);
        at(0x4203fcee);
        push_slot(16);
        at(0x4203fcf1);
        push_slot(12);
        at(0x4203fcf4);
        immediate(0);
        at(0x4203fcf6);
        push_slot(8);
        child(0x4203fcf9, 0x4203fd49);
        at(0x4203fcfe);
        push(ax);
        indirect(0x4203fcff, 0x421b8ec0);
    }
    at(0x4203fd05);
    pop(si);
    at(0x4203fd06);
    pop(bp);
    at(0x4203fd07);
    ret(call, 36);
}

void NameEngine::lookup_map(const Call& call) const {
    at(0x42040105);
    immediate(0x42165f9c);
    at(0x4204010a);
    immediate(0x42165f94);
    at(0x4204010f);
    immediate(0x421812c8);
    at(0x42040114);
    immediate(17);
    runtime(0x42040116, 0x4203ffb0);
    at(0x4204011b);
    add(sp, 16);
    at(0x4204011e);
    ret(call);
}
} // namespace fc::text_detail
