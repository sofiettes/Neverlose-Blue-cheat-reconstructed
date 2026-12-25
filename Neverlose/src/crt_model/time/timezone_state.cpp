#include "names.hpp"

namespace fc::text_detail {
// The scalar accessors return addresses. The two zone tables instead
// return the current pointer stored in the corresponding global slot.
void NameEngine::daylight_addr(const Call& call) const {
    at(0x4204020f);
    set(ax, 0x425287fc);
    at(0x42040214);
    ret(call);
}

void NameEngine::bias_addr(const Call& call) const {
    at(0x42040215);
    set(ax, 0x42528800);
    at(0x4204021a);
    ret(call);
}

void NameEngine::offset_addr(const Call& call) const {
    at(0x4204021b);
    set(ax, 0x425287f8);
    at(0x42040220);
    ret(call);
}

void NameEngine::zone_bytes(const Call& call) const {
    at(0x42040221);
    set(ax, load(0x42528804));
    at(0x42040226);
    ret(call);
}

void NameEngine::get_daylight(const Call& call) const {
    prologue(0x42040227);
    at(0x4204022c);
    set(cx, slot(8));
    at(0x4204022f);
    test(cx);
    at(0x42040231);
    if (!zero()) {
        at(0x42040248);
        set(ax, load(0x425287fc));
        at(0x4204024d);
        write_from(cx, 0, ax);
        at(0x4204024f);
        clear(ax);
        at(0x42040251);
        pop(bp);
        at(0x42040252);
        ret(call);
        return;
    }
    runtime(0x42040233, 0x42026fb4);
    at(0x42040238);
    store(reg(ax), 0x16);
    child(0x4204023e, 0x42028cdf);
    at(0x42040243);
    immediate(0x16);
    at(0x42040245);
    pop(ax);
    at(0x42040246);
    pop(bp);
    at(0x42040247);
    ret(call);
}

void NameEngine::get_bias(const Call& call) const {
    prologue(0x42040253);
    at(0x42040258);
    set(cx, slot(8));
    at(0x4204025b);
    test(cx);
    at(0x4204025d);
    if (!zero()) {
        at(0x42040274);
        set(ax, load(0x42528800));
        at(0x42040279);
        write_from(cx, 0, ax);
        at(0x4204027b);
        clear(ax);
        at(0x4204027d);
        pop(bp);
        at(0x4204027e);
        ret(call);
        return;
    }
    runtime(0x4204025f, 0x42026fb4);
    at(0x42040264);
    store(reg(ax), 0x16);
    child(0x4204026a, 0x42028cdf);
    at(0x4204026f);
    immediate(0x16);
    at(0x42040271);
    pop(ax);
    at(0x42040272);
    pop(bp);
    at(0x42040273);
    ret(call);
}

void NameEngine::get_offset(const Call& call) const {
    prologue(0x4204027f);
    at(0x42040284);
    set(cx, slot(8));
    at(0x42040287);
    test(cx);
    at(0x42040289);
    if (!zero()) {
        at(0x420402a0);
        set(ax, load(0x425287f8));
        at(0x420402a5);
        write_from(cx, 0, ax);
        at(0x420402a7);
        clear(ax);
        at(0x420402a9);
        pop(bp);
        at(0x420402aa);
        ret(call);
        return;
    }
    runtime(0x4204028b, 0x42026fb4);
    at(0x42040290);
    store(reg(ax), 0x16);
    child(0x42040296, 0x42028cdf);
    at(0x4204029b);
    immediate(0x16);
    at(0x4204029d);
    pop(ax);
    at(0x4204029e);
    pop(bp);
    at(0x4204029f);
    ret(call);
}

void NameEngine::zone_units(const Call& call) const {
    at(0x420402ab);
    set(ax, load(0x42528808));
    at(0x420402b0);
    ret(call);
}
} // namespace fc::text_detail
