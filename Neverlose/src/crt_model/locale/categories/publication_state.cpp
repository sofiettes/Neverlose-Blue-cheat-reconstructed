#include "names.hpp"

namespace fc::text_detail {
namespace {
void copy_dwords(const Integer& m) {
    // REP MOVSD with DF clear under the ordinary CRT convention. Read and
    // write one word at a time so overlap is visible to the next iteration.
    // A failed access leaves the registers at the first uncompleted word.
    for (;;) {
        const auto count = m.cpu.reg(cx), source = m.cpu.reg(si), destination = m.cpu.reg(di);
        const U remaining = count.read();
        if (!remaining)
            return;
        const U from = source.read(), to = destination.read();
        const U value = m.load(from);
        m.store(to, value);
        m.set(si, from + 4);
        m.set(di, to + 4);
        m.set(cx, remaining - 1);
    }
}

void compare_states(const Integer& m) {
    const auto destination = m.cpu.reg(ax), source = m.cpu.reg(si);
    const U a = destination.read(), b = source.read();
    m.compare(a, b);
}

void merge_result(const Integer& m) {
    const auto left = m.cpu.reg(ax), right = m.cpu.reg(cx);
    const U a = left.read(), b = right.read(), value = a | b;
    m.set(ax, value);
    m.logical(value);
}

void exchange_marker(const Integer& m) {
    // Single-threaded virtual XCHG. Commit ECX after the checked write
    // succeeds, without changing any arithmetic flags.
    const auto pointer = m.cpu.reg(ax), input = m.cpu.reg(cx);
    const U address = pointer.read(), value = input.read(), old = m.load(address);
    m.store(address, value);
    m.set(cx, old);
}
} // namespace

void NameEngine::reset_public(const Call& call) const {
    prologue(0x4203f07c);
    at(0x4203f081);
    sub(sp, 12);
    at(0x4203f084);
    immediate(4);
    at(0x4203f086);
    pop(ax);
    at(0x4203f087);
    save(0u - 8, ax);
    at(0x4203f08a);
    set(cx, reg(bp) - 1);
    at(0x4203f08d);
    save(0u - 12, ax);
    at(0x4203f090);
    set(ax, reg(bp) - 8);
    at(0x4203f093);
    push(ax);
    at(0x4203f094);
    set(ax, reg(bp) - 1);
    at(0x4203f097);
    push(ax);
    at(0x4203f098);
    set(ax, reg(bp) - 12);
    at(0x4203f09b);
    push(ax);
    child(0x4203f09c, 0x4203f754);
    at(0x4203f0a1);
    leave();
    at(0x4203f0a2);
    ret(call);
}

void NameEngine::copy_state(const Call& call) const {
    prologue(0x4203f0a3);
    at(0x4203f0a8);
    push(si);
    at(0x4203f0a9);
    set(si, slot(12));
    at(0x4203f0ac);
    test(si);
    at(0x4203f0ae);
    if (zero())
        goto finish;
    at(0x4203f0b0);
    set(ax, slot(8));
    at(0x4203f0b3);
    test(ax);
    at(0x4203f0b5);
    if (zero())
        goto finish;
    at(0x4203f0b7);
    compare_states(*this);
    at(0x4203f0b9);
    if (zero())
        goto finish;
    at(0x4203f0bb);
    push(di);
    at(0x4203f0bc);
    immediate(0x2e);
    at(0x4203f0be);
    pop(cx);
    at(0x4203f0bf);
    copy(di, ax);
    at(0x4203f0c1);
    copy_dwords(*this);
    at(0x4203f0c3);
    and_data(reg(ax) + 12, 0);
    at(0x4203f0c7);
    push(ax);
    runtime(0x4203f0c8, 0x4204c91b);
    at(0x4203f0cd);
    pop(cx);
    at(0x4203f0ce);
    pop(di);
finish:
    at(0x4203f0cf);
    pop(si);
    at(0x4203f0d0);
    pop(bp);
    at(0x4203f0d1);
    ret(call);
}

void NameEngine::prepare_state(const Call& call) const {
    prologue(0x4203f0d2);
    at(0x4203f0d7);
    sub(sp, 0x20);
    at(0x4203f0da);
    push(si);
    at(0x4203f0db);
    push(di);
    at(0x4203f0dc);
    immediate(0xb8);
    at(0x4203f0e1);
    immediate(1);
    at(0x4203f0e3);
    copy(di, cx);
    LocaleEngine::runtime(0x4203f0e5, 0x42040c56);
    at(0x4203f0ea);
    set(dx, load(reg(di)));
    at(0x4203f0ec);
    copy(si, ax);
    at(0x4203f0ee);
    immediate(0);
    at(0x4203f0f0);
    write_from(dx, 0, si);
    runtime(0x4203f0f2, 0x4203d838);
    at(0x4203f0f7);
    add(sp, 12);
    at(0x4203f0fa);
    test(si);
    at(0x4203f0fc);
    if (zero())
        goto finish;

    // Snapshot the five live pointers only after the release call.
    at(0x4203f0fe);
    set(ax, load(reg(di)));
    at(0x4203f100);
    set(cx, reg(bp) - 1);
    at(0x4203f103);
    save(0u - 0x20, ax);
    at(0x4203f106);
    set(ax, load(reg(di) + 4));
    at(0x4203f109);
    save(0u - 0x1c, ax);
    at(0x4203f10c);
    set(ax, load(reg(di) + 8));
    at(0x4203f10f);
    save(0u - 0x18, ax);
    at(0x4203f112);
    set(ax, load(reg(di) + 12));
    at(0x4203f115);
    save(0u - 0x14, ax);
    at(0x4203f118);
    set(ax, load(reg(di) + 16));
    at(0x4203f11b);
    immediate(4);
    at(0x4203f11d);
    save(0u - 0x10, ax);
    at(0x4203f120);
    pop(ax);
    at(0x4203f121);
    save(0u - 8, ax);
    at(0x4203f124);
    save(0u - 12, ax);
    at(0x4203f127);
    set(ax, reg(bp) - 8);
    at(0x4203f12a);
    push(ax);
    at(0x4203f12b);
    set(ax, reg(bp) - 0x20);
    at(0x4203f12e);
    push(ax);
    at(0x4203f12f);
    set(ax, reg(bp) - 12);
    at(0x4203f132);
    push(ax);
    child(0x4203f133, 0x4203f7c2);
finish:
    at(0x4203f138);
    pop(di);
    at(0x4203f139);
    pop(si);
    at(0x4203f13a);
    leave();
    at(0x4203f13b);
    ret(call);
}

void NameEngine::publish_state(const Call& call) const {
    at(0x4203f13c);
    copy(di, di);
    at(0x4203f13e);
    push(si);
    at(0x4203f13f);
    copy(si, cx);
    at(0x4203f141);
    set(ax, load(reg(si) + 4));
    at(0x4203f144);
    set(ax, load(reg(ax)));
    at(0x4203f146);
    push_data(ax, 0x4c);
    at(0x4203f149);
    set(ax, load(reg(si)));
    at(0x4203f14b);
    push_data(ax, 0);
    child(0x4203f14d, 0x4203f0a3);
    at(0x4203f152);
    set(ax, load(reg(si) + 16));
    at(0x4203f155);
    push_data(ax, 0);
    at(0x4203f157);
    set(ax, load(reg(si) + 12));
    at(0x4203f15a);
    push_data(ax, 0);
    at(0x4203f15c);
    set(ax, load(reg(si)));
    at(0x4203f15e);
    push_data(ax, 0);
    child(0x4203f160, 0x4203ed8c);
    at(0x4203f165);
    set(cx, load(reg(si) + 8));
    at(0x4203f168);
    add(sp, 20);
    at(0x4203f16b);
    write_from(cx, 0, ax);
    at(0x4203f16d);
    test(ax);
    at(0x4203f16f);
    if (zero())
        goto release;
    at(0x4203f175);
    set(ax, load(reg(si) + 16));
    at(0x4203f178);
    set(ax, load(reg(ax)));
    at(0x4203f17a);
    test(ax);
    at(0x4203f17c);
    if (zero())
        goto replace;

    // Compare the current name two wide units at a time. Stop before
    // touching the second unit if the first differs or terminates the name.
    at(0x4203f17e);
    set(dx, 0x424ae198);
    at(0x4203f183);
    push(di);
    do {
        at(0x4203f184);
        part(di, load(reg(ax), 2), 16);
        at(0x4203f187);
        clear(cx);
        at(0x4203f189);
        add(cx, 1, true);
        at(0x4203f18a);
        compare_unit(dx, 0, di, false);
        at(0x4203f18d);
        if (!zero())
            goto mismatch;
        at(0x4203f18f);
        logical(word(di), 16);
        at(0x4203f192);
        if (zero())
            break;
        at(0x4203f194);
        part(di, load(reg(ax) + 2, 2), 16);
        at(0x4203f198);
        compare_unit(dx, 2, di, false);
        at(0x4203f19c);
        if (!zero())
            goto mismatch;
        at(0x4203f19e);
        add(ax, 4);
        at(0x4203f1a1);
        add(dx, 4);
        at(0x4203f1a4);
        logical(word(di), 16);
        at(0x4203f1a7);
    } while (!zero());
    at(0x4203f1a9);
    clear(ax);
    at(0x4203f1ab);
    goto compared;
mismatch:
    at(0x4203f1ad);
    borrow_mask(ax);
    at(0x4203f1af);
    merge_result(*this);
compared:
    at(0x4203f1b1);
    pop(di);
    at(0x4203f1b2);
    test(ax);
    at(0x4203f1b4);
    if (zero())
        goto replace;
    at(0x4203f1b6);
    set(ax, 0x42528708);
    at(0x4203f1bb);
    exchange_marker(*this);

replace:
    at(0x4203f1bd);
    set(ax, load(reg(si)));
    at(0x4203f1bf);
    push_data(ax, 0);
    at(0x4203f1c1);
    set(ax, load(reg(si) + 4));
    at(0x4203f1c4);
    set(ax, load(reg(ax)));
    at(0x4203f1c6);
    add(ax, 0x4c);
    at(0x4203f1c9);
    push(ax);
    runtime(0x4203f1ca, 0x4204cc65);
    at(0x4203f1cf);
    set(ax, load(reg(si)));
    at(0x4203f1d1);
    push_data(ax, 0);
    runtime(0x4203f1d3, 0x4204c998);
    at(0x4203f1d8);
    set(ax, load(reg(si) + 4));
    at(0x4203f1db);
    add(sp, 12);
    at(0x4203f1de);
    set(ax, load(reg(ax)));
    at(0x4203f1e0);
    logical(load(reg(ax) + 0x350, 1) & 2u, 8);
    at(0x4203f1e7);
    if (!zero())
        goto finish;
    at(0x4203f1e9);
    logical(load(0x424ae8b0, 1) & 1u, 8);
    at(0x4203f1f0);
    if (!zero())
        goto finish;

    // The global update has an early ESI restore and its own return.
    at(0x4203f1f2);
    push_data(ax, 0x4c);
    at(0x4203f1f5);
    immediate(0x4252870c);
    runtime(0x4203f1fa, 0x4204cc65);
    at(0x4203f1ff);
    set(ax, load(0x4252870c));
    at(0x4203f204);
    pop(cx);
    at(0x4203f205);
    pop(cx);
    at(0x4203f206);
    pop(si);
    at(0x4203f207);
    set(cx, load(reg(ax) + 0x88));
    at(0x4203f20d);
    store(0x424ae090, reg(cx));
    at(0x4203f213);
    set(cx, load(reg(ax)));
    at(0x4203f215);
    store(0x424adf18, reg(cx));
    at(0x4203f21b);
    set(ax, load(reg(ax) + 4));
    at(0x4203f21e);
    store(0x424ae19c, reg(ax));
    at(0x4203f223);
    ret(call);
    return;
release:
    at(0x4203f224);
    set(ax, load(reg(si)));
    at(0x4203f226);
    push_data(ax, 0);
    runtime(0x4203f228, 0x4204c998);
    at(0x4203f22d);
    set(ax, load(reg(si)));
    at(0x4203f22f);
    push_data(ax, 0);
    LocaleEngine::runtime(0x4203f231, 0x4204ca19);
    at(0x4203f236);
    pop(cx);
    at(0x4203f237);
    pop(cx);
finish:
    at(0x4203f238);
    pop(si);
    at(0x4203f239);
    ret(call);
}
} // namespace fc::text_detail
