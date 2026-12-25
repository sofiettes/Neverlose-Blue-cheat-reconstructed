#include "names.hpp"

namespace fc::text_detail {
namespace {
void combine(const Integer& m, R dst, R src, bool plus) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U a = left.read(), b = right.read(), value = plus ? a + b : a - b;
    m.set(dst, value);
    m.arithmetic(a, b, value, plus);
}

void subtract_slot(const Integer& m, R dst, U displacement) {
    const auto left = m.cpu.reg(dst), frame = m.cpu.reg(bp);
    const U a = left.read(), address = frame.read() + displacement, b = m.load(address, 4, true);
    m.set(dst, a - b);
    m.arithmetic(a, b, a - b, false);
}

U indexed(const Integer& m, R base, R index, U displacement) {
    const auto first = m.cpu.reg(base), second = m.cpu.reg(index);
    const U address = first.read(), position = second.read();
    return address + position + displacement;
}

void xor_frame(const Integer& m, R dst) {
    const auto left = m.cpu.reg(dst), frame = m.cpu.reg(bp);
    const U a = left.read(), b = frame.read(), value = a ^ b;
    m.set(dst, value);
    m.logical(value);
}

void shift_ten(const Integer& m) {
    const U old = m.reg(ax), value = old >> 10;
    m.set(ax, value);
    m.flags.apply(
        {cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | ((old >> 9) & 1), af | of});
}

void compare_third(const Integer& m) {
    const auto base = m.cpu.reg(cx), source = m.cpu.reg(ax);
    const U address = base.read() + 2, b = source.read_masked(255), a = m.load(address, 1);
    m.arithmetic(a, b, (a - b) & 255u, false, false, 0x80);
}

void compare_output(const Integer& m) {
    const auto output = m.cpu.reg(ax), current = m.cpu.reg(si);
    const U a = output.read(), b = current.read();
    m.compare(a, b);
}

void compare_room(const Integer& m) {
    const auto frame = m.cpu.reg(bp), length = m.cpu.reg(bx);
    const U address = frame.read() + 16, count = length.read();
    m.compare(m.load(address, 4, true), count);
}
} // namespace

