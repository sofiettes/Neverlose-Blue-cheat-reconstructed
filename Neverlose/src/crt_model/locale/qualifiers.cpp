#include "names.hpp"

namespace fc::text_detail {
namespace {
// Keep both operands from the same instruction even if resolving a deferred
// word changes other live registers.
void combine(const Integer& m, R dst, R src, bool plus) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U a = left.read(), b = right.read(), value = plus ? a + b : a - b;
    m.set(dst, value);
    m.arithmetic(a, b, value, plus);
}

void xor_frame(const Integer& m, R dst) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(bp);
    const U a = left.read(), b = right.read(), value = a ^ b;
    m.set(dst, value);
    m.logical(value);
}
} // namespace

void NameEngine::language_region(const Call& call) const {
    prologue(0x4204dc6b);
    at(0x4204dc70);
    push(cx);
    at(0x4204dc71);
    push(bx);
    at(0x4204dc72);
    push(si);
    at(0x4204dc73);
    set(si, slot(8));
    at(0x4204dc76);
    clear(bx);
    at(0x4204dc78);
    push(di);
    at(0x4204dc79);
    immediate(2);
    at(0x4204dc7b);
    pop(di);
    at(0x4204dc7c);
    set(cx, load(reg(si)));
    at(0x4204dc7e);
    save(0xfffffffcu, bx);
    at(0x4204dc81);
    set(dx, reg(cx) + 2);
    do {
        at(0x4204dc84);
        part(ax, load(reg(cx), 2), 16);
        at(0x4204dc87);
        combine(*this, cx, di, true);
        at(0x4204dc89);
        cmp16(word(ax), word(bx));
        at(0x4204dc8c);
    } while (!zero());
    at(0x4204dc8e);
    combine(*this, cx, dx, false);
    at(0x4204dc90);
    clear(ax);
    at(0x4204dc92);
    set(dx, load(reg(si) + 4));
    at(0x4204dc95);
    sar1(cx);
    at(0x4204dc97);
    compare(reg(cx), 3);
    at(0x4204dc9a);
    part(ax, zero() ? 1u : 0u, 8);
    at(0x4204dc9d);
    set(bx, reg(dx) + 2);
    at(0x4204dca0);
    write_from(si, 0x10, ax);
    do {
        at(0x4204dca3);
        part(ax, load(reg(dx), 2), 16);
        at(0x4204dca6);
        combine(*this, dx, di, true);
        at(0x4204dca8);
        const U current = word(ax);
        cmp16(current, slot(0xfffffffcu, 2));
        at(0x4204dcac);
    } while (!zero());
    at(0x4204dcae);
    combine(*this, dx, bx, false);
    at(0x4204dcb0);
    clear(ax);
    at(0x4204dcb2);
    sar1(dx);
    at(0x4204dcb4);
    compare(reg(dx), 3);
    at(0x4204dcb7);
    part(ax, zero() ? 1u : 0u, 8);
    at(0x4204dcba);
    write_from(si, 0x14, ax);
    at(0x4204dcbd);
    compare(reg(cx), 3);
    at(0x4204dcc0);
    if (!zero()) {
        at(0x4204dcc2);
        push_data(si, 0);
        child(0x4204dcc4, 0x4204e2c1);
        at(0x4204dcc9);
        pop(cx);
        at(0x4204dcca);
        copy(di, ax);
    }
    at(0x4204dccc);
    clear(bx);
    at(0x4204dcce);
    write_from(si, 0xc, di);
    at(0x4204dcd1);
    push(bx);
    at(0x4204dcd2);
    push(bx);
    at(0x4204dcd3);
    immediate(3);
    at(0x4204dcd5);
    immediate(0x4204dd04);
    child(0x4204dcda, 0x4203f97e);

    // Reacquire the current record after enumeration. A match needs a low
    // selection bit and both qualification bits.
    at(0x4204dcdf);
    set(cx, load(reg(si) + 8));
    at(0x4204dce2);
    logical(low(cx) & 7u, 8);
    at(0x4204dce5);
    part(dx, zero() ? 0u : 1u, 8);
    at(0x4204dce8);
    bit_test(cx, 9);
    at(0x4204dcec);
    part(ax, flags.read(cf) & cf, 8);
    at(0x4204dcef);
    const U both = low(dx) & low(ax);
    part(dx, both, 8);
    logical(both, 8);
    at(0x4204dcf1);
    bit_test(cx, 8);
    at(0x4204dcf5);
    part(ax, flags.read(cf) & cf, 8);
    at(0x4204dcf8);
    logical(low(ax) & low(dx), 8);
    at(0x4204dcfa);
    if (zero()) {
        at(0x4204dcfc);
        write_from(si, 8, bx);
    }
    at(0x4204dcff);
    pop(di);
    at(0x4204dd00);
    pop(si);
    at(0x4204dd01);
    pop(bx);
    at(0x4204dd02);
    leave();
    at(0x4204dd03);
    ret(call);
}

