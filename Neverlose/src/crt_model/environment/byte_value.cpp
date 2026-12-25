#include "names.hpp"

namespace fc::text_detail {
namespace {
void byte_difference(const Integer& m, R dst, R src) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U a = left.read(), b = right.read();
    m.set(dst, a - b);
    m.arithmetic(a, b, a - b, false);
}

void byte_sum(const Integer& m, R dst, R src) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U a = left.read(), b = right.read();
    m.set(dst, a + b);
    m.arithmetic(a, b, a + b, true);
}

void byte_row_length(const Integer& m) {
    const auto cursor = m.cpu.reg(dx), frame = m.cpu.reg(bp);
    const U a = cursor.read(), address = frame.read() - 4;
    const U b = m.load(address, 4, true);
    m.set(dx, a - b);
    m.arithmetic(a, b, a - b, false);
}

U byte_address(const Integer& m, R base, R offset) {
    const auto a = m.cpu.reg(base), b = m.cpu.reg(offset);
    return a.read() + b.read();
}
} // namespace

void NameEngine::byte_value_entry(const Call& call) const {
    prologue(0x42031ae4);
    at(0x42031ae9);
    pop(bp);
    at(0x42031aea);
    return locked_byte_value(call);
}

void NameEngine::byte_duplicate_entry(const Call& call) const {
    prologue(0x42031aef);
    at(0x42031af4);
    immediate(0);
    at(0x42031af6);
    immediate(0);
    at(0x42031af8);
    immediate(1);
    at(0x42031afa);
    push_slot(0x10);
    at(0x42031afd);
    push_slot(0xc);
    at(0x42031b00);
    push_slot(8);
    child(0x42031b03, 0x42031beb);
    at(0x42031b08);
    add(sp, 0x18);
    at(0x42031b0b);
    pop(bp);
    at(0x42031b0c);
    ret(call);
}

// Only the borrowed-pointer interface has a length guard before the lock.
void NameEngine::locked_byte_value(const Call& call) const {
    at(0x42031b0d);
    immediate(0xc);
    at(0x42031b0f);
    immediate(0x42237e90);
    LocaleEngine::runtime(0x42031b14, 0x41e02a10);
    at(0x42031b19);
    set(si, slot(8));
    at(0x42031b1c);
    test(si);
    at(0x42031b1e);
    if (!zero())
        goto check_size;
invalid:
    runtime(0x42031b20, 0x42026fb4);
    at(0x42031b25);
    store(reg(ax), 0x16);
    child(0x42031b2b, 0x42028cdf);
    at(0x42031b30);
    clear(ax);
    at(0x42031b32);
    goto restore;
check_size:
    at(0x42031b34);
    set(di, 0x7fff);
    at(0x42031b39);
    push(di);
    at(0x42031b3a);
    push(si);
    child(0x42031b3b, 0x42035162);
    at(0x42031b40);
    pop(cx);
    at(0x42031b41);
    pop(cx);
    at(0x42031b42);
    compare(reg(ax), reg(di));
    at(0x42031b44);
    if (!(flags.read(cf) & cf))
        goto invalid;
    at(0x42031b46);
    clear_local(0u - 0x1c);
    at(0x42031b4a);
    immediate(0xb);
    LocaleEngine::runtime(0x42031b4c, 0x4202a185);
    at(0x42031b51);
    pop(cx);
    at(0x42031b52);
    clear_local(0u - 4);
    at(0x42031b56);
    push(si);
    child(0x42031b57, 0x42031c50);
    at(0x42031b5c);
    pop(cx);
    at(0x42031b5d);
    copy(si, ax);
    at(0x42031b5f);
    save(0u - 0x1c, si);
    at(0x42031b62);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x42031b69, 0x42031b83);
    at(0x42031b6e);
    copy(ax, si);
restore:
    at(0x42031b70);
    set(cx, slot(0u - 0x10));
    at(0x42031b73);
    cpu.define_exception_chain_head(reg(cx));
    at(0x42031b7a);
    pop(cx);
    at(0x42031b7b);
    pop(di);
    at(0x42031b7c);
    pop(si);
    at(0x42031b7d);
    pop(bx);
    at(0x42031b7e);
    leave();
    at(0x42031b7f);
    ret(call);
}

