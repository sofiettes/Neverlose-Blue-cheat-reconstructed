#include "names.hpp"

namespace fc::text_detail {
namespace {
void xor_frame(const Integer& m, R dst) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(bp);
    const U a = left.read(), b = right.read(), value = a ^ b;
    m.set(dst, value);
    m.logical(value);
}

void compare_registers(const Integer& m, R left, R right) {
    const auto first = m.cpu.reg(left), second = m.cpu.reg(right);
    const U a = first.read(), b = second.read();
    m.compare(a, b);
}

void compare_local(const Integer& m, U offset) {
    const auto frame = m.cpu.reg(bp), zero_value = m.cpu.reg(si);
    const U address = frame.read() - offset, value = zero_value.read();
    m.compare(m.load(address, 4, true), value);
}

void decrement_limit(const Integer& m) {
    const U address = m.reg(bp) - 0x1c, old = m.load(address, 4, true);
    m.store(address, old - 1, 4, true);
    m.arithmetic(old, 1, old - 1, false);
}

void subtract_start(const Integer& m) {
    const auto end = m.cpu.reg(bx), start = m.cpu.reg(cx);
    const U a = end.read(), b = start.read();
    m.set(bx, a - b);
    m.arithmetic(a, b, a - b, false);
}

void store_output(const Integer& m, R index) {
    const auto base = m.cpu.reg(dx), offset = m.cpu.reg(index), input = m.cpu.reg(ax);
    const U address = base.read() + offset.read(), value = input.read_masked(255);
    m.store(address, value, 1);
}

U indexed_address(const Integer& m, R base, R index, U offset) {
    const auto first = m.cpu.reg(base), second = m.cpu.reg(index);
    const U start = first.read(), position = second.read();
    return start + position + offset;
}

void compare_copied(const Integer& m) {
    const auto count = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U copied = count.read(), address = frame.read() - 0x24;
    m.compare(copied, m.load(address, 4, true));
}

bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}
} // namespace

