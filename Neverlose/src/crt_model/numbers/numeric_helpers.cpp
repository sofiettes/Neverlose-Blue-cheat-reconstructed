#include "names.hpp"

namespace fc::text_detail {
namespace {
// Resolve the two input registers from the same instruction snapshot.
void mask_classification(const NameEngine& m, R source) {
    const auto classification = m.cpu.reg(ax), mask = m.cpu.reg(source);
    const U bits = classification.read(), requested = mask.read(), result = bits & requested;
    m.set(ax, result);
    m.logical(result);
}
} // namespace

void NameEngine::check_source(const Call& call) const {
    at(0x42019a2a);
    compare(load(reg(cx)), 0);
    at(0x42019a2d);
    if (!zero()) {
        at(0x42019a42);
        part(ax, 1, 8);
        at(0x42019a44);
        ret(call);
        return;
    }
    runtime(0x42019a2f, 0x42026fb4);
    at(0x42019a34);
    store(reg(ax), 0x16);
    child(0x42019a3a, 0x42028cdf);
    at(0x42019a3f);
    part(ax, 0, 8);
    logical(0, 8);
    at(0x42019a41);
    ret(call);
}

void NameEngine::unread_unit(const Call& call) const {
    prologue(0x42019a45);
    at(0x42019a4a);
    set(ax, load(reg(cx)));
    at(0x42019a4c);
    add(ax, 0u - 2);
    at(0x42019a4f);
    write_from(cx, 0, ax);
    at(0x42019a51);
    part(cx, slot(8, 2), 16);
    at(0x42019a55);
    logical(word(cx), 16);
    at(0x42019a58);
    if (!zero()) {
        at(0x42019a5a);
        const auto cursor = cpu.reg(ax), unit = cpu.reg(cx);
        const U address = cursor.read(), expected = unit.read_masked(0xffff);
        cmp16(load(address, 2), expected);
        at(0x42019a5d);
        if (!zero()) {
            runtime(0x42019a5f, 0x42026fb4);
            at(0x42019a64);
            store(reg(ax), 0x16);
            child(0x42019a6a, 0x42028cdf);
        }
    }
    at(0x42019a6f);
    pop(bp);
    at(0x42019a70);
    ret(call, 4);
}

void NameEngine::range_error(const Call& call) const {
    prologue(0x4201b174);
    at(0x4201b179);
    logical(slot(8, 1) & 4u, 8);
    at(0x4201b17d);
    if (!zero())
        goto overflow;
    at(0x4201b17f);
    logical(slot(8, 1) & 1u, 8);
    at(0x4201b183);
    if (!zero()) {
        at(0x4201b185);
        logical(slot(8, 1) & 2u, 8);
        at(0x4201b189);
        if (zero()) {
            at(0x4201b198);
            compare(slot(12), 0x7fffffffu);
            at(0x4201b19f);
            part(ax, above() ? 1u : 0u, 8);
            at(0x4201b1a2);
            pop(bp);
            at(0x4201b1a3);
            ret(call);
            return;
        }
        at(0x4201b18b);
        compare(slot(12), 0x80000000u);
        at(0x4201b192);
        if (above())
            goto overflow;
    }
    at(0x4201b194);
    part(ax, 0, 8);
    logical(0, 8);
    at(0x4201b196);
    pop(bp);
    at(0x4201b197);
    ret(call);
    return;
overflow:
    at(0x4201b1a4);
    part(ax, 1, 8);
    at(0x4201b1a6);
    pop(bp);
    at(0x4201b1a7);
    ret(call);
}

void NameEngine::classify_unit(const Call& call) const {
    prologue(0x42042faa);
    at(0x42042faf);
    push(cx);
    at(0x42042fb0);
    push(cx);
    at(0x42042fb1);
    part(ax, slot(8, 2), 16);
    at(0x42042fb5);
    set(cx, 0xffff);
    at(0x42042fba);
    push(si);
    at(0x42042fbb);
    part(si, slot(12, 2), 16);
    at(0x42042fbf);
    set(dx, word(si));
    at(0x42042fc2);
    cmp16(word(ax), word(cx));
    at(0x42042fc5);
    if (zero())
        goto unmatched;
    at(0x42042fc7);
    set(cx, 0x100);
    at(0x42042fcc);
    cmp16(word(ax), word(cx));
    at(0x42042fcf);
    if (flags.read(cf) & cf) {
        at(0x42042fd1);
        set(cx, word(ax));
        at(0x42042fd4);
        set(ax, load(0x424adf1c));
        at(0x42042fd9);
        const auto base = cpu.reg(ax), index = cpu.reg(cx);
        const U table = base.read(), unit = index.read();
        set(ax, load(table + unit * 2u, 2));
        at(0x42042fdd);
        mask_classification(*this, dx);
        at(0x42042fdf);
        goto finish;
    }

    // Only the low words of the two saved stack slots are input and output.
    at(0x42042fe1);
    save(0u - 8, ax, 2);
    at(0x42042fe5);
    clear(ax);
    at(0x42042fe7);
    save(0u - 4, ax, 2);
    at(0x42042feb);
    set(ax, reg(bp) - 4);
    at(0x42042fee);
    push(ax);
    at(0x42042fef);
    immediate(1);
    at(0x42042ff1);
    set(ax, reg(bp) - 8);
    at(0x42042ff4);
    push(ax);
    at(0x42042ff5);
    immediate(1);
    child(0x42042ff7, 0x420505c6);
    at(0x42042ffc);
    add(sp, 0x10);
    at(0x42042fff);
    test(ax);
    at(0x42043001);
    if (zero())
        goto unmatched;
    at(0x42043003);
    set(ax, slot(0u - 4, 2));
    at(0x42043007);
    set(cx, word(si));
    at(0x4204300a);
    mask_classification(*this, cx);
    at(0x4204300c);
    goto finish;
unmatched:
    at(0x4204300e);
    clear(ax);
finish:
    at(0x42043010);
    pop(si);
    at(0x42043011);
    leave();
    at(0x42043012);
    ret(call);
}

void NameEngine::classify_external(const Call& call) const {
    prologue(0x420505c6);
    at(0x420505cb);
    push_slot(0x14);
    at(0x420505ce);
    push_slot(0x10);
    at(0x420505d1);
    push_slot(0xc);
    at(0x420505d4);
    push_slot(8);
    indirect(0x420505d7, 0x421b8e28);
    at(0x420505dd);
    pop(bp);
    at(0x420505de);
    ret(call);
}
} // namespace fc::text_detail