void NameEngine::byte_value_unlock(const Call& call) const {
    at(0x42031b83);
    immediate(0xb);
    LocaleEngine::runtime(0x42031b85, 0x4202a19c);
    at(0x42031b8a);
    pop(cx);
    at(0x42031b8b);
    ret(call);
}

void NameEngine::locked_byte_duplicate(const Call& call) const {
    at(0x42031beb);
    immediate(0xc);
    at(0x42031bed);
    immediate(0x42237ed0);
    LocaleEngine::runtime(0x42031bf2, 0x41e02a10);
    at(0x42031bf7);
    clear_local(0u - 0x1c);
    at(0x42031bfb);
    immediate(0xb);
    LocaleEngine::runtime(0x42031bfd, 0x4202a185);
    at(0x42031c02);
    pop(cx);
    at(0x42031c03);
    clear_local(0u - 4);
    at(0x42031c07);
    push_slot(0x1c);
    at(0x42031c0a);
    push_slot(0x18);
    at(0x42031c0d);
    push_slot(0x14);
    at(0x42031c10);
    push_slot(0x10);
    at(0x42031c13);
    push_slot(0xc);
    at(0x42031c16);
    push_slot(8);
    child(0x42031c19, 0x42031def);
    at(0x42031c1e);
    add(sp, 0x18);
    at(0x42031c21);
    copy(si, ax);
    at(0x42031c23);
    save(0u - 0x1c, si);
    at(0x42031c26);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x42031c2d, 0x42031c47);
    at(0x42031c32);
    copy(ax, si);
    at(0x42031c34);
    set(cx, slot(0u - 0x10));
    at(0x42031c37);
    cpu.define_exception_chain_head(reg(cx));
    at(0x42031c3e);
    pop(cx);
    at(0x42031c3f);
    pop(di);
    at(0x42031c40);
    pop(si);
    at(0x42031c41);
    pop(bx);
    at(0x42031c42);
    leave();
    at(0x42031c43);
    ret(call);
}

void NameEngine::byte_duplicate_unlock(const Call& call) const {
    at(0x42031c47);
    immediate(0xb);
    LocaleEngine::runtime(0x42031c49, 0x4202a19c);
    at(0x42031c4e);
    pop(cx);
    at(0x42031c4f);
    ret(call);
}

void NameEngine::lookup_byte_value(const Call& call) const {
    prologue(0x42031c50);
    at(0x42031c55);
    push(cx);
    at(0x42031c56);
    push(si);
    at(0x42031c57);
    push(di);
    child(0x42031c58, 0x420287bb);
    at(0x42031c5d);
    copy(di, ax);
    at(0x42031c5f);
    test(di);
    at(0x42031c61);
    if (zero())
        goto absent;
    at(0x42031c63);
    compare(slot(8), 0);
    at(0x42031c67);
    if (zero())
        goto absent;
    at(0x42031c69);
    set(si, slot(8));
    at(0x42031c6c);
    set(cx, reg(si) + 1);
    do {
        at(0x42031c6f);
        part(ax, load(reg(si), 1), 8);
        at(0x42031c71);
        add(si, 1, true);
        at(0x42031c72);
        logical(low(ax), 8);
        at(0x42031c74);
    } while (!zero());
    at(0x42031c76);
    byte_difference(*this, si, cx);
    at(0x42031c78);
    goto read_row;
measure:
    at(0x42031c7a);
    copy(dx, cx);
    at(0x42031c7c);
    set(ax, reg(dx) + 1);
    at(0x42031c7f);
    save(0u - 4, ax);
    do {
        at(0x42031c82);
        part(ax, load(reg(dx), 1), 8);
        at(0x42031c84);
        add(dx, 1, true);
        at(0x42031c85);
        logical(low(ax), 8);
        at(0x42031c87);
    } while (!zero());
    at(0x42031c89);
    byte_row_length(*this);
    at(0x42031c8c);
    compare(reg(dx), reg(si));
    at(0x42031c8e);
    if (!above())
        goto advance;
    at(0x42031c90);
    {
        const U ch = load(byte_address(*this, cx, si), 1);
        arithmetic(ch, 0x3d, (ch - 0x3d) & 255, false, false, 0x80);
    }
    at(0x42031c94);
    if (!zero())
        goto advance;
    at(0x42031c96);
    push(si);
    at(0x42031c97);
    push_slot(8);
    at(0x42031c9a);
    push(cx);
    child(0x42031c9b, 0x42049e3c);
    at(0x42031ca0);
    add(sp, 0xc);
    at(0x42031ca3);
    test(ax);
    at(0x42031ca5);
    if (zero())
        goto found;
advance:
    at(0x42031ca7);
    add(di, 4);
read_row:
    at(0x42031caa);
    set(cx, load(reg(di)));
    at(0x42031cac);
    test(cx);
    at(0x42031cae);
    if (!zero())
        goto measure;
absent:
    at(0x42031cb0);
    clear(ax);
restore:
    at(0x42031cb2);
    pop(di);
    at(0x42031cb3);
    pop(si);
    at(0x42031cb4);
    leave();
    at(0x42031cb5);
    ret(call);
    return;
found:
    at(0x42031cb6);
    set(ax, load(reg(di)));
    at(0x42031cb8);
    add(ax, 1, true);
    at(0x42031cb9);
    byte_sum(*this, ax, si);
    at(0x42031cbb);
    goto restore;
}

