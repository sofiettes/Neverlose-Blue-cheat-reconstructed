#include "names.hpp"

namespace fc::text_detail {
// Only the argument handler uses the nullable lookup. The number conversion
// helper takes a terminal path when the very same indexed lookup returns zero.
void NameEngine::parameter_thread(const Call& call) const {
    prologue(0x42010530);
    at(0x42010535);
    push(cx);
    at(0x42010536);
    push(si);
    at(0x42010537);
    push(di);
    at(0x42010538);
    copy(di, cx);
    indirect(0x4201053a, 0x421b8de8);
    at(0x42010540);
    cmp_byte(load(reg(di) + 8, 1));
    at(0x42010544);
    save(0u - 4, ax);
    at(0x42010547);
    if (zero()) {
        at(0x42010549);
        store(reg(di) + 4, 0);
        at(0x42010550);
        clear(ax);
        at(0x42010552);
        store(reg(di) + 8, 1, 1);
        at(0x42010556);
    } else {
        at(0x42010558);
        set(ax, load(reg(di) + 4));
    }
    at(0x4201055b);
    push(ax);
    at(0x4201055c);
    set(ax, reg(bp) - 4);
    at(0x4201055f);
    push(ax);
    runtime(0x42010560, 0x4203dcf2);
    at(0x42010565);
    add(sp, 8);
    at(0x42010568);
    copy(si, ax);
    at(0x4201056a);
    write_from(di, 0, si);
    at(0x4201056c);
    push_slot(0u - 4);
    indirect(0x4201056f, 0x421b8f50);
    at(0x42010575);
    pop(di);
    at(0x42010576);
    copy(ax, si);
    at(0x42010578);
    pop(si);
    at(0x42010579);
    copy(sp, bp);
    at(0x4201057b);
    pop(bp);
    at(0x4201057c);
    ret(call);
}

void NameEngine::parameter_index(const Call& call) const {
    at(0x42028f05);
    copy(di, di);
    at(0x42028f07);
    push(si);
    at(0x42028f08);
    copy(si, cx);
    at(0x42028f0a);
    cmp_byte(load(reg(si) + 8, 1));
    at(0x42028f0e);
    if (!zero()) {
        at(0x42028f29);
        set(ax, load(reg(si) + 4));
        at(0x42028f2c);
        pop(si);
        at(0x42028f2d);
        ret(call);
        return;
    }
    indirect(0x42028f10, 0x421b8de8);
    // The original AND reads the old word even when the immediate is zero.
    at(0x42028f16);
    and_data(reg(si) + 4, 0);
    at(0x42028f1a);
    push(ax);
    at(0x42028f1b);
    store(reg(si) + 8, 1, 1);
    indirect(0x42028f1f, 0x421b8f50);
    at(0x42028f25);
    clear(ax);
    at(0x42028f27);
    pop(si);
    at(0x42028f28);
    ret(call);
}

void NameEngine::parameter_handler(const Call& call) const {
    prologue(0x42028e88);
    at(0x42028e8d);
    push(si);
    at(0x42028e8e);
    push(di);
    at(0x42028e8f);
    set(di, slot(0x1c));
    at(0x42028e92);
    set(ax, load(reg(di)));
    at(0x42028e94);
    test(ax);
    at(0x42028e96);
    if (zero()) {
        at(0x42028e98);
        copy(cx, di);
        child(0x42028e9a, 0x42010530);
        at(0x42028e9f);
        test(ax);
        at(0x42028ea1);
        if (zero())
            goto fallback;
    }
    at(0x42028ea3);
    set(si, load(reg(ax) + 0x35c));
    at(0x42028ea9);
    test(si);
    at(0x42028eab);
    if (zero())
        goto fallback;
    at(0x42028ead);
    push_slot(0x18);
    at(0x42028eb0);
    push_slot(0x14);
    at(0x42028eb3);
    push_slot(0x10);
    at(0x42028eb6);
    push_slot(0xc);
    at(0x42028eb9);
    push_slot(8);
dispatch:
    at(0x42028ebc);
    copy(cx, si);
    indirect(0x42028ebe, 0x42529000);
    at(0x42028ec4);
    {
        const auto top = cpu.reg(sp), current = cpu.reg(si);
        const U before = top.read(), target = current.read();
        const auto callback = cpu.begin_call_with_captured_esp(0x42028ec4, 2, before);
        external(callback, target, false);
    }
    at(0x42028ec6);
    add(sp, 0x14);
    at(0x42028ec9);
    pop(di);
    at(0x42028eca);
    pop(si);
    at(0x42028ecb);
    pop(bp);
    at(0x42028ecc);
    ret(call);
    return;

fallback:
    at(0x42028ecd);
    copy(cx, di);
    child(0x42028ecf, 0x42028f05);
    at(0x42028ed4);
    push_slot(0x18);
    at(0x42028ed7);
    set(cx, load(0x42262700));
    at(0x42028edd);
    push_slot(0x14);
    at(0x42028ee0);
    set(si, load(0x42528448u + reg(ax) * 4));
    at(0x42028ee7);
    set(cx, reg(cx) & 31);
    test(cx);
    at(0x42028eea);
    push_slot(0x10);
    at(0x42028eed);
    {
        const U old = reg(si);
        set(si, old ^ load(0x42262700));
        test(si);
    }
    at(0x42028ef3);
    push_slot(0xc);
    at(0x42028ef6);
    {
        const U count = low(cx) & 31;
        if (count) {
            const U value = std::rotr(reg(si), int(count));
            set(si, value);
            const U carry = value >> 31;
            if (count == 1)
                flags.apply({cf | of, carry | (((value >> 30) ^ carry) & 1) * of, 0});
            else
                flags.apply({cf, carry, of});
        }
    }
    at(0x42028ef8);
    push_slot(8);
    at(0x42028efb);
    test(si);
    at(0x42028efd);
    if (!zero())
        goto dispatch;
    terminal(0x42028eff, 0x42028f04);
}
} // namespace fc::text_detail
