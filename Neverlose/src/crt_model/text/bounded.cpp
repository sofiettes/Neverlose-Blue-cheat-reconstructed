#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U back(U n) {
    return 0u - n;
}
}

void NameEngine::bounded_entry(const Call& call) const {
    prologue(0x4202df88);
    at(0x4202df8d);
    compare(load(0x42528708), 0);
    at(0x4202df94);
    if (!zero()) {
        at(0x4202dfbf);
        immediate(0);
        at(0x4202dfc1);
        push_slot(16);
        at(0x4202dfc4);
        push_slot(12);
        at(0x4202dfc7);
        push_slot(8);
        child(0x4202dfca, 0x4202dfd4);
        at(0x4202dfcf);
        add(sp, 16);
        at(0x4202dfd2);
        pop(bp);
        at(0x4202dfd3);
        ret(call);
        return;
    }

    // Validate the pointers before examining the bound. The successful
    // ASCII transfer reuses this CALL's return slot.
    at(0x4202df96);
    compare(slot(8), 0);
    at(0x4202df9a);
    if (!zero()) {
        at(0x4202dfb3);
        compare(slot(12), 0);
        at(0x4202dfb7);
        if (!zero()) {
            at(0x4202dfb9);
            pop(bp);
            at(0x4202dfba);
            return bounded_ascii(call);
        }
    }
    runtime(0x4202df9c, 0x42026fb4);
    at(0x4202dfa1);
    store(reg(ax), 22);
    child(0x4202dfa7, 0x42028cdf);
    at(0x4202dfac);
    set(ax, 0x7fffffffu);
    at(0x4202dfb1);
    pop(bp);
    at(0x4202dfb2);
    ret(call);
}

void NameEngine::bounded_locale(const Call& call) const {
    prologue(0x4202dfd4);
    at(0x4202dfd9);
    sub(sp, 20);
    at(0x4202dfdc);
    push(di);
    at(0x4202dfdd);
    set(di, slot(8));
    at(0x4202dfe0);
    test(di);
    at(0x4202dfe2);
    if (zero()) {
        runtime(0x4202dfe4, 0x42026fb4);
        at(0x4202dfe9);
        store(reg(ax), 22);
        child(0x4202dfef, 0x42028cdf);
        at(0x4202dff4);
        set(ax, 0x7fffffffu);
        at(0x4202dff9);
        goto restore_di;
    }
    at(0x4202dffe);
    push(bx);
    at(0x4202dfff);
    set(bx, slot(12));
    at(0x4202e002);
    test(bx);
    at(0x4202e004);
    if (zero()) {
        runtime(0x4202e006, 0x42026fb4);
        at(0x4202e00b);
        store(reg(ax), 22);
        child(0x4202e011, 0x42028cdf);
        at(0x4202e016);
        set(ax, 0x7fffffffu);
        at(0x4202e01b);
        goto restore_bx;
    }
    at(0x4202e020);
    push(si);
    at(0x4202e021);
    set(si, slot(16));
    at(0x4202e024);
    test(si);
    at(0x4202e026);
    if (zero()) {
        at(0x4202e028);
        clear(ax);
        at(0x4202e02a);
        goto restore_si;
    }

    at(0x4202e02c);
    push_slot(20);
    at(0x4202e02f);
    set(cx, reg(bp) - 20);
    runtime(0x4202e032, 0x4200d7bb);
    at(0x4202e037);
    set(ax, slot(back(16)));
    at(0x4202e03a);
    compare(load(reg(ax) + 0xa8), 0);
    at(0x4202e041);
    if (zero()) {
        at(0x4202e043);
        push(si);
        at(0x4202e044);
        push(bx);
        at(0x4202e045);
        push(di);
        child(0x4202e046, 0x4202e0a7);
        at(0x4202e04b);
        add(sp, 12);
        at(0x4202e04e);
        copy(cx, ax);
        at(0x4202e050);
    } else {
        do {
            // Keep the first folded value in its actual DWORD slot across
            // the second call. Both argument pairs remain live until then.
            at(0x4202e052);
            set(ax, load(reg(di), 2));
            at(0x4202e055);
            set(cx, reg(bp) - 16);
            at(0x4202e058);
            push(cx);
            at(0x4202e059);
            push(ax);
            at(0x4202e05a);
            set(di, reg(di) + 2);
            child(0x4202e05d, 0x4202df49);
            at(0x4202e062);
            set(ax, word(ax));
            at(0x4202e065);
            set(cx, reg(bp) - 16);
            at(0x4202e068);
            save(back(4), ax);
            at(0x4202e06b);
            set(ax, load(reg(bx), 2));
            at(0x4202e06e);
            set(bx, reg(bx) + 2);
            at(0x4202e071);
            push(cx);
            at(0x4202e072);
            push(ax);
            child(0x4202e073, 0x4202df49);
            at(0x4202e078);
            set(dx, slot(back(4)));
            at(0x4202e07b);
            add(sp, 16);
            at(0x4202e07e);
            set(ax, word(ax));
            at(0x4202e081);
            copy(cx, dx);
            at(0x4202e083);
            sub(cx, reg(ax));
            at(0x4202e085);
            if (!zero())
                break;
            at(0x4202e087);
            test(dx);
            at(0x4202e089);
            if (zero())
                break;
            at(0x4202e08b);
            sub(si, 1);
            at(0x4202e08e);
        } while (!zero());
    }

    at(0x4202e090);
    cmp_byte(slot(back(8), 1));
    at(0x4202e094);
    if (!zero()) {
        at(0x4202e096);
        set(ax, slot(back(20)));
        at(0x4202e099);
        and_data(reg(ax) + 0x350, 0xfffffffdu);
    }
    at(0x4202e0a0);
    copy(ax, cx);
restore_si:
    at(0x4202e0a2);
    pop(si);
restore_bx:
    at(0x4202e0a3);
    pop(bx);
restore_di:
    at(0x4202e0a4);
    pop(di);
    at(0x4202e0a5);
    leave();
    at(0x4202e0a6);
    ret(call);
}

