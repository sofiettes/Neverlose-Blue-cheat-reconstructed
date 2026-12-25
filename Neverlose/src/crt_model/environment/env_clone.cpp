#include "names.hpp"

namespace fc::text_detail {
namespace {
void compare_original(const Integer& m, U address) {
    const U current = m.reg(ax);
    m.compare(current, m.load(address));
}

// ESI is a signed byte displacement within the pointer vector.
void row_index(const Integer& m) {
    const U old = m.reg(si);
    const U result = (old >> 2) | ((old & 0x80000000u) ? 0xc0000000u : 0u);
    m.set(si, result);
    m.flags.apply(
        {cf | pf | zf | sf, Integer::value_flags(result, 0x80000000u) | ((old >> 1) & 1), af | of});
}

void read_suffix(const NameEngine& m, bool wide) {
    const auto row = m.cpu.reg(ax), size = m.cpu.reg(bx);
    if (wide) {
        const U base = row.read(), units = size.read();
        m.set(ax, m.load(base + 2 * units, 2));
    } else {
        const U bytes = size.read(), base = row.read();
        m.part(ax, m.load(bytes + base, 1), 8);
    }
}

void compare_equal_sign(const Integer& m) {
    const U byte = m.low(ax);
    m.arithmetic(byte, 0x3d, (byte - 0x3d) & 255u, false, false, 0x80);
}

void compare_end(const NameEngine& m) {
    const auto unit = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U value = unit.read_masked(0xffff), address = frame.read() - 4;
    m.cmp16(value, m.load(address, 2, true));
}

void compare_slot(const Integer& m, R address_reg, R src) {
    const auto base = m.cpu.reg(address_reg), zero = m.cpu.reg(src);
    const U address = base.read(), value = zero.read();
    m.compare(m.load(address), value);
}

// EBX holds the distance from the input table to its clone. EDI
// advances through the input. Each instruction rereads its own slot.
U clone_slot(const Integer& m) {
    const auto distance = m.cpu.reg(bx), source = m.cpu.reg(di);
    const U delta = distance.read(), cursor = source.read();
    return delta + cursor;
}

void store_clone(const Integer& m) {
    const auto row = m.cpu.reg(ax);
    const U address = clone_slot(m);
    m.store(address, row.read());
}

void push_element(const Integer& m, R base, R index, U scale, U offset) {
    const auto top = m.cpu.reg(sp), first = m.cpu.reg(base), second = m.cpu.reg(index);
    const U before = top.read(), start = first.read(), position = second.read();
    const U address = start + position * scale + offset;
    m.cpu.push_word_with_captured_esp(before, m.load(address));
}
} // namespace

void NameEngine::detach_byte_table(const Call& call) const {
    at(0x42045da7);
    set(ax, load(0x42528438));
    at(0x42045dac);
    compare_original(*this, 0x42528444);
    at(0x42045db2);
    if (!zero())
        goto finish;
    at(0x42045db4);
    push(ax);
    child(0x42045db5, 0x42045e88);
    at(0x42045dba);
    pop(cx);
    at(0x42045dbb);
    store(0x42528438, reg(ax));
finish:
    at(0x42045dc0);
    ret(call);
}

void NameEngine::find_byte_row(const Call& call) const {
    prologue(0x42045dc1);
    at(0x42045dc6);
    push(bx);
    at(0x42045dc7);
    push(si);
    at(0x42045dc8);
    push(di);
    at(0x42045dc9);
    set(di, load(0x42528438));
    at(0x42045dcf);
    copy(si, di);
    at(0x42045dd1);
    set(ax, load(reg(di)));
    at(0x42045dd3);
    test(ax);
    at(0x42045dd5);
    if (zero())
        goto missing;
    at(0x42045dd7);
    set(bx, slot(0xc));
row:
    at(0x42045dda);
    push(bx);
    at(0x42045ddb);
    push(ax);
    at(0x42045ddc);
    push_slot(8);
    child(0x42045ddf, 0x42049e3c);
    at(0x42045de4);
    add(sp, 0xc);
    at(0x42045de7);
    test(ax);
    at(0x42045de9);
    if (!zero())
        goto advance;
    at(0x42045deb);
    set(ax, load(reg(si)));
    at(0x42045ded);
    read_suffix(*this, false);
    at(0x42045df0);
    compare_equal_sign(*this);
    at(0x42045df2);
    if (zero())
        goto found;
    at(0x42045df4);
    logical(low(ax), 8);
    at(0x42045df6);
    if (zero())
        goto found;
advance:
    at(0x42045df8);
    add(si, 4);
    at(0x42045dfb);
    set(ax, load(reg(si)));
    at(0x42045dfd);
    test(ax);
    at(0x42045dff);
    if (!zero())
        goto row;
missing:
    at(0x42045e01);
    sub(si, reg(di));
    at(0x42045e03);
    row_index(*this);
    at(0x42045e06);
    negate(si);
finish:
    at(0x42045e08);
    pop(di);
    at(0x42045e09);
    copy(ax, si);
    at(0x42045e0b);
    pop(si);
    at(0x42045e0c);
    pop(bx);
    at(0x42045e0d);
    pop(bp);
    at(0x42045e0e);
    ret(call);
    return;
found:
    at(0x42045e0f);
    sub(si, reg(di));
    at(0x42045e11);
    row_index(*this);
    at(0x42045e14);
    goto finish;
}

void NameEngine::detach_wide_table(const Call& call) const {
    at(0x42045e16);
    set(ax, load(0x4252843c));
    at(0x42045e1b);
    compare_original(*this, 0x42528440);
    at(0x42045e21);
    if (!zero())
        goto finish;
    at(0x42045e23);
    push(ax);
    child(0x42045e24, 0x42045f38);
    at(0x42045e29);
    pop(cx);
    at(0x42045e2a);
    store(0x4252843c, reg(ax));
finish:
    at(0x42045e2f);
    ret(call);
}

void NameEngine::find_wide_row(const Call& call) const {
    prologue(0x42045e30);
    at(0x42045e35);
    push(bx);
    at(0x42045e36);
    push(si);
    at(0x42045e37);
    push(di);
    at(0x42045e38);
    set(di, load(0x4252843c));
    at(0x42045e3e);
    copy(si, di);
    at(0x42045e40);
    set(ax, load(reg(di)));
    at(0x42045e42);
    test(ax);
    at(0x42045e44);
    if (zero())
        goto missing;
    at(0x42045e46);
    set(bx, slot(0xc));
row:
    at(0x42045e49);
    push(bx);
    at(0x42045e4a);
    push(ax);
    at(0x42045e4b);
    push_slot(8);
    child(0x42045e4e, 0x42049d0f);
    at(0x42045e53);
    add(sp, 0xc);
    at(0x42045e56);
    test(ax);
    at(0x42045e58);
    if (!zero())
        goto advance;
    at(0x42045e5a);
    set(ax, load(reg(si)));
    at(0x42045e5c);
    read_suffix(*this, true);
    at(0x42045e60);
    compare(reg(ax), 0x3d);
    at(0x42045e63);
    if (zero())
        goto found;
    at(0x42045e65);
    logical(word(ax), 16);
    at(0x42045e68);
    if (zero())
        goto found;
advance:
    at(0x42045e6a);
    add(si, 4);
    at(0x42045e6d);
    set(ax, load(reg(si)));
    at(0x42045e6f);
    test(ax);
    at(0x42045e71);
    if (!zero())
        goto row;
missing:
    at(0x42045e73);
    sub(si, reg(di));
    at(0x42045e75);
    row_index(*this);
    at(0x42045e78);
    negate(si);
finish:
    at(0x42045e7a);
    pop(di);
    at(0x42045e7b);
    copy(ax, si);
    at(0x42045e7d);
    pop(si);
    at(0x42045e7e);
    pop(bx);
    at(0x42045e7f);
    pop(bp);
    at(0x42045e80);
    ret(call);
    return;
found:
    at(0x42045e81);
    sub(si, reg(di));
    at(0x42045e83);
    row_index(*this);
    at(0x42045e86);
    goto finish;
}

void NameEngine::clone_byte_table(const Call& call) const {
    prologue(0x42045e88);
    at(0x42045e8d);
    push(cx);
    at(0x42045e8e);
    push(di);
    at(0x42045e8f);
    set(di, slot(8));
    at(0x42045e92);
    test(di);
    at(0x42045e94);
    if (!zero())
        goto count;
    at(0x42045e96);
    clear(ax);
finish:
    at(0x42045e98);
    pop(di);
    at(0x42045e99);
    leave();
    at(0x42045e9a);
    ret(call);
    return;
count:
    at(0x42045e9b);
    clear(cx);
    at(0x42045e9d);
    copy(ax, di);
    at(0x42045e9f);
    compare_slot(*this, di, cx);
    at(0x42045ea1);
    if (zero())
        goto allocate;
next:
    at(0x42045ea3);
    set(ax, reg(ax) + 4);
    at(0x42045ea6);
    add(cx, 1, true);
    at(0x42045ea7);
    compare(load(reg(ax)), 0);
    at(0x42045eaa);
    if (!zero())
        goto next;
allocate:
    at(0x42045eac);
    push(si);
    at(0x42045ead);
    set(ax, reg(cx) + 1);
    at(0x42045eb0);
    immediate(4);
    at(0x42045eb2);
    push(ax);
    LocaleEngine::runtime(0x42045eb3, 0x42040c56);
    at(0x42045eb8);
    copy(si, ax);
    at(0x42045eba);
    pop(cx);
    at(0x42045ebb);
    pop(cx);
    at(0x42045ebc);
    test(si);
    at(0x42045ebe);
    if (zero())
        goto allocation_failed;
    at(0x42045ec0);
    set(cx, load(reg(di)));
    at(0x42045ec2);
    test(cx);
    at(0x42045ec4);
    if (zero())
        goto complete;
    at(0x42045ec6);
    push(bx);
    at(0x42045ec7);
    copy(bx, si);
    at(0x42045ec9);
    sub(bx, reg(di));
row:
    at(0x42045ecb);
    set(dx, reg(cx) + 1);
unit:
    at(0x42045ece);
    part(ax, load(reg(cx), 1), 8);
    at(0x42045ed0);
    add(cx, 1, true);
    at(0x42045ed1);
    logical(low(ax), 8);
    at(0x42045ed3);
    if (!zero())
        goto unit;
    at(0x42045ed5);
    sub(cx, reg(dx));
    at(0x42045ed7);
    immediate(1);
    at(0x42045ed9);
    set(ax, reg(cx) + 1);
    at(0x42045edc);
    push(ax);
    at(0x42045edd);
    save(0u - 4, ax);
    LocaleEngine::runtime(0x42045ee0, 0x42040c56);
    at(0x42045ee5);
    immediate(0);
    at(0x42045ee7);
    store_clone(*this);
    runtime(0x42045eea, 0x4203d838);
    at(0x42045eef);
    add(sp, 0xc);
    at(0x42045ef2);
    compare(load(clone_slot(*this)), 0);
    at(0x42045ef6);
    if (zero())
        goto allocation_failed;
    at(0x42045ef8);
    push_data(di, 0);
    at(0x42045efa);
    push_slot(0u - 4);
    at(0x42045efd);
    push_element(*this, bx, di, 1, 0);
    child(0x42045f00, 0x420339bc);
    at(0x42045f05);
    add(sp, 0xc);
    at(0x42045f08);
    test(ax);
    at(0x42045f0a);
    if (!zero())
        goto copy_failed;
    at(0x42045f0c);
    add(di, 4);
    at(0x42045f0f);
    set(cx, load(reg(di)));
    at(0x42045f11);
    test(cx);
    at(0x42045f13);
    if (!zero())
        goto row;
    at(0x42045f15);
    pop(bx);
complete:
    at(0x42045f16);
    immediate(0);
    runtime(0x42045f18, 0x4203d838);
    at(0x42045f1d);
    pop(cx);
    at(0x42045f1e);
    copy(ax, si);
    at(0x42045f20);
    pop(si);
    at(0x42045f21);
    goto finish;
copy_failed:
    at(0x42045f2b);
    clear(ax);
    at(0x42045f2d);
    push(ax);
    at(0x42045f2e);
    push(ax);
    at(0x42045f2f);
    push(ax);
    at(0x42045f30);
    push(ax);
    at(0x42045f31);
    push(ax);
    terminal(0x42045f32, 0x42045f37);
allocation_failed:
    runtime(0x42045f26, 0x4202f699);
    throw LocaleTrap{0x42045f26};
}

void NameEngine::clone_wide_table(const Call& call) const {
    prologue(0x42045f38);
    at(0x42045f3d);
    push(cx);
    at(0x42045f3e);
    push(cx);
    at(0x42045f3f);
    push(di);
    at(0x42045f40);
    set(di, slot(8));
    at(0x42045f43);
    test(di);
    at(0x42045f45);
    if (!zero())
        goto count;
    at(0x42045f47);
    clear(ax);
finish:
    at(0x42045f49);
    pop(di);
    at(0x42045f4a);
    leave();
    at(0x42045f4b);
    ret(call);
    return;
count:
    at(0x42045f4c);
    clear(dx);
    at(0x42045f4e);
    copy(ax, di);
    at(0x42045f50);
    copy(cx, dx);
    at(0x42045f52);
    save(0u - 4, dx);
    at(0x42045f55);
    compare_slot(*this, di, dx);
    at(0x42045f57);
    if (zero())
        goto allocate;
next:
    at(0x42045f59);
    set(ax, reg(ax) + 4);
    at(0x42045f5c);
    add(cx, 1, true);
    at(0x42045f5d);
    compare_slot(*this, ax, dx);
    at(0x42045f5f);
    if (!zero())
        goto next;
allocate:
    at(0x42045f61);
    push(si);
    at(0x42045f62);
    set(ax, reg(cx) + 1);
    at(0x42045f65);
    immediate(4);
    at(0x42045f67);
    push(ax);
    LocaleEngine::runtime(0x42045f68, 0x42040c56);
    at(0x42045f6d);
    copy(si, ax);
    at(0x42045f6f);
    pop(cx);
    at(0x42045f70);
    pop(cx);
    at(0x42045f71);
    test(si);
    at(0x42045f73);
    if (zero())
        goto allocation_failed;
    at(0x42045f75);
    set(cx, load(reg(di)));
    at(0x42045f77);
    test(cx);
    at(0x42045f79);
    if (zero())
        goto complete;
    at(0x42045f7b);
    push(bx);
    at(0x42045f7c);
    copy(bx, si);
    at(0x42045f7e);
    sub(bx, reg(di));
row:
    at(0x42045f80);
    set(dx, reg(cx) + 2);
unit:
    at(0x42045f83);
    part(ax, load(reg(cx), 2), 16);
    at(0x42045f86);
    add(cx, 2);
    at(0x42045f89);
    compare_end(*this);
    at(0x42045f8d);
    if (!zero())
        goto unit;
    at(0x42045f8f);
    sub(cx, reg(dx));
    at(0x42045f91);
    sar1(cx);
    at(0x42045f93);
    immediate(2);
    at(0x42045f95);
    set(ax, reg(cx) + 1);
    at(0x42045f98);
    push(ax);
    at(0x42045f99);
    save(0u - 8, ax);
    LocaleEngine::runtime(0x42045f9c, 0x42040c56);
    at(0x42045fa1);
    store_clone(*this);
    at(0x42045fa4);
    clear(ax);
    at(0x42045fa6);
    push(ax);
    runtime(0x42045fa7, 0x4203d838);
    at(0x42045fac);
    add(sp, 0xc);
    at(0x42045faf);
    compare(load(clone_slot(*this)), 0);
    at(0x42045fb3);
    if (zero())
        goto allocation_failed;
    at(0x42045fb5);
    push_data(di, 0);
    at(0x42045fb7);
    push_slot(0u - 8);
    at(0x42045fba);
    push_element(*this, bx, di, 1, 0);
    child(0x42045fbd, 0x4203f854);
    at(0x42045fc2);
    add(sp, 0xc);
    at(0x42045fc5);
    test(ax);
    at(0x42045fc7);
    if (!zero())
        goto copy_failed;
    at(0x42045fc9);
    add(di, 4);
    at(0x42045fcc);
    set(cx, load(reg(di)));
    at(0x42045fce);
    test(cx);
    at(0x42045fd0);
    if (!zero())
        goto row;
    at(0x42045fd2);
    pop(bx);
complete:
    at(0x42045fd3);
    clear(ax);
    at(0x42045fd5);
    push(ax);
    runtime(0x42045fd6, 0x4203d838);
    at(0x42045fdb);
    pop(cx);
    at(0x42045fdc);
    copy(ax, si);
    at(0x42045fde);
    pop(si);
    at(0x42045fdf);
    goto finish;
copy_failed:
    at(0x42045fe9);
    clear(ax);
    at(0x42045feb);
    push(ax);
    at(0x42045fec);
    push(ax);
    at(0x42045fed);
    push(ax);
    at(0x42045fee);
    push(ax);
    at(0x42045fef);
    push(ax);
    terminal(0x42045ff0, 0x42045ff5);
allocation_failed:
    runtime(0x42045fe4, 0x4202f699);
    throw LocaleTrap{0x42045fe4};
}
} // namespace fc::text_detail
