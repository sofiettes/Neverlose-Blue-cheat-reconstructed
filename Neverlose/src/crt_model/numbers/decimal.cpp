#include "names.hpp"

namespace fc::text_detail {
namespace {
// The optional end pointer sits in the second reserved stack word.
// AND reads its old value before clearing it, including on a fault.
void clear_end_pointer(const Integer& m) {
    const U address = m.reg(cx) + 4;
    (void)m.load(address, 4, true);
    m.store(address, 0, 4, true);
    m.logical(0);
}
} // namespace

void NameEngine::decimal32(const Call& call) const {
    prologue(0x4202fffd);
    at(0x42030002);
    sub(sp, 0x2c);
    at(0x42030005);
    set(cx, reg(bp) - 0x2c);
    at(0x42030008);
    push(si);
    at(0x42030009);
    immediate(0);
    child(0x4203000b, 0x420103d0);
    at(0x42030010);
    set(ax, slot(8));
    at(0x42030013);
    immediate(1);
    at(0x42030015);
    immediate(10);
    at(0x42030017);
    push(cx);
    at(0x42030018);
    push(cx);
    at(0x42030019);
    copy(cx, sp);
    at(0x4203001b);
    clear_end_pointer(*this);
    at(0x4203001f);
    write_from(cx, 0, ax, 4, true);
    at(0x42030021);
    set(ax, reg(bp) - 0x2c);
    at(0x42030024);
    push(ax);
    child(0x42030025, 0x4202ca56);
    at(0x4203002a);
    add(sp, 20);
    at(0x4203002d);
    set(cx, reg(bp) - 0x2c);
    at(0x42030030);
    copy(si, ax);
    child(0x42030032, 0x42010430);
    at(0x42030037);
    copy(ax, si);
    at(0x42030039);
    pop(si);
    at(0x4203003a);
    leave();
    at(0x4203003b);
    ret(call);
}

void NameEngine::decimal64(const Call& call) const {
    prologue(0x4203003c);
    at(0x42030041);
    sub(sp, 0x2c);
    at(0x42030044);
    set(cx, reg(bp) - 0x2c);
    at(0x42030047);
    push(si);
    at(0x42030048);
    push(di);
    at(0x42030049);
    immediate(0);
    child(0x4203004b, 0x420103d0);
    at(0x42030050);
    set(ax, slot(8));
    at(0x42030053);
    immediate(1);
    at(0x42030055);
    immediate(10);
    at(0x42030057);
    push(cx);
    at(0x42030058);
    push(cx);
    at(0x42030059);
    copy(cx, sp);
    at(0x4203005b);
    clear_end_pointer(*this);
    at(0x4203005f);
    write_from(cx, 0, ax, 4, true);
    at(0x42030061);
    set(ax, reg(bp) - 0x2c);
    at(0x42030064);
    push(ax);
    child(0x42030065, 0x4202cc9d);
    at(0x4203006a);
    add(sp, 20);
    at(0x4203006d);
    set(cx, reg(bp) - 0x2c);
    // Keep both result words across publication of the error state.
    at(0x42030070);
    copy(si, ax);
    at(0x42030072);
    copy(di, dx);
    child(0x42030074, 0x42010430);
    at(0x42030079);
    copy(dx, di);
    at(0x4203007b);
    copy(ax, si);
    at(0x4203007d);
    pop(di);
    at(0x4203007e);
    pop(si);
    at(0x4203007f);
    leave();
    at(0x42030080);
    ret(call);
}
} // namespace fc::text_detail
