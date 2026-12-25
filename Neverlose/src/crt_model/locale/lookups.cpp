#include "names.hpp"
#include <limits>

namespace fc::text_detail {
void NameEngine::alias(const Call& call) const {
    prologue(0x4204dbfe);
    at(0x4204dc03);
    push(cx);
    at(0x4204dc04);
    push(si);
    at(0x4204dc05);
    set(si, slot(12));
    at(0x4204dc08);
    clear(dx);
    at(0x4204dc0a);
    push(di);
    at(0x4204dc0b);
    add(dx, 1, true);
    at(0x4204dc0c);
    clear(di);
    at(0x4204dc0e);
    test(si);
    at(0x4204dc10);
    if (flags.read(sf) & sf)
        goto done;
    at(0x4204dc12);
    push(bx);
    do {
        at(0x4204dc13);
        test(dx);
        at(0x4204dc15);
        if (zero())
            break;
        at(0x4204dc17);
        set(ax, reg(di) + reg(si));
        at(0x4204dc1a);
        set(dx, (reg(ax) >> 31) ? full : 0u);
        at(0x4204dc1b);
        sub(ax, reg(dx));
        at(0x4204dc1d);
        copy(bx, ax);
        at(0x4204dc1f);
        set(ax, slot(8));
        at(0x4204dc22);
        sar1(bx);
        at(0x4204dc24);
        const auto product = std::int64_t(std::bit_cast<std::int32_t>(reg(bx))) * 12;
        const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
        set(cx, U(product));
        flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | zf | sf});
        at(0x4204dc27);
        save(0u - 4, cx);
        at(0x4204dc2a);
        const auto top = cpu.reg(sp), offset = cpu.reg(cx), base = cpu.reg(ax);
        const U before = top.read(), address = offset.read() + base.read();
        cpu.push_word_with_captured_esp(before, load(address));
        at(0x4204dc2d);
        set(ax, slot(16));
        at(0x4204dc30);
        push_data(ax, 0);
        child(0x4204dc32, 0x4202de0b);
        at(0x4204dc37);
        copy(dx, ax);
        at(0x4204dc39);
        pop(cx);
        at(0x4204dc3a);
        pop(cx);
        at(0x4204dc3b);
        test(dx);
        at(0x4204dc3d);
        if (zero()) {
            at(0x4204dc3f);
            set(ax, slot(8));
            at(0x4204dc42);
            set(cx, slot(0u - 4));
            at(0x4204dc45);
            add(ax, 4);
            at(0x4204dc48);
            add(cx, reg(ax));
            at(0x4204dc4a);
            set(ax, slot(16));
            at(0x4204dc4d);
            write_from(ax, 0, cx);
            at(0x4204dc4f);
        } else {
            at(0x4204dc51);
            if (flags.read(sf) & sf) {
                at(0x4204dc53);
                set(si, reg(bx) - 1);
                at(0x4204dc56);
            } else {
                at(0x4204dc58);
                set(di, reg(bx) + 1);
            }
        }
        at(0x4204dc5b);
        compare(reg(di), reg(si));
        at(0x4204dc5d);
    } while (signed_le());
    at(0x4204dc5f);
    pop(bx);
done:
    at(0x4204dc60);
    clear(ax);
    at(0x4204dc62);
    test(dx);
    at(0x4204dc64);
    pop(di);
    at(0x4204dc65);
    part(ax, zero() ? 1 : 0, 8);
    at(0x4204dc68);
    pop(si);
    at(0x4204dc69);
    leave();
    at(0x4204dc6a);
    ret(call);
}

void NameEngine::information(const Call& call) const {
    prologue(0x4203fb6a);
    at(0x4203fb6f);
    push(si);
    child(0x4203fb70, 0x4204009d);
    at(0x4203fb75);
    push_slot(20);
    at(0x4203fb78);
    copy(si, ax);
    at(0x4203fb7a);
    push_slot(16);
    at(0x4203fb7d);
    push_slot(12);
    at(0x4203fb80);
    test(si);
    at(0x4203fb82);
    if (!zero()) {
        at(0x4203fb84);
        push_slot(8);
        at(0x4203fb87);
        copy(cx, si);
        indirect(0x4203fb89, 0x42529000);
        at(0x4203fb8f);
        const auto top = cpu.reg(sp), address = cpu.reg(si);
        const U before = top.read(), target = address.read();
        const auto nested = cpu.begin_call_with_captured_esp(0x4203fb8f, 2, before);
        external(nested, target, false);
        at(0x4203fb91);
    } else {
        at(0x4203fb93);
        immediate(0);
        at(0x4203fb95);
        push_slot(8);
        child(0x4203fb98, 0x4203fd49);
        at(0x4203fb9d);
        push(ax);
        indirect(0x4203fb9e, 0x421b8df0);
    }
    at(0x4203fba4);
    pop(si);
    at(0x4203fba5);
    pop(bp);
    at(0x4203fba6);
    ret(call, 16);
}