void NameEngine::duplicate_byte_value(const Call& call) const {
    prologue(0x42031def);
    at(0x42031df4);
    push(cx);
    at(0x42031df5);
    push(si);
    at(0x42031df6);
    push(di);
    at(0x42031df7);
    set(di, slot(8));
    at(0x42031dfa);
    test(di);
    at(0x42031dfc);
    if (!zero())
        goto initialize;
invalid:
    runtime(0x42031dfe, 0x42026fb4);
    at(0x42031e03);
    immediate(0x16);
    at(0x42031e05);
    pop(si);
    at(0x42031e06);
    write_from(ax, 0, si);
    child(0x42031e08, 0x42028cdf);
    at(0x42031e0d);
    copy(ax, si);
    at(0x42031e0f);
    goto finish;
initialize:
    at(0x42031e11);
    and_data(reg(di), 0);
    at(0x42031e14);
    set(si, slot(0xc));
    at(0x42031e17);
    test(si);
    at(0x42031e19);
    if (zero())
        goto validate;
    at(0x42031e1b);
    and_data(reg(si), 0);
validate:
    at(0x42031e1e);
    compare(slot(0x10), 0);
    at(0x42031e22);
    if (zero())
        goto invalid;
    at(0x42031e24);
    push(bx);
    at(0x42031e25);
    push_slot(0x10);
    child(0x42031e28, 0x42031c50);
    at(0x42031e2d);
    copy(bx, ax);
    at(0x42031e2f);
    pop(cx);
    at(0x42031e30);
    test(bx);
    at(0x42031e32);
    if (zero())
        goto success;
    at(0x42031e34);
    copy(cx, bx);
    at(0x42031e36);
    set(dx, reg(cx) + 1);
    do {
        at(0x42031e39);
        part(ax, load(reg(cx), 1), 8);
        at(0x42031e3b);
        add(cx, 1, true);
        at(0x42031e3c);
        logical(low(ax), 8);
        at(0x42031e3e);
    } while (!zero());
    at(0x42031e40);
    byte_difference(*this, cx, dx);
    at(0x42031e42);
    immediate(1);
    at(0x42031e44);
    set(ax, reg(cx) + 1);
    at(0x42031e47);
    push(ax);
    at(0x42031e48);
    save(0u - 4, ax);
    runtime(0x42031e4b, 0x42030081);
    at(0x42031e50);
    write_from(di, 0, ax);
    at(0x42031e52);
    pop(cx);
    at(0x42031e53);
    pop(cx);
    at(0x42031e54);
    test(ax);
    at(0x42031e56);
    if (!zero())
        goto copy_value;
    runtime(0x42031e58, 0x42026fb4);
    at(0x42031e5d);
    immediate(0xc);
    at(0x42031e5f);
    pop(cx);
    at(0x42031e60);
    write_from(ax, 0, cx);
    at(0x42031e62);
    copy(ax, cx);
restore_bx:
    at(0x42031e64);
    pop(bx);
finish:
    at(0x42031e65);
    pop(di);
    at(0x42031e66);
    pop(si);
    at(0x42031e67);
    leave();
    at(0x42031e68);
    ret(call);
    return;
copy_value:
    at(0x42031e69);
    set(di, slot(0u - 4));
    at(0x42031e6c);
    push(bx);
    at(0x42031e6d);
    push(di);
    at(0x42031e6e);
    push(ax);
    child(0x42031e6f, 0x420339bc);
    at(0x42031e74);
    add(sp, 0xc);
    at(0x42031e77);
    test(ax);
    at(0x42031e79);
    if (!zero())
        goto unexpected;
    at(0x42031e7b);
    test(si);
    at(0x42031e7d);
    if (zero())
        goto success;
    at(0x42031e7f);
    write_from(si, 0, di);
success:
    at(0x42031e81);
    clear(ax);
    at(0x42031e83);
    goto restore_bx;
unexpected:
    at(0x42031e85);
    clear(ax);
    at(0x42031e87);
    push(ax);
    at(0x42031e88);
    push(ax);
    at(0x42031e89);
    push(ax);
    at(0x42031e8a);
    push(ax);
    at(0x42031e8b);
    push(ax);
    terminal(0x42031e8c, 0x42031e91);
}

