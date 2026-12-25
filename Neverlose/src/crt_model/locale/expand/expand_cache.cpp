#include "names.hpp"

namespace fc::text_detail {
void NameEngine::expand_page(const Call& call) const {
    prologue(0x4203f632);
    at(0x4203f637);
    push(cx);
    at(0x4203f638);
    clear_local(0u - 4);
    at(0x4203f63c);
    set(ax, reg(bp) - 4);
    at(0x4203f63f);
    immediate(2);
    at(0x4203f641);
    push(ax);
    at(0x4203f642);
    immediate(0x20001004);
    at(0x4203f647);
    push_slot(8);
    child(0x4203f64a, 0x4203fb6a);
    at(0x4203f64f);
    test(ax);
    at(0x4203f651);
    if (!zero()) {
        at(0x4203f653);
        set(ax, slot(0u - 4));
        at(0x4203f656);
        test(ax);
        at(0x4203f658);
        if (!zero())
            goto done;
    }
    at(0x4203f65a);
    set(ax, 65001);
done:
    at(0x4203f65f);
    leave();
    at(0x4203f660);
    ret(call);
}

void NameEngine::cache_begin(const Call& call) const {
    // The local record retains the destination, capacity, thread scratch
    // pointer and a byte indicating whether a new name has been copied.
    prologue(0x4203f661);
    at(0x4203f666);
    set(ax, slot(16));
    at(0x4203f669);
    set(dx, slot(12));
    at(0x4203f66c);
    push(bx);
    at(0x4203f66d);
    push(si);
    at(0x4203f66e);
    set(si, slot(8));
    at(0x4203f671);
    clear(bx);
    at(0x4203f673);
    push(di);
    at(0x4203f674);
    copy(di, cx);
    at(0x4203f676);
    immediate(0x55);
    at(0x4203f678);
    write_from(di, 8, ax);
    at(0x4203f67b);
    add(ax, 0x250);
    at(0x4203f680);
    push(ax);
    at(0x4203f681);
    push(dx);
    at(0x4203f682);
    push(si);
    at(0x4203f683);
    write_from(di, 0, si);
    at(0x4203f685);
    write_from(di, 4, dx);
    at(0x4203f688);
    write_from(di, 12, bx, 1);
    child(0x4203f68b, 0x4204d88d);
    at(0x4203f690);
    add(sp, 16);
    at(0x4203f693);
    test(ax);
    at(0x4203f695);
    if (!zero()) {
        at(0x4203f6a0);
        push(bx);
        at(0x4203f6a1);
        push(bx);
        at(0x4203f6a2);
        push(bx);
        at(0x4203f6a3);
        push(bx);
        at(0x4203f6a4);
        push(bx);
        terminal(0x4203f6a5, 0x4203f6aa);
    }
    at(0x4203f697);
    copy(ax, di);
    at(0x4203f699);
    pop(di);
    at(0x4203f69a);
    pop(si);
    at(0x4203f69b);
    pop(bx);
    at(0x4203f69c);
    pop(bp);
    at(0x4203f69d);
    ret(call, 12);
}

void NameEngine::cache_end(const Call& call) const {
    // If no new name was copied, restore the caller's saved name.
    at(0x4203f6ab);
    cmp_byte(load(reg(cx) + 12, 1));
    at(0x4203f6af);
    if (zero()) {
        at(0x4203f6b1);
        push_data(cx, 4);
        at(0x4203f6b4);
        set(ax, load(reg(cx) + 8));
        at(0x4203f6b7);
        push_data(cx, 0);
        at(0x4203f6b9);
        add(ax, 0x250);
        at(0x4203f6be);
        immediate(0x55);
        at(0x4203f6c0);
        push(ax);
        child(0x4203f6c1, 0x4204d88d);
        at(0x4203f6c6);
        add(sp, 16);
        at(0x4203f6c9);
        test(ax);
        at(0x4203f6cb);
        if (!zero()) {
            at(0x4203f6ce);
            clear(ax);
            at(0x4203f6d0);
            push(ax);
            at(0x4203f6d1);
            push(ax);
            at(0x4203f6d2);
            push(ax);
            at(0x4203f6d3);
            push(ax);
            at(0x4203f6d4);
            push(ax);
            terminal(0x4203f6d5, 0x4203f6da);
        }
    }
    at(0x4203f6cd);
    ret(call);
}

void NameEngine::cache_store(const Call& call) const {
    prologue(0x4203f6db);
    at(0x4203f6e0);
    push(si);
    at(0x4203f6e1);
    push_slot(12);
    at(0x4203f6e4);
    copy(si, cx);
    at(0x4203f6e6);
    push_slot(8);
    at(0x4203f6e9);
    immediate(0x55);
    at(0x4203f6eb);
    set(ax, load(reg(si) + 8));
    at(0x4203f6ee);
    add(ax, 0x250);
    at(0x4203f6f3);
    push(ax);
    child(0x4203f6f4, 0x4204d88d);
    at(0x4203f6f9);
    add(sp, 16);
    at(0x4203f6fc);
    test(ax);
    at(0x4203f6fe);
    if (!zero()) {
        at(0x4203f712);
        clear(ax);
        at(0x4203f714);
        push(ax);
        at(0x4203f715);
        push(ax);
        at(0x4203f716);
        push(ax);
        at(0x4203f717);
        push(ax);
        at(0x4203f718);
        push(ax);
        terminal(0x4203f719, 0x4203f71e);
    }
    at(0x4203f700);
    push_slot(12);
    at(0x4203f703);
    copy(cx, si);
    at(0x4203f705);
    push_slot(8);
    child(0x4203f708, 0x4203f71f);
    at(0x4203f70d);
    pop(si);
    at(0x4203f70e);
    pop(bp);
    at(0x4203f70f);
    ret(call, 8);
}

void NameEngine::cache_copy(const Call& call) const {
    prologue(0x4203f71f);
    at(0x4203f724);
    push(si);
    at(0x4203f725);
    push_slot(12);
    at(0x4203f728);
    copy(si, cx);
    at(0x4203f72a);
    push_slot(8);
    at(0x4203f72d);
    push_data(si, 4);
    at(0x4203f730);
    push_data(si, 0);
    child(0x4203f732, 0x4204d88d);
    at(0x4203f737);
    add(sp, 16);
    at(0x4203f73a);
    test(ax);
    at(0x4203f73c);
    if (!zero()) {
        at(0x4203f747);
        clear(ax);
        at(0x4203f749);
        push(ax);
        at(0x4203f74a);
        push(ax);
        at(0x4203f74b);
        push(ax);
        at(0x4203f74c);
        push(ax);
        at(0x4203f74d);
        push(ax);
        terminal(0x4203f74e, 0x4203f753);
    }
    at(0x4203f73e);
    store(reg(si) + 12, 1, 1);
    at(0x4203f742);
    pop(si);
    at(0x4203f743);
    pop(bp);
    at(0x4203f744);
    ret(call, 8);
}
} // namespace fc::text_detail
