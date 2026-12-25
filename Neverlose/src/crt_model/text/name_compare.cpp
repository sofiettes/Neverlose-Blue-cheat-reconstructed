#include "names.hpp"

namespace fc::text_detail {
void NameEngine::compare_names(const Call& call) const {
    prologue(0x42049d0f);
    at(0x42049d14);
    compare(load(0x42528708), 0);
    at(0x42049d1b);
    push(si);
    at(0x42049d1c);
    if (!zero())
        goto localized;

    // The default path checks both pointers even when the count is zero.
    at(0x42049d1e);
    compare(slot(8), 0);
    at(0x42049d22);
    if (!zero())
        goto second;
invalid:
    runtime(0x42049d24, 0x42026fb4);
    at(0x42049d29);
    store(reg(ax), 0x16);
    child(0x42049d2f, 0x42028cdf);
    at(0x42049d34);
    set(ax, 0x7fffffffu);
    at(0x42049d39);
    goto finish;
second:
    at(0x42049d3b);
    compare(slot(0xc), 0);
    at(0x42049d3f);
    if (zero())
        goto invalid;
    at(0x42049d41);
    set(si, 0x7fffffffu);
    at(0x42049d46);
    compare(slot(0x10), reg(si));
    at(0x42049d49);
    if (!above())
        goto ascii;
    runtime(0x42049d4b, 0x42026fb4);
    at(0x42049d50);
    store(reg(ax), 0x16);
    child(0x42049d56, 0x42028cdf);
    at(0x42049d5b);
    copy(ax, si);
    at(0x42049d5d);
    goto finish;
localized:
    at(0x42049d66);
    immediate(0);
    at(0x42049d68);
    push_slot(0x10);
    at(0x42049d6b);
    push_slot(0xc);
    at(0x42049d6e);
    push_slot(8);
    child(0x42049d71, 0x42049d7c);
    at(0x42049d76);
    add(sp, 0x10);
finish:
    at(0x42049d79);
    pop(si);
    at(0x42049d7a);
    pop(bp);
    at(0x42049d7b);
    ret(call);
    return;
ascii:
    at(0x42049d5f);
    pop(si);
    at(0x42049d60);
    pop(bp);
    at(0x42049d61);
    return bounded_ascii(call);
}

void NameEngine::compare_names_locale(const Call& call) const {
    prologue(0x42049d7c);
    at(0x42049d81);
    sub(sp, 0x10);
    at(0x42049d84);
    push(di);
    at(0x42049d85);
    set(di, slot(0x10));
    at(0x42049d88);
    test(di);
    at(0x42049d8a);
    if (!zero())
        goto first;
    at(0x42049d8c);
    clear(ax);
    at(0x42049d8e);
    goto finish;
first:
    at(0x42049d93);
    compare(slot(8), 0);
    at(0x42049d97);
    if (!zero())
        goto second;
invalid:
    runtime(0x42049d99, 0x42026fb4);
    at(0x42049d9e);
    store(reg(ax), 0x16);
    child(0x42049da4, 0x42028cdf);
    at(0x42049da9);
    set(ax, 0x7fffffffu);
    at(0x42049dae);
    goto finish;
second:
    at(0x42049db3);
    compare(slot(0xc), 0);
    at(0x42049db7);
    if (zero())
        goto invalid;
    at(0x42049db9);
    push(si);
    at(0x42049dba);
    set(si, 0x7fffffffu);
    at(0x42049dbf);
    compare(reg(di), reg(si));
    at(0x42049dc1);
    if (!above())
        goto acquire;
    runtime(0x42049dc3, 0x42026fb4);
    at(0x42049dc8);
    store(reg(ax), 0x16);
    child(0x42049dce, 0x42028cdf);
    at(0x42049dd3);
    goto result;
acquire:
    at(0x42049dd5);
    push_slot(0x14);
    at(0x42049dd8);
    set(cx, reg(bp) - 0x10);
    runtime(0x42049ddb, 0x4200d7bb);
    at(0x42049de0);
    set(ax, slot(0u - 0xc));
    at(0x42049de3);
    push(di);
    at(0x42049de4);
    push_slot(0xc);
    at(0x42049de7);
    set(ax, load(reg(ax) + 0xa4));
    at(0x42049ded);
    test(ax);
    at(0x42049def);
    if (!zero())
        goto localized;
    at(0x42049df1);
    push_slot(8);
    child(0x42049df4, 0x4202e0a7);
    at(0x42049df9);
    add(sp, 0xc);
    at(0x42049dfc);
    copy(si, ax);
    at(0x42049dfe);
    goto release;
localized:
    // The comparator uses one-based ordering codes. On zero,
    // set the error slot and keep the original INT_MAX result.
    at(0x42049e00);
    push(di);
    at(0x42049e01);
    push_slot(8);
    at(0x42049e04);
    immediate(0x1001);
    at(0x42049e09);
    push(ax);
    collation_step(0x42049e0a, 0x42051610);
    at(0x42049e0f);
    add(sp, 0x18);
    at(0x42049e12);
    test(ax);
    at(0x42049e14);
    if (!zero())
        goto ordering;
    runtime(0x42049e16, 0x42026fb4);
    at(0x42049e1b);
    store(reg(ax), 0x16);
    at(0x42049e21);
    goto release;
ordering:
    at(0x42049e23);
    set(si, reg(ax) - 2);
release:
    at(0x42049e26);
    cmp_byte(slot(0u - 4, 1));
    at(0x42049e2a);
    if (zero())
        goto result;
    at(0x42049e2c);
    set(cx, slot(0u - 0x10));
    at(0x42049e2f);
    and_data(reg(cx) + 0x350, 0xfffffffdu);
result:
    at(0x42049e36);
    copy(ax, si);
    at(0x42049e38);
    pop(si);
finish:
    at(0x42049e39);
    pop(di);
    at(0x42049e3a);
    leave();
    at(0x42049e3b);
    ret(call);
}
} // namespace fc::text_detail