void NameEngine::code_page_name(const Call& call) const {
    // The original has two identical unrolled word loops with different
    // epilogues. Do not fetch a second unit after a mismatch or first NUL.
    auto equal_pairwise = [&](U start) {
        for (;;) {
            at(start);
            part(dx, load(reg(ax), 2), 16);
            at(start + 3);
            cmp16(word(dx), load(reg(cx), 2));
            at(start + 6);
            if (!zero())
                return false;
            at(start + 8);
            logical(word(dx), 16);
            at(start + 11);
            if (zero())
                return true;
            at(start + 13);
            part(dx, load(reg(ax) + 2, 2), 16);
            at(start + 17);
            cmp16(word(dx), load(reg(cx) + 2, 2));
            at(start + 21);
            if (!zero())
                return false;
            at(start + 23);
            add(ax, 4);
            at(start + 26);
            add(cx, 4);
            at(start + 29);
            logical(word(dx), 16);
            at(start + 32);
            if (zero()) {
                if (start == 0x4204e201)
                    at(0x4204e223);
                return true;
            }
        }
    };
    prologue(0x4204e184);
    at(0x4204e189);
    push(cx);
    at(0x4204e18a);
    push(si);
    at(0x4204e18b);
    set(si, slot(8));
    at(0x4204e18e);
    push(di);
    at(0x4204e18f);
    test(si);
    at(0x4204e191);
    if (zero())
        goto ansi;
    at(0x4204e197);
    clear(di);
    at(0x4204e199);
    cmp16(load(reg(si), 2), word(di));
    at(0x4204e19c);
    if (zero())
        goto ansi;
    at(0x4204e1a2);
    set(cx, 0x421a9870);
    at(0x4204e1a7);
    copy(ax, si);
    if (equal_pairwise(0x4204e1a9)) {
        at(0x4204e1cb);
        copy(ax, di);
        at(0x4204e1cd);
    } else {
        at(0x4204e1cf);
        borrow_mask(ax);
        at(0x4204e1d1);
        set(ax, reg(ax) | 1);
        logical(reg(ax));
    }
    at(0x4204e1d4);
    test(ax);
    at(0x4204e1d6);
    if (zero())
        goto ansi;
    at(0x4204e1d8);
    immediate(0x421a9e2c);
    at(0x4204e1dd);
    push(si);
    child(0x4204e1de, 0x4202de0b);
    at(0x4204e1e3);
    pop(cx);
    at(0x4204e1e4);
    pop(cx);
    at(0x4204e1e5);
    test(ax);
    at(0x4204e1e7);
    if (zero())
        goto utf;
    at(0x4204e1e9);
    immediate(0x421a9e60);
    at(0x4204e1ee);
    push(si);
    child(0x4204e1ef, 0x4202de0b);
    at(0x4204e1f4);
    pop(cx);
    at(0x4204e1f5);
    pop(cx);
    at(0x4204e1f6);
    test(ax);
    at(0x4204e1f8);
    if (zero())
        goto utf;
    at(0x4204e1fa);
    set(cx, 0x421a9868);
    at(0x4204e1ff);
    copy(ax, si);
    if (!equal_pairwise(0x4204e201)) {
        at(0x4204e225);
        borrow_mask(di);
        at(0x4204e227);
        set(di, reg(di) | 1);
        logical(reg(di));
    }
    at(0x4204e22a);
    test(di);
    at(0x4204e22c);
    if (!zero())
        goto numeric;
    at(0x4204e22e);
    immediate(2);
    at(0x4204e230);
    set(ax, reg(bp) - 4);
    at(0x4204e233);
    push(ax);
    at(0x4204e234);
    immediate(0x2000000b);
    at(0x4204e239);
    goto info;
numeric:
    at(0x4204e24c);
    push(si);
    child(0x4204e24d, 0x4202ffbe);
    at(0x4204e252);
    pop(cx);
    at(0x4204e253);
    goto done;
ansi:
    at(0x4204e255);
    immediate(2);
    at(0x4204e257);
    set(ax, reg(bp) - 4);
    at(0x4204e25a);
    push(ax);
    at(0x4204e25b);
    immediate(0x20001004);
info:
    at(0x4204e260);
    set(ax, slot(12));
    at(0x4204e263);
    add(ax, 0x250);
    at(0x4204e268);
    push(ax);
    child(0x4204e269, 0x4203fb6a);
    at(0x4204e26e);
    test(ax);
    at(0x4204e270);
    if (zero()) {
        at(0x4204e272);
        goto done;
    }
    at(0x4204e23b);
    set(ax, slot(0u - 4));
    at(0x4204e23e);
    compare(reg(ax), 3);
    at(0x4204e241);
    if (bool(flags.read(sf) & sf) == bool(flags.read(of) & of))
        goto done;
utf:
    at(0x4204e243);
    set(ax, 65001);
done:
    at(0x4204e248);
    pop(di);
    at(0x4204e249);
    pop(si);
    at(0x4204e24a);
    leave();
    at(0x4204e24b);
    ret(call);
}
} // namespace fc::text_detail
