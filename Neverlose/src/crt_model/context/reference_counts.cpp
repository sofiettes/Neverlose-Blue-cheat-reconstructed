#include "locale.hpp"

namespace fc::text_detail {

void LocaleEngine::adjust_block(const Call& call, bool retain) const {
    prologue(retain ? 0x4204c91b : 0x4204c998);
    at(retain ? 0x4204c920 : 0x4204c99d);
    set(ax, slot(8));
    if (!retain) {
        // Only the release entry admits a null block without touching it.
        at(0x4204c9a0);
        test(ax);
        at(0x4204c9a2);
        if (zero()) {
            at(0x4204ca17);
            pop(bp);
            at(0x4204ca18);
            ret(call);
            return;
        }
    }

    at(retain ? 0x4204c923 : 0x4204c9a4);
    locked_increment(reg(ax) + 12, retain);

    // Load these in the original order. A counter may alias a later field.
    at(retain ? 0x4204c927 : 0x4204c9a8);
    set(cx, load(reg(ax) + 0x7c));
    at(retain ? 0x4204c92a : 0x4204c9ab);
    test(cx);
    at(retain ? 0x4204c92c : 0x4204c9ad);
    if (!zero()) {
        at(retain ? 0x4204c92e : 0x4204c9af);
        locked_increment(reg(cx), retain);
    }
    at(retain ? 0x4204c931 : 0x4204c9b2);
    set(cx, load(reg(ax) + 0x84));
    at(retain ? 0x4204c937 : 0x4204c9b8);
    test(cx);
    at(retain ? 0x4204c939 : 0x4204c9ba);
    if (!zero()) {
        at(retain ? 0x4204c93b : 0x4204c9bc);
        locked_increment(reg(cx), retain);
    }
    at(retain ? 0x4204c93e : 0x4204c9bf);
    set(cx, load(reg(ax) + 0x80));
    at(retain ? 0x4204c944 : 0x4204c9c5);
    test(cx);
    at(retain ? 0x4204c946 : 0x4204c9c7);
    if (!zero()) {
        at(retain ? 0x4204c948 : 0x4204c9c9);
        locked_increment(reg(cx), retain);
    }
    at(retain ? 0x4204c94b : 0x4204c9cc);
    set(cx, load(reg(ax) + 0x8c));
    at(retain ? 0x4204c951 : 0x4204c9d2);
    test(cx);
    at(retain ? 0x4204c953 : 0x4204c9d4);
    if (!zero()) {
        at(retain ? 0x4204c955 : 0x4204c9d6);
        locked_increment(reg(cx), retain);
    }

    // Each of six 16-byte entries has two separately guarded count pointers.
    // Keep the PUSH/POP through memory and the SUB-based loop condition.
    at(retain ? 0x4204c958 : 0x4204c9d9);
    push(si);
    at(retain ? 0x4204c959 : 0x4204c9da);
    immediate(6);
    at(retain ? 0x4204c95b : 0x4204c9dc);
    set(cx, reg(ax) + 0x28);
    at(retain ? 0x4204c95e : 0x4204c9df);
    pop(si);
    do {
        at(retain ? 0x4204c95f : 0x4204c9e0);
        compare(load(reg(cx) - 8), 0x424ae198);
        at(retain ? 0x4204c966 : 0x4204c9e7);
        if (!zero()) {
            at(retain ? 0x4204c968 : 0x4204c9e9);
            set(dx, load(reg(cx)));
            at(retain ? 0x4204c96a : 0x4204c9eb);
            test(dx);
            at(retain ? 0x4204c96c : 0x4204c9ed);
            if (!zero()) {
                at(retain ? 0x4204c96e : 0x4204c9ef);
                locked_increment(reg(dx), retain);
            }
        }
        at(retain ? 0x4204c971 : 0x4204c9f2);
        compare(load(reg(cx) - 12), 0);
        at(retain ? 0x4204c975 : 0x4204c9f6);
        if (!zero()) {
            at(retain ? 0x4204c977 : 0x4204c9f8);
            set(dx, load(reg(cx) - 4));
            at(retain ? 0x4204c97a : 0x4204c9fb);
            test(dx);
            at(retain ? 0x4204c97c : 0x4204c9fd);
            if (!zero()) {
                at(retain ? 0x4204c97e : 0x4204c9ff);
                locked_increment(reg(dx), retain);
            }
        }
        at(retain ? 0x4204c981 : 0x4204ca02);
        add(cx, 16);
        at(retain ? 0x4204c984 : 0x4204ca05);
        sub(si, 1);
        at(retain ? 0x4204c987 : 0x4204ca08);
    } while (!zero());

    at(retain ? 0x4204c989 : 0x4204ca0a);
    push_data(ax, 0x9c);
    if (retain)
        child(0x4204c98f, 0x4204cb61);
    else
        child(0x4204ca10, 0x4204cb8a);
    at(retain ? 0x4204c994 : 0x4204ca15);
    pop(cx);
    at(retain ? 0x4204c995 : 0x4204ca16);
    pop(si);
    at(retain ? 0x4204c996 : 0x4204ca17);
    pop(bp);
    at(retain ? 0x4204c997 : 0x4204ca18);
    ret(call);
}

void LocaleEngine::adjust_tail(const Call& call, bool retain) const {
    prologue(retain ? 0x4204cb61 : 0x4204cb8a);
    at(retain ? 0x4204cb66 : 0x4204cb8f);
    set(cx, slot(8));
    at(retain ? 0x4204cb69 : 0x4204cb92);
    test(cx);
    at(retain ? 0x4204cb6b : 0x4204cb94);
    if (!zero()) {
        at(retain ? 0x4204cb6d : 0x4204cb96);
        compare(reg(cx), 0x42165d88);
        at(retain ? 0x4204cb73 : 0x4204cb9c);
    }
    // Either equality selects the same return value. TEST leaves AF
    // undefined on null, while CMP defines it on the shared object.
    if (zero()) {
        at(retain ? 0x4204cb83 : 0x4204cbac);
        set(ax, 0x7fffffffu);
        at(retain ? 0x4204cb88 : 0x4204cbb1);
        pop(bp);
        at(retain ? 0x4204cb89 : 0x4204cbb2);
        ret(call);
        return;
    }

    // XADD transfers the old count to EAX. The last INC/DEC computes
    // the returned count there, keeping CF from XADD even on wraparound.
    if (retain) {
        at(0x4204cb75);
        clear(ax);
        at(0x4204cb77);
        add(ax, 1, true);
        at(0x4204cb78);
        locked_xadd(reg(cx) + 0xb0, ax);
        at(0x4204cb80);
        add(ax, 1, true);
    } else {
        // OR EAX,-1 determines every result bit independently of old EAX.
        at(0x4204cb9e);
        set(ax, full);
        logical(full);
        at(0x4204cba1);
        locked_xadd(reg(cx) + 0xb0, ax);
        at(0x4204cba9);
        sub(ax, 1, true);
    }
    at(retain ? 0x4204cb81 : 0x4204cbaa);
    pop(bp);
    at(retain ? 0x4204cb82 : 0x4204cbab);
    ret(call);
}

} // namespace fc::text_detail
