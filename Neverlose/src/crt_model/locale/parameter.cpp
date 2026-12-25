#include "names.hpp"

namespace fc::text_detail {
void NameEngine::parameter_default(const Call& call) const {
    at(0x42028cdf);
    clear(ax);
    at(0x42028ce1);
    push(ax);
    at(0x42028ce2);
    push(ax);
    at(0x42028ce3);
    push(ax);
    at(0x42028ce4);
    push(ax);
    at(0x42028ce5);
    push(ax);
    child(0x42028ce6, 0x42028f2e);
    at(0x42028ceb);
    add(sp, 0x14);
    at(0x42028cee);
    ret(call);
}

void NameEngine::parameter_terminal(const Call&) const {
    at(0x42028cef);
    copy(di, di);
    at(0x42028cf1);
    push(si);
    at(0x42028cf2);
    clear(si);
    at(0x42028cf4);
    push(si);
    at(0x42028cf5);
    push(si);
    at(0x42028cf6);
    push(si);
    at(0x42028cf7);
    push(si);
    at(0x42028cf8);
    push(si);
    child(0x42028cf9, 0x42028f2e);
    at(0x42028cfe);
    add(sp, 0x14);

    // All five words come from the current ESI after the handler returns.
    at(0x42028d01);
    push(si);
    at(0x42028d02);
    push(si);
    at(0x42028d03);
    push(si);
    at(0x42028d04);
    push(si);
    at(0x42028d05);
    push(si);
    terminal(0x42028d06, 0x42028d0b);
}

void NameEngine::parameter_context(const Call& call) const {
    prologue(0x42028f2e);
    at(0x42028f33);
    sub(sp, 0x28);
    at(0x42028f36);
    set(cx, reg(bp) - 0x28);
    at(0x42028f39);
    immediate(0);
    child(0x42028f3b, 0x420103d0);
    at(0x42028f40);
    set(ax, reg(bp) - 0x28);
    at(0x42028f43);
    push(ax);
    at(0x42028f44);
    push_slot(0x18);
    at(0x42028f47);
    push_slot(0x14);
    at(0x42028f4a);
    push_slot(0x10);
    at(0x42028f4d);
    push_slot(0xc);
    at(0x42028f50);
    push_slot(8);
    child(0x42028f53, 0x42028e88);
    at(0x42028f58);
    add(sp, 0x18);
    at(0x42028f5b);
    set(cx, reg(bp) - 0x28);
    child(0x42028f5e, 0x42010430);
    at(0x42028f63);
    leave();
    at(0x42028f64);
    ret(call);
}
} // namespace fc::text_detail
