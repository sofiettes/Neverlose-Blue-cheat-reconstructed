#include "names.hpp"

namespace fc::text_detail {
// Keep the integer result across destruction of the locale context.
// Both wide wrappers use the same cursor initializer as the byte wrappers.
void NameEngine::parse_ws32(const Call& call) const {
    prologue(0x4202c8a0);
    at(0x4202c8a5);
    sub(sp, 0x2c);
    at(0x4202c8a8);
    set(cx, reg(bp) - 0x2c);
    at(0x4202c8ab);
    push(si);
    at(0x4202c8ac);
    immediate(0);
    child(0x4202c8ae, 0x420103d0);
    at(0x4202c8b3);
    immediate(1);
    at(0x4202c8b5);
    push_slot(0x10);
    at(0x4202c8b8);
    push(cx);
    at(0x4202c8b9);
    push(cx);
    at(0x4202c8ba);
    copy(ax, sp);
    at(0x4202c8bc);
    push_slot(0xc);
    at(0x4202c8bf);
    push_slot(8);
    at(0x4202c8c2);
    push(ax);
    child(0x4202c8c3, 0x42019a0f);
    at(0x4202c8c8);
    add(sp, 0xc);
    at(0x4202c8cb);
    set(ax, reg(bp) - 0x2c);
    at(0x4202c8ce);
    push(ax);
    child(0x4202c8cf, 0x4202cf65);
    at(0x4202c8d4);
    add(sp, 0x14);
    at(0x4202c8d7);
    set(cx, reg(bp) - 0x2c);
    at(0x4202c8da);
    copy(si, ax);
    child(0x4202c8dc, 0x42010430);
    at(0x4202c8e1);
    copy(ax, si);
    at(0x4202c8e3);
    pop(si);
    at(0x4202c8e4);
    leave();
    at(0x4202c8e5);
    ret(call);
}

void NameEngine::parse_wu64(const Call& call) const {
    prologue(0x4202c8e6);
    at(0x4202c8eb);
    sub(sp, 0x2c);
    at(0x4202c8ee);
    set(cx, reg(bp) - 0x2c);
    at(0x4202c8f1);
    push(si);
    at(0x4202c8f2);
    push(di);
    at(0x4202c8f3);
    immediate(0);
    child(0x4202c8f5, 0x420103d0);
    at(0x4202c8fa);
    immediate(0);
    at(0x4202c8fc);
    push_slot(0x10);
    at(0x4202c8ff);
    push(cx);
    at(0x4202c900);
    push(cx);
    at(0x4202c901);
    copy(ax, sp);
    at(0x4202c903);
    push_slot(0xc);
    at(0x4202c906);
    push_slot(8);
    at(0x4202c909);
    push(ax);
    child(0x4202c90a, 0x42019a0f);
    at(0x4202c90f);
    add(sp, 0xc);
    at(0x4202c912);
    set(ax, reg(bp) - 0x2c);
    at(0x4202c915);
    push(ax);
    child(0x4202c916, 0x4202d573);
    at(0x4202c91b);
    add(sp, 0x14);
    at(0x4202c91e);
    set(cx, reg(bp) - 0x2c);
    at(0x4202c921);
    copy(si, ax);
    at(0x4202c923);
    copy(di, dx);
    child(0x4202c925, 0x42010430);
    at(0x4202c92a);
    copy(dx, di);
    at(0x4202c92c);
    copy(ax, si);
    at(0x4202c92e);
    pop(di);
    at(0x4202c92f);
    pop(si);
    at(0x4202c930);
    leave();
    at(0x4202c931);
    ret(call);
}
} // namespace fc::text_detail