void NameEngine::bounded_ascii(const Call& call) const {
    prologue(0x4202e0a7);
    at(0x4202e0ac);
    set(cx, slot(16));
    at(0x4202e0af);
    test(cx);
    at(0x4202e0b1);
    if (zero()) {
        at(0x4202e0b3);
        clear(ax);
        at(0x4202e0b5);
        pop(bp);
        at(0x4202e0b6);
        ret(call);
        return;
    }
    at(0x4202e0b7);
    push(bx);
    at(0x4202e0b8);
    set(bx, slot(12));
    at(0x4202e0bb);
    push(si);
    at(0x4202e0bc);
    push(di);
    at(0x4202e0bd);
    set(di, slot(8));
    do {
        at(0x4202e0c0);
        set(dx, load(reg(di), 2));
        at(0x4202e0c3);
        set(di, reg(di) + 2);
        at(0x4202e0c6);
        set(ax, reg(dx) - 0x41);
        at(0x4202e0c9);
        compare(reg(ax), 25);
        at(0x4202e0cc);
        if (!above()) {
            at(0x4202e0ce);
            add(dx, 32);
        }
        at(0x4202e0d1);
        set(si, load(reg(bx), 2));
        at(0x4202e0d4);
        add(bx, 2);
        at(0x4202e0d7);
        set(ax, reg(si) - 0x41);
        at(0x4202e0da);
        compare(reg(ax), 25);
        at(0x4202e0dd);
        if (!above()) {
            at(0x4202e0df);
            add(si, 32);
        }
        at(0x4202e0e2);
        copy(ax, dx);
        at(0x4202e0e4);
        sub(ax, reg(si));
        at(0x4202e0e6);
        if (!zero())
            break;
        at(0x4202e0e8);
        test(dx);
        at(0x4202e0ea);
        if (zero())
            break;
        at(0x4202e0ec);
        sub(cx, 1);
        at(0x4202e0ef);
    } while (!zero());
    at(0x4202e0f1);
    pop(di);
    at(0x4202e0f2);
    pop(si);
    at(0x4202e0f3);
    pop(bx);
    at(0x4202e0f4);
    pop(bp);
    at(0x4202e0f5);
    ret(call);
}

} // namespace fc::text_detail
