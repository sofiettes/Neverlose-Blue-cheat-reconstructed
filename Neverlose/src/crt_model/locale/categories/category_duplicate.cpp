#include "names.hpp"

namespace fc::text_detail {
void NameEngine::duplicate_identifier(const Call& call) const {
    prologue(0x4203e18f);
    at(0x4203e194);
    compare(slot(8), 0);
    at(0x4203e198);
    push(bx);
    at(0x4203e199);
    push(di);
    at(0x4203e19a);
    if (zero())
        goto fail;
    at(0x4203e19c);
    immediate(0x55);
    at(0x4203e19e);
    push_slot(8);
    child(0x4203e1a1, 0x42034fb2);
    at(0x4203e1a6);
    copy(bx, ax);
    at(0x4203e1a8);
    pop(cx);
    at(0x4203e1a9);
    pop(cx);
    at(0x4203e1aa);
    compare(reg(bx), 0x55);
    at(0x4203e1ad);
    if (!(flags.read(cf) & cf))
        goto fail;
    at(0x4203e1af);
    set(cx, reg(bx) * 2 + 2);
    at(0x4203e1b6);
    push(cx);
    runtime(0x4203e1b7, 0x4203d872);
    at(0x4203e1bc);
    copy(di, ax);
    at(0x4203e1be);
    pop(cx);
    at(0x4203e1bf);
    test(di);
    at(0x4203e1c1);
    if (zero())
        goto fail;

    // Reload the source after allocation. Capacity and count include NUL.
    at(0x4203e1c3);
    set(cx, reg(bx) + 1);
    at(0x4203e1c6);
    push(cx);
    at(0x4203e1c7);
    push_slot(8);
    at(0x4203e1ca);
    push(cx);
    at(0x4203e1cb);
    push(di);
    child(0x4203e1cc, 0x4204d88d);
    at(0x4203e1d1);
    add(sp, 16);
    at(0x4203e1d4);
    test(ax);
    at(0x4203e1d6);
    if (!zero())
        goto invalid;
    at(0x4203e1d8);
    copy(ax, di);
    at(0x4203e1da);
    goto finish;
fail:
    at(0x4203e1dc);
    clear(ax);
finish:
    at(0x4203e1de);
    pop(di);
    at(0x4203e1df);
    pop(bx);
    at(0x4203e1e0);
    pop(bp);
    at(0x4203e1e1);
    ret(call);
    return;
invalid:
    at(0x4203e1e2);
    clear(ax);
    at(0x4203e1e4);
    push(ax);
    at(0x4203e1e5);
    push(ax);
    at(0x4203e1e6);
    push(ax);
    at(0x4203e1e7);
    push(ax);
    at(0x4203e1e8);
    push(ax);
    terminal(0x4203e1e9, 0x4203e1ee);
}
} // namespace fc::text_detail
