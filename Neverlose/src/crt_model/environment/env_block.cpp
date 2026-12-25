#include "names.hpp"

namespace fc::text_detail {
namespace {
void block_subtract(const Integer& m, R dst, R src) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U a = left.read(), b = right.read();
    m.set(dst, a - b);
    m.arithmetic(a, b, a - b, false);
}

void block_mask(const Integer& m) {
    const U bytes = m.reg(bx) & 0xfffffffeu;
    m.set(bx, bytes);
    m.logical(bytes);
}

void block_compare(const NameEngine& m) {
    const auto left = m.cpu.reg(ax), right = m.cpu.reg(di);
    const U a = left.read_masked(0xffff), b = right.read_masked(0xffff);
    m.cmp16(a, b);
}

void block_advance(const Integer& m) {
    const auto cursor = m.cpu.reg(dx), length = m.cpu.reg(cx);
    const U address = cursor.read(), units = length.read();
    m.set(dx, address + units * 2);
}
} // namespace

void NameEngine::acquire_byte_block(const Call& call) const {
    prologue(0x42045781);
    at(0x42045786);
    push(cx);
    at(0x42045787);
    push(cx);
    at(0x42045788);
    push(si);
    indirect(0x42045789, 0x421b8dbc);
    at(0x4204578f);
    copy(si, ax);
    at(0x42045791);
    test(si);
    at(0x42045793);
    if (zero())
        goto finish;
    at(0x42045799);
    push(bx);
    at(0x4204579a);
    push(si);
    child(0x4204579b, 0x4204586f);
    at(0x420457a0);
    clear(bx);
    at(0x420457a2);
    block_subtract(*this, ax, si);
    // Convert the entire block, including the separators and the final
    // zero. The sizing call also discards the argument to end_of_block.
    at(0x420457a4);
    push(bx);
    at(0x420457a5);
    push(bx);
    at(0x420457a6);
    push(bx);
    at(0x420457a7);
    push(bx);
    at(0x420457a8);
    sar1(ax);
    at(0x420457aa);
    push(ax);
    at(0x420457ab);
    push(si);
    at(0x420457ac);
    push(bx);
    at(0x420457ad);
    push(bx);
    at(0x420457ae);
    save(0u - 8, ax);
    child(0x420457b1, 0x4203d982);
    at(0x420457b6);
    add(sp, 0x24);
    at(0x420457b9);
    save(0u - 4, ax);
    at(0x420457bc);
    test(ax);
    at(0x420457be);
    if (!zero())
        goto allocate;
    at(0x420457c0);
    push(si);
    indirect(0x420457c1, 0x421b8d7c);
    at(0x420457c7);
    clear(ax);
    at(0x420457c9);
    goto restore_bx;
allocate:
    at(0x420457cb);
    push(di);
    at(0x420457cc);
    push(ax);
    runtime(0x420457cd, 0x4203d872);
    at(0x420457d2);
    copy(di, ax);
    at(0x420457d4);
    pop(cx);
    // This zero serves as either the last converter argument or the
    // null pointer passed to cleanup after a failed allocation.
    at(0x420457d5);
    push(bx);
    at(0x420457d6);
    test(di);
    at(0x420457d8);
    if (!zero())
        goto convert;
    runtime(0x420457da, 0x4203d838);
    at(0x420457df);
    pop(cx);
    at(0x420457e0);
    push(si);
    indirect(0x420457e1, 0x421b8d7c);
    at(0x420457e7);
    clear(ax);
    at(0x420457e9);
    goto restore_di;
convert:
    at(0x420457eb);
    push(bx);
    at(0x420457ec);
    push_slot(0u - 4);
    at(0x420457ef);
    push(di);
    at(0x420457f0);
    push_slot(0u - 8);
    at(0x420457f3);
    push(si);
    at(0x420457f4);
    push(bx);
    at(0x420457f5);
    push(bx);
    child(0x420457f6, 0x4203d982);
    at(0x420457fb);
    add(sp, 0x20);
    at(0x420457fe);
    test(ax);
    at(0x42045800);
    if (!zero())
        goto keep;
    at(0x42045802);
    push(di);
    runtime(0x42045803, 0x4203d838);
    at(0x42045808);
    goto release;
keep:
    at(0x4204580a);
    push(bx);
    runtime(0x4204580b, 0x4203d838);
    at(0x42045810);
    copy(bx, di);
release:
    at(0x42045812);
    pop(cx);
    at(0x42045813);
    push(si);
    indirect(0x42045814, 0x421b8d7c);
    at(0x4204581a);
    copy(ax, bx);
restore_di:
    at(0x4204581c);
    pop(di);
restore_bx:
    at(0x4204581d);
    pop(bx);
finish:
    at(0x4204581e);
    pop(si);
    at(0x4204581f);
    leave();
    at(0x42045820);
    ret(call);
}

