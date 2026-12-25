#include "names.hpp"

namespace fc::text_detail {
namespace {
void compare_input(const NameEngine& m) {
    const auto frame = m.cpu.reg(bp), accumulator = m.cpu.reg(ax);
    const U address = frame.read() + 8, value = accumulator.read_masked(0xffffu);
    m.cmp16(m.load(address, 2, true), value);
}

void mapped_byte(const NameEngine& m) {
    const auto table = m.cpu.reg(ax), index = m.cpu.reg(dx);
    const U address = table.read() + index.read();
    m.set(ax, m.load(address, 1));
}
} // namespace

void NameEngine::lower_default(const Call& call) const {
    prologue(0x42034b0e);
    at(0x42034b13);
    immediate(0);
    at(0x42034b15);
    push_slot(8);
    child(0x42034b18, 0x42034b21);
    at(0x42034b1d);
    pop(cx);
    at(0x42034b1e);
    pop(cx);
    at(0x42034b1f);
    pop(bp);
    at(0x42034b20);
    ret(call);
}

void NameEngine::lower_locale(const Call& call) const {
    prologue(0x42034b21);
    at(0x42034b26);
    set(ax, 0xffff);
    at(0x42034b2b);
    sub(sp, 0x14);
    at(0x42034b2e);
    compare_input(*this);
    at(0x42034b32);
    if (zero())
        goto finish;
    at(0x42034b38);
    push(si);
    at(0x42034b39);
    push_slot(0xc);
    at(0x42034b3c);
    set(cx, reg(bp) - 0x14);
    runtime(0x42034b3f, 0x4200d7bb);
    at(0x42034b44);
    set(cx, slot(0u - 0x10));
    at(0x42034b47);
    set(si, 0x100);
    at(0x42034b4c);
    part(ax, slot(8, 2), 16);
    at(0x42034b50);
    compare(load(reg(cx) + 8), 0xfde9);
    at(0x42034b57);
    if (zero()) {
        // UTF-8 sends every non-ASCII unit to the wide mapper.
        at(0x42034b59);
        set(dx, reg(si) - 0x80);
        at(0x42034b5c);
        cmp16(word(ax), word(dx));
        at(0x42034b5f);
        if (!(flags.read(cf) & cf))
            goto wide;
        at(0x42034b61);
        set(dx, low(ax));
        at(0x42034b64);
        logical(load(0x42164062 + reg(dx) * 2, 1) & 1u, 8);
        at(0x42034b6c);
        if (!zero()) {
            at(0x42034b6e);
            set(ax, load(reg(cx) + 0x94));
            at(0x42034b74);
            mapped_byte(*this);
            at(0x42034b78);
        } else {
            at(0x42034b7a);
            set(ax, low(ax));
        }
        at(0x42034b7d);
        set(ax, word(ax));
        at(0x42034b80);
    } else {
        at(0x42034b82);
        cmp16(word(ax), word(si));
        at(0x42034b85);
        if (flags.read(cf) & cf) {
            at(0x42034b87);
            set(dx, low(ax));
            at(0x42034b8a);
            logical(load(0x42164062 + reg(dx) * 2, 1) & 1u, 8);
            at(0x42034b92);
            if (!zero()) {
                at(0x42034b94);
                set(ax, load(reg(cx) + 0x94));
                at(0x42034b9a);
                mapped_byte(*this);
                at(0x42034b9e);
            } else {
                at(0x42034ba0);
                set(ax, low(ax));
                at(0x42034ba3);
            }
        } else {
            at(0x42034ba5);
            compare(load(reg(cx) + 0xa8), 0);
            at(0x42034bac);
            if (!zero())
                goto wide;
        }
    }
    at(0x42034bae);
    set(ax, word(ax));
    at(0x42034bb1);
    set(ax, word(ax));
    at(0x42034bb4);
    goto extend;
wide:
    at(0x42034bb6);
    immediate(1);
    at(0x42034bb8);
    set(ax, reg(bp) - 4);
    at(0x42034bbb);
    push(ax);
    at(0x42034bbc);
    immediate(1);
    at(0x42034bbe);
    set(ax, reg(bp) + 8);
    at(0x42034bc1);
    push(ax);
    at(0x42034bc2);
    push(si);
    at(0x42034bc3);
    push_data(cx, 0xa8);
    child(0x42034bc9, 0x4204c4b4);
    at(0x42034bce);
    add(sp, 0x18);
    at(0x42034bd1);
    test(ax);
    at(0x42034bd3);
    if (!zero())
        goto converted;
    at(0x42034bd5);
    set(ax, slot(8, 2));
extend:
    at(0x42034bd9);
    set(ax, word(ax));
    at(0x42034bdc);
    goto cleanup;
converted:
    at(0x42034bde);
    set(ax, slot(0u - 4, 2));
cleanup:
    at(0x42034be2);
    cmp_byte(slot(0u - 8, 1));
    at(0x42034be6);
    pop(si);
    at(0x42034be7);
    if (!zero()) {
        at(0x42034be9);
        set(cx, slot(0u - 0x14));
        at(0x42034bec);
        and_data(reg(cx) + 0x350, 0xfffffffdu);
    }
finish:
    at(0x42034bf3);
    leave();
    at(0x42034bf4);
    ret(call);
}

void NameEngine::upper_default(const Call& call) const {
    prologue(0x42034bf5);
    at(0x42034bfa);
    immediate(0);
    at(0x42034bfc);
    push_slot(8);
    child(0x42034bff, 0x42034c08);
    at(0x42034c04);
    pop(cx);
    at(0x42034c05);
    pop(cx);
    at(0x42034c06);
    pop(bp);
    at(0x42034c07);
    ret(call);
}

void NameEngine::upper_locale(const Call& call) const {
    prologue(0x42034c08);
    at(0x42034c0d);
    set(ax, 0xffff);
    at(0x42034c12);
    sub(sp, 0x14);
    at(0x42034c15);
    compare_input(*this);
    at(0x42034c19);
    if (zero())
        goto finish;
    at(0x42034c1f);
    push_slot(0xc);
    at(0x42034c22);
    set(cx, reg(bp) - 0x14);
    runtime(0x42034c25, 0x4200d7bb);
    at(0x42034c2a);
    set(ax, slot(0u - 0x10));
    at(0x42034c2d);
    part(cx, slot(8, 2), 16);
    at(0x42034c31);
    compare(load(reg(ax) + 8), 0xfde9);
    at(0x42034c38);
    if (zero()) {
        at(0x42034c3a);
        set(dx, 0x80);
        at(0x42034c3f);
        cmp16(word(cx), word(dx));
        at(0x42034c42);
        if (!(flags.read(cf) & cf))
            goto wide;
        at(0x42034c44);
        set(dx, low(cx));
        at(0x42034c47);
        logical(load(0x42164062 + reg(dx) * 2, 1) & 2u, 8);
        at(0x42034c4f);
        if (!zero()) {
            at(0x42034c51);
            set(ax, load(reg(ax) + 0x98));
            at(0x42034c57);
            mapped_byte(*this);
            at(0x42034c5b);
        } else {
            at(0x42034c5d);
            set(ax, low(cx));
        }
        at(0x42034c60);
        set(ax, word(ax));
        at(0x42034c63);
    } else {
        at(0x42034c65);
        set(dx, 0x100);
        at(0x42034c6a);
        cmp16(word(cx), word(dx));
        at(0x42034c6d);
        if (flags.read(cf) & cf) {
            at(0x42034c6f);
            set(dx, low(cx));
            at(0x42034c72);
            logical(load(0x42164062 + reg(dx) * 2, 1) & 2u, 8);
            at(0x42034c7a);
            if (!zero()) {
                at(0x42034c7c);
                set(ax, load(reg(ax) + 0x98));
                at(0x42034c82);
                mapped_byte(*this);
                at(0x42034c86);
            } else {
                at(0x42034c88);
                set(ax, low(cx));
            }
        } else {
            at(0x42034c90);
            compare(load(reg(ax) + 0xa8), 0);
            at(0x42034c97);
            if (!zero())
                goto wide;
            at(0x42034c99);
            set(ax, word(cx));
            goto narrow;
        }
    }
    at(0x42034c8b);
    set(ax, word(ax));
    at(0x42034c8e);
narrow:
    at(0x42034c9c);
    set(ax, word(ax));
    at(0x42034c9f);
    goto extend;
wide:
    at(0x42034ca1);
    immediate(1);
    at(0x42034ca3);
    set(cx, reg(bp) - 4);
    at(0x42034ca6);
    push(cx);
    at(0x42034ca7);
    immediate(1);
    at(0x42034ca9);
    set(cx, reg(bp) + 8);
    at(0x42034cac);
    push(cx);
    at(0x42034cad);
    immediate(0x200);
    at(0x42034cb2);
    push_data(ax, 0xa8);
    child(0x42034cb8, 0x4204c4b4);
    at(0x42034cbd);
    add(sp, 0x18);
    at(0x42034cc0);
    test(ax);
    at(0x42034cc2);
    if (!zero())
        goto converted;
    at(0x42034cc4);
    set(ax, slot(8, 2));
extend:
    at(0x42034cc8);
    set(ax, word(ax));
    at(0x42034ccb);
    goto cleanup;
converted:
    at(0x42034ccd);
    set(ax, slot(0u - 4, 2));
cleanup:
    at(0x42034cd1);
    cmp_byte(slot(0u - 8, 1));
    at(0x42034cd5);
    if (!zero()) {
        at(0x42034cd7);
        set(cx, slot(0u - 0x14));
        at(0x42034cda);
        and_data(reg(cx) + 0x350, 0xfffffffdu);
    }
finish:
    at(0x42034ce1);
    leave();
    at(0x42034ce2);
    ret(call);
}
} // namespace fc::text_detail
