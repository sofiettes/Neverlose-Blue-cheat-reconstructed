#include "names.hpp"

namespace fc::text_detail {
namespace {
void digit_offset(const NameEngine& m) {
    // SBB CL,CL depends on carry alone. Preserve the high bytes of ECX.
    const bool borrow = (m.flags.read(cf) & cf) != 0;
    m.part(cx, borrow ? 0xff : 0, 8);
    m.flags.apply({all, borrow ? (cf | pf | af | sf) : (zf | pf), 0});
}

void add_byte(const NameEngine& m, U operand) {
    const U a = m.low(cx), value = (a + operand) & 0xff;
    m.part(cx, value, 8);
    m.arithmetic(a, operand, value, true, false, 0x80);
}
} // namespace

void NameEngine::format64_entry(const Call& call) const {
    prologue(0x4204c0e3);
    at(0x4204c0e8);
    immediate(0);
    at(0x4204c0ea);
    push_slot(0x18);
    at(0x4204c0ed);
    push_slot(0x14);
    at(0x4204c0f0);
    push_slot(0x10);
    at(0x4204c0f3);
    push_slot(0xc);
    at(0x4204c0f6);
    push_slot(8);
    child(0x4204c0f9, 0x4204c103);
    at(0x4204c0fe);
    add(sp, 0x18);
    at(0x4204c101);
    pop(bp);
    at(0x4204c102);
    ret(call);
}

void NameEngine::format64_checked(const Call& call) const {
    prologue(0x4204c103);
    at(0x4204c108);
    set(cx, slot(0x10));
    at(0x4204c10b);
    push(si);
    at(0x4204c10c);
    test(cx);
    at(0x4204c10e);
    if (zero()) {
        runtime(0x4204c110, 0x42026fb4);
        at(0x4204c115);
        immediate(0x16);
        at(0x4204c117);
        pop(si);
        at(0x4204c118);
        write_from(ax, 0, si);
        child(0x4204c11a, 0x42028cdf);
        at(0x4204c11f);
        copy(ax, si);
        at(0x4204c121);
        goto finish;
    }
    at(0x4204c123);
    set(dx, slot(0x14));
    at(0x4204c126);
    push(bx);
    at(0x4204c127);
    test(dx);
    at(0x4204c129);
    if (zero())
        goto invalid;
    // The full low flag byte is used for this length check. The digit
    // loop treats every nonzero byte as a request for a single minus sign.
    at(0x4204c12b);
    set(bx, slot(0x1c));
    at(0x4204c12e);
    set(ax, low(bx));
    at(0x4204c131);
    add(ax, 1, true);
    at(0x4204c132);
    store(reg(cx), 0, 1);
    at(0x4204c135);
    compare(reg(dx), reg(ax));
    at(0x4204c137);
    if (!above()) {
        runtime(0x4204c139, 0x42026fb4);
        at(0x4204c13e);
        immediate(0x22);
        at(0x4204c140);
        goto report;
    }
    at(0x4204c142);
    set(si, slot(0x18));
    at(0x4204c145);
    set(ax, reg(si) - 2);
    at(0x4204c148);
    compare(reg(ax), 0x22);
    at(0x4204c14b);
    if (!above())
        goto digits;
invalid:
    runtime(0x4204c14d, 0x42026fb4);
    at(0x4204c152);
    immediate(0x16);
report:
    at(0x4204c154);
    pop(si);
    at(0x4204c155);
    write_from(ax, 0, si);
    child(0x4204c157, 0x42028cdf);
    at(0x4204c15c);
    copy(ax, si);
    at(0x4204c15e);
    goto restore;
digits:
    at(0x4204c160);
    push(bx);
    at(0x4204c161);
    push(si);
    at(0x4204c162);
    push(dx);
    at(0x4204c163);
    push(cx);
    at(0x4204c164);
    push_slot(0xc);
    at(0x4204c167);
    push_slot(8);
    child(0x4204c16a, 0x4204c176);
    at(0x4204c16f);
    add(sp, 0x18);
restore:
    at(0x4204c172);
    pop(bx);
finish:
    at(0x4204c173);
    pop(si);
    at(0x4204c174);
    pop(bp);
    at(0x4204c175);
    ret(call);
}

void NameEngine::format64_digits(const Call& call) const {
    constexpr U length = 0u - 4, cursor = 0u - 8, temp = 0u - 12, radix = 0u - 16, begin = 0u - 20,
                last = 0u - 24;
    prologue(0x4204c176);
    at(0x4204c17b);
    sub(sp, 0x18);
    at(0x4204c17e);
    set(cx, slot(0x10));
    at(0x4204c181);
    copy(dx, cx);
    at(0x4204c183);
    set(ax, slot(8));
    at(0x4204c186);
    push(si);
    at(0x4204c187);
    clear(si);
    at(0x4204c189);
    save(cursor, cx);
    at(0x4204c18c);
    cmp_byte(slot(0x1c, 1));
    at(0x4204c190);
    push(di);
    at(0x4204c191);
    set(di, slot(0xc));
    at(0x4204c194);
    save(length, si);
    at(0x4204c197);
    save(temp, ax);
    at(0x4204c19a);
    if (!zero()) {
        at(0x4204c19c);
        add(si, 1, true);
        at(0x4204c19d);
        store(reg(cx), 0x2d, 1);
        at(0x4204c1a0);
        negate(ax);
        at(0x4204c1a2);
        save(length, si);
        at(0x4204c1a5);
        set(dx, reg(cx) + 1);
        at(0x4204c1a8);
        save(temp, ax);
        at(0x4204c1ab);
        add(di, flags.read(cf) & cf);
        at(0x4204c1ae);
        save(cursor, dx);
        at(0x4204c1b1);
        negate(di);
    }
    at(0x4204c1b3);
    set(si, slot(temp));
    at(0x4204c1b6);
    push(bx);
    at(0x4204c1b7);
    set(bx, slot(0x18));
    at(0x4204c1ba);
    save(begin, dx);
    at(0x4204c1bd);
    save(radix, bx);
    // Each helper consumes four argument words. The quotient reads the
    // saved radix independently after the remainder has been computed.
    do {
        at(0x4204c1c0);
        immediate(0);
        at(0x4204c1c2);
        push(bx);
        at(0x4204c1c3);
        push(di);
        at(0x4204c1c4);
        push(si);
        at(0x4204c1c5);
        save(last, dx);
        child(0x4204c1c8, 0x41e03110);
        at(0x4204c1cd);
        immediate(0);
        at(0x4204c1cf);
        push_slot(radix);
        at(0x4204c1d2);
        copy(bx, ax);
        at(0x4204c1d4);
        push(di);
        at(0x4204c1d5);
        push(si);
        child(0x4204c1d6, 0x41da7e00);
        at(0x4204c1db);
        immediate(9);
        at(0x4204c1dd);
        pop(cx);
        at(0x4204c1de);
        compare(reg(cx), reg(bx));
        at(0x4204c1e0);
        copy(si, ax);
        at(0x4204c1e2);
        set(ax, slot(cursor));
        at(0x4204c1e5);
        copy(di, dx);
        at(0x4204c1e7);
        digit_offset(*this);
        at(0x4204c1e9);
        part(cx, low(cx) & 0x27, 8);
        logical(low(cx), 8);
        at(0x4204c1ec);
        add_byte(*this, 0x30);
        at(0x4204c1ef);
        add_byte(*this, low(bx));
        at(0x4204c1f1);
        set(dx, reg(ax) + 1);
        at(0x4204c1f4);
        write_from(ax, 0, cx, 1);
        at(0x4204c1f6);
        set(ax, slot(length));
        at(0x4204c1f9);
        add(ax, 1, true);
        at(0x4204c1fa);
        save(temp, dx);
        at(0x4204c1fd);
        save(length, ax);
        at(0x4204c200);
        test(di);
        at(0x4204c202);
        if (!zero())
            goto more;
        at(0x4204c204);
        test(si);
        at(0x4204c206);
        if (zero())
            goto done;
    more:
        at(0x4204c208);
        set(cx, slot(0x14));
        at(0x4204c20b);
        set(bx, slot(radix));
        at(0x4204c20e);
        save(cursor, dx);
        at(0x4204c211);
        compare(reg(ax), reg(cx));
        at(0x4204c213);
    } while (flags.read(cf) & cf);
    at(0x4204c215);
    set(dx, slot(temp));
check:
    at(0x4204c218);
    set(si, slot(begin));
    at(0x4204c21b);
    pop(bx);
    at(0x4204c21c);
    compare(reg(ax), reg(cx));
    at(0x4204c21e);
    if (flags.read(cf) & cf)
        goto reverse;
    at(0x4204c220);
    set(ax, slot(0x10));
    at(0x4204c223);
    store(reg(ax), 0, 1);
    runtime(0x4204c226, 0x42026fb4);
    at(0x4204c22b);
    immediate(0x22);
    at(0x4204c22d);
    pop(si);
    at(0x4204c22e);
    write_from(ax, 0, si);
    child(0x4204c230, 0x42028cdf);
    at(0x4204c235);
    copy(ax, si);
    at(0x4204c237);
    goto restore;
done:
    at(0x4204c239);
    set(cx, slot(0x14));
    at(0x4204c23c);
    goto check;
reverse:
    at(0x4204c23e);
    store(reg(dx), 0, 1);
    at(0x4204c241);
    set(dx, slot(last));
    // The first swap runs even when both pointers name the same byte.
    do {
        at(0x4204c244);
        part(ax, load(reg(si), 1), 8);
        at(0x4204c246);
        part(cx, load(reg(dx), 1), 8);
        at(0x4204c248);
        write_from(dx, 0, ax, 1);
        at(0x4204c24a);
        sub(dx, 1, true);
        at(0x4204c24b);
        write_from(si, 0, cx, 1);
        at(0x4204c24d);
        add(si, 1, true);
        at(0x4204c24e);
        compare(reg(si), reg(dx));
        at(0x4204c250);
    } while (flags.read(cf) & cf);
    at(0x4204c252);
    clear(ax);
restore:
    at(0x4204c254);
    pop(di);
    at(0x4204c255);
    pop(si);
    at(0x4204c256);
    leave();
    at(0x4204c257);
    ret(call);
}
} // namespace fc::text_detail
