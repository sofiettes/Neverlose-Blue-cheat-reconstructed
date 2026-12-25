#include "names.hpp"

namespace fc::text_detail {
void NameEngine::legacy_code(const Call& call) const {
    prologue(0x4204ea5a);
    at(0x4204ea5f);
    push(cx);
    at(0x4204ea60);
    set(cx, slot(8));
    at(0x4204ea63);
    push(si);
    at(0x4204ea64);
    push(di);
    at(0x4204ea65);
    test(cx);
    at(0x4204ea67);
    if (zero())
        goto ansi;
    at(0x4204ea6d);
    clear(ax);
    at(0x4204ea6f);
    compare_unit(cx, 0, ax, true);
    at(0x4204ea72);
    if (zero())
        goto ansi;

    // The pairwise comparisons stop on either half of a wide pair. Only
    // the second half advances the pointers, even when it contains NUL.
    at(0x4204ea78);
    set(si, 0x421a9870);
    at(0x4204ea7d);
    copy(dx, cx);
    do {
        at(0x4204ea7f);
        part(di, load(reg(dx), 2), 16);
        at(0x4204ea82);
        compare_unit(si, 0, di, false);
        at(0x4204ea85);
        if (!zero())
            goto ansi_mismatch;
        at(0x4204ea87);
        logical(word(di), 16);
        at(0x4204ea8a);
        if (zero())
            break;
        at(0x4204ea8c);
        part(di, load(reg(dx) + 2, 2), 16);
        at(0x4204ea90);
        compare_unit(si, 2, di, false);
        at(0x4204ea94);
        if (!zero())
            goto ansi_mismatch;
        at(0x4204ea96);
        add(dx, 4);
        at(0x4204ea99);
        add(si, 4);
        at(0x4204ea9c);
        logical(word(di), 16);
        at(0x4204ea9f);
    } while (!zero());
    at(0x4204eaa1);
    copy(dx, ax);
    at(0x4204eaa3);
    goto ansi_result;
ansi_mismatch:
    at(0x4204eaa5);
    borrow_mask(dx);
    at(0x4204eaa7);
    set(dx, reg(dx) | 1u);
    logical(reg(dx));
ansi_result:
    at(0x4204eaaa);
    test(dx);
    at(0x4204eaac);
    if (zero())
        goto ansi;
    at(0x4204eaae);
    set(si, 0x421a9868);
    at(0x4204eab3);
    copy(dx, cx);
    do {
        at(0x4204eab5);
        part(di, load(reg(dx), 2), 16);
        at(0x4204eab8);
        compare_unit(si, 0, di, false);
        at(0x4204eabb);
        if (!zero())
            goto oem_mismatch;
        at(0x4204eabd);
        logical(word(di), 16);
        at(0x4204eac0);
        if (zero())
            goto oem_result;
        at(0x4204eac2);
        part(di, load(reg(dx) + 2, 2), 16);
        at(0x4204eac6);
        compare_unit(si, 2, di, false);
        at(0x4204eaca);
        if (!zero())
            goto oem_mismatch;
        at(0x4204eacc);
        add(dx, 4);
        at(0x4204eacf);
        add(si, 4);
        at(0x4204ead2);
        logical(word(di), 16);
        at(0x4204ead5);
    } while (!zero());
    at(0x4204ead7);
    goto oem_result;
oem_mismatch:
    at(0x4204ead9);
    borrow_mask(ax);
    at(0x4204eadb);
    set(ax, reg(ax) | 1u);
    logical(reg(ax));
oem_result:
    at(0x4204eade);
    test(ax);
    at(0x4204eae0);
    if (!zero())
        goto numeric;
    at(0x4204eae2);
    immediate(2);
    at(0x4204eae4);
    set(ax, reg(bp) - 4);
    at(0x4204eae7);
    push(ax);
    at(0x4204eae8);
    set(ax, slot(12));
    at(0x4204eaeb);
    immediate(0x2000000b);
    at(0x4204eaf0);
    push_data(ax, 8);
    indirect(0x4204eaf3, 0x421b8df0);
    at(0x4204eaf9);
    test(ax);
    at(0x4204eafb);
    if (zero())
        goto fail;
    at(0x4204eafd);
    set(ax, slot(0u - 4));
    at(0x4204eb00);
    goto done;
numeric:
    at(0x4204eb02);
    push(cx);
    child(0x4204eb03, 0x4202ffbe);
    at(0x4204eb08);
    pop(cx);
    at(0x4204eb09);
    goto done;
ansi:
    at(0x4204eb0b);
    immediate(2);
    at(0x4204eb0d);
    set(ax, reg(bp) - 4);
    at(0x4204eb10);
    push(ax);
    at(0x4204eb11);
    set(ax, slot(12));
    at(0x4204eb14);
    immediate(0x20001004);
    at(0x4204eb19);
    push_data(ax, 8);
    indirect(0x4204eb1c, 0x421b8df0);
    at(0x4204eb22);
    test(ax);
    at(0x4204eb24);
    if (!zero())
        goto ansi_value;
fail:
    at(0x4204eb26);
    clear(ax);
    at(0x4204eb28);
    goto done;
ansi_value:
    at(0x4204eb2a);
    set(ax, slot(0u - 4));
    at(0x4204eb2d);
    test(ax);
    at(0x4204eb2f);
    if (!zero())
        goto done;
    indirect(0x4204eb31, 0x421b8d88);
done:
    at(0x4204eb37);
    pop(di);
    at(0x4204eb38);
    pop(si);
    at(0x4204eb39);
    leave();
    at(0x4204eb3a);
    ret(call);
}
} // namespace fc::text_detail