void NameEngine::utf8_decode(const Call& call) const {
    prologue(0x42047487);
    at(0x4204748c);
    push(cx);
    at(0x4204748d);
    push(cx);
    at(0x4204748e);
    compare(slot(8), 0);
    at(0x42047492);
    push(bx);
    at(0x42047493);
    push(si);
    at(0x42047494);
    push(di);
    at(0x42047495);
    set(di, slot(12));
    at(0x42047498);
    set(di, load(reg(di)));
    at(0x4204749a);
    if (zero())
        goto measure;
    at(0x420474a0);
    set(bx, slot(16));
    at(0x420474a3);
    set(si, slot(8));
    at(0x420474a6);
    test(bx);
    at(0x420474a8);
    if (zero())
        goto publish;
    do {
        at(0x420474aa);
        push(di);
        at(0x420474ab);
        set(cx, reg(bp) - 1);
        child(0x420474ae, 0x4204758f);
        at(0x420474b3);
        push_slot(24);
        at(0x420474b6);
        push_slot(20);
        at(0x420474b9);
        push(ax);
        at(0x420474ba);
        set(ax, reg(bp) - 8);
        at(0x420474bd);
        push(di);
        at(0x420474be);
        push(ax);
        runtime(0x420474bf, 0x420511c8);
        at(0x420474c4);
        copy(dx, ax);
        at(0x420474c6);
        add(sp, 20);
        at(0x420474c9);
        compare(reg(dx), full);
        at(0x420474cc);
        if (zero())
            goto invalid;
        at(0x420474ce);
        test(dx);
        at(0x420474d0);
        if (zero())
            goto terminate;

        // A surrogate pair needs two output slots. If only one remains,
        // leave the input cursor on the first byte of this character.
        at(0x420474d2);
        set(cx, slot(0u - 8));
        at(0x420474d5);
        compare(reg(cx), 0xffff);
        at(0x420474db);
        if (above()) {
            at(0x420474dd);
            compare(reg(bx), 1);
            at(0x420474e0);
            if (!above())
                goto publish;
            at(0x420474e2);
            sub(cx, 0x10000);
            at(0x420474e8);
            sub(bx, 1, true);
            at(0x420474e9);
            copy(ax, cx);
            at(0x420474eb);
            save(0u - 8, cx);
            at(0x420474ee);
            shift_ten(*this);
            at(0x420474f1);
            set(cx, reg(cx) & 0x3ff);
            logical(reg(cx));
            at(0x420474f7);
            set(ax, reg(ax) | 0xd800);
            logical(reg(ax));
            at(0x420474fc);
            write_from(si, 0, ax, 2);
            at(0x420474ff);
            add(si, 2);
            at(0x42047502);
            set(cx, reg(cx) | 0xdc00);
            logical(reg(cx));
        }
        at(0x42047508);
        write_from(si, 0, cx, 2);
        at(0x4204750b);
        combine(*this, di, dx, true);
        at(0x4204750d);
        add(si, 2);
        at(0x42047510);
        sub(bx, 1);
        at(0x42047513);
    } while (!zero());

publish:
    at(0x42047515);
    set(bx, slot(12));
    at(0x42047518);
    subtract_slot(*this, si, 8);
    at(0x4204751b);
    sar1(si);
    at(0x4204751d);
    write_from(bx, 0, di);
count:
    at(0x4204751f);
    copy(ax, si);
    at(0x42047521);
    goto finish;
terminate:
    at(0x42047523);
    clear(di);
    at(0x42047525);
    clear(ax);
    at(0x42047527);
    write_from(si, 0, ax, 2);
    at(0x4204752a);
    goto publish;
invalid:
    at(0x4204752c);
    set(ax, slot(12));
    at(0x4204752f);
    write_from(ax, 0, di);
    at(0x42047531);
    set(ax, slot(24));
    at(0x42047534);
    store(reg(ax) + 0x1c, 1, 1);
    at(0x42047538);
    store(reg(ax) + 0x18, 42);
    at(0x4204753f);
    set(ax, full);
    logical(full);
    at(0x42047542);
    goto finish;

measure:
    // The sizing path advances only the local cursor. Each four-byte
    // input contributes an extra UTF-16 unit.
    at(0x42047544);
    push(di);
    at(0x42047545);
    set(cx, reg(bp) - 1);
    at(0x42047548);
    clear(si);
    child(0x4204754a, 0x4204758f);
    at(0x4204754f);
    set(bx, slot(24));
    at(0x42047552);
    goto check_length;
advance:
    at(0x42047554);
    test(ax);
    at(0x42047556);
    if (zero())
        goto count;
    at(0x42047558);
    compare(reg(ax), 4);
    at(0x4204755b);
    if (zero()) {
        at(0x4204755d);
        add(si, 1, true);
    }
    at(0x4204755e);
    combine(*this, di, ax, true);
    at(0x42047560);
    set(cx, reg(bp) - 1);
    at(0x42047563);
    push(di);
    at(0x42047564);
    add(si, 1, true);
    child(0x42047565, 0x4204758f);
check_length:
    at(0x4204756a);
    push(bx);
    at(0x4204756b);
    push_slot(20);
    at(0x4204756e);
    push(ax);
    at(0x4204756f);
    push(di);
    at(0x42047570);
    immediate(0);
    runtime(0x42047572, 0x420511c8);
    at(0x42047577);
    add(sp, 20);
    at(0x4204757a);
    compare(reg(ax), full);
    at(0x4204757d);
    if (!zero())
        goto advance;
    at(0x4204757f);
    store(reg(bx) + 0x1c, 1, 1);
    at(0x42047583);
    store(reg(bx) + 0x18, 42);
finish:
    at(0x4204758a);
    pop(di);
    at(0x4204758b);
    pop(si);
    at(0x4204758c);
    pop(bx);
    at(0x4204758d);
    leave();
    at(0x4204758e);
    ret(call);
}

