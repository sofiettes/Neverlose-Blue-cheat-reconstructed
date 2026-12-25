#include "names.hpp"

namespace fc::text_detail {
namespace {
void end_word(const NameEngine& m) {
    const auto value = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U ch = value.read_masked(0xffff), address = frame.read() - 4;
    m.cmp16(ch, m.load(address, 2, true));
}

void length_from_slot(const NameEngine& m) {
    const auto cursor = m.cpu.reg(cx), frame = m.cpu.reg(bp);
    const U end = cursor.read(), address = frame.read() - 8;
    const U start = m.load(address, 4, true);
    m.set(cx, end - start);
    m.arithmetic(end, start, end - start, false);
}

void length_from_register(const NameEngine& m) {
    const auto cursor = m.cpu.reg(si), start = m.cpu.reg(cx);
    const U a = cursor.read(), b = start.read();
    m.set(si, a - b);
    m.arithmetic(a, b, a - b, false);
}

U indexed_unit(const NameEngine& m, R base) {
    const auto start = m.cpu.reg(base), index = m.cpu.reg(si);
    return start.read() + index.read() * 2;
}
} // namespace

void NameEngine::wide_value_entry(const Call& call) const {
    prologue(0x42031ad9);
    at(0x42031ade);
    pop(bp);
    at(0x42031adf);
    return locked_wide_value(call);
}

void NameEngine::locked_wide_value(const Call& call) const {
    at(0x42031b8c);
    immediate(0xc);
    at(0x42031b8e);
    immediate(0x42237eb0);
    LocaleEngine::runtime(0x42031b93, 0x41e02a10);
    at(0x42031b98);
    clear_local(0u - 0x1c);
    at(0x42031b9c);
    immediate(0xb);
    LocaleEngine::runtime(0x42031b9e, 0x4202a185);
    at(0x42031ba3);
    pop(cx);
    at(0x42031ba4);
    clear_local(0u - 4);
    at(0x42031ba8);
    push_slot(0x14);
    at(0x42031bab);
    push_slot(0x10);
    at(0x42031bae);
    push_slot(0xc);
    at(0x42031bb1);
    push_slot(8);
    child(0x42031bb4, 0x42031d41);
    at(0x42031bb9);
    add(sp, 0x10);
    at(0x42031bbc);
    copy(si, ax);
    at(0x42031bbe);
    save(0u - 0x1c, si);
    at(0x42031bc1);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x42031bc8, 0x42031be2);
    at(0x42031bcd);
    copy(ax, si);
    at(0x42031bcf);
    set(cx, slot(0u - 0x10));
    at(0x42031bd2);
    cpu.define_exception_chain_head(reg(cx));
    at(0x42031bd9);
    pop(cx);
    at(0x42031bda);
    pop(di);
    at(0x42031bdb);
    pop(si);
    at(0x42031bdc);
    pop(bx);
    at(0x42031bdd);
    leave();
    at(0x42031bde);
    ret(call);
}

// The ordinary caller has already loaded the result. Exception delivery
// would enter one instruction earlier to recover it from the frame.
void NameEngine::wide_value_unlock(const Call& call) const {
    at(0x42031be2);
    immediate(0xb);
    LocaleEngine::runtime(0x42031be4, 0x4202a19c);
    at(0x42031be9);
    pop(cx);
    at(0x42031bea);
    ret(call);
}

void NameEngine::lookup_wide_value(const Call& call) const {
    prologue(0x42031cbd);
    at(0x42031cc2);
    push(cx);
    at(0x42031cc3);
    push(cx);
    at(0x42031cc4);
    push(si);
    at(0x42031cc5);
    push(di);
    child(0x42031cc6, 0x420287c0);
    at(0x42031ccb);
    copy(di, ax);
    at(0x42031ccd);
    test(di);
    at(0x42031ccf);
    if (zero())
        goto absent;
    at(0x42031cd1);
    compare(slot(8), 0);
    at(0x42031cd5);
    if (zero())
        goto absent;
    at(0x42031cd7);
    set(si, slot(8));
    at(0x42031cda);
    clear(dx);
    at(0x42031cdc);
    save(0u - 4, dx);
    at(0x42031cdf);
    set(cx, reg(si) + 2);
    do {
        at(0x42031ce2);
        part(ax, load(reg(si), 2), 16);
        at(0x42031ce5);
        add(si, 2);
        at(0x42031ce8);
        cmp16(word(ax), word(dx));
        at(0x42031ceb);
    } while (!zero());
    at(0x42031ced);
    length_from_register(*this);
    at(0x42031cef);
    sar1(si);
    at(0x42031cf1);
    goto next_slot;
measure:
    at(0x42031cf3);
    copy(cx, dx);
    at(0x42031cf5);
    set(ax, reg(cx) + 2);
    at(0x42031cf8);
    save(0u - 8, ax);
    do {
        at(0x42031cfb);
        part(ax, load(reg(cx), 2), 16);
        at(0x42031cfe);
        add(cx, 2);
        at(0x42031d01);
        end_word(*this);
        at(0x42031d05);
    } while (!zero());
    at(0x42031d07);
    length_from_slot(*this);
    at(0x42031d0a);
    sar1(cx);
    at(0x42031d0c);
    compare(reg(cx), reg(si));
    at(0x42031d0e);
    if (!above())
        goto advance;
    at(0x42031d10);
    cmp16(load(indexed_unit(*this, dx), 2), 0x3d);
    at(0x42031d15);
    if (!zero())
        goto advance;
    at(0x42031d17);
    push(si);
    at(0x42031d18);
    push_slot(8);
    at(0x42031d1b);
    push(dx);
    child(0x42031d1c, 0x42049d0f);
    at(0x42031d21);
    add(sp, 0xc);
    at(0x42031d24);
    test(ax);
    at(0x42031d26);
    if (zero())
        goto found;
advance:
    at(0x42031d28);
    add(di, 4);
next_slot:
    at(0x42031d2b);
    set(dx, load(reg(di)));
    at(0x42031d2d);
    test(dx);
    at(0x42031d2f);
    if (!zero())
        goto measure;
absent:
    at(0x42031d31);
    clear(ax);
restore:
    at(0x42031d33);
    pop(di);
    at(0x42031d34);
    pop(si);
    at(0x42031d35);
    leave();
    at(0x42031d36);
    ret(call);
    return;
found:
    at(0x42031d37);
    set(ax, load(reg(di)));
    at(0x42031d39);
    set(ax, indexed_unit(*this, ax));
    at(0x42031d3c);
    add(ax, 2);
    at(0x42031d3f);
    goto restore;
}

