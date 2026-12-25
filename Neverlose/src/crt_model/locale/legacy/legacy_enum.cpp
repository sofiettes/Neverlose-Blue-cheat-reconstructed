#include "names.hpp"

namespace fc::text_detail {
namespace {
void combine(const Integer& m, R dst, R src, bool plus) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U a = left.read(), b = right.read(), value = plus ? a + b : a - b;
    m.set(dst, value);
    m.arithmetic(a, b, value, plus);
}
} // namespace

void NameEngine::legacy_pair(const Call& call) const {
    prologue(0x4204e546);
    at(0x4204e54b);
    push(bx);
    at(0x4204e54c);
    push(si);
    at(0x4204e54d);
    push(di);
    runtime(0x4204e54e, 0x4203dac4);
    at(0x4204e553);
    copy(si, ax);
    at(0x4204e555);
    clear(bx);
    at(0x4204e557);
    immediate(2);
    at(0x4204e559);
    pop(dx);
    at(0x4204e55a);
    set(cx, load(reg(si) + 0x50));
    at(0x4204e55d);
    set(di, reg(cx) + 2);
    do {
        at(0x4204e560);
        part(ax, load(reg(cx), 2), 16);
        at(0x4204e563);
        combine(*this, cx, dx, true);
        at(0x4204e565);
        cmp16(word(ax), word(bx));
        at(0x4204e568);
    } while (!zero());
    at(0x4204e56a);
    combine(*this, cx, di, false);
    at(0x4204e56c);
    clear(ax);
    at(0x4204e56e);
    sar1(cx);
    at(0x4204e570);
    compare(reg(cx), 3);
    at(0x4204e573);
    set(cx, load(reg(si) + 0x54));
    at(0x4204e576);
    part(ax, zero() ? 1u : 0u, 8);
    at(0x4204e579);
    write_from(si, 0x60, ax);
    at(0x4204e57c);
    set(di, reg(cx) + 2);
    do {
        at(0x4204e57f);
        part(ax, load(reg(cx), 2), 16);
        at(0x4204e582);
        combine(*this, cx, dx, true);
        at(0x4204e584);
        cmp16(word(ax), word(bx));
        at(0x4204e587);
    } while (!zero());
    at(0x4204e589);
    combine(*this, cx, di, false);
    at(0x4204e58b);
    clear(ax);
    at(0x4204e58d);
    set(di, slot(8));
    at(0x4204e590);
    sar1(cx);
    at(0x4204e592);
    compare(reg(cx), 3);
    at(0x4204e595);
    part(ax, zero() ? 1u : 0u, 8);
    at(0x4204e598);
    write_from(si, 0x64, ax);
    at(0x4204e59b);
    write_from(di, 4, bx);
    at(0x4204e59e);
    compare_data_register(si, 0x60, bx);
    at(0x4204e5a1);
    if (zero()) {
        at(0x4204e5a3);
        push_data(si, 0x50);
        child(0x4204e5a6, 0x4204ec29);
        at(0x4204e5ab);
        pop(cx);
        at(0x4204e5ac);
        copy(dx, ax);
    }
    at(0x4204e5ae);
    immediate(1);
    at(0x4204e5b0);
    immediate(0x4204e5e1);
    at(0x4204e5b5);
    write_from(si, 0x5c, dx);
    indirect(0x4204e5b8, 0x421b8d50);

    // Re-read the callback's status. The pair needs one low selection bit
    // and both of the independent language and country qualifications.
    at(0x4204e5be);
    set(cx, load(reg(di)));
    at(0x4204e5c0);
    logical(low(cx) & 7u, 8);
    at(0x4204e5c3);
    part(dx, zero() ? 0u : 1u, 8);
    at(0x4204e5c6);
    bit_test(cx, 9);
    at(0x4204e5ca);
    part(ax, flags.read(cf) & cf, 8);
    at(0x4204e5cd);
    const U both = low(dx) & low(ax);
    part(dx, both, 8);
    logical(both, 8);
    at(0x4204e5cf);
    bit_test(cx, 8);
    at(0x4204e5d3);
    part(ax, flags.read(cf) & cf, 8);
    at(0x4204e5d6);
    logical(low(ax) & low(dx), 8);
    at(0x4204e5d8);
    if (zero()) {
        at(0x4204e5da);
        write_from(di, 0, bx);
    }
    at(0x4204e5dc);
    pop(di);
    at(0x4204e5dd);
    pop(si);
    at(0x4204e5de);
    pop(bx);
    at(0x4204e5df);
    pop(bp);
    at(0x4204e5e0);
    ret(call);
}

