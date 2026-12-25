#include "names.hpp"

namespace fc::text_detail {
namespace {
void high_byte(const Integer& m, R dst, U value) {
    m.cpu.reg(dst).write_masked(0xff00, value << 8);
}

void byte_or(const NameEngine& m, bool upper) {
    const U shift = upper ? 8u : 0u;
    const U value = m.cpu.reg(ax).read_masked(0xffu << shift) >> shift;
    m.cpu.reg(ax).write_masked(0xffu << shift, value << shift);
    m.logical(value, 8);
}

void byte_cmp(const Integer& m, bool upper, R src, bool src_upper) {
    const auto left = m.cpu.reg(ax), right = m.cpu.reg(src);
    const U first = upper ? 8u : 0u, second = src_upper ? 8u : 0u;
    const U a = left.read_masked(0xffu << first) >> first;
    const U b = right.read_masked(0xffu << second) >> second;
    m.arithmetic(a, b, (a - b) & 255u, false, false, 0x80);
}

void byte_add(const Integer& m, bool upper) {
    const auto left = m.cpu.reg(ax), right = m.cpu.reg(dx);
    const U shift = upper ? 8u : 0u;
    const U a = left.read_masked(0xffu << shift) >> shift;
    const U b = right.read_masked(0xff00) >> 8, result = (a + b) & 255u;
    m.cpu.reg(ax).write_masked(0xffu << shift, result << shift);
    m.arithmetic(a, b, result, true, false, 0x80);
}

void mapped_byte(const Integer& m, R dst, R table) {
    const auto index = m.cpu.reg(ax), base = m.cpu.reg(table);
    const U offset = index.read(), address = base.read() + offset;
    m.set(dst, m.load(address, 1));
}
} // namespace

void NameEngine::compare_byte_prefix(const Call& call) const {
    prologue(0x4202c768);
    at(0x4202c76d);
    compare(load(0x42528708), 0);
    at(0x4202c774);
    push(si);
    at(0x4202c775);
    if (!zero())
        goto localized;
    at(0x4202c777);
    compare(slot(8), 0);
    at(0x4202c77b);
    if (!zero())
        goto second;
invalid:
    runtime(0x4202c77d, 0x42026fb4);
    at(0x4202c782);
    store(reg(ax), 0x16);
    child(0x4202c788, 0x42028cdf);
    at(0x4202c78d);
    set(ax, 0x7fffffffu);
    at(0x4202c792);
    goto finish;
second:
    at(0x4202c794);
    compare(slot(0xc), 0);
    at(0x4202c798);
    if (zero())
        goto invalid;
    at(0x4202c79a);
    set(si, 0x7fffffffu);
    at(0x4202c79f);
    compare(slot(0x10), reg(si));
    at(0x4202c7a2);
    if (!above())
        goto ascii;
    runtime(0x4202c7a4, 0x42026fb4);
    at(0x4202c7a9);
    store(reg(ax), 0x16);
    child(0x4202c7af, 0x42028cdf);
    at(0x4202c7b4);
    copy(ax, si);
    at(0x4202c7b6);
    goto finish;
localized:
    at(0x4202c7bf);
    immediate(0);
    at(0x4202c7c1);
    push_slot(0x10);
    at(0x4202c7c4);
    push_slot(0xc);
    at(0x4202c7c7);
    push_slot(8);
    child(0x4202c7ca, 0x4202c7d5);
    at(0x4202c7cf);
    add(sp, 0x10);
finish:
    at(0x4202c7d2);
    pop(si);
    at(0x4202c7d3);
    pop(bp);
    at(0x4202c7d4);
    ret(call);
    return;
ascii:
    at(0x4202c7b8);
    pop(si);
    at(0x4202c7b9);
    pop(bp);
    at(0x4202c7ba);
    return compare_byte_ascii(call);
}

void NameEngine::compare_byte_prefix_locale(const Call& call) const {
    prologue(0x4202c7d5);
    at(0x4202c7da);
    sub(sp, 0x14);
    at(0x4202c7dd);
    push(di);
    at(0x4202c7de);
    set(di, slot(8));
    at(0x4202c7e1);
    test(di);
    at(0x4202c7e3);
    if (!zero())
        goto second;
    runtime(0x4202c7e5, 0x42026fb4);
    at(0x4202c7ea);
    store(reg(ax), 0x16);
    child(0x4202c7f0, 0x42028cdf);
    at(0x4202c7f5);
    set(ax, 0x7fffffffu);
    at(0x4202c7fa);
    goto restore_di;
second:
    at(0x4202c7ff);
    push(bx);
    at(0x4202c800);
    set(bx, slot(0xc));
    at(0x4202c803);
    test(bx);
    at(0x4202c805);
    if (!zero())
        goto count;
    runtime(0x4202c807, 0x42026fb4);
    at(0x4202c80c);
    store(reg(ax), 0x16);
    child(0x4202c812, 0x42028cdf);
    at(0x4202c817);
    set(ax, 0x7fffffffu);
    at(0x4202c81c);
    goto restore_bx;
count:
    at(0x4202c81e);
    push(si);
    at(0x4202c81f);
    set(si, slot(0x10));
    at(0x4202c822);
    compare(reg(si), 0x7fffffffu);
    at(0x4202c828);
    if (!above())
        goto valid;
    runtime(0x4202c82a, 0x42026fb4);
    at(0x4202c82f);
    store(reg(ax), 0x16);
    child(0x4202c835, 0x42028cdf);
    at(0x4202c83a);
    set(ax, 0x7fffffffu);
    at(0x4202c83f);
    goto restore_si;
valid:
    at(0x4202c841);
    test(si);
    at(0x4202c843);
    if (!zero())
        goto acquire;
    at(0x4202c845);
    clear(ax);
    at(0x4202c847);
    goto restore_si;
acquire:
    at(0x4202c849);
    push_slot(0x14);
    at(0x4202c84c);
    set(cx, reg(bp) - 0x14);
    runtime(0x4202c84f, 0x4200d7bb);
    at(0x4202c854);
    set(ax, slot(0u - 0x10));
    at(0x4202c857);
    set(cx, load(reg(ax) + 0x94));
    at(0x4202c85d);
    save(0u - 4, cx);
    // Each unsigned input byte indexes the locale's lowercase map.
    // The full difference of the two mapped bytes is the result.
next_byte:
    at(0x4202c860);
    part(ax, load(reg(di), 1), 8);
    at(0x4202c862);
    add(di, 1, true);
    at(0x4202c863);
    set(dx, slot(0u - 4));
    at(0x4202c866);
    set(ax, low(ax));
    at(0x4202c869);
    mapped_byte(*this, cx, cx);
    at(0x4202c86d);
    part(ax, load(reg(bx), 1), 8);
    at(0x4202c86f);
    add(bx, 1, true);
    at(0x4202c870);
    set(ax, low(ax));
    at(0x4202c873);
    mapped_byte(*this, ax, dx);
    at(0x4202c877);
    copy(dx, cx);
    at(0x4202c879);
    sub(dx, reg(ax));
    at(0x4202c87b);
    if (!zero())
        goto release;
    at(0x4202c87d);
    test(cx);
    at(0x4202c87f);
    if (zero())
        goto release;
    at(0x4202c881);
    set(cx, slot(0u - 4));
    at(0x4202c884);
    sub(si, 1);
    at(0x4202c887);
    if (!zero())
        goto next_byte;
release:
    at(0x4202c889);
    cmp_byte(slot(0u - 8, 1));
    at(0x4202c88d);
    if (zero())
        goto result;
    at(0x4202c88f);
    set(cx, slot(0u - 0x14));
    at(0x4202c892);
    and_data(reg(cx) + 0x350, 0xfffffffdu);
result:
    at(0x4202c899);
    copy(ax, dx);
restore_si:
    at(0x4202c89b);
    pop(si);
restore_bx:
    at(0x4202c89c);
    pop(bx);
restore_di:
    at(0x4202c89d);
    pop(di);
    at(0x4202c89e);
    leave();
    at(0x4202c89f);
    ret(call);
}

void NameEngine::compare_byte_ascii(const Call& call) const {
    at(0x420471a0);
    push(bp);
    at(0x420471a1);
    copy(bp, sp);
    at(0x420471a3);
    push(di);
    at(0x420471a4);
    push(si);
    at(0x420471a5);
    push(bx);
    at(0x420471a6);
    set(cx, slot(0x10));
    at(0x420471a9);
    set(cx, reg(cx));
    test(cx);
    at(0x420471ab);
    if (zero())
        goto result;
    at(0x420471ad);
    set(si, slot(8));
    at(0x420471b0);
    set(di, slot(0xc));
    at(0x420471b3);
    high_byte(*this, bx, 0x41);
    at(0x420471b5);
    part(bx, 0x5a, 8);
    at(0x420471b7);
    high_byte(*this, dx, 0x20);
    at(0x420471b9);
    copy(cx, cx);
    // Read the right byte even when the left byte is zero. Either
    // terminator goes directly to the comparison without case folding.
next_byte:
    at(0x420471bc);
    high_byte(*this, ax, load(reg(si), 1));
    at(0x420471be);
    byte_or(*this, true);
    at(0x420471c0);
    part(ax, load(reg(di), 1), 8);
    at(0x420471c2);
    if (zero())
        goto stopped;
    at(0x420471c4);
    byte_or(*this, false);
    at(0x420471c6);
    if (zero())
        goto stopped;
    at(0x420471c8);
    add(si, 1);
    at(0x420471cb);
    add(di, 1);
    at(0x420471ce);
    byte_cmp(*this, true, bx, true);
    at(0x420471d0);
    if (flags.read(cf) & cf)
        goto right;
    at(0x420471d2);
    byte_cmp(*this, true, bx, false);
    at(0x420471d4);
    if (above())
        goto right;
    at(0x420471d6);
    byte_add(*this, true);
right:
    at(0x420471d8);
    byte_cmp(*this, false, bx, true);
    at(0x420471da);
    if (flags.read(cf) & cf)
        goto compare_pair;
    at(0x420471dc);
    byte_cmp(*this, false, bx, false);
    at(0x420471de);
    if (above())
        goto compare_pair;
    at(0x420471e0);
    byte_add(*this, false);
compare_pair:
    at(0x420471e2);
    byte_cmp(*this, true, ax, false);
    at(0x420471e4);
    if (!zero())
        goto mismatch;
    at(0x420471e6);
    sub(cx, 1);
    at(0x420471e9);
    if (!zero())
        goto next_byte;
stopped:
    at(0x420471eb);
    clear(cx);
    at(0x420471ed);
    byte_cmp(*this, true, ax, false);
    at(0x420471ef);
    if (zero())
        goto result;
mismatch:
    at(0x420471f1);
    set(cx, full);
    at(0x420471f6);
    if (flags.read(cf) & cf)
        goto result;
    at(0x420471f8);
    negate(cx);
result:
    at(0x420471fa);
    copy(ax, cx);
    at(0x420471fc);
    pop(bx);
    at(0x420471fd);
    pop(si);
    at(0x420471fe);
    pop(di);
    at(0x420471ff);
    leave();
    at(0x42047200);
    ret(call);
}

void NameEngine::compare_byte_names(const Call& call) const {
    prologue(0x42049e3c);
    at(0x42049e41);
    compare(load(0x42528708), 0);
    at(0x42049e48);
    if (zero())
        goto plain;
    at(0x42049e50);
    immediate(0);
    at(0x42049e52);
    push_slot(0x10);
    at(0x42049e55);
    push_slot(0xc);
    at(0x42049e58);
    push_slot(8);
    child(0x42049e5b, 0x42049e65);
    at(0x42049e60);
    add(sp, 0x10);
    at(0x42049e63);
    pop(bp);
    at(0x42049e64);
    ret(call);
    return;
plain:
    at(0x42049e4a);
    pop(bp);
    at(0x42049e4b);
    return compare_byte_prefix(call);
}

void NameEngine::compare_byte_names_locale(const Call& call) const {
    prologue(0x42049e65);
    at(0x42049e6a);
    sub(sp, 0x10);
    at(0x42049e6d);
    set(cx, reg(bp) - 0x10);
    at(0x42049e70);
    push(bx);
    at(0x42049e71);
    push(si);
    at(0x42049e72);
    push(di);
    at(0x42049e73);
    push_slot(0x14);
    runtime(0x42049e76, 0x4200d7bb);
    at(0x42049e7b);
    set(ax, slot(0x10));
    at(0x42049e7e);
    test(ax);
    at(0x42049e80);
    if (!zero())
        goto pointers;
    at(0x42049e82);
    clear(si);
    at(0x42049e84);
    goto release;
pointers:
    at(0x42049e89);
    set(cx, slot(8));
    at(0x42049e8c);
    test(cx);
    at(0x42049e8e);
    if (zero())
        goto invalid;
    at(0x42049e90);
    set(dx, slot(0xc));
    at(0x42049e93);
    test(dx);
    at(0x42049e95);
    if (!zero())
        goto count;
invalid:
    runtime(0x42049e97, 0x42026fb4);
    at(0x42049e9c);
    store(reg(ax), 0x16);
    child(0x42049ea2, 0x42028cdf);
    at(0x42049ea7);
    set(si, 0x7fffffffu);
    at(0x42049eac);
    goto release;
count:
    at(0x42049eae);
    set(si, 0x7fffffffu);
    at(0x42049eb3);
    compare(reg(ax), reg(si));
    at(0x42049eb5);
    if (!above())
        goto token;
    runtime(0x42049eb7, 0x42026fb4);
    at(0x42049ebc);
    store(reg(ax), 0x16);
    child(0x42049ec2, 0x42028cdf);
    at(0x42049ec7);
    goto release;
token:
    at(0x42049ec9);
    set(di, slot(0u - 0xc));
    at(0x42049ecc);
    set(bx, load(reg(di) + 0xa4));
    at(0x42049ed2);
    test(bx);
    at(0x42049ed4);
    if (!zero())
        goto localized;
    // With no collation token, pass the two words of the acquired
    // locale to the byte-map comparator.
    at(0x42049ed6);
    set(si, reg(bp) - 0xc);
    at(0x42049ed9);
    push(si);
    at(0x42049eda);
    push(ax);
    at(0x42049edb);
    push(dx);
    at(0x42049edc);
    push(cx);
    child(0x42049edd, 0x4202c7d5);
    at(0x42049ee2);
    add(sp, 0x10);
    at(0x42049ee5);
    copy(si, ax);
    at(0x42049ee7);
    goto release;
localized:
    at(0x42049ee9);
    push_data(di, 0x10);
    at(0x42049eec);
    push(ax);
    at(0x42049eed);
    push(dx);
    at(0x42049eee);
    push(ax);
    at(0x42049eef);
    push(cx);
    at(0x42049ef0);
    immediate(0x1001);
    at(0x42049ef5);
    set(ax, reg(bp) - 0xc);
    at(0x42049ef8);
    push(bx);
    at(0x42049ef9);
    push(ax);
    collation_step(0x42049efa, 0x42051675);
    at(0x42049eff);
    add(sp, 0x20);
    at(0x42049f02);
    test(ax);
    at(0x42049f04);
    if (!zero())
        goto ordering;
    runtime(0x42049f06, 0x42026fb4);
    at(0x42049f0b);
    store(reg(ax), 0x16);
    at(0x42049f11);
    goto release;
ordering:
    at(0x42049f13);
    set(si, reg(ax) - 2);
release:
    at(0x42049f16);
    cmp_byte(slot(0u - 4, 1));
    at(0x42049f1a);
    if (zero())
        goto restore;
    at(0x42049f1c);
    set(cx, slot(0u - 0x10));
    at(0x42049f1f);
    and_data(reg(cx) + 0x350, 0xfffffffdu);
restore:
    at(0x42049f26);
    pop(di);
    at(0x42049f27);
    copy(ax, si);
    at(0x42049f29);
    pop(si);
    at(0x42049f2a);
    pop(bx);
    at(0x42049f2b);
    leave();
    at(0x42049f2c);
    ret(call);
}
} // namespace fc::text_detail