void NameEngine::copy_wide_value(const Call& call) const {
    prologue(0x42031d41);
    at(0x42031d46);
    push(cx);
    at(0x42031d47);
    push(cx);
    at(0x42031d48);
    push(si);
    at(0x42031d49);
    push(di);
    at(0x42031d4a);
    set(di, slot(8));
    at(0x42031d4d);
    test(di);
    at(0x42031d4f);
    if (!zero())
        goto initialize;
    runtime(0x42031d51, 0x42026fb4);
    at(0x42031d56);
    immediate(0x16);
    at(0x42031d58);
    pop(si);
    at(0x42031d59);
    write_from(ax, 0, si);
    child(0x42031d5b, 0x42028cdf);
    at(0x42031d60);
    copy(ax, si);
    at(0x42031d62);
    goto finish;
initialize:
    at(0x42031d64);
    set(si, slot(0x10));
    at(0x42031d67);
    clear(ax);
    at(0x42031d69);
    push(bx);
    at(0x42031d6a);
    set(bx, slot(0xc));
    at(0x42031d6d);
    save(0u - 4, ax);
    at(0x42031d70);
    write_from(di, 0, ax);
    at(0x42031d72);
    test(bx);
    at(0x42031d74);
    if (zero())
        goto no_destination;
    at(0x42031d76);
    test(si);
    at(0x42031d78);
    if (zero())
        goto invalid;
    at(0x42031d7a);
    write_from(bx, 0, ax, 2);
lookup:
    at(0x42031d7d);
    push_slot(0x14);
    child(0x42031d80, 0x42031cbd);
    at(0x42031d85);
    copy(dx, ax);
    at(0x42031d87);
    pop(cx);
    at(0x42031d88);
    test(dx);
    at(0x42031d8a);
    if (zero())
        goto success;
    at(0x42031d8c);
    copy(cx, dx);
    at(0x42031d8e);
    set(ax, reg(cx) + 2);
    at(0x42031d91);
    save(0u - 8, ax);
    do {
        at(0x42031d94);
        part(ax, load(reg(cx), 2), 16);
        at(0x42031d97);
        add(cx, 2);
        at(0x42031d9a);
        end_word(*this);
        at(0x42031d9e);
    } while (!zero());
    at(0x42031da0);
    length_from_slot(*this);
    at(0x42031da3);
    sar1(cx);
    at(0x42031da5);
    add(cx, 1, true);
    at(0x42031da6);
    write_from(di, 0, cx);
    at(0x42031da8);
    test(si);
    at(0x42031daa);
    if (zero())
        goto success;
    at(0x42031dac);
    compare(reg(cx), reg(si));
    at(0x42031dae);
    if (!above())
        goto copy_value;
    at(0x42031db0);
    immediate(0x22);
    at(0x42031db2);
    pop(ax);
    at(0x42031db3);
    goto restore_bx;
no_destination:
    at(0x42031db5);
    test(si);
    at(0x42031db7);
    if (zero())
        goto lookup;
invalid:
    runtime(0x42031db9, 0x42026fb4);
    at(0x42031dbe);
    immediate(0x16);
    at(0x42031dc0);
    pop(si);
    at(0x42031dc1);
    write_from(ax, 0, si);
    child(0x42031dc3, 0x42028cdf);
    at(0x42031dc8);
    copy(ax, si);
    at(0x42031dca);
    goto restore_bx;
copy_value:
    at(0x42031dcc);
    push(dx);
    at(0x42031dcd);
    push(si);
    at(0x42031dce);
    push(bx);
    child(0x42031dcf, 0x4203f854);
    at(0x42031dd4);
    add(sp, 0xc);
    at(0x42031dd7);
    test(ax);
    at(0x42031dd9);
    if (!zero())
        goto unexpected;
success:
    at(0x42031ddb);
    clear(ax);
restore_bx:
    at(0x42031ddd);
    pop(bx);
finish:
    at(0x42031dde);
    pop(di);
    at(0x42031ddf);
    pop(si);
    at(0x42031de0);
    leave();
    at(0x42031de1);
    ret(call);
    return;
unexpected:
    at(0x42031de2);
    clear(ax);
    at(0x42031de4);
    push(ax);
    at(0x42031de5);
    push(ax);
    at(0x42031de6);
    push(ax);
    at(0x42031de7);
    push(ax);
    at(0x42031de8);
    push(ax);
    terminal(0x42031de9, 0x42031dee);
}
} // namespace fc::text_detail
