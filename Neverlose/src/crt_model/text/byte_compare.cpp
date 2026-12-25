#include "names.hpp"

namespace fc::text_detail {
namespace {
enum class Layout { First, Regular, Reload, Short };

// Distances from the initial DWORD load to CMP, JE, the first byte
// check, its SUB, and the next byte check. Only the final three byte
// checks have a fixed stride. Short branches save four bytes each.
struct WordSites {
    U cmp, branch, first, subtract, second, stride;
};

constexpr WordSites sites(Layout layout) {
    switch (layout) {
        case Layout::First:
            return {2, 4, 10, 16, 42, 34};
        case Layout::Regular:
            return {3, 6, 12, 19, 45, 34};
        case Layout::Reload:
            return {3, 6, 12, 20, 46, 34};
        case Layout::Short:
            return {3, 6, 8, 15, 37, 30};
    }
    throw Reject("unknown DWORD comparison layout");
}

struct CompareOps {
    const NameEngine& m;

    void combine(R dst, R src, bool plus) const {
        const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
        const U a = left.read(), b = right.read(), value = plus ? a + b : a - b;
        m.set(dst, value);
        m.arithmetic(a, b, value, plus);
    }

    void compare_length() const {
        const auto remaining = m.cpu.reg(di), block = m.cpu.reg(bx);
        const U a = remaining.read(), b = block.read();
        m.compare(a, b);
    }

    // ECX and EAX hold zero-extended bytes. SUB cannot overflow the
    // signed range here. SETG and LEA normalize a difference to +/-1.
    bool byte_result(U pc) const {
        m.at(pc);
        combine(cx, ax, false);
        m.at(pc + 2);
        if (!m.zero()) {
            m.at(pc + 4);
            m.clear(ax);
            m.at(pc + 6);
            m.test(cx);
            m.at(pc + 8);
            m.part(ax, U(!m.signed_le()), 8);
            m.at(pc + 11);
            m.set(cx, m.reg(ax) * 2 - 1);
        }
        m.at(pc + 18);
        m.test(cx);
        m.at(pc + 20);
        return !m.zero();
    }

