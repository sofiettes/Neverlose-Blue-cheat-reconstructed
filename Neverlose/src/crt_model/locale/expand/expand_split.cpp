#include "names.hpp"

namespace fc::text_detail {
namespace {
void compare_count(const NameEngine& m, R value, bool memory_left) {
    const auto frame = m.cpu.reg(bp), other = m.cpu.reg(value);
    const U address = frame.read() + 16, word = other.read();
    const U count = m.load(address, 4, true);
    if (memory_left)
        m.compare(count, word);
    else
        m.compare(word, count);
}

bool less(const NameEngine& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

void delimiter_address(const NameEngine& m) {
    const auto pointer = m.cpu.reg(si), count = m.cpu.reg(ax);
    m.set(cx, pointer.read() + count.read() * 2u);
}
} // namespace

void NameEngine::append_part(const Call& call) const {
    prologue(0x4203e643);
    at(0x4203e648);
    push(bx);
    at(0x4203e649);
    clear(bx);
    at(0x4203e64b);
    push(si);
    at(0x4203e64c);
    copy(si, bx);
    at(0x4203e64e);
    compare_count(*this, bx, true);
    at(0x4203e651);
    if (signed_le())
        goto finish;
    at(0x4203e653);
    push(di);
    at(0x4203e654);
    set(di, reg(bp) + 16);
    do {
        // Fetch each argument from the current vararg cursor. Capacity and
        // destination also remain live in the caller's stack argument area.
        at(0x4203e657);
        set(di, reg(di) + 4);
        at(0x4203e65a);
        push_data(di, 0);
        at(0x4203e65c);
        push_slot(12);
        at(0x4203e65f);
        push_slot(8);
        child(0x4203e662, 0x4204636e);
        at(0x4203e667);
        add(sp, 12);
        at(0x4203e66a);
        test(ax);
        at(0x4203e66c);
        if (!zero())
            goto failure;
        at(0x4203e66e);
        add(si, 1, true);
        at(0x4203e66f);
        compare_count(*this, si, false);
        at(0x4203e672);
    } while (less(*this));
    at(0x4203e674);
    pop(di);
finish:
    at(0x4203e675);
    pop(si);
    at(0x4203e676);
    pop(bx);
    at(0x4203e677);
    pop(bp);
    at(0x4203e678);
    ret(call);
    return;
failure:
    at(0x4203e679);
    push(bx);
    at(0x4203e67a);
    push(bx);
    at(0x4203e67b);
    push(bx);
    at(0x4203e67c);
    push(bx);
    at(0x4203e67d);
    push(bx);
    terminal(0x4203e67e, 0x4203e683);
}

void NameEngine::join_name(const Call& call) const {
    prologue(0x4203e684);
    at(0x4203e689);
    push(si);
    at(0x4203e68a);
    push(di);
    at(0x4203e68b);
    set(di, slot(16));
    at(0x4203e68e);
    push(di);
    at(0x4203e68f);
    push_slot(12);
    at(0x4203e692);
    push_slot(8);
    child(0x4203e695, 0x4203f854);
    at(0x4203e69a);
    add(sp, 12);
    at(0x4203e69d);
    clear(si);
    at(0x4203e69f);
    test(ax);
    at(0x4203e6a1);
    if (!zero())
        goto failure;
    at(0x4203e6a3);
    set(ax, reg(di) + 0x80);
    at(0x4203e6a9);
    compare_unit(ax, 0, si, true);
    at(0x4203e6ac);
    if (!zero()) {
        at(0x4203e6ae);
        push(ax);
        at(0x4203e6af);
        immediate(0x421a95a4);
        at(0x4203e6b4);
        immediate(2);
        at(0x4203e6b6);
        push_slot(12);
        at(0x4203e6b9);
        push_slot(8);
        child(0x4203e6bc, 0x4203e643);
        at(0x4203e6c1);
        add(sp, 20);
    }
    at(0x4203e6c4);
    add(di, 0x100);
    at(0x4203e6ca);
    compare_unit(di, 0, si, true);
    at(0x4203e6cd);
    if (!zero()) {
        at(0x4203e6cf);
        push(di);
        at(0x4203e6d0);
        immediate(0x421aa0cc);
        at(0x4203e6d5);
        immediate(2);
        at(0x4203e6d7);
        push_slot(12);
        at(0x4203e6da);
        push_slot(8);
        child(0x4203e6dd, 0x4203e643);
        at(0x4203e6e2);
        add(sp, 20);
    }
    at(0x4203e6e5);
    pop(di);
    at(0x4203e6e6);
    pop(si);
    at(0x4203e6e7);
    pop(bp);
    at(0x4203e6e8);
    ret(call);
    return;
failure:
    at(0x4203e6e9);
    push(si);
    at(0x4203e6ea);
    push(si);
    at(0x4203e6eb);
    push(si);
    at(0x4203e6ec);
    push(si);
    at(0x4203e6ed);
    push(si);
    terminal(0x4203e6ee, 0x4203e6f3);
}

void NameEngine::split_name(const Call& call) const {
    prologue(0x4203e6f4);
    at(0x4203e6f9);
    push(cx);
    at(0x4203e6fa);
    push(cx);
    at(0x4203e6fb);
    push(bx);
    at(0x4203e6fc);
    push(si);
    at(0x4203e6fd);
    push(di);
    at(0x4203e6fe);
    set(di, slot(8));
    at(0x4203e701);
    clear(bx);
    at(0x4203e703);
    immediate(0x1ca);
    at(0x4203e708);
    push(bx);
    at(0x4203e709);
    push(di);
    runtime(0x4203e70a, 0x4200cf20);
    at(0x4203e70f);
    set(si, slot(12));
    at(0x4203e712);
    add(sp, 12);
    at(0x4203e715);
    set(ax, load(reg(si), 2));
    at(0x4203e718);
    logical(word(ax), 16);
    at(0x4203e71b);
    if (!zero())
        goto first;
success:
    at(0x4203e71d);
    clear(ax);
    at(0x4203e71f);
    goto finish;
first:
    at(0x4203e724);
    immediate(0x2e);
    at(0x4203e726);
    pop(cx);
    at(0x4203e727);
    cmp16(word(ax), word(cx));
    at(0x4203e72a);
    if (!zero())
        goto fields;
    at(0x4203e72c);
    set(ax, reg(si) + 2);
    at(0x4203e72f);
    compare_unit(ax, 0, bx, true);
    at(0x4203e732);
    if (zero())
        goto fields;
    // A leading dot with a nonempty suffix uses a bounded copy and
    // explicitly writes the last WORD even after successful termination.
    at(0x4203e734);
    immediate(15);
    at(0x4203e736);
    push(ax);
    at(0x4203e737);
    set(ax, reg(di) + 0x100);
    at(0x4203e73d);
    immediate(16);
    at(0x4203e73f);
    push(ax);
    child(0x4203e740, 0x4204d88d);
    at(0x4203e745);
    add(sp, 16);
    at(0x4203e748);
    test(ax);
    at(0x4203e74a);
    if (!zero())
        goto failure;
    at(0x4203e750);
    write_from(di, 0x11e, ax, 2);
    at(0x4203e757);
    goto success;
fields:
    at(0x4203e759);
    save(0u - 4, bx);
next:
    at(0x4203e75c);
    immediate(0x421aa0f0);
    at(0x4203e761);
    push(si);
    child(0x4203e762, 0x4204d966);
    at(0x4203e767);
    pop(cx);
    at(0x4203e768);
    pop(cx);
    at(0x4203e769);
    test(ax);
    at(0x4203e76b);
    if (zero())
        goto invalid;
    at(0x4203e771);
    delimiter_address(*this);
    at(0x4203e774);
    set(bx, load(reg(cx), 2));
    at(0x4203e777);
    save(0u - 8, cx);
    at(0x4203e77a);
    set(cx, slot(0u - 4));
    at(0x4203e77d);
    immediate(0x2c);
    at(0x4203e77f);
    pop(dx);
    at(0x4203e780);
    test(cx);
    at(0x4203e782);
    if (!zero())
        goto later;
    at(0x4203e784);
    compare(reg(ax), 64);
    at(0x4203e787);
    if (!(flags.read(cf) & cf))
        goto invalid;
    at(0x4203e78d);
    push(ax);
    at(0x4203e78e);
    push(si);
    at(0x4203e78f);
    immediate(64);
    at(0x4203e791);
    push(di);
    child(0x4203e792, 0x4204d88d);
    at(0x4203e797);
    add(sp, 16);
    at(0x4203e79a);
    test(ax);
    at(0x4203e79c);
    if (!zero())
        goto reset_error;
    at(0x4203e7a2);
    immediate(0x2e);
    at(0x4203e7a4);
    pop(ax);
    at(0x4203e7a5);
    cmp16(word(bx), word(ax));
    at(0x4203e7a8);
    if (!zero())
        goto delimiter;
    at(0x4203e7aa);
    clear(ax);
    at(0x4203e7ac);
    add(ax, 1, true);
    at(0x4203e7ad);
    goto advance;
later:
    at(0x4203e7af);
    compare(reg(cx), 1);
    at(0x4203e7b2);
    if (!zero())
        goto suffix;
    at(0x4203e7b4);
    compare(reg(ax), 64);
    at(0x4203e7b7);
    if (!(flags.read(cf) & cf))
        goto invalid;
    at(0x4203e7b9);
    compare(reg(bx), 0x5f);
    at(0x4203e7bc);
    if (zero())
        goto invalid;
    at(0x4203e7be);
    push(ax);
    at(0x4203e7bf);
    push(si);
    at(0x4203e7c0);
    immediate(64);
    at(0x4203e7c2);
    set(ax, reg(di) + 0x80);
    at(0x4203e7c8);
    goto copy_field;
suffix:
    at(0x4203e7ca);
    compare(reg(cx), 2);
    at(0x4203e7cd);
    if (!zero())
        goto invalid;
    at(0x4203e7cf);
    compare(reg(ax), 16);
    at(0x4203e7d2);
    if (!(flags.read(cf) & cf))
        goto invalid;
    at(0x4203e7d4);
    logical(word(bx), 16);
    at(0x4203e7d7);
    if (zero())
        goto copy_suffix;
    at(0x4203e7d9);
    cmp16(word(bx), word(dx));
    at(0x4203e7dc);
    if (!zero())
        goto invalid;
copy_suffix:
    at(0x4203e7de);
    push(ax);
    at(0x4203e7df);
    push(si);
    at(0x4203e7e0);
    immediate(16);
    at(0x4203e7e2);
    set(ax, reg(di) + 0x100);
copy_field:
    at(0x4203e7e8);
    push(ax);
    child(0x4203e7e9, 0x4204d88d);
    at(0x4203e7ee);
    add(sp, 16);
    at(0x4203e7f1);
    test(ax);
    at(0x4203e7f3);
    if (!zero())
        goto reset_error;
delimiter:
    at(0x4203e7f5);
    immediate(0x2c);
    at(0x4203e7f7);
    pop(ax);
    at(0x4203e7f8);
    cmp16(word(bx), word(ax));
    at(0x4203e7fb);
    if (zero())
        goto success;
    at(0x4203e801);
    logical(word(bx), 16);
    at(0x4203e804);
    if (zero())
        goto success;
    at(0x4203e80a);
    set(ax, slot(0u - 4));
advance:
    at(0x4203e80d);
    set(si, slot(0u - 8));
    at(0x4203e810);
    add(si, 2);
    at(0x4203e813);
    add(ax, 1, true);
    at(0x4203e814);
    save(0u - 4, ax);
    at(0x4203e817);
    goto next;
invalid:
    at(0x4203e81c);
    set(ax, full);
    logical(full);
finish:
    at(0x4203e81f);
    pop(di);
    at(0x4203e820);
    pop(si);
    at(0x4203e821);
    pop(bx);
    at(0x4203e822);
    leave();
    at(0x4203e823);
    ret(call);
    return;
reset_error:
    at(0x4203e824);
    clear(bx);
failure:
    at(0x4203e826);
    push(bx);
    at(0x4203e827);
    push(bx);
    at(0x4203e828);
    push(bx);
    at(0x4203e829);
    push(bx);
    at(0x4203e82a);
    push(bx);
    terminal(0x4203e82b, 0x4203e830);
}
} // namespace fc::text_detail
