#include "names.hpp"

namespace fc::text_detail {
namespace {
void compare_length(const NameEngine& m, bool memory_left) {
    const auto frame = m.cpu.reg(bp), index = m.cpu.reg(di);
    const U address = frame.read() + 12, position = index.read();
    const U count = m.load(address, 4, true);
    if (memory_left)
        m.compare(count, position);
    else
        m.compare(position, count);
}

void indexed_unit(const NameEngine& m, R base, R index) {
    const auto pointer = m.cpu.reg(base), offset = m.cpu.reg(index);
    const U address = pointer.read() + offset.read() * 2u;
    m.set(si, m.load(address, 2));
}
} // namespace

void NameEngine::part_letters(const Call& call) const {
    prologue(0x4203f23a);
    at(0x4203f23f);
    push(bx);
    at(0x4203f240);
    push(si);
    at(0x4203f241);
    push(di);
    at(0x4203f242);
    clear(di);
    at(0x4203f244);
    compare_length(*this, true);
    at(0x4203f247);
    if (!above())
        goto success;
    at(0x4203f249);
    set(bx, slot(8));
    do {
        at(0x4203f24c);
        indexed_unit(*this, bx, di);
        child(0x4203f250, 0x4200fd1d);
        at(0x4203f255);
        immediate(0x103);
        at(0x4203f25a);
        push(si);
        at(0x4203f25b);
        push(ax);
        child(0x4203f25c, 0x4200fd41);
        at(0x4203f261);
        add(sp, 12);
        at(0x4203f264);
        test(ax);
        at(0x4203f266);
        if (zero())
            goto invalid;
        at(0x4203f268);
        add(di, 1, true);
        at(0x4203f269);
        compare_length(*this, false);
        at(0x4203f26c);
    } while (flags.read(cf) & cf);
success:
    at(0x4203f26e);
    part(ax, 1, 8);
finish:
    at(0x4203f270);
    pop(di);
    at(0x4203f271);
    pop(si);
    at(0x4203f272);
    pop(bx);
    at(0x4203f273);
    pop(bp);
    at(0x4203f274);
    ret(call);
    return;
invalid:
    at(0x4203f275);
    part(ax, 0, 8);
    logical(0, 8);
    at(0x4203f277);
    goto finish;
}

// The two- or three-letter language is copied to both its own buffer
// and the beginning of the combined name.
void NameEngine::part_language(const Call& call) const {
    prologue(0x4203f279);
    at(0x4203f27e);
    push(bx);
    at(0x4203f27f);
    push(si);
    at(0x4203f280);
    set(si, slot(12));
    at(0x4203f283);
    clear(bx);
    at(0x4203f285);
    compare_data_register(si, 8, bx);
    at(0x4203f288);
    if (!zero())
        goto invalid;
    at(0x4203f28a);
    set(cx, load(reg(si) + 4));
    at(0x4203f28d);
    set(ax, reg(cx) - 2);
    at(0x4203f290);
    compare(reg(ax), 1);
    at(0x4203f293);
    if (above())
        goto invalid;
    at(0x4203f295);
    push(cx);
    at(0x4203f296);
    push_data(si, 0);
    child(0x4203f298, 0x4203f23a);
    at(0x4203f29d);
    pop(cx);
    at(0x4203f29e);
    pop(cx);
    at(0x4203f29f);
    logical(low(ax), 8);
    at(0x4203f2a1);
    if (zero())
        goto invalid;
    at(0x4203f2a3);
    push(di);
    at(0x4203f2a4);
    push_data(si, 4);
    at(0x4203f2a7);
    set(di, slot(8));
    at(0x4203f2aa);
    push_data(si, 0);
    at(0x4203f2ac);
    immediate(64);
    at(0x4203f2ae);
    push(di);
    child(0x4203f2af, 0x4204d88d);
    at(0x4203f2b4);
    add(sp, 16);
    at(0x4203f2b7);
    test(ax);
    at(0x4203f2b9);
    if (!zero())
        goto failure;
    at(0x4203f2bb);
    push_data(si, 4);
    at(0x4203f2be);
    set(cx, reg(di) + 0x120);
    at(0x4203f2c4);
    push_data(si, 0);
    at(0x4203f2c6);
    immediate(0x55);
    at(0x4203f2c8);
    push(cx);
    child(0x4203f2c9, 0x4204d88d);
    at(0x4203f2ce);
    add(sp, 16);
    at(0x4203f2d1);
    pop(di);
    at(0x4203f2d2);
    test(ax);
    at(0x4203f2d4);
    if (!zero())
        goto failure;
    at(0x4203f2d6);
    part(ax, 1, 8);
    at(0x4203f2d8);
    goto finish;
invalid:
    at(0x4203f2da);
    part(ax, 0, 8);
    logical(0, 8);
finish:
    at(0x4203f2dc);
    pop(si);
    at(0x4203f2dd);
    pop(bx);
    at(0x4203f2de);
    pop(bp);
    at(0x4203f2df);
    ret(call);
    return;
failure:
    at(0x4203f2e0);
    push(bx);
    at(0x4203f2e1);
    push(bx);
    at(0x4203f2e2);
    push(bx);
    at(0x4203f2e3);
    push(bx);
    at(0x4203f2e4);
    push(bx);
    terminal(0x4203f2e5, 0x4203f2ea);
}

// This four-letter component is the optional script in a locale tag.
void NameEngine::part_region(const Call& call) const {
    prologue(0x4203f2eb);
    at(0x4203f2f0);
    push(bx);
    at(0x4203f2f1);
    push(si);
    at(0x4203f2f2);
    set(si, slot(12));
    at(0x4203f2f5);
    clear(bx);
    at(0x4203f2f7);
    compare_data_register(si, 8, bx);
    at(0x4203f2fa);
    if (!zero())
        goto invalid;
    at(0x4203f2fc);
    compare(load(reg(si) + 4), 4);
    at(0x4203f300);
    if (!zero())
        goto invalid;
    at(0x4203f302);
    immediate(4);
    at(0x4203f304);
    push_data(si, 0);
    child(0x4203f306, 0x4203f23a);
    at(0x4203f30b);
    pop(cx);
    at(0x4203f30c);
    pop(cx);
    at(0x4203f30d);
    logical(low(ax), 8);
    at(0x4203f30f);
    if (zero())
        goto invalid;
    at(0x4203f311);
    push(di);
    at(0x4203f312);
    set(di, slot(8));
    at(0x4203f315);
    immediate(1);
    at(0x4203f317);
    immediate(0x421aa0ec);
    at(0x4203f31c);
    add(di, 0x120);
    at(0x4203f322);
    immediate(0x55);
    at(0x4203f324);
    push(di);
    child(0x4203f325, 0x4204d79a);
    at(0x4203f32a);
    add(sp, 16);
    at(0x4203f32d);
    test(ax);
    at(0x4203f32f);
    if (!zero())
        goto failure;
    at(0x4203f331);
    push_data(si, 4);
    at(0x4203f334);
    push_data(si, 0);
    at(0x4203f336);
    immediate(0x55);
    at(0x4203f338);
    push(di);
    child(0x4203f339, 0x4204d79a);
    at(0x4203f33e);
    add(sp, 16);
    at(0x4203f341);
    pop(di);
    at(0x4203f342);
    test(ax);
    at(0x4203f344);
    if (!zero())
        goto failure;
    at(0x4203f346);
    part(ax, 1, 8);
    at(0x4203f348);
    goto finish;
invalid:
    at(0x4203f34a);
    part(ax, 0, 8);
    logical(0, 8);
finish:
    at(0x4203f34c);
    pop(si);
    at(0x4203f34d);
    pop(bx);
    at(0x4203f34e);
    pop(bp);
    at(0x4203f34f);
    ret(call);
    return;
failure:
    at(0x4203f350);
    push(bx);
    at(0x4203f351);
    push(bx);
    at(0x4203f352);
    push(bx);
    at(0x4203f353);
    push(bx);
    at(0x4203f354);
    push(bx);
    terminal(0x4203f355, 0x4203f35a);
}

// Accept two letters or three digits. After the letter check fails,
// the original reads the length again before testing for digits.
void NameEngine::part_mixed(const Call& call) const {
    prologue(0x4203f35b);
    at(0x4203f360);
    push(cx);
    at(0x4203f361);
    push(bx);
    at(0x4203f362);
    push(si);
    at(0x4203f363);
    push(di);
    at(0x4203f364);
    set(di, slot(12));
    at(0x4203f367);
    clear(bx);
    at(0x4203f369);
    compare_data_register(di, 8, bx);
    at(0x4203f36c);
    if (!zero())
        goto invalid;
    at(0x4203f372);
    compare(load(reg(di) + 4), 2);
    at(0x4203f376);
    if (!zero())
        goto digits;
    at(0x4203f378);
    immediate(2);
    at(0x4203f37a);
    push_data(di, 0);
    child(0x4203f37c, 0x4203f23a);
    at(0x4203f381);
    pop(cx);
    at(0x4203f382);
    pop(cx);
    at(0x4203f383);
    logical(low(ax), 8);
    at(0x4203f385);
    if (!zero())
        goto accept;
digits:
    at(0x4203f387);
    compare(load(reg(di) + 4), 3);
    at(0x4203f38b);
    if (!zero())
        goto invalid;
    at(0x4203f38d);
    set(ax, load(reg(di)));
    at(0x4203f38f);
    save(0u - 4, ax);
    do {
        at(0x4203f392);
        indexed_unit(*this, ax, bx);
        child(0x4203f396, 0x4200fd1d);
        at(0x4203f39b);
        immediate(4);
        at(0x4203f39d);
        push(si);
        at(0x4203f39e);
        push(ax);
        child(0x4203f39f, 0x4200fd41);
        at(0x4203f3a4);
        add(sp, 12);
        at(0x4203f3a7);
        test(ax);
        at(0x4203f3a9);
        if (zero())
            goto invalid;
        at(0x4203f3ab);
        set(ax, slot(0u - 4));
        at(0x4203f3ae);
        add(bx, 1, true);
        at(0x4203f3af);
        compare(reg(bx), 3);
        at(0x4203f3b2);
    } while (flags.read(cf) & cf);
    at(0x4203f3b4);
    clear(bx);
accept:
    at(0x4203f3b6);
    push_data(di, 4);
    at(0x4203f3b9);
    set(si, slot(8));
    at(0x4203f3bc);
    push_data(di, 0);
    at(0x4203f3be);
    immediate(64);
    at(0x4203f3c0);
    set(ax, reg(si) + 0x80);
    at(0x4203f3c6);
    push(ax);
    child(0x4203f3c7, 0x4204d88d);
    at(0x4203f3cc);
    add(sp, 16);
    at(0x4203f3cf);
    test(ax);
    at(0x4203f3d1);
    if (!zero())
        goto failure;
    at(0x4203f3d3);
    immediate(1);
    at(0x4203f3d5);
    immediate(0x421aa0ec);
    at(0x4203f3da);
    add(si, 0x120);
    at(0x4203f3e0);
    immediate(0x55);
    at(0x4203f3e2);
    push(si);
    child(0x4203f3e3, 0x4204d79a);
    at(0x4203f3e8);
    add(sp, 16);
    at(0x4203f3eb);
    test(ax);
    at(0x4203f3ed);
    if (!zero())
        goto failure;
    at(0x4203f3ef);
    push_data(di, 4);
    at(0x4203f3f2);
    push_data(di, 0);
    at(0x4203f3f4);
    immediate(0x55);
    at(0x4203f3f6);
    push(si);
    child(0x4203f3f7, 0x4204d79a);
    at(0x4203f3fc);
    add(sp, 16);
    at(0x4203f3ff);
    test(ax);
    at(0x4203f401);
    if (!zero())
        goto failure;
    at(0x4203f403);
    part(ax, 1, 8);
    at(0x4203f405);
    goto finish;
invalid:
    at(0x4203f407);
    part(ax, 0, 8);
    logical(0, 8);
finish:
    at(0x4203f409);
    pop(di);
    at(0x4203f40a);
    pop(si);
    at(0x4203f40b);
    pop(bx);
    at(0x4203f40c);
    leave();
    at(0x4203f40d);
    ret(call);
    return;
failure:
    at(0x4203f40e);
    push(bx);
    at(0x4203f40f);
    push(bx);
    at(0x4203f410);
    push(bx);
    at(0x4203f411);
    push(bx);
    at(0x4203f412);
    push(bx);
    terminal(0x4203f413, 0x4203f418);
}

void NameEngine::part_suffix(const Call& call) const {
    prologue(0x4203f419);
    at(0x4203f41e);
    set(ax, slot(12));
    at(0x4203f421);
    compare(load(reg(ax) + 8), 2);
    at(0x4203f425);
    if (zero())
        goto accept;
    at(0x4203f427);
    part(ax, 0, 8);
    logical(0, 8);
    at(0x4203f429);
    pop(bp);
    at(0x4203f42a);
    ret(call);
    return;
accept:
    at(0x4203f42b);
    push_data(ax, 4);
    at(0x4203f42e);
    push_data(ax, 0);
    at(0x4203f430);
    set(ax, slot(8));
    at(0x4203f433);
    add(ax, 0x100);
    at(0x4203f438);
    immediate(16);
    at(0x4203f43a);
    push(ax);
    child(0x4203f43b, 0x4204d88d);
    at(0x4203f440);
    add(sp, 16);
    at(0x4203f443);
    test(ax);
    at(0x4203f445);
    if (!zero())
        goto failure;
    at(0x4203f447);
    part(ax, 1, 8);
    at(0x4203f449);
    pop(bp);
    at(0x4203f44a);
    ret(call);
    return;
failure:
    at(0x4203f44b);
    clear(ax);
    at(0x4203f44d);
    push(ax);
    at(0x4203f44e);
    push(ax);
    at(0x4203f44f);
    push(ax);
    at(0x4203f450);
    push(ax);
    at(0x4203f451);
    push(ax);
    terminal(0x4203f452, 0x4203f457);
}
} // namespace fc::text_detail