    bool different(U pc, U offset, Layout layout) const {
        const WordSites pos = sites(layout);
        m.at(pc);
        m.set(ax, m.load(m.reg(si) + offset));
        m.at(pc + pos.cmp);
        m.compare_register_data(ax, dx, offset);
        m.at(pc + pos.branch);
        if (m.zero())
            return false;

        // Some unrolled blocks discard the low byte of the first load
        // and fetch both bytes again in right-to-left operand order.
        const U first = pc + pos.first;
        if (layout == Layout::Reload) {
            m.at(first);
            m.set(ax, m.load(m.reg(dx) + offset, 1));
            m.at(first + 4);
            m.set(cx, m.load(m.reg(si) + offset, 1));
        } else {
            m.at(first);
            m.set(cx, m.low(ax));
            m.at(first + 3);
            m.set(ax, m.load(m.reg(dx) + offset, 1));
        }
        if (byte_result(pc + pos.subtract))
            return true;

        // Re-read from memory in the original order, even when all
        // four byte comparisons now agree after a DWORD mismatch.
        for (U i = 1; i < 4; ++i) {
            const U next = pc + pos.second + (i - 1) * pos.stride;
            m.at(next);
            m.set(cx, m.load(m.reg(si) + offset + i, 1));
            m.at(next + 4);
            m.set(ax, m.load(m.reg(dx) + offset + i, 1));
            if (byte_result(next + 8))
                return true;
        }
        return false;
    }
};
} // namespace

void NameEngine::compare_bytes(const Call& call) const {
    const CompareOps op{*this};
    at(0x4200b31d);
    push(bp);
    at(0x4200b31e);
    copy(bp, sp);
    at(0x4200b320);
    push(si);
    at(0x4200b321);
    push(di);
    at(0x4200b322);
    set(di, slot(16));
    at(0x4200b325);
    copy(ax, di);
    at(0x4200b327);
    sub(ax, 0);
    at(0x4200b32a);
    if (zero())
        goto empty;
    at(0x4200b330);
    sub(ax, 1);
    at(0x4200b333);
    if (zero())
        goto one;
    at(0x4200b339);
    sub(ax, 1);
    at(0x4200b33c);
    if (zero())
        goto two;
    at(0x4200b342);
    sub(ax, 1);
    at(0x4200b345);
    if (zero())
        goto three;
    at(0x4200b34b);
    sub(ax, 1);
    at(0x4200b34e);
    if (zero())
        goto four;

    at(0x4200b354);
    set(dx, slot(12));
    at(0x4200b357);
    set(si, slot(8));
    at(0x4200b35a);
    push(bx);
    at(0x4200b35b);
    immediate(0x20);
    at(0x4200b35d);
    pop(bx);
    at(0x4200b35e);
    goto check_block;

block:
    // The eight DWORDs are tested in source order. The fifth block
    // loads both bytes again when its DWORD comparison fails.
    if (op.different(0x4200b363, 0, Layout::First))
        goto result;
    if (op.different(0x4200b3f3, 4, Layout::Regular))
        goto result;
    if (op.different(0x4200b486, 8, Layout::Regular))
        goto result;
    if (op.different(0x4200b519, 12, Layout::Regular))
        goto result;
    if (op.different(0x4200b5ac, 16, Layout::Reload))
        goto result;
    if (op.different(0x4200b640, 20, Layout::Regular))
        goto result;
    if (op.different(0x4200b6d3, 24, Layout::Regular))
        goto result;
    if (op.different(0x4200b766, 28, Layout::Regular))
        goto result;
    at(0x4200b7f9);
    op.combine(si, bx, true);
    at(0x4200b7fb);
    op.combine(dx, bx, true);
    at(0x4200b7fd);
    op.combine(di, bx, false);
check_block:
    at(0x4200b7ff);
    op.compare_length();
    at(0x4200b801);
    if (!(flags.read(cf) & cf))
        goto block;

    // For a short suffix the two pointers first move to the end.
    // The checked table selects one of four chains with negative offsets.
    at(0x4200b807);
    op.combine(si, di, true);
    at(0x4200b809);
    op.combine(dx, di, true);
    at(0x4200b80b);
    switch (load(0x4200c919 + reg(di) * 4)) {
        case 0x4200bc06:
            goto tail0;
        case 0x4200c006:
            goto tail1;
        case 0x4200c42e:
            goto tail2;
        case 0x4200bfc2:
            goto tail3;
        case 0x4200bb87:
            goto tail4;
        case 0x4200bf72:
            goto tail5;
        case 0x4200c39b:
            goto tail6;
        case 0x4200c7b3:
            goto tail7;
        case 0x4200baf4:
            goto tail8;
        case 0x4200bedf:
            goto tail9;
        case 0x4200c308:
            goto tail10;
        case 0x4200c720:
            goto tail11;
        case 0x4200ba60:
            goto tail12;
        case 0x4200be4c:
            goto tail13;
        case 0x4200c275:
            goto tail14;
        case 0x4200c68d:
            goto tail15;
        case 0x4200b9cd:
            goto tail16;
        case 0x4200bdb9:
            goto tail17;
        case 0x4200c1e2:
            goto tail18;
        case 0x4200c5fa:
            goto tail19;
        case 0x4200b939:
            goto tail20;
        case 0x4200bd26:
            goto tail21;
        case 0x4200c14f:
            goto tail22;
        case 0x4200c567:
            goto tail23;
        case 0x4200b8a6:
            goto tail24;
        case 0x4200bc93:
            goto tail25;
        case 0x4200c0bc:
            goto tail26;
        case 0x4200c4d4:
            goto tail27;
        case 0x4200b812:
            goto tail28;
        case 0x4200bc10:
            goto tail29;
        case 0x4200c029:
            goto tail30;
        case 0x4200c441:
            goto tail31;
        default:
            throw Reject("unrecognized comparison tail");
    }

tail28:
    if (op.different(0x4200b812, 0u - 28, Layout::Reload))
        goto result;
tail24:
    if (op.different(0x4200b8a6, 0u - 24, Layout::Regular))
        goto result;
tail20:
    if (op.different(0x4200b939, 0u - 20, Layout::Reload))
        goto result;
tail16:
    if (op.different(0x4200b9cd, 0u - 16, Layout::Regular))
        goto result;
tail12:
    if (op.different(0x4200ba60, 0u - 12, Layout::Reload))
        goto result;
tail8:
    if (op.different(0x4200baf4, 0u - 8, Layout::Regular))
        goto result;
tail4:
    if (op.different(0x4200bb87, 0u - 4, Layout::Short))
        goto result;
tail0:
    at(0x4200bc06);
    clear(cx);
result:
    at(0x4200bc08);
    copy(ax, cx);
    at(0x4200bc0a);
    pop(bx);
    at(0x4200bc0b);
    goto finish;

tail29:
    if (op.different(0x4200bc10, 0u - 29, Layout::Short))
        goto result;
tail25:
    if (op.different(0x4200bc93, 0u - 25, Layout::Regular))
        goto result;
tail21:
    if (op.different(0x4200bd26, 0u - 21, Layout::Regular))
        goto result;
tail17:
    if (op.different(0x4200bdb9, 0u - 17, Layout::Regular))
        goto result;
tail13:
    if (op.different(0x4200be4c, 0u - 13, Layout::Regular))
        goto result;
tail9:
    if (op.different(0x4200bedf, 0u - 9, Layout::Regular))
        goto result;
tail5:
    at(0x4200bf72);
    set(ax, load(reg(si) - 5));
    at(0x4200bf75);
    compare_register_data(ax, dx, 0u - 5);
    at(0x4200bf78);
    if (zero())
        goto tail1;

last_five:
    // The seven-byte suffix shares the last five individual byte checks.
    // It enters here only after its first two bytes compare equal.
    at(0x4200bf7e);
    set(ax, load(reg(dx) - 5, 1));
    at(0x4200bf82);
    set(cx, load(reg(si) - 5, 1));
    at(0x4200bf86);
    op.combine(cx, ax, false);
    at(0x4200bf88);
    if (!zero()) {
        at(0x4200bf8a);
        clear(ax);
        at(0x4200bf8c);
        test(cx);
        at(0x4200bf8e);
        part(ax, U(!signed_le()), 8);
        at(0x4200bf91);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200bf98);
    test(cx);
    at(0x4200bf9a);
    if (!zero())
        goto result;
    at(0x4200bfa0);
    set(ax, load(reg(dx) - 4, 1));
    at(0x4200bfa4);
    set(cx, load(reg(si) - 4, 1));
    at(0x4200bfa8);
    op.combine(cx, ax, false);
    at(0x4200bfaa);
    if (!zero()) {
        at(0x4200bfac);
        clear(ax);
        at(0x4200bfae);
        test(cx);
        at(0x4200bfb0);
        part(ax, U(!signed_le()), 8);
        at(0x4200bfb3);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200bfba);
    test(cx);
    at(0x4200bfbc);
    if (!zero())
        goto result;
tail3:
    at(0x4200bfc2);
    set(ax, load(reg(dx) - 3, 1));
    at(0x4200bfc6);
    set(cx, load(reg(si) - 3, 1));
    at(0x4200bfca);
    op.combine(cx, ax, false);
    at(0x4200bfcc);
    if (!zero()) {
        at(0x4200bfce);
        clear(ax);
        at(0x4200bfd0);
        test(cx);
        at(0x4200bfd2);
        part(ax, U(!signed_le()), 8);
        at(0x4200bfd5);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200bfdc);
    test(cx);
    at(0x4200bfde);
    if (!zero())
        goto result;
last_two:
    at(0x4200bfe4);
    set(ax, load(reg(dx) - 2, 1));
    at(0x4200bfe8);
    set(cx, load(reg(si) - 2, 1));
    at(0x4200bfec);
    op.combine(cx, ax, false);
    at(0x4200bfee);
    if (!zero()) {
        at(0x4200bff0);
        clear(ax);
        at(0x4200bff2);
        test(cx);
        at(0x4200bff4);
        part(ax, U(!signed_le()), 8);
        at(0x4200bff7);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200bffe);
    test(cx);
    at(0x4200c000);
    if (!zero())
        goto result;
tail1:
    at(0x4200c006);
    set(ax, load(reg(dx) - 1, 1));
    at(0x4200c00a);
    set(cx, load(reg(si) - 1, 1));
    at(0x4200c00e);
    op.combine(cx, ax, false);
    at(0x4200c010);
    if (zero())
        goto result;
    at(0x4200c016);
    clear(ax);
    at(0x4200c018);
    test(cx);
    at(0x4200c01a);
    part(ax, U(!signed_le()), 8);
    at(0x4200c01d);
    set(cx, reg(ax) * 2 - 1);
    at(0x4200c024);
    goto result;

tail30:
    if (op.different(0x4200c029, 0u - 30, Layout::Regular))
        goto result;
tail26:
    if (op.different(0x4200c0bc, 0u - 26, Layout::Regular))
        goto result;
tail22:
    if (op.different(0x4200c14f, 0u - 22, Layout::Regular))
        goto result;
tail18:
    if (op.different(0x4200c1e2, 0u - 18, Layout::Regular))
        goto result;
tail14:
    if (op.different(0x4200c275, 0u - 14, Layout::Regular))
        goto result;
tail10:
    if (op.different(0x4200c308, 0u - 10, Layout::Regular))
        goto result;
tail6:
    if (op.different(0x4200c39b, 0u - 6, Layout::Regular))
        goto result;

tail2:
    // A two-byte suffix starts with a single word comparison. On a
    // mismatch the two byte reads are repeated individually.
    at(0x4200c42e);
    part(ax, load(reg(si) - 2, 2), 16);
    at(0x4200c432);
    compare_unit(dx, 0u - 2, ax, false);
    at(0x4200c436);
    if (zero())
        goto tail0;
    at(0x4200c43c);
    goto last_two;

tail31:
    if (op.different(0x4200c441, 0u - 31, Layout::Regular))
        goto result;
tail27:
    if (op.different(0x4200c4d4, 0u - 27, Layout::Regular))
        goto result;
tail23:
    if (op.different(0x4200c567, 0u - 23, Layout::Regular))
        goto result;
tail19:
    if (op.different(0x4200c5fa, 0u - 19, Layout::Regular))
        goto result;
tail15:
    if (op.different(0x4200c68d, 0u - 15, Layout::Regular))
        goto result;
tail11:
    if (op.different(0x4200c720, 0u - 11, Layout::Regular))
        goto result;
tail7:
    at(0x4200c7b3);
    set(ax, load(reg(si) - 7));
    at(0x4200c7b6);
    compare_register_data(ax, dx, 0u - 7);
    at(0x4200c7b9);
    if (zero())
        goto tail3;
    at(0x4200c7bf);
    set(ax, load(reg(dx) - 7, 1));
    at(0x4200c7c3);
    set(cx, load(reg(si) - 7, 1));
    at(0x4200c7c7);
    op.combine(cx, ax, false);
    at(0x4200c7c9);
    if (!zero()) {
        at(0x4200c7cb);
        clear(ax);
        at(0x4200c7cd);
        test(cx);
        at(0x4200c7cf);
        part(ax, U(!signed_le()), 8);
        at(0x4200c7d2);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200c7d9);
    test(cx);
    at(0x4200c7db);
    if (!zero())
        goto result;
    at(0x4200c7e1);
    set(cx, load(reg(si) - 6, 1));
    at(0x4200c7e5);
    set(ax, load(reg(dx) - 6, 1));
    at(0x4200c7e9);
    op.combine(cx, ax, false);
    at(0x4200c7eb);
    if (!zero()) {
        at(0x4200c7ed);
        clear(ax);
        at(0x4200c7ef);
        test(cx);
        at(0x4200c7f1);
        part(ax, U(!signed_le()), 8);
        at(0x4200c7f4);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200c7fb);
    test(cx);
    at(0x4200c7fd);
    if (!zero())
        goto result;
    at(0x4200c803);
    goto last_five;

four:
    // For direct lengths 2 through 4, EDX points to the left buffer
    // and ESI to the right. All four short paths share the last SUB.
    at(0x4200c808);
    set(dx, slot(8));
    at(0x4200c80b);
    set(si, slot(12));
    at(0x4200c80e);
    set(cx, load(reg(dx), 1));
    at(0x4200c811);
    set(ax, load(reg(si), 1));
    at(0x4200c814);
    op.combine(cx, ax, false);
    at(0x4200c816);
    if (!zero()) {
        at(0x4200c818);
        clear(ax);
        at(0x4200c81a);
        test(cx);
        at(0x4200c81c);
        part(ax, U(!signed_le()), 8);
        at(0x4200c81f);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200c826);
    test(cx);
    at(0x4200c828);
    if (!zero())
        goto small_result;
    at(0x4200c82a);
    set(cx, load(reg(dx) + 1, 1));
    at(0x4200c82e);
    set(ax, load(reg(si) + 1, 1));
    at(0x4200c832);
    op.combine(cx, ax, false);
    at(0x4200c834);
    if (!zero()) {
        at(0x4200c836);
        clear(ax);
        at(0x4200c838);
        test(cx);
        at(0x4200c83a);
        part(ax, U(!signed_le()), 8);
        at(0x4200c83d);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200c844);
    test(cx);
    at(0x4200c846);
    if (!zero())
        goto small_result;
    at(0x4200c848);
    set(cx, load(reg(dx) + 2, 1));
    at(0x4200c84c);
    set(ax, load(reg(si) + 2, 1));
    at(0x4200c850);
    op.combine(cx, ax, false);
    at(0x4200c852);
    if (!zero()) {
        at(0x4200c854);
        clear(ax);
        at(0x4200c856);
        test(cx);
        at(0x4200c858);
        part(ax, U(!signed_le()), 8);
        at(0x4200c85b);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200c862);
    test(cx);
    at(0x4200c864);
    if (!zero())
        goto small_result;
    at(0x4200c866);
    set(cx, load(reg(dx) + 3, 1));
    at(0x4200c86a);
    set(ax, load(reg(si) + 3, 1));
final_byte:
    at(0x4200c86e);
    op.combine(cx, ax, false);
    at(0x4200c870);
    if (zero())
        goto small_result;
    at(0x4200c872);
    clear(ax);
    at(0x4200c874);
    test(cx);
    at(0x4200c876);
    part(ax, U(!signed_le()), 8);
    at(0x4200c879);
    set(cx, reg(ax) * 2 - 1);
small_result:
    at(0x4200c880);
    copy(ax, cx);
    at(0x4200c882);
    goto finish;

three:
    at(0x4200c887);
    set(dx, slot(8));
    at(0x4200c88a);
    set(si, slot(12));
    at(0x4200c88d);
    set(cx, load(reg(dx), 1));
    at(0x4200c890);
    set(ax, load(reg(si), 1));
    at(0x4200c893);
    op.combine(cx, ax, false);
    at(0x4200c895);
    if (!zero()) {
        at(0x4200c897);
        clear(ax);
        at(0x4200c899);
        test(cx);
        at(0x4200c89b);
        part(ax, U(!signed_le()), 8);
        at(0x4200c89e);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200c8a5);
    test(cx);
    at(0x4200c8a7);
    if (!zero())
        goto small_result;
    at(0x4200c8a9);
    set(cx, load(reg(dx) + 1, 1));
    at(0x4200c8ad);
    set(ax, load(reg(si) + 1, 1));
    at(0x4200c8b1);
    op.combine(cx, ax, false);
    at(0x4200c8b3);
    if (!zero()) {
        at(0x4200c8b5);
        clear(ax);
        at(0x4200c8b7);
        test(cx);
        at(0x4200c8b9);
        part(ax, U(!signed_le()), 8);
        at(0x4200c8bc);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200c8c3);
    test(cx);
    at(0x4200c8c5);
    if (!zero())
        goto small_result;
    at(0x4200c8c7);
    set(cx, load(reg(dx) + 2, 1));
    at(0x4200c8cb);
    set(ax, load(reg(si) + 2, 1));
    at(0x4200c8cf);
    goto final_byte;

two:
    at(0x4200c8d1);
    set(dx, slot(8));
    at(0x4200c8d4);
    set(si, slot(12));
    at(0x4200c8d7);
    set(cx, load(reg(dx), 1));
    at(0x4200c8da);
    set(ax, load(reg(si), 1));
    at(0x4200c8dd);
    op.combine(cx, ax, false);
    at(0x4200c8df);
    if (!zero()) {
        at(0x4200c8e1);
        clear(ax);
        at(0x4200c8e3);
        test(cx);
        at(0x4200c8e5);
        part(ax, U(!signed_le()), 8);
        at(0x4200c8e8);
        set(cx, reg(ax) * 2 - 1);
    }
    at(0x4200c8ef);
    test(cx);
    at(0x4200c8f1);
    if (!zero())
        goto small_result;
    at(0x4200c8f3);
    set(cx, load(reg(dx) + 1, 1));
    at(0x4200c8f7);
    set(ax, load(reg(si) + 1, 1));
    at(0x4200c8fb);
    goto final_byte;

one:
    at(0x4200c900);
    set(ax, slot(8));
    at(0x4200c903);
    set(cx, load(reg(ax), 1));
    at(0x4200c906);
    set(ax, slot(12));
    at(0x4200c909);
    set(ax, load(reg(ax), 1));
    at(0x4200c90c);
    goto final_byte;

empty:
    at(0x4200c911);
    clear(ax);
finish:
    at(0x4200c913);
    pop(di);
    at(0x4200c914);
    pop(si);
    at(0x4200c915);
    pop(bp);
    at(0x4200c916);
    ret(call);
}
} // namespace fc::text_detail