void NameEngine::language_only(const Call& call) const {
    prologue(0x4204dfe5);
    at(0x4204dfea);
    push(bx);
    at(0x4204dfeb);
    push(si);
    at(0x4204dfec);
    set(si, slot(8));
    at(0x4204dfef);
    clear(bx);
    at(0x4204dff1);
    push(di);
    at(0x4204dff2);
    immediate(2);
    at(0x4204dff4);
    pop(dx);
    at(0x4204dff5);
    set(cx, load(reg(si)));
    at(0x4204dff7);
    set(di, reg(cx) + 2);
    do {
        at(0x4204dffa);
        part(ax, load(reg(cx), 2), 16);
        at(0x4204dffd);
        combine(*this, cx, dx, true);
        at(0x4204dfff);
        cmp16(word(ax), word(bx));
        at(0x4204e002);
    } while (!zero());
    at(0x4204e004);
    combine(*this, cx, di, false);
    at(0x4204e006);
    clear(ax);
    at(0x4204e008);
    sar1(cx);
    at(0x4204e00a);
    compare(reg(cx), 3);
    at(0x4204e00d);
    part(ax, zero() ? 1u : 0u, 8);
    at(0x4204e010);
    write_from(si, 0x10, ax);
    // SETE and MOV preserve the comparison at E00A.
    at(0x4204e013);
    if (!zero()) {
        at(0x4204e015);
        push_data(si, 0);
        child(0x4204e017, 0x4204e2c1);
        at(0x4204e01c);
        pop(cx);
        at(0x4204e01d);
        copy(dx, ax);
    }
    at(0x4204e01f);
    push(bx);
    at(0x4204e020);
    push(bx);
    at(0x4204e021);
    immediate(3);
    at(0x4204e023);
    immediate(0x4204e03e);
    at(0x4204e028);
    write_from(si, 0xc, dx);
    child(0x4204e02b, 0x4203f97e);
    at(0x4204e030);
    logical(load(reg(si) + 8, 1) & 4u, 8);
    at(0x4204e034);
    if (zero()) {
        at(0x4204e036);
        write_from(si, 8, bx);
    }
    at(0x4204e039);
    pop(di);
    at(0x4204e03a);
    pop(si);
    at(0x4204e03b);
    pop(bx);
    at(0x4204e03c);
    pop(bp);
    at(0x4204e03d);
    ret(call);
}

void NameEngine::default_name(const Call& call) const {
    prologue(0x4204e0fd);
    at(0x4204e102);
    sub(sp, 0xb0);
    at(0x4204e108);
    set(ax, load(0x42262700));
    at(0x4204e10d);
    xor_frame(*this, ax);
    at(0x4204e10f);
    save(0xfffffffcu, ax);
    at(0x4204e112);
    push(si);
    at(0x4204e113);
    set(si, slot(8));
    at(0x4204e116);
    set(ax, reg(bp) - 0xb0);
    at(0x4204e11c);
    immediate(0x55);
    at(0x4204e11e);
    push(ax);
    at(0x4204e11f);
    const U address = reg(si) + 8;
    const U selected = load(address) | 0x104u;
    store(address, selected);
    logical(selected);
    child(0x4204e126, 0x4203fbee);
    at(0x4204e12b);
    compare(reg(ax), 1);
    at(0x4204e12e);
    if (!signed_le()) {
        at(0x4204e130);
        set(cx, reg(bp) - 0xb0);
        at(0x4204e136);
        push(di);
        at(0x4204e137);
        set(dx, reg(cx) + 2);
        at(0x4204e13a);
        clear(di);
        do {
            at(0x4204e13c);
            part(ax, load(reg(cx), 2), 16);
            at(0x4204e13f);
            add(cx, 2);
            at(0x4204e142);
            cmp16(word(ax), word(di));
            at(0x4204e145);
        } while (!zero());
        at(0x4204e147);
        combine(*this, cx, dx, false);
        at(0x4204e149);
        sar1(cx);
        at(0x4204e14b);
        set(ax, reg(cx) + 1);
        at(0x4204e14e);
        push(ax);
        at(0x4204e14f);
        set(ax, reg(bp) - 0xb0);
        at(0x4204e155);
        push(ax);
        at(0x4204e156);
        set(ax, reg(si) + 0x250);
        at(0x4204e15c);
        immediate(0x55);
        at(0x4204e15e);
        push(ax);
        child(0x4204e15f, 0x4204d88d);
        at(0x4204e164);
        add(sp, 0x10);
        at(0x4204e167);
        test(ax);
        at(0x4204e169);
        if (!zero()) {
            at(0x4204e179);
            push(di);
            at(0x4204e17a);
            push(di);
            at(0x4204e17b);
            push(di);
            at(0x4204e17c);
            push(di);
            at(0x4204e17d);
            push(di);
            terminal(0x4204e17e, 0x4204e183);
        }
        at(0x4204e16b);
        pop(di);
    }
    at(0x4204e16c);
    set(cx, slot(0xfffffffcu));
    at(0x4204e16f);
    xor_frame(*this, cx);
    at(0x4204e171);
    pop(si);
    runtime(0x4204e172, 0x41da7c5c);
    at(0x4204e177);
    leave();
    at(0x4204e178);
    ret(call);
}