void NameEngine::copy_byte_string(const Call& call) const {
    prologue(0x420339bc);
    at(0x420339c1);
    set(dx, slot(8));
    at(0x420339c4);
    push(si);
    at(0x420339c5);
    push(di);
    at(0x420339c6);
    test(dx);
    at(0x420339c8);
    if (zero())
        goto invalid;
    at(0x420339ca);
    set(cx, slot(0xc));
    at(0x420339cd);
    test(cx);
    at(0x420339cf);
    if (zero())
        goto invalid;
    at(0x420339d1);
    set(si, slot(0x10));
    at(0x420339d4);
    test(si);
    at(0x420339d6);
    if (!zero())
        goto begin;
    at(0x420339d8);
    store(reg(dx), 0, 1);
invalid:
    runtime(0x420339db, 0x42026fb4);
    at(0x420339e0);
    immediate(0x16);
report:
    at(0x420339e2);
    pop(si);
    at(0x420339e3);
    write_from(ax, 0, si);
    child(0x420339e5, 0x42028cdf);
finish:
    at(0x420339ea);
    pop(di);
    at(0x420339eb);
    copy(ax, si);
    at(0x420339ed);
    pop(si);
    at(0x420339ee);
    pop(bp);
    at(0x420339ef);
    ret(call);
    return;
begin:
    at(0x420339f0);
    copy(di, dx);
    at(0x420339f2);
    byte_difference(*this, si, dx);
    do {
        at(0x420339f4);
        part(ax, load(byte_address(*this, si, di), 1), 8);
        at(0x420339f7);
        write_from(di, 0, ax, 1);
        at(0x420339f9);
        add(di, 1, true);
        at(0x420339fa);
        logical(low(ax), 8);
        at(0x420339fc);
        if (zero())
            goto success;
        at(0x420339fe);
        sub(cx, 1);
        at(0x42033a01);
    } while (!zero());
    at(0x42033a03);
    test(cx);
    at(0x42033a05);
    if (!zero())
        goto success;
    at(0x42033a07);
    write_from(dx, 0, cx, 1);
    runtime(0x42033a09, 0x42026fb4);
    at(0x42033a0e);
    immediate(0x22);
    at(0x42033a10);
    goto report;
success:
    at(0x42033a12);
    clear(si);
    at(0x42033a14);
    goto finish;
}
} // namespace fc::text_detail
