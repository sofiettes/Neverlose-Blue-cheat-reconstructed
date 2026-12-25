#include "names.hpp"

namespace fc::text_detail {
namespace {
void retain_indicator(const Integer& m) {
    const auto mask = m.cpu.reg(cx), source = m.cpu.reg(di);
    const U a = mask.read(), b = source.read(), value = a & b;
    m.set(cx, value);
    m.logical(value);
}

void retain_default(const Integer& m) {
    const auto mask = m.cpu.reg(si), frame = m.cpu.reg(bp);
    const U bits = mask.read(), address = frame.read() + 0x20;
    const U value = bits & m.load(address, 4, true);
    m.set(si, value);
    m.logical(value);
}

void compare_page(const Integer& m) {
    const auto page = m.cpu.reg(ax), threshold = m.cpu.reg(cx);
    const U a = page.read(), b = threshold.read();
    m.compare(a, b);
}

void filter_output_flags(const Integer& m) {
    const U result = m.reg(ax) & 0xffffff7fu;
    m.set(ax, result);
    m.logical(result);
}
} // namespace

void NameEngine::output_bytes(const Call& call) const {
    prologue(0x4203d982);
    at(0x4203d987);
    set(dx, slot(8));
    at(0x4203d98a);
    push(bx);
    at(0x4203d98b);
    push(si);
    at(0x4203d98c);
    push(di);
    at(0x4203d98d);
    compare(reg(dx), 65000);
    at(0x4203d993);
    if (zero())
        goto suppress;
    at(0x4203d995);
    compare(reg(dx), 65001);
    at(0x4203d99b);
    if (zero())
        goto suppress;
    at(0x4203d99d);
    part(bx, 0, 8);
    logical(0, 8);
    at(0x4203d99f);
    goto filter;
suppress:
    at(0x4203d9a1);
    part(bx, 1, 8);
filter:
    at(0x4203d9a3);
    push_slot(12);
    at(0x4203d9a6);
    push(dx);
    child(0x4203d9a7, 0x4203d9ee);
    at(0x4203d9ac);
    set(di, slot(0x24));
    at(0x4203d9af);
    pop(cx);
    at(0x4203d9b0);
    pop(cx);

    // Both optional arguments are read even when the masks suppress them.
    // The second MOVZX leaves the first NEG's carry live for SBB.
    at(0x4203d9b1);
    set(cx, low(bx));
    at(0x4203d9b4);
    negate(cx);
    at(0x4203d9b6);
    set(si, low(bx));
    at(0x4203d9b9);
    borrow_mask(cx);
    at(0x4203d9bb);
    set(cx, ~reg(cx));
    at(0x4203d9bd);
    retain_indicator(*this);
    at(0x4203d9bf);
    negate(si);
    at(0x4203d9c1);
    borrow_mask(si);
    at(0x4203d9c3);
    set(si, ~reg(si));
    at(0x4203d9c5);
    retain_default(*this);
    at(0x4203d9c8);
    logical(low(bx), 8);
    at(0x4203d9ca);
    if (zero())
        goto send;
    at(0x4203d9cc);
    test(di);
    at(0x4203d9ce);
    if (zero())
        goto send;
    at(0x4203d9d0);
    and_data(reg(di), 0);
send:
    at(0x4203d9d3);
    push(cx);
    at(0x4203d9d4);
    push(si);
    at(0x4203d9d5);
    push_slot(0x1c);
    at(0x4203d9d8);
    push_slot(0x18);
    at(0x4203d9db);
    push_slot(0x14);
    at(0x4203d9de);
    push_slot(0x10);
    at(0x4203d9e1);
    push(ax);
    at(0x4203d9e2);
    push(dx);
    indirect(0x4203d9e3, 0x421b8fc0);
    at(0x4203d9e9);
    pop(di);
    at(0x4203d9ea);
    pop(si);
    at(0x4203d9eb);
    pop(bx);
    at(0x4203d9ec);
    pop(bp);
    at(0x4203d9ed);
    ret(call);
}

// Preserve each subtraction and shared branch. ECX retains the last
// threshold, and the zero-flags return skips the second input entirely.
void NameEngine::output_flags(const Call& call) const {
    prologue(0x4203d9ee);
    at(0x4203d9f3);
    set(ax, slot(8));
    at(0x4203d9f6);
    set(cx, 0xdeac);
    at(0x4203d9fb);
    compare_page(*this);
    at(0x4203d9fd);
    if (above())
        goto high;
    at(0x4203d9ff);
    if (zero())
        goto discard;
    at(0x4203da01);
    set(cx, 0xc433);
    at(0x4203da06);
    compare_page(*this);
    at(0x4203da08);
    if (above())
        goto middle;
    at(0x4203da0a);
    if (zero())
        goto discard;
    at(0x4203da0c);
    sub(ax, 0x2a);
    at(0x4203da0f);
    if (zero())
        goto discard;
    at(0x4203da11);
    sub(ax, 0xc402);
    at(0x4203da16);
    if (zero())
        goto discard;
    at(0x4203da18);
    sub(ax, 1);
    at(0x4203da1b);
    if (zero())
        goto discard;
    at(0x4203da1d);
    sub(ax, 1);
    at(0x4203da20);
    if (zero())
        goto discard;
    at(0x4203da22);
    sub(ax, 3);
    at(0x4203da25);
    goto last;
middle:
    at(0x4203da27);
    sub(ax, 0xc435);
    at(0x4203da2c);
    if (zero())
        goto discard;
    at(0x4203da2e);
    sub(ax, 0x1263);
    at(0x4203da33);
    if (zero())
        goto discard;
    at(0x4203da35);
    sub(ax, 0x812);
    at(0x4203da3a);
    goto pair;
high:
    at(0x4203da3c);
    set(cx, 0xdeb1);
    at(0x4203da41);
    compare_page(*this);
    at(0x4203da43);
    if (above())
        goto upper;
    at(0x4203da45);
    if (zero())
        goto discard;
    at(0x4203da47);
    sub(ax, 0xdead);
    at(0x4203da4c);
    if (zero())
        goto discard;
    at(0x4203da4e);
    sub(ax, 1);
    at(0x4203da51);
    if (zero())
        goto discard;
    at(0x4203da53);
    sub(ax, 1);
    at(0x4203da56);
    goto pair;
upper:
    at(0x4203da58);
    sub(ax, 0xdeb2);
    at(0x4203da5d);
    if (zero())
        goto discard;
    at(0x4203da5f);
    sub(ax, 1);
    at(0x4203da62);
    if (zero())
        goto discard;
    at(0x4203da64);
    sub(ax, 0x1f35);
pair:
    at(0x4203da69);
    if (zero())
        goto discard;
    at(0x4203da6b);
    sub(ax, 1);
last:
    at(0x4203da6e);
    if (zero())
        goto discard;
    at(0x4203da70);
    set(ax, slot(12));
    at(0x4203da73);
    filter_output_flags(*this);
    at(0x4203da78);
    pop(bp);
    at(0x4203da79);
    ret(call);
    return;
discard:
    at(0x4203da7a);
    clear(ax);
    at(0x4203da7c);
    pop(bp);
    at(0x4203da7d);
    ret(call);
}
} // namespace fc::text_detail