void NameEngine::name_matches(const Call& call) const {
    prologue(0x4204e274);
    at(0x4204e279);
    sub(sp, 0x18);
    at(0x4204e27c);
    set(ax, load(0x42262700));
    at(0x4204e281);
    xor_frame(*this, ax);
    at(0x4204e283);
    save(0xfffffffcu, ax);
    at(0x4204e286);
    push(si);
    at(0x4204e287);
    set(si, slot(8));
    at(0x4204e28a);
    set(ax, reg(bp) - 0x18);
    at(0x4204e28d);
    immediate(9);
    at(0x4204e28f);
    push(ax);
    at(0x4204e290);
    immediate(0x59);
    at(0x4204e292);
    push(si);
    child(0x4204e293, 0x4203fb6a);
    at(0x4204e298);
    test(ax);
    at(0x4204e29a);
    if (zero()) {
        at(0x4204e2b2);
        clear(ax);
    } else {
        at(0x4204e29c);
        immediate(9);
        at(0x4204e29e);
        set(ax, reg(bp) - 0x18);
        at(0x4204e2a1);
        push(si);
        at(0x4204e2a2);
        push(ax);
        child(0x4204e2a3, 0x4204d9bf);
        at(0x4204e2a8);
        add(sp, 0xc);
        at(0x4204e2ab);
        negate(ax);
        at(0x4204e2ad);
        borrow_mask(ax);
        at(0x4204e2af);
        add(ax, 1, true);
        at(0x4204e2b0);
    }
    at(0x4204e2b4);
    set(cx, slot(0xfffffffcu));
    at(0x4204e2b7);
    xor_frame(*this, cx);
    at(0x4204e2b9);
    pop(si);
    runtime(0x4204e2ba, 0x41da7c5c);
    at(0x4204e2bf);
    leave();
    at(0x4204e2c0);
    ret(call);
}

void NameEngine::leading_letters(const Call& call) const {
    prologue(0x4204e2c1);
    at(0x4204e2c6);
    set(cx, slot(8));
    at(0x4204e2c9);
    clear(dx);
    at(0x4204e2cb);
    test(cx);
    at(0x4204e2cd);
    if (zero()) {
        at(0x4204e2cf);
        clear(ax);
        at(0x4204e2d1);
        pop(bp);
        at(0x4204e2d2);
        ret(call);
        return;
    }
    for (;;) {
        at(0x4204e2d3);
        set(ax, load(reg(cx), 2));
        at(0x4204e2d6);
        add(cx, 2);
        at(0x4204e2d9);
        cmp16(word(ax), 0x41);
        at(0x4204e2dd);
        bool upper = false;
        if (!(flags.read(cf) & cf)) {
            at(0x4204e2df);
            cmp16(word(ax), 0x5a);
            at(0x4204e2e3);
            upper = !above();
        }
        if (!upper) {
            // The original ADD updates the whole register before CMP AX.
            at(0x4204e2e5);
            add(ax, 0xffffff9fu);
            at(0x4204e2e8);
            cmp16(word(ax), 0x19);
            at(0x4204e2ec);
            if (above())
                break;
        }
        at(0x4204e2ee);
        add(dx, 1, true);
        at(0x4204e2ef);
    }
    at(0x4204e2f1);
    copy(ax, dx);
    at(0x4204e2f3);
    pop(bp);
    at(0x4204e2f4);
    ret(call);
}
} // namespace fc::text_detail
