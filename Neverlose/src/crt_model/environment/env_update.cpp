#include "names.hpp"

namespace fc::text_detail {
namespace {
// Resolve the instruction operands from one register snapshot per operation.
// A storage read can use a provider that also changes the live register file.
U indexed(const Integer& m, R base, R index, U scale) {
    const auto p = m.cpu.reg(base), i = m.cpu.reg(index);
    const U address = p.read(), offset = i.read();
    return address + offset * scale;
}

void store_indexed(const Integer& m, R base, R index, U scale, R value, U offset = 0, U width = 4) {
    const auto data = m.cpu.reg(value);
    const U address = indexed(m, base, index, scale) + offset;
    m.store(address, width == 4 ? data.read() : data.read_masked(width == 2 ? 0xffffu : 255u), width);
}

void push_row(const Integer& m, R base, R index) {
    const auto top = m.cpu.reg(sp), p = m.cpu.reg(base), i = m.cpu.reg(index);
    const U before = top.read(), address = p.read(), position = i.read();
    m.cpu.push_word_with_captured_esp(before, m.load(address + position * 4));
}

void check_row(const Integer& m, R base, R index) {
    const auto zero_word = m.cpu.reg(bx);
    const U address = indexed(m, base, index, 4), other = zero_word.read();
    m.compare(m.load(address), other);
}

void check_value(const Integer& m, U offset, U width) {
    const auto frame = m.cpu.reg(bp), zero_word = m.cpu.reg(bx);
    const U mask = width == 1 ? 255u : 65535u;
    const U address = frame.read() - offset, other = zero_word.read_masked(mask);
    const U value = m.load(address, width, true);
    m.arithmetic(value, other, (value - other) & mask, false, false, (mask + 1) >> 1);
}

void compare_words(const Integer& m, R a, R b) {
    const auto left = m.cpu.reg(a), right = m.cpu.reg(b);
    const U x = left.read(), y = right.read();
    m.compare(x, y);
}

void distance(const Integer& m, R cursor, R start) {
    const auto end = m.cpu.reg(cursor), begin = m.cpu.reg(start);
    const U a = end.read(), b = begin.read();
    m.set(cursor, a - b);
    m.arithmetic(a, b, a - b, false);
}

void check_table(const Integer& m, U address) {
    const U other = m.reg(bx);
    m.compare(m.load(address), other);
}

void offset_of_copy(const Integer& m) {
    const auto dst = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U start = dst.read(), address = frame.read() + 8;
    const U source = m.load(address, 4, true);
    m.set(ax, start - source);
    m.arithmetic(start, source, start - source, false);
}

void check_propagation(const Integer& m) {
    const auto frame = m.cpu.reg(bp), zero_word = m.cpu.reg(bx);
    const U address = frame.read() + 12, other = zero_word.read();
    m.compare(m.load(address, 4, true), other);
}

void offset_value(const Integer& m) {
    const auto x = m.cpu.reg(cx), y = m.cpu.reg(ax);
    const U a = x.read(), b = y.read();
    m.set(cx, a + b);
    m.arithmetic(a, b, a + b, true);
}

void select_value(const Integer& m) {
    const auto mask = m.cpu.reg(ax), address = m.cpu.reg(cx);
    const U bits = mask.read(), value = address.read();
    m.set(ax, bits & value);
    m.logical(bits & value);
}
} // namespace

void NameEngine::update_byte_entry(const Call& call) const {
    prologue(0x420458a6);
    at(0x420458ab);
    pop(bp);
    at(0x420458ac);
    return update_byte_table(call);
}

void NameEngine::update_wide_entry(const Call& call) const {
    prologue(0x420458b1);
    at(0x420458b6);
    pop(bp);
    at(0x420458b7);
    return update_wide_table(call);
}

void NameEngine::update_byte_table(const Call& call) const {
    prologue(0x420458bc);
    at(0x420458c1);
    sub(sp, 0x10);
    at(0x420458c4);
    push(bx);
    at(0x420458c5);
    push(si);
    at(0x420458c6);
    set(si, slot(8));
    at(0x420458c9);
    test(si);
    at(0x420458cb);
    if (!zero())
        goto validate;
    runtime(0x420458cd, 0x42026fb4);
    at(0x420458d2);
    store(reg(ax), 0x16);
    at(0x420458d8);
    set(ax, full);
    logical(full);
    at(0x420458db);
    goto finish;
validate:
    at(0x420458e0);
    push(di);
    at(0x420458e1);
    immediate(0x3d);
    at(0x420458e3);
    push(si);
    at(0x420458e4);
    copy(di, si);
    row_child(0x420458e6, 0x4200d080);
    at(0x420458eb);
    save(0u - 16, ax);
    at(0x420458ee);
    pop(cx);
    at(0x420458ef);
    pop(cx);
    at(0x420458f0);
    test(ax);
    at(0x420458f2);
    if (zero())
        goto invalid;
    at(0x420458f8);
    compare_words(*this, ax, si);
    at(0x420458fa);
    if (zero())
        goto invalid;
    at(0x42045900);
    part(ax, load(reg(ax) + 1, 1), 8);
    at(0x42045903);
    save(0u - 1, ax, 1);

    // Detach the original table before editing. The saved first value byte distinguishes deletion.
    child(0x42045906, 0x42045da7);
    at(0x4204590b);
    clear(bx);
    at(0x4204590d);
    check_table(*this, 0x42528438);
    at(0x42045913);
    if (!zero())
        goto locate;
    at(0x42045915);
    check_propagation(*this);
    at(0x42045918);
    if (zero())
        goto new_tables;
    at(0x4204591a);
    check_table(*this, 0x4252843c);
    at(0x42045920);
    if (zero())
        goto new_tables;
    child(0x42045922, 0x420287bb);
    at(0x42045927);
    test(ax);
    at(0x42045929);
    if (!zero())
        goto detach_loaded;
    runtime(0x4204592b, 0x42026fb4);
    at(0x42045930);
    store(reg(ax), 0x16);
discard_with_error:
    at(0x42045936);
    set(bx, full);
    logical(full);
discard:
    at(0x42045939);
    push(si);
    at(0x4204593a);
    goto release;
detach_loaded:
    child(0x4204593f, 0x42045da7);
    at(0x42045944);
    goto locate;

    // A deletion against an absent table consumes the input without creating a table.
new_tables:
    at(0x42045946);
    check_value(*this, 1, 1);
    at(0x42045949);
    if (zero())
        goto discard;
    at(0x4204594b);
    immediate(4);
    at(0x4204594d);
    immediate(1);
    LocaleEngine::runtime(0x4204594f, 0x42040c56);
    at(0x42045954);
    push(bx);
    at(0x42045955);
    store(0x42528438, reg(ax));
    runtime(0x4204595a, 0x4203d838);
    at(0x4204595f);
    add(sp, 0xc);
    at(0x42045962);
    check_table(*this, 0x42528438);
    at(0x42045968);
    if (zero())
        goto discard_with_error;
    at(0x4204596a);
    check_table(*this, 0x4252843c);
    at(0x42045970);
    if (!zero())
        goto locate;
    at(0x42045972);
    immediate(4);
    at(0x42045974);
    immediate(1);
    LocaleEngine::runtime(0x42045976, 0x42040c56);
    at(0x4204597b);
    push(bx);
    at(0x4204597c);
    store(0x4252843c, reg(ax));
    runtime(0x42045981, 0x4203d838);
    at(0x42045986);
    add(sp, 0xc);
    at(0x42045989);
    check_table(*this, 0x4252843c);
    at(0x4204598f);
    if (zero())
        goto discard_with_error;
locate:
    at(0x42045991);
    set(ax, load(0x42528438));
    at(0x42045996);
    save(0u - 8, ax);
    at(0x42045999);
    test(ax);
    at(0x4204599b);
    if (zero())
        goto discard_with_error;
    at(0x4204599d);
    set(ax, slot(0u - 16));
    at(0x420459a0);
    distance(*this, ax, si);
    at(0x420459a2);
    push(ax);
    at(0x420459a3);
    push(si);
    child(0x420459a4, 0x42045dc1);
    at(0x420459a9);
    save(0u - 12, ax);
    at(0x420459ac);
    pop(cx);
    at(0x420459ad);
    pop(cx);
    at(0x420459ae);
    set(cx, slot(0u - 8));
    at(0x420459b1);
    test(ax);
    at(0x420459b3);
    if (flags.read(sf) & sf)
        goto append;
    at(0x420459b5);
    compare_data_register(cx, 0, bx);
    at(0x420459b7);
    if (zero())
        goto append;

    // Release the previous row. Deletion shifts the terminating pointer as well.
    at(0x420459b9);
    push_row(*this, cx, ax);
    runtime(0x420459bc, 0x4203d838);
    at(0x420459c1);
    pop(cx);
    at(0x420459c2);
    set(cx, slot(0u - 12));
    at(0x420459c5);
    check_value(*this, 1, 1);
    at(0x420459c8);
    if (!zero())
        goto replace;
    at(0x420459ca);
    set(dx, slot(0u - 8));
    at(0x420459cd);
    goto test_next;
shift:
    at(0x420459cf);
    set(ax, load(indexed(*this, dx, cx, 4) + 4));
    at(0x420459d3);
    store_indexed(*this, dx, cx, 4, ax);
    at(0x420459d6);
    add(cx, 1, true);
test_next:
    at(0x420459d7);
    check_row(*this, dx, cx);
    at(0x420459da);
    if (!zero())
        goto shift;
    at(0x420459dc);
    immediate(4);
    at(0x420459de);
    push(cx);
    at(0x420459df);
    push(dx);
    row_child(0x420459e0, 0x4204411c);
    at(0x420459e5);
    push(bx);
    at(0x420459e6);
    save(0u - 12, ax);
    runtime(0x420459e9, 0x4203d838);
    at(0x420459ee);
    set(ax, slot(0u - 12));
    at(0x420459f1);
    add(sp, 0x10);
    at(0x420459f4);
    test(ax);
    at(0x420459f6);
    if (zero())
        goto propagate;
    at(0x420459f8);
    goto publish;
replace:
    at(0x420459fa);
    set(ax, slot(0u - 8));
    at(0x420459fd);
    copy(di, bx);
    at(0x420459ff);
    store_indexed(*this, ax, cx, 4, si);
    at(0x42045a02);
    goto propagate;

    // A miss carries the negated row count. The new row and terminator take two slots.
append:
    at(0x42045a04);
    check_value(*this, 1, 1);
    at(0x42045a07);
    if (zero())
        goto discard;
    at(0x42045a0d);
    negate(ax);
    at(0x42045a0f);
    save(0u - 12, ax);
    at(0x42045a12);
    set(dx, reg(ax) + 2);
    at(0x42045a15);
    compare_words(*this, dx, ax);
    at(0x42045a17);
    if (flags.read(cf) & cf)
        goto discard_with_error;
    at(0x42045a1d);
    compare(reg(dx), 0x3fffffff);
    at(0x42045a23);
    if (!(flags.read(cf) & cf))
        goto discard_with_error;
    at(0x42045a29);
    immediate(4);
    at(0x42045a2b);
    push(dx);
    at(0x42045a2c);
    push(cx);
    row_child(0x42045a2d, 0x4204411c);
    at(0x42045a32);
    push(bx);
    at(0x42045a33);
    save(0u - 8, ax);
    runtime(0x42045a36, 0x4203d838);
    at(0x42045a3b);
    set(ax, slot(0u - 8));
    at(0x42045a3e);
    add(sp, 0x10);
    at(0x42045a41);
    test(ax);
    at(0x42045a43);
    if (zero())
        goto discard_with_error;
    at(0x42045a49);
    set(cx, slot(0u - 12));
    at(0x42045a4c);
    copy(di, bx);
    at(0x42045a4e);
    store_indexed(*this, ax, cx, 4, si);
    at(0x42045a51);
    store_indexed(*this, ax, cx, 4, bx, 4);
publish:
    at(0x42045a55);
    store(0x42528438, reg(ax));

    // An optional second step splits a separate copy at the first equals sign.
propagate:
    at(0x42045a5a);
    check_propagation(*this);
    at(0x42045a5d);
    if (zero())
        goto success;
    at(0x42045a63);
    set(cx, reg(si) + 1);
length:
    at(0x42045a66);
    part(ax, load(reg(si), 1), 8);
    at(0x42045a68);
    add(si, 1, true);
    at(0x42045a69);
    logical(low(ax), 8);
    at(0x42045a6b);
    if (!zero())
        goto length;
    at(0x42045a6d);
    distance(*this, si, cx);
    at(0x42045a6f);
    immediate(1);
    at(0x42045a71);
    set(ax, reg(si) + 2);
    at(0x42045a74);
    push(ax);
    at(0x42045a75);
    save(0u - 12, ax);
    LocaleEngine::runtime(0x42045a78, 0x42040c56);
    at(0x42045a7d);
    copy(si, ax);
    at(0x42045a7f);
    pop(cx);
    at(0x42045a80);
    pop(cx);
    at(0x42045a81);
    test(si);
    at(0x42045a83);
    if (!zero())
        goto copy_assignment;

    // Failure to allocate the scratch copy keeps the table update and its zero status.
    at(0x42045a85);
    push(bx);
    runtime(0x42045a86, 0x4203d838);
    at(0x42045a8b);
    goto discard_temporary;
copy_assignment:
    at(0x42045a8d);
    push_slot(8);
    at(0x42045a90);
    push_slot(0u - 12);
    at(0x42045a93);
    push(si);
    child(0x42045a94, 0x420339bc);
    at(0x42045a99);
    add(sp, 0xc);
    at(0x42045a9c);
    test(ax);
    at(0x42045a9e);
    if (!zero())
        goto copy_failed;
    at(0x42045aa0);
    set(dx, slot(0u - 16));
    at(0x42045aa3);
    copy(ax, si);
    at(0x42045aa5);
    offset_of_copy(*this);
    at(0x42045aa8);
    set(cx, reg(dx) + 1);
    at(0x42045aab);
    offset_value(*this);
    at(0x42045aad);
    store_indexed(*this, ax, dx, 1, bx, 0, 1);
    at(0x42045ab0);
    set(ax, (slot(0u - 1, 1) ^ 0x80u) - 0x80u);
    at(0x42045ab4);
    negate(ax);
    at(0x42045ab6);
    borrow_mask(ax);
    at(0x42045ab8);
    select_value(*this);
    at(0x42045aba);
    push(ax);
    at(0x42045abb);
    push(si);
    runtime(0x42045abc, 0x42050bab);
    at(0x42045ac1);
    pop(cx);
    at(0x42045ac2);
    pop(cx);
    at(0x42045ac3);
    test(ax);
    at(0x42045ac5);
    if (!zero())
        goto applied;

    // A zero provider result sets the error slot to 42 after the local change.
    runtime(0x42045ac7, 0x42026fb4);
    at(0x42045acc);
    push(si);
    at(0x42045acd);
    store(reg(ax), 0x2a);
    runtime(0x42045ad3, 0x4203d838);
    at(0x42045ad8);
    set(bx, full);
    logical(full);
discard_temporary:
    at(0x42045adb);
    pop(cx);
    at(0x42045adc);
    push(di);
release:
    runtime(0x42045add, 0x4203d838);
    at(0x42045ae2);
    copy(ax, bx);
    at(0x42045ae4);
    goto restore;
applied:
    at(0x42045ae6);
    push(si);
    runtime(0x42045ae7, 0x4203d838);
    at(0x42045aec);
    pop(cx);
success:
    at(0x42045aed);
    push(di);
    runtime(0x42045aee, 0x4203d838);
    at(0x42045af3);
    clear(ax);
    at(0x42045af5);
    goto restore;
invalid:
    runtime(0x42045af7, 0x42026fb4);
    at(0x42045afc);
    push(si);
    at(0x42045afd);
    store(reg(ax), 0x16);
    runtime(0x42045b03, 0x4203d838);
    at(0x42045b08);
    set(ax, full);
    logical(full);
restore:
    at(0x42045b0b);
    pop(cx);
    at(0x42045b0c);
    pop(di);
finish:
    at(0x42045b0d);
    pop(si);
    at(0x42045b0e);
    pop(bx);
    at(0x42045b0f);
    leave();
    at(0x42045b10);
    ret(call);
    return;
copy_failed:
    at(0x42045b11);
    push(bx);
    at(0x42045b12);
    push(bx);
    at(0x42045b13);
    push(bx);
    at(0x42045b14);
    push(bx);
    at(0x42045b15);
    push(bx);
    terminal(0x42045b16, 0x42045b1b);
}

void NameEngine::update_wide_table(const Call& call) const {
    prologue(0x42045b1c);
    at(0x42045b21);
    sub(sp, 0x14);
    at(0x42045b24);
    push(bx);
    at(0x42045b25);
    push(si);
    at(0x42045b26);
    set(si, slot(8));
    at(0x42045b29);
    test(si);
    at(0x42045b2b);
    if (!zero())
        goto validate;
    runtime(0x42045b2d, 0x42026fb4);
    at(0x42045b32);
    store(reg(ax), 0x16);
    at(0x42045b38);
    set(ax, full);
    logical(full);
    at(0x42045b3b);
    goto finish;
validate:
    at(0x42045b40);
    push(di);
    at(0x42045b41);
    immediate(0x3d);
    at(0x42045b43);
    push(si);
    at(0x42045b44);
    copy(di, si);
    runtime(0x42045b46, 0x42050afc);
    at(0x42045b4b);
    save(0u - 16, ax);
    at(0x42045b4e);
    pop(cx);
    at(0x42045b4f);
    pop(cx);
    at(0x42045b50);
    test(ax);
    at(0x42045b52);
    if (zero())
        goto invalid;
    at(0x42045b58);
    compare_words(*this, ax, si);
    at(0x42045b5a);
    if (zero())
        goto invalid;
    at(0x42045b60);
    set(cx, load(reg(ax) + 2, 2));
    at(0x42045b64);
    copy(ax, cx);
    at(0x42045b66);
    save(0u - 20, ax);
    at(0x42045b69);
    save(0u - 12, ax);

    // Keep the first UTF-16 value unit in two slots. One survives reuse of the size slot.
    child(0x42045b6c, 0x42045e16);
    at(0x42045b71);
    set(ax, load(0x4252843c));
    at(0x42045b76);
    clear(bx);
    at(0x42045b78);
    save(0u - 4, ax);
    at(0x42045b7b);
    test(ax);
    at(0x42045b7d);
    if (!zero())
        goto locate;
    at(0x42045b83);
    set(ax, load(0x42528438));
    at(0x42045b88);
    check_propagation(*this);
    at(0x42045b8b);
    if (zero())
        goto new_tables;
    at(0x42045b8d);
    test(ax);
    at(0x42045b8f);
    if (zero())
        goto new_tables;
    child(0x42045b91, 0x420287c0);
    at(0x42045b96);
    test(ax);
    at(0x42045b98);
    if (!zero())
        goto detach_loaded;
    runtime(0x42045b9a, 0x42026fb4);
    at(0x42045b9f);
    store(reg(ax), 0x16);
discard_with_error:
    at(0x42045ba5);
    set(bx, full);
    logical(full);
discard:
    at(0x42045ba8);
    push(si);
    at(0x42045ba9);
    goto release;
detach_loaded:
    child(0x42045bae, 0x42045e16);
    at(0x42045bb3);
    set(ax, load(0x4252843c));
    at(0x42045bb8);
    save(0u - 4, ax);
    at(0x42045bbb);
    goto check_loaded;

    // A deletion against an absent table consumes the input without creating a table.
new_tables:
    at(0x42045bbd);
    check_value(*this, 12, 2);
    at(0x42045bc1);
    if (zero())
        goto discard;
    at(0x42045bc3);
    test(ax);
    at(0x42045bc5);
    if (!zero())
        goto new_wide;
    at(0x42045bc7);
    immediate(4);
    at(0x42045bc9);
    immediate(1);
    LocaleEngine::runtime(0x42045bcb, 0x42040c56);
    at(0x42045bd0);
    push(bx);
    at(0x42045bd1);
    store(0x42528438, reg(ax));
    runtime(0x42045bd6, 0x4203d838);
    at(0x42045bdb);
    add(sp, 0xc);
    at(0x42045bde);
    check_table(*this, 0x42528438);
    at(0x42045be4);
    if (zero())
        goto discard_with_error;
    at(0x42045be6);
    set(ax, load(0x4252843c));
    at(0x42045beb);
    save(0u - 4, ax);
    at(0x42045bee);
    test(ax);
    at(0x42045bf0);
    if (!zero())
        goto locate;
new_wide:
    at(0x42045bf2);
    immediate(4);
    at(0x42045bf4);
    immediate(1);
    LocaleEngine::runtime(0x42045bf6, 0x42040c56);
    at(0x42045bfb);
    push(bx);
    at(0x42045bfc);
    store(0x4252843c, reg(ax));
    runtime(0x42045c01, 0x4203d838);
    at(0x42045c06);
    set(ax, load(0x4252843c));
    at(0x42045c0b);
    add(sp, 0xc);
    at(0x42045c0e);
    save(0u - 4, ax);
    at(0x42045c11);
    test(ax);
    at(0x42045c13);
    if (zero())
        goto discard_with_error;
check_loaded:
    at(0x42045c15);
    test(ax);
    at(0x42045c17);
    if (zero())
        goto discard_with_error;
locate:
    at(0x42045c19);
    set(ax, slot(0u - 16));
    at(0x42045c1c);
    distance(*this, ax, si);
    at(0x42045c1e);
    sar1(ax);
    at(0x42045c20);
    push(ax);
    at(0x42045c21);
    push(si);
    at(0x42045c22);
    save(0u - 16, ax);
    child(0x42045c25, 0x42045e30);
    at(0x42045c2a);
    pop(cx);
    at(0x42045c2b);
    pop(cx);
    at(0x42045c2c);
    copy(cx, ax);
    at(0x42045c2e);
    set(ax, slot(0u - 4));
    at(0x42045c31);
    save(0u - 8, cx);
    at(0x42045c34);
    test(cx);
    at(0x42045c36);
    if (flags.read(sf) & sf)
        goto append;
    at(0x42045c38);
    compare_data_register(ax, 0, bx);
    at(0x42045c3a);
    if (zero())
        goto append;

    // Release the previous row. Deletion shifts the terminating pointer as well.
    at(0x42045c3c);
    push_row(*this, ax, cx);
    runtime(0x42045c3f, 0x4203d838);
    at(0x42045c44);
    set(dx, slot(0u - 8));
    at(0x42045c47);
    pop(cx);
    at(0x42045c48);
    check_value(*this, 12, 2);
    at(0x42045c4c);
    if (!zero())
        goto replace;
    at(0x42045c4e);
    set(cx, slot(0u - 4));
    at(0x42045c51);
    goto test_next;
shift:
    at(0x42045c53);
    set(ax, load(indexed(*this, cx, dx, 4) + 4));
    at(0x42045c57);
    store_indexed(*this, cx, dx, 4, ax);
    at(0x42045c5a);
    add(dx, 1, true);
test_next:
    at(0x42045c5b);
    check_row(*this, cx, dx);
    at(0x42045c5e);
    if (!zero())
        goto shift;
    at(0x42045c60);
    immediate(4);
    at(0x42045c62);
    push(dx);
    at(0x42045c63);
    push(cx);
    row_child(0x42045c64, 0x4204411c);
    at(0x42045c69);
    push(bx);
    at(0x42045c6a);
    save(0u - 12, ax);
    runtime(0x42045c6d, 0x4203d838);
    at(0x42045c72);
    set(ax, slot(0u - 12));
    at(0x42045c75);
    add(sp, 0x10);
    at(0x42045c78);
    test(ax);
    at(0x42045c7a);
    if (zero())
        goto propagate;
    at(0x42045c7c);
    goto publish;
replace:
    at(0x42045c7e);
    set(ax, slot(0u - 4));
    at(0x42045c81);
    copy(di, bx);
    at(0x42045c83);
    store_indexed(*this, ax, dx, 4, si);
    at(0x42045c86);
    goto propagate;

    // A miss carries the negated row count. The new row and terminator take two slots.
append:
    at(0x42045c88);
    check_value(*this, 12, 2);
    at(0x42045c8c);
    if (zero())
        goto discard;
    at(0x42045c92);
    negate(cx);
    at(0x42045c94);
    save(0u - 8, cx);
    at(0x42045c97);
    set(dx, reg(cx) + 2);
    at(0x42045c9a);
    compare_words(*this, dx, cx);
    at(0x42045c9c);
    if (flags.read(cf) & cf)
        goto discard_with_error;
    at(0x42045ca2);
    compare(reg(dx), 0x3fffffff);
    at(0x42045ca8);
    if (!(flags.read(cf) & cf))
        goto discard_with_error;
    at(0x42045cae);
    immediate(4);
    at(0x42045cb0);
    push(dx);
    at(0x42045cb1);
    push(ax);
    row_child(0x42045cb2, 0x4204411c);
    at(0x42045cb7);
    push(bx);
    at(0x42045cb8);
    save(0u - 12, ax);
    runtime(0x42045cbb, 0x4203d838);
    at(0x42045cc0);
    set(ax, slot(0u - 12));
    at(0x42045cc3);
    add(sp, 0x10);
    at(0x42045cc6);
    test(ax);
    at(0x42045cc8);
    if (zero())
        goto discard_with_error;
    at(0x42045cce);
    set(dx, slot(0u - 8));
    at(0x42045cd1);
    copy(di, bx);
    at(0x42045cd3);
    store_indexed(*this, ax, dx, 4, si);
    at(0x42045cd6);
    store_indexed(*this, ax, dx, 4, bx, 4);
publish:
    at(0x42045cda);
    store(0x4252843c, reg(ax));

    // An optional second step splits a separate copy at the first equals sign.
propagate:
    at(0x42045cdf);
    check_propagation(*this);
    at(0x42045ce2);
    if (zero())
        goto success;
    at(0x42045ce8);
    set(cx, reg(si) + 2);
length:
    at(0x42045ceb);
    part(ax, load(reg(si), 2), 16);
    at(0x42045cee);
    add(si, 2);
    at(0x42045cf1);
    cmp16(word(ax), word(bx));
    at(0x42045cf4);
    if (!zero())
        goto length;
    at(0x42045cf6);
    distance(*this, si, cx);
    at(0x42045cf8);
    sar1(si);
    at(0x42045cfa);
    immediate(2);
    at(0x42045cfc);
    set(ax, reg(si) + 2);
    at(0x42045cff);
    push(ax);
    at(0x42045d00);
    save(0u - 12, ax);
    LocaleEngine::runtime(0x42045d03, 0x42040c56);
    at(0x42045d08);
    copy(si, ax);
    at(0x42045d0a);
    pop(cx);
    at(0x42045d0b);
    pop(cx);
    at(0x42045d0c);
    test(si);
    at(0x42045d0e);
    if (!zero())
        goto copy_assignment;

    // Failure to allocate the scratch copy keeps the table update and its zero status.
    at(0x42045d10);
    push(bx);
    runtime(0x42045d11, 0x4203d838);
    at(0x42045d16);
    goto discard_temporary;
copy_assignment:
    at(0x42045d18);
    push_slot(8);
    at(0x42045d1b);
    push_slot(0u - 12);
    at(0x42045d1e);
    push(si);
    child(0x42045d1f, 0x4203f854);
    at(0x42045d24);
    add(sp, 0xc);
    at(0x42045d27);
    test(ax);
    at(0x42045d29);
    if (!zero())
        goto copy_failed;
    at(0x42045d2b);
    set(ax, slot(0u - 16));
    at(0x42045d2e);
    clear(dx);
    at(0x42045d30);
    set(cx, reg(ax) + 1);
    at(0x42045d33);
    store_indexed(*this, si, ax, 2, dx, 0, 2);
    at(0x42045d37);
    set(ax, slot(0u - 20));
    at(0x42045d3a);
    set(cx, indexed(*this, si, cx, 2));
    at(0x42045d3d);
    set(ax, word(ax));
    at(0x42045d40);
    negate(ax);
    at(0x42045d42);
    borrow_mask(ax);
    at(0x42045d44);
    select_value(*this);
    at(0x42045d46);
    push(ax);
    at(0x42045d47);
    push(si);
    indirect(0x42045d48, 0x421b8f3c);
    at(0x42045d4e);
    test(ax);
    at(0x42045d50);
    if (!zero())
        goto applied;

    // A zero provider result sets the error slot to 42 after the local change.
    runtime(0x42045d52, 0x42026fb4);
    at(0x42045d57);
    push(si);
    at(0x42045d58);
    store(reg(ax), 0x2a);
    runtime(0x42045d5e, 0x4203d838);
    at(0x42045d63);
    set(bx, full);
    logical(full);
discard_temporary:
    at(0x42045d66);
    pop(cx);
    at(0x42045d67);
    push(di);
release:
    runtime(0x42045d68, 0x4203d838);
    at(0x42045d6d);
    copy(ax, bx);
    at(0x42045d6f);
    goto restore;
applied:
    at(0x42045d71);
    push(si);
    runtime(0x42045d72, 0x4203d838);
    at(0x42045d77);
    pop(cx);
success:
    at(0x42045d78);
    push(di);
    runtime(0x42045d79, 0x4203d838);
    at(0x42045d7e);
    clear(ax);
    at(0x42045d80);
    goto restore;
invalid:
    runtime(0x42045d82, 0x42026fb4);
    at(0x42045d87);
    push(si);
    at(0x42045d88);
    store(reg(ax), 0x16);
    runtime(0x42045d8e, 0x4203d838);
    at(0x42045d93);
    set(ax, full);
    logical(full);
restore:
    at(0x42045d96);
    pop(cx);
    at(0x42045d97);
    pop(di);
finish:
    at(0x42045d98);
    pop(si);
    at(0x42045d99);
    pop(bx);
    at(0x42045d9a);
    leave();
    at(0x42045d9b);
    ret(call);
    return;
copy_failed:
    at(0x42045d9c);
    push(bx);
    at(0x42045d9d);
    push(bx);
    at(0x42045d9e);
    push(bx);
    at(0x42045d9f);
    push(bx);
    at(0x42045da0);
    push(bx);
    terminal(0x42045da1, 0x42045da6);
}

} // namespace fc::text_detail