void NameEngine::utf8_window(const Call& call) const {
    prologue(0x4204758f);
    at(0x42047594);
    set(cx, slot(8));
    at(0x42047597);
    cmp_byte(load(reg(cx), 1));
    at(0x4204759a);
    if (!zero())
        goto second;
    at(0x4204759c);
    clear(ax);
    at(0x4204759e);
    add(ax, 1, true);
    at(0x4204759f);
    goto finish;
second:
    at(0x420475a1);
    cmp_byte(load(reg(cx) + 1, 1));
    at(0x420475a5);
    if (!zero())
        goto third;
    at(0x420475a7);
    immediate(2);
    at(0x420475a9);
    pop(ax);
    at(0x420475aa);
    goto finish;
third:
    at(0x420475ac);
    clear(ax);
    at(0x420475ae);
    compare_third(*this);
    at(0x420475b1);
    part(ax, U(!zero()), 8);
    at(0x420475b4);
    add(ax, 3);
finish:
    at(0x420475b7);
    pop(bp);
    at(0x420475b8);
    ret(call, 4);
}

void NameEngine::utf8_encode(const Call& call) const {
    prologue(0x4204c54e);
    at(0x4204c553);
    sub(sp, 0x24);
    at(0x4204c556);
    set(ax, load(0x42262700));
    at(0x4204c55b);
    xor_frame(*this, ax);
    at(0x4204c55d);
    save(0u - 4, ax);
    at(0x4204c560);
    set(ax, slot(12));
    at(0x4204c563);
    set(cx, slot(8));
    at(0x4204c566);
    set(dx, slot(24));
    at(0x4204c569);
    save(0u - 0x24, cx);
    at(0x4204c56c);
    save(0u - 0x18, ax);
    at(0x4204c56f);
    save(0u - 0x1c, dx);
    at(0x4204c572);
    push(bx);
    at(0x4204c573);
    set(bx, slot(20));
    at(0x4204c576);
    save(0u - 0x20, bx);
    at(0x4204c579);
    push(si);
    at(0x4204c57a);
    push(di);
    at(0x4204c57b);
    set(di, load(reg(ax)));
    at(0x4204c57d);
    test(cx);
    at(0x4204c57f);
    if (zero())
        goto measure;
    at(0x4204c585);
    set(ax, slot(16));
    at(0x4204c588);
    copy(si, cx);
    at(0x4204c58a);
    save(0u - 0x10, di);
choose_buffer:
    // With fewer than four bytes left, stage the conversion in the
    // frame and copy the result only when the whole character fits.
    at(0x4204c58d);
    compare(reg(ax), 4);
    at(0x4204c590);
    if (!(flags.read(cf) & cf))
        goto direct;
    at(0x4204c592);
    set(cx, reg(bp) - 12);
    at(0x4204c595);
    save(0u - 0x14, cx);
    at(0x4204c598);
    goto convert;
direct:
    at(0x4204c59a);
    copy(cx, si);
    at(0x4204c59c);
    save(0u - 0x14, si);
convert:
    at(0x4204c59f);
    set(ax, load(reg(di), 2));
    at(0x4204c5a2);
    push(dx);
    at(0x4204c5a3);
    push(bx);
    at(0x4204c5a4);
    push(ax);
    at(0x4204c5a5);
    push(cx);
    runtime(0x4204c5a6, 0x42051d7f);
    at(0x4204c5ab);
    copy(bx, ax);
    at(0x4204c5ad);
    add(sp, 16);
    at(0x4204c5b0);
    compare(reg(bx), full);
    at(0x4204c5b3);
    if (zero())
        goto invalid;
    at(0x4204c5b5);
    set(ax, slot(0u - 0x14));
    at(0x4204c5b8);
    compare_output(*this);
    at(0x4204c5ba);
    if (zero())
        goto inspect;
    at(0x4204c5bc);
    compare_room(*this);
    at(0x4204c5bf);
    if (flags.read(cf) & cf)
        goto no_room;
    at(0x4204c5c1);
    push(bx);
    at(0x4204c5c2);
    push(ax);
    at(0x4204c5c3);
    push(si);
    runtime(0x4204c5c4, 0x4200c9a0);
    at(0x4204c5c9);
    add(sp, 12);
inspect:
    at(0x4204c5cc);
    test(bx);
    at(0x4204c5ce);
    if (zero())
        goto pending;
    at(0x4204c5d0);
    set(ax, indexed(*this, bx, si, 0));
    at(0x4204c5d3);
    set(cx, reg(ax) - 1);
    at(0x4204c5d6);
    copy(si, ax);
    at(0x4204c5d8);
    cmp_byte(load(reg(cx), 1));
    at(0x4204c5db);
    if (!zero())
        goto advance;
    at(0x4204c5dd);
    clear(ax);
    at(0x4204c5df);
    copy(si, cx);
publish:
    at(0x4204c5e1);
    set(dx, slot(0u - 0x18));
    at(0x4204c5e4);
    subtract_slot(*this, si, 0u - 0x24);
    at(0x4204c5e7);
    write_from(dx, 0, ax);
    at(0x4204c5e9);
    copy(ax, si);
    at(0x4204c5eb);
    goto finish;
pending:
    at(0x4204c5ed);
    combine(*this, si, bx, true);
advance:
    // A zero-byte result consumes one UTF-16 unit locally. Preserve
    // the saved cursor until a later unit produces output.
    at(0x4204c5ef);
    add(di, 2);
    at(0x4204c5f2);
    test(bx);
    at(0x4204c5f4);
    if (!zero()) {
        at(0x4204c5f6);
        save(0u - 0x10, di);
    }
    at(0x4204c5f9);
    set(ax, slot(16));
    at(0x4204c5fc);
    set(dx, slot(0u - 0x1c));
    at(0x4204c5ff);
    combine(*this, ax, bx, false);
    at(0x4204c601);
    set(bx, slot(0u - 0x20));
    at(0x4204c604);
    save(16, ax);
    at(0x4204c607);
    goto choose_buffer;
no_room:
    at(0x4204c609);
    set(ax, slot(0u - 0x10));
    at(0x4204c60c);
    goto publish;
invalid:
    at(0x4204c60e);
    set(dx, slot(0u - 0x18));
    at(0x4204c611);
    set(ax, full);
    logical(full);
    at(0x4204c614);
    set(cx, slot(0u - 0x10));
    at(0x4204c617);
    write_from(dx, 0, cx);
    at(0x4204c619);
    goto finish;

measure:
    at(0x4204c61b);
    clear(si);
    at(0x4204c61d);
    push(dx);
    at(0x4204c61e);
    goto measure_unit;
check_end:
    at(0x4204c620);
    test(ax);
    at(0x4204c622);
    if (zero())
        goto accumulate;
    at(0x4204c624);
    cmp_byte(load(indexed(*this, bp, ax, 0u - 13), 1, true));
    at(0x4204c629);
    if (zero())
        goto exclude_terminator;
accumulate:
    at(0x4204c62b);
    push_slot(0u - 0x1c);
    at(0x4204c62e);
    combine(*this, si, ax, true);
    at(0x4204c630);
    add(di, 2);
measure_unit:
    at(0x4204c633);
    set(ax, load(reg(di), 2));
    at(0x4204c636);
    push(bx);
    at(0x4204c637);
    push(ax);
    at(0x4204c638);
    set(ax, reg(bp) - 12);
    at(0x4204c63b);
    push(ax);
    runtime(0x4204c63c, 0x42051d7f);
    at(0x4204c641);
    add(sp, 16);
    at(0x4204c644);
    compare(reg(ax), full);
    at(0x4204c647);
    if (!zero())
        goto check_end;
    at(0x4204c649);
    goto finish;
exclude_terminator:
    at(0x4204c64b);
    sub(ax, 1, true);
    at(0x4204c64c);
    combine(*this, ax, si, true);
finish:
    at(0x4204c64e);
    set(cx, slot(0u - 4));
    at(0x4204c651);
    pop(di);
    at(0x4204c652);
    pop(si);
    at(0x4204c653);
    xor_frame(*this, cx);
    at(0x4204c655);
    pop(bx);
    runtime(0x4204c656, 0x41da7c5c);
    at(0x4204c65b);
    leave();
    at(0x4204c65c);
    ret(call);
}
} // namespace fc::text_detail