void NameEngine::encode_bytes(const Call& call) const {
    prologue(0x42035347);
    at(0x4203534c);
    sub(sp, 0x28);
    at(0x4203534f);
    set(ax, load(0x42262700));
    at(0x42035354);
    xor_frame(*this, ax);
    at(0x42035356);
    save(0u - 4, ax);
    at(0x42035359);
    set(dx, slot(8));
    at(0x4203535c);
    set(cx, slot(12));
    at(0x4203535f);
    push(bx);
    at(0x42035360);
    set(bx, slot(16));
    at(0x42035363);
    push(si);
    at(0x42035364);
    clear(si);
    at(0x42035366);
    save(0u - 0x20, dx);
    at(0x42035369);
    save(0u - 0x18, cx);
    at(0x4203536c);
    save(0u - 0x10, si);
    at(0x4203536f);
    push(di);
    at(0x42035370);
    set(di, slot(20));
    at(0x42035373);
    test(dx);
    at(0x42035375);
    if (zero())
        goto input;
    at(0x42035377);
    test(bx);
    at(0x42035379);
    if (!zero())
        goto input;
    at(0x4203537b);
    clear(ax);
    at(0x4203537d);
    goto finish;
input:
    at(0x42035382);
    test(cx);
    at(0x42035384);
    if (!zero())
        goto locale;
    at(0x42035386);
    push(di);
    at(0x42035387);
    push(si);
    at(0x42035388);
    push(si);
    at(0x42035389);
    push(si);
    at(0x4203538a);
    push(si);
    at(0x4203538b);
    push(si);
    at(0x4203538c);
    store(reg(di) + 0x1c, 1, 1);
    at(0x42035390);
    store(reg(di) + 0x18, 22);
    child(0x42035397, 0x42028e88);
    at(0x4203539c);
    add(sp, 24);
    at(0x4203539f);
    goto failed;

locale:
    at(0x420353a4);
    cmp_byte(load(reg(di) + 0x14, 1));
    at(0x420353a8);
    if (!zero())
        goto page;
    at(0x420353aa);
    copy(cx, di);
    child(0x420353ac, 0x420104d0);
    at(0x420353b1);
    set(cx, slot(0u - 0x18));
    at(0x420353b4);
    set(dx, slot(0u - 0x20));
page:
    at(0x420353b7);
    set(ax, load(reg(di) + 12));
    at(0x420353ba);
    set(bx, load(reg(ax) + 8));
    at(0x420353bd);
    compare(reg(bx), 65001);
    at(0x420353c3);
    save(0u - 0x14, bx);
    at(0x420353c6);
    set(bx, slot(16));
    at(0x420353c9);
    if (!zero())
        goto other;
    at(0x420353cb);
    push(di);
    at(0x420353cc);
    set(ax, reg(bp) - 0x28);
    at(0x420353cf);
    save(0u - 0x28, si);
    at(0x420353d2);
    push(ax);
    at(0x420353d3);
    push(bx);
    at(0x420353d4);
    set(ax, reg(bp) - 0x18);
    at(0x420353d7);
    save(0u - 0x24, si);
    at(0x420353da);
    push(ax);
    at(0x420353db);
    push(dx);
    runtime(0x420353dc, 0x4204c54e);
    at(0x420353e1);
    add(sp, 20);
    at(0x420353e4);
    goto finish;

other:
    at(0x420353e9);
    set(bx, load(reg(ax) + 0xa8));
    at(0x420353ef);
    save(0u - 0x24, bx);
    at(0x420353f2);
    set(bx, slot(16));
    at(0x420353f5);
    test(dx);
    at(0x420353f7);
    if (zero())
        goto measure;
    at(0x420353fd);
    compare_data_register(ax, 0xa8, si);
    at(0x42035403);
    if (!zero())
        goto provider;
    at(0x42035405);
    test(bx);
    at(0x42035407);
    if (zero())
        goto count;
    at(0x42035409);
    set(ax, 0xff);
    // The byte store precedes the second word read, including for aliases.
    do {
        at(0x4203540e);
        compare_unit(cx, 0, ax, true);
        at(0x42035411);
        if (above())
            goto encoding_error;
        at(0x42035417);
        part(ax, load(reg(cx), 1), 8);
        at(0x42035419);
        store_output(*this, si);
        at(0x4203541c);
        part(ax, load(reg(cx), 2), 16);
        at(0x4203541f);
        add(cx, 2);
        at(0x42035422);
        save(0u - 0x18, cx);
        at(0x42035425);
        logical(word(ax), 16);
        at(0x42035428);
        if (zero())
            goto count;
        at(0x4203542a);
        add(si, 1, true);
        at(0x4203542b);
        set(ax, 0xff);
        at(0x42035430);
        compare_registers(*this, si, bx);
        at(0x42035432);
    } while (flags.read(cf) & cf);
count:
    at(0x42035434);
    copy(ax, si);
    at(0x42035436);
    goto finish;

provider:
    at(0x4203543b);
    compare(load(reg(ax) + 4), 1);
    at(0x4203543f);
    if (!zero())
        goto multibyte;
    at(0x42035441);
    test(bx);
    at(0x42035443);
    if (zero())
        goto single;
    at(0x42035445);
    copy(ax, cx);
    at(0x42035447);
    save(0u - 0x1c, bx);
    do {
        at(0x4203544a);
        compare_unit(ax, 0, si, true);
        at(0x4203544d);
        if (zero())
            goto terminated;
        at(0x4203544f);
        add(ax, 2);
        at(0x42035452);
        decrement_limit(*this);
        at(0x42035456);
    } while (!zero());
    at(0x42035458);
    goto single;
terminated:
    at(0x4203545a);
    copy(bx, ax);
    at(0x4203545c);
    subtract_start(*this);
    at(0x4203545e);
    sar1(bx);
    at(0x42035460);
    add(bx, 1, true);
single:
    at(0x42035461);
    set(ax, reg(bp) - 0x10);
    at(0x42035464);
    push(ax);
    at(0x42035465);
    push(si);
    at(0x42035466);
    push(bx);
    at(0x42035467);
    push(dx);
    at(0x42035468);
    push(bx);
    at(0x42035469);
    push(cx);
    at(0x4203546a);
    push(si);
    at(0x4203546b);
    push_slot(0u - 0x14);
    runtime(0x4203546e, 0x4203d982);
    at(0x42035473);
    add(sp, 32);
    at(0x42035476);
    test(ax);
    at(0x42035478);
    if (zero())
        goto encoding_error;
    at(0x4203547e);
    compare_local(*this, 0x10);
    at(0x42035481);
    if (!zero())
        goto encoding_error;
    at(0x42035487);
    set(cx, slot(0u - 0x20));
    at(0x4203548a);
    cmp_byte(load(indexed_address(*this, cx, ax, 0u - 1), 1));
    at(0x4203548f);
    if (!zero())
        goto finish;
    at(0x42035495);
    goto trim;

multibyte:
    at(0x42035497);
    set(ax, reg(bp) - 0x10);
    at(0x4203549a);
    push(ax);
    at(0x4203549b);
    push(si);
    at(0x4203549c);
    push(bx);
    at(0x4203549d);
    push(dx);
    at(0x4203549e);
    immediate(0u - 1);
    at(0x420354a0);
    push(cx);
    at(0x420354a1);
    push(si);
    at(0x420354a2);
    push_slot(0u - 0x14);
    runtime(0x420354a5, 0x4203d982);
    at(0x420354aa);
    add(sp, 32);
    at(0x420354ad);
    save(0u - 0x14, ax);
    at(0x420354b0);
    compare_local(*this, 0x10);
    at(0x420354b3);
    if (!zero())
        goto encoding_error;
    at(0x420354b9);
    test(ax);
    at(0x420354bb);
    if (zero())
        goto check_error;
trim:
    at(0x420354bd);
    sub(ax, 1, true);
    at(0x420354be);
    goto finish;
check_error:
    indirect(0x420354c3, 0x421b8de8);
    at(0x420354c9);
    compare(reg(ax), 0x7a);
    at(0x420354cc);
    if (!zero())
        goto encoding_error;
    at(0x420354d2);
    test(bx);
    at(0x420354d4);
    if (zero())
        goto no_room;
    at(0x420354da);
    set(ax, slot(0u - 0x18));

    // On insufficient space convert one wide unit at a time. The page
    // and maximum width come from the current locale on each iteration.
    do {
        at(0x420354dd);
        set(dx, load(reg(di) + 12));
        at(0x420354e0);
        set(cx, load(reg(dx) + 4));
        at(0x420354e3);
        compare(reg(cx), 5);
        at(0x420354e6);
        if (!signed_le()) {
            at(0x420354e8);
            immediate(5);
            at(0x420354ea);
            pop(cx);
        }
        at(0x420354eb);
        set(bx, reg(bp) - 0x10);
        at(0x420354ee);
        push(bx);
        at(0x420354ef);
        push(si);
        at(0x420354f0);
        push(cx);
        at(0x420354f1);
        set(cx, reg(bp) - 12);
        at(0x420354f4);
        push(cx);
        at(0x420354f5);
        immediate(1);
        at(0x420354f7);
        push(ax);
        at(0x420354f8);
        push(si);
        at(0x420354f9);
        push_data(dx, 8);
        runtime(0x420354fc, 0x4203d982);
        at(0x42035501);
        set(bx, slot(16));
        at(0x42035504);
        copy(dx, ax);
        at(0x42035506);
        add(sp, 32);
        at(0x42035509);
        save(0u - 0x24, dx);
        at(0x4203550c);
        test(dx);
        at(0x4203550e);
        if (zero())
            goto encoding_error;
        at(0x42035514);
        compare_local(*this, 0x10);
        at(0x42035517);
        if (!zero())
            goto encoding_error;
        at(0x4203551d);
        test(dx);
        at(0x4203551f);
        if (flags.read(sf) & sf)
            goto encoding_error;
        at(0x42035525);
        compare(reg(dx), 5);
        at(0x42035528);
        if (above())
            goto encoding_error;
        at(0x4203552e);
        set(cx, slot(0u - 0x14));
        at(0x42035531);
        set(ax, indexed_address(*this, dx, cx, 0));
        at(0x42035534);
        compare_registers(*this, ax, bx);
        at(0x42035536);
        if (above())
            goto copied;
        at(0x42035538);
        copy(ax, si);
        at(0x4203553a);
        save(0u - 0x1c, ax);
        at(0x4203553d);
        test(dx);
        at(0x4203553f);
        if (signed_le())
            goto advance;
        at(0x42035541);
        set(dx, slot(0u - 0x20));
        do {
            // AL temporarily overwrites the low byte of the index. The
            // saved full index is restored only after testing the byte.
            at(0x42035544);
            part(ax, load(indexed_address(*this, bp, ax, 0u - 12), 1, true), 8);
            at(0x42035548);
            store_output(*this, cx);
            at(0x4203554b);
            logical(low(ax), 8);
            at(0x4203554d);
            if (zero())
                goto copied;
            at(0x4203554f);
            set(ax, slot(0u - 0x1c));
            at(0x42035552);
            add(ax, 1, true);
            at(0x42035553);
            add(cx, 1, true);
            at(0x42035554);
            save(0u - 0x1c, ax);
            at(0x42035557);
            save(0u - 0x14, cx);
            at(0x4203555a);
            compare_copied(*this);
            at(0x4203555d);
        } while (signed_less(*this));
    advance:
        at(0x4203555f);
        set(ax, slot(0u - 0x18));
        at(0x42035562);
        add(ax, 2);
        at(0x42035565);
        save(0u - 0x18, ax);
        at(0x42035568);
        compare_registers(*this, cx, bx);
        at(0x4203556a);
    } while (flags.read(cf) & cf);
copied:
    at(0x42035570);
    copy(ax, cx);
    at(0x42035572);
    goto finish;
no_room:
    at(0x42035574);
    set(cx, slot(0u - 0x14));
    at(0x42035577);
    goto copied;

measure:
    at(0x42035579);
    compare_local(*this, 0x24);
    at(0x4203557c);
    if (!zero())
        goto measure_provider;
    at(0x4203557e);
    set(ax, load(reg(cx), 2));
    at(0x42035581);
    logical(word(ax), 16);
    at(0x42035584);
    if (zero())
        goto count;
    at(0x4203558a);
    copy(dx, ax);
    at(0x4203558c);
    set(ax, 0xff);
    do {
        at(0x42035591);
        cmp16(word(dx), word(ax));
        at(0x42035594);
        if (above())
            goto encoding_error;
        at(0x42035596);
        add(cx, 2);
        at(0x42035599);
        add(si, 1, true);
        at(0x4203559a);
        set(ax, load(reg(cx), 2));
        at(0x4203559d);
        copy(dx, ax);
        at(0x4203559f);
        logical(word(ax), 16);
        at(0x420355a2);
        set(ax, 0xff);
        at(0x420355a7);
    } while (!zero());
    at(0x420355a9);
    goto count;
measure_provider:
    at(0x420355ae);
    set(ax, reg(bp) - 0x10);
    at(0x420355b1);
    push(ax);
    at(0x420355b2);
    push(si);
    at(0x420355b3);
    push(si);
    at(0x420355b4);
    push(si);
    at(0x420355b5);
    immediate(0u - 1);
    at(0x420355b7);
    push(cx);
    at(0x420355b8);
    push(si);
    at(0x420355b9);
    push_slot(0u - 0x14);
    runtime(0x420355bc, 0x4203d982);
    at(0x420355c1);
    add(sp, 32);
    at(0x420355c4);
    test(ax);
    at(0x420355c6);
    if (zero())
        goto encoding_error;
    at(0x420355c8);
    compare_local(*this, 0x10);
    at(0x420355cb);
    if (zero())
        goto trim;
encoding_error:
    at(0x420355d1);
    store(reg(di) + 0x18, 42);
    at(0x420355d8);
    store(reg(di) + 0x1c, 1, 1);
failed:
    at(0x420355dc);
    set(ax, full);
    logical(full);
finish:
    at(0x420355df);
    set(cx, slot(0u - 4));
    at(0x420355e2);
    pop(di);
    at(0x420355e3);
    pop(si);
    at(0x420355e4);
    xor_frame(*this, cx);
    at(0x420355e6);
    pop(bx);
    runtime(0x420355e7, 0x41da7c5c);
    at(0x420355ec);
    leave();
    at(0x420355ed);
    ret(call);
}
} // namespace fc::text_detail