void NameEngine::legacy_language(const Call& call) const {
    prologue(0x4204e834);
    at(0x4204e839);
    push(bx);
    at(0x4204e83a);
    push(si);
    at(0x4204e83b);
    push(di);
    runtime(0x4204e83c, 0x4203dac4);
    at(0x4204e841);
    copy(si, ax);
    at(0x4204e843);
    clear(bx);
    at(0x4204e845);
    immediate(2);
    at(0x4204e847);
    pop(dx);
    at(0x4204e848);
    set(cx, load(reg(si) + 0x50));
    at(0x4204e84b);
    set(di, reg(cx) + 2);
    do {
        at(0x4204e84e);
        part(ax, load(reg(cx), 2), 16);
        at(0x4204e851);
        combine(*this, cx, dx, true);
        at(0x4204e853);
        cmp16(word(ax), word(bx));
        at(0x4204e856);
    } while (!zero());
    at(0x4204e858);
    combine(*this, cx, di, false);
    at(0x4204e85a);
    clear(ax);
    at(0x4204e85c);
    sar1(cx);
    at(0x4204e85e);
    compare(reg(cx), 3);
    at(0x4204e861);
    part(ax, zero() ? 1u : 0u, 8);
    at(0x4204e864);
    write_from(si, 0x60, ax);
    at(0x4204e867);
    if (!zero()) {
        at(0x4204e869);
        push_data(si, 0x50);
        child(0x4204e86c, 0x4204ec29);
        at(0x4204e871);
        pop(cx);
        at(0x4204e872);
        copy(dx, ax);
    }
    at(0x4204e874);
    immediate(1);
    at(0x4204e876);
    immediate(0x4204e893);
    at(0x4204e87b);
    write_from(si, 0x5c, dx);
    indirect(0x4204e87e, 0x421b8d50);
    at(0x4204e884);
    set(ax, slot(8));
    at(0x4204e887);
    logical(load(reg(ax), 1) & 4u, 8);
    at(0x4204e88a);
    if (zero()) {
        at(0x4204e88c);
        write_from(ax, 0, bx);
    }
    at(0x4204e88e);
    pop(di);
    at(0x4204e88f);
    pop(si);
    at(0x4204e890);
    pop(bx);
    at(0x4204e891);
    pop(bp);
    at(0x4204e892);
    ret(call);
}

void NameEngine::legacy_country(const Call& call) const {
    prologue(0x4204e968);
    at(0x4204e96d);
    push(si);
    at(0x4204e96e);
    push(di);
    runtime(0x4204e96f, 0x4203dac4);
    at(0x4204e974);
    copy(dx, ax);
    at(0x4204e976);
    clear(di);
    at(0x4204e978);
    set(cx, load(reg(dx) + 0x54));
    at(0x4204e97b);
    set(si, reg(cx) + 2);
    do {
        at(0x4204e97e);
        part(ax, load(reg(cx), 2), 16);
        at(0x4204e981);
        add(cx, 2);
        at(0x4204e984);
        cmp16(word(ax), word(di));
        at(0x4204e987);
    } while (!zero());
    at(0x4204e989);
    combine(*this, cx, si, false);
    at(0x4204e98b);
    clear(ax);
    at(0x4204e98d);
    sar1(cx);
    at(0x4204e98f);
    compare(reg(cx), 3);
    at(0x4204e992);
    immediate(1);
    at(0x4204e994);
    part(ax, zero() ? 1u : 0u, 8);
    at(0x4204e997);
    immediate(0x4204e9b3);
    at(0x4204e99c);
    write_from(dx, 0x64, ax);
    indirect(0x4204e99f, 0x421b8d50);
    at(0x4204e9a5);
    set(ax, slot(8));
    at(0x4204e9a8);
    logical(load(reg(ax), 1) & 4u, 8);
    at(0x4204e9ab);
    if (zero()) {
        at(0x4204e9ad);
        write_from(ax, 0, di);
    }
    at(0x4204e9af);
    pop(di);
    at(0x4204e9b0);
    pop(si);
    at(0x4204e9b1);
    pop(bp);
    at(0x4204e9b2);
    ret(call);
}
} // namespace fc::text_detail