void NameEngine::acquire_wide_block(const Call& call) const {
    at(0x42045821);
    copy(di, di);
    at(0x42045823);
    push(si);
    indirect(0x42045824, 0x421b8dbc);
    at(0x4204582a);
    copy(si, ax);
    at(0x4204582c);
    test(si);
    at(0x4204582e);
    if (!zero())
        goto measure;
    at(0x42045830);
    pop(si);
    at(0x42045831);
    ret(call);
    return;
measure:
    at(0x42045832);
    push(bx);
    at(0x42045833);
    push(di);
    at(0x42045834);
    push(si);
    child(0x42045835, 0x4204586f);
    at(0x4204583a);
    copy(bx, ax);
    at(0x4204583c);
    block_subtract(*this, bx, si);
    at(0x4204583e);
    block_mask(*this);
    at(0x42045841);
    push(bx);
    runtime(0x42045842, 0x4203d872);
    at(0x42045847);
    copy(di, ax);
    at(0x42045849);
    pop(cx);
    at(0x4204584a);
    pop(cx);
    at(0x4204584b);
    test(di);
    at(0x4204584d);
    if (zero())
        goto release;
    at(0x4204584f);
    push(bx);
    at(0x42045850);
    push(si);
    at(0x42045851);
    push(di);
    child(0x42045852, 0x4200c9a0);
    at(0x42045857);
    add(sp, 0xc);
release:
    at(0x4204585a);
    immediate(0);
    runtime(0x4204585c, 0x4203d838);
    at(0x42045861);
    pop(cx);
    at(0x42045862);
    push(si);
    indirect(0x42045863, 0x421b8d7c);
    at(0x42045869);
    copy(ax, di);
    at(0x4204586b);
    pop(di);
    at(0x4204586c);
    pop(bx);
    at(0x4204586d);
    pop(si);
    at(0x4204586e);
    ret(call);
}

void NameEngine::end_of_block(const Call& call) const {
    prologue(0x4204586f);
    at(0x42045874);
    set(dx, slot(8));
    at(0x42045877);
    push(di);
    at(0x42045878);
    clear(di);
    at(0x4204587a);
    compare_unit(dx, 0, di, true);
    at(0x4204587d);
    if (zero())
        goto finish;
    at(0x4204587f);
    push(si);
row:
    at(0x42045880);
    copy(cx, dx);
    at(0x42045882);
    set(si, reg(cx) + 2);
unit:
    at(0x42045885);
    part(ax, load(reg(cx), 2), 16);
    at(0x42045888);
    add(cx, 2);
    at(0x4204588b);
    block_compare(*this);
    at(0x4204588e);
    if (!zero())
        goto unit;
    at(0x42045890);
    block_subtract(*this, cx, si);
    at(0x42045892);
    sar1(cx);
    at(0x42045894);
    block_advance(*this);
    at(0x42045897);
    add(dx, 2);
    at(0x4204589a);
    compare_unit(dx, 0, di, true);
    at(0x4204589d);
    if (!zero())
        goto row;
    at(0x4204589f);
    pop(si);
finish:
    // The returned address follows the first empty row, including when
    // the very first UTF-16 unit is zero.
    at(0x420458a0);
    set(ax, reg(dx) + 2);
    at(0x420458a3);
    pop(di);
    at(0x420458a4);
    pop(bp);
    at(0x420458a5);
    ret(call);
}
} // namespace fc::text_detail
