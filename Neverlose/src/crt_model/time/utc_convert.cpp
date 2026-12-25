#include "utc_ops.hpp"

namespace fc::text_detail {
void NameEngine::split_year(const Call& call) const {
    prologue(0x42028579);
    at(0x4202857e);
    push(cx);
    at(0x4202857f);
    push(cx);
    at(0x42028580);
    set(ax, slot(8));
    at(0x42028583);
    set(cx, 0x1e13380);
    at(0x42028588);
    push(bx);
    at(0x42028589);
    push(si);
    at(0x4202858a);
    push(di);
    at(0x4202858b);
    set(bx, load(reg(ax)));
    at(0x4202858d);
    set(ax, load(reg(ax) + 4));
    at(0x42028590);
    immediate(0);
    at(0x42028592);
    push(cx);
    at(0x42028593);
    push(ax);
    at(0x42028594);
    push(bx);
    at(0x42028595);
    save(0u - 8, ax);
    child(0x42028598, 0x41da7d50);
    at(0x4202859d);
    copy(di, ax);
    at(0x4202859f);
    set(ax, reg(di) + 0x46);
    at(0x420285a2);
    push(ax);
    at(0x420285a3);
    save(0u - 4, ax);
    child(0x420285a6, 0x42028632);
    at(0x420285ab);
    pop(cx);
    // Subtract whole 365-day years and the additional leap days as
    // separate signed products. Publish both words before any correction.
    at(0x420285ac);
    set(cx, 0x15180);
    at(0x420285b1);
    utc_product(*this, cx);
    at(0x420285b3);
    copy(si, dx);
    at(0x420285b5);
    copy(cx, ax);
    at(0x420285b7);
    copy(ax, di);
    at(0x420285b9);
    set(dx, 0x1e13380);
    at(0x420285be);
    set(di, slot(0u - 8));
    at(0x420285c1);
    utc_product(*this, dx);
    at(0x420285c3);
    sub(bx, reg(ax));
    at(0x420285c5);
    utc_borrow(*this, di, dx);
    at(0x420285c7);
    sub(bx, reg(cx));
    at(0x420285c9);
    utc_borrow(*this, di, si);
    at(0x420285cb);
    set(si, slot(8));
    at(0x420285ce);
    write_from(si, 0, bx);
    at(0x420285d0);
    write_from(si, 4, di);
    at(0x420285d3);
    test(di);
    at(0x420285d5);
    if (!signed_le())
        goto resolved;
    at(0x420285d7);
    if (signed_less(*this))
        goto previous_year;
    at(0x420285d9);
    test(bx);
    at(0x420285db);
    if (!(flags.read(cf) & cf))
        goto resolved;
previous_year:
    // The high-word ADC has a zero operand, so only the incoming carry
    // is added. Neither the intervening load nor the store changes CF.
    at(0x420285dd);
    set(ax, 0x1e13380);
    at(0x420285e2);
    add(bx, reg(ax));
    at(0x420285e4);
    set(ax, slot(0u - 4));
    at(0x420285e7);
    write_from(si, 0, bx);
    at(0x420285e9);
    add(di, flags.read(cf) & cf);
    at(0x420285ec);
    sub(ax, 1, true);
    at(0x420285ed);
    push(ax);
    at(0x420285ee);
    write_from(si, 4, di);
    at(0x420285f1);
    save(0u - 4, ax);
    child(0x420285f4, 0x4200dc01);
    at(0x420285f9);
    pop(cx);
    at(0x420285fa);
    logical(low(ax), 8);
    at(0x420285fc);
    if (zero())
        goto corrected;
    at(0x420285fe);
    set(ax, slot(0xc));
    at(0x42028601);
    add(bx, 0x15180);
    at(0x42028607);
    write_from(si, 0, bx);
    at(0x42028609);
    add(di, flags.read(cf) & cf);
    at(0x4202860c);
    write_from(si, 4, di);
    at(0x4202860f);
    store(reg(ax), 1, 1);
corrected:
    at(0x42028612);
    set(si, slot(0u - 4));
finish:
    at(0x42028615);
    pop(di);
    at(0x42028616);
    copy(ax, si);
    at(0x42028618);
    pop(si);
    at(0x42028619);
    pop(bx);
    at(0x4202861a);
    leave();
    at(0x4202861b);
    ret(call);
    return;
resolved:
    at(0x4202861c);
    set(si, slot(0u - 4));
    at(0x4202861f);
    push(si);
    child(0x42028620, 0x4200dc01);
    at(0x42028625);
    pop(cx);
    at(0x42028626);
    logical(low(ax), 8);
    at(0x42028628);
    if (zero())
        goto finish;
    at(0x4202862a);
    set(cx, slot(0xc));
    at(0x4202862d);
    store(reg(cx), 1, 1);
    at(0x42028630);
    goto finish;
}

void NameEngine::utc_fields(const Call& call) const {
    prologue(0x4202866c);
    at(0x42028671);
    sub(sp, 0xc);
    at(0x42028674);
    push(si);
    at(0x42028675);
    set(si, slot(8));
    at(0x42028678);
    test(si);
    at(0x4202867a);
    if (!zero())
        goto initialize;
    runtime(0x4202867c, 0x42026fb4);
    at(0x42028681);
    immediate(0x16);
    at(0x42028683);
    pop(si);
    at(0x42028684);
    write_from(ax, 0, si);
    child(0x42028686, 0x42028cdf);
    at(0x4202868b);
    copy(ax, si);
    at(0x4202868d);
    goto return_status;
initialize:
    // The output is filled even for a null source or an invalid time.
    at(0x42028692);
    push(di);
    at(0x42028693);
    immediate(9);
    at(0x42028695);
    set(ax, full);
    logical(full);
    at(0x42028698);
    copy(di, si);
    at(0x4202869a);
    pop(cx);
    at(0x4202869b);
    utc_fill(*this);
    at(0x4202869d);
    set(di, slot(0xc));
    at(0x420286a0);
    test(di);
    at(0x420286a2);
    if (!zero())
        goto bounds;
    runtime(0x420286a4, 0x42026fb4);
    at(0x420286a9);
    immediate(0x16);
    at(0x420286ab);
    pop(si);
    at(0x420286ac);
    write_from(ax, 0, si);
    child(0x420286ae, 0x42028cdf);
    at(0x420286b3);
    goto invalid;
bounds:
    at(0x420286b5);
    set(cx, load(reg(di) + 4));
    at(0x420286b8);
    set(ax, load(reg(di)));
    at(0x420286ba);
    save(0u - 0xc, ax);
    at(0x420286bd);
    save(0u - 8, cx);
    at(0x420286c0);
    compare(reg(cx), full);
    at(0x420286c3);
    if (!signed_le())
        goto upper_bound;
    at(0x420286c5);
    if (signed_less(*this))
        goto out_of_range;
    at(0x420286c7);
    compare(reg(ax), 0xffff5740u);
    at(0x420286cc);
    if (flags.read(cf) & cf)
        goto out_of_range;
upper_bound:
    at(0x420286ce);
    immediate(7);
    at(0x420286d0);
    pop(dx);
    at(0x420286d1);
    compare(reg(cx), reg(dx));
    at(0x420286d3);
    if (signed_less(*this))
        goto convert;
    at(0x420286d5);
    if (!signed_le())
        goto out_of_range;
    at(0x420286d7);
    compare(reg(ax), 0x9358efdfu);
    at(0x420286dc);
    if (!above())
        goto convert;
out_of_range:
    runtime(0x420286de, 0x42026fb4);
    at(0x420286e3);
    immediate(0x16);
    at(0x420286e5);
    pop(si);
    at(0x420286e6);
    write_from(ax, 0, si);
invalid:
    at(0x420286e8);
    copy(ax, si);
    at(0x420286ea);
    goto restore_di;
convert:
    at(0x420286ef);
    push(bx);
    at(0x420286f0);
    set(ax, reg(bp) - 1);
    at(0x420286f3);
    store(reg(bp) - 1, 0, 1, true);
    at(0x420286f7);
    push(ax);
    at(0x420286f8);
    set(ax, reg(bp) - 0xc);
    at(0x420286fb);
    push(ax);
    child(0x420286fc, 0x42028579);
    at(0x42028701);
    set(bx, slot(0u - 0xc));
    at(0x42028704);
    pop(cx);
    at(0x42028705);
    pop(cx);
    at(0x42028706);
    immediate(0);
    at(0x42028708);
    write_from(si, 0x14, ax);
    at(0x4202870b);
    set(ax, 0x15180);
    at(0x42028710);
    push(ax);
    at(0x42028711);
    push_slot(0u - 8);
    at(0x42028714);
    push(bx);
    child(0x42028715, 0x41da7d50);
    at(0x4202871a);
    copy(cx, ax);
    at(0x4202871c);
    set(dx, 0x15180);
    at(0x42028721);
    utc_product(*this, dx);
    at(0x42028723);
    write_from(si, 0x1c, cx);
    at(0x42028726);
    sub(bx, reg(ax));
    at(0x42028728);
    set(ax, slot(0u - 8));
    at(0x4202872b);
    utc_borrow(*this, ax, dx);
    at(0x4202872d);
    cmp_byte(slot(0u - 1, 1));
    at(0x42028731);
    save(0u - 8, ax);
    at(0x42028734);
    set(dx, 0x42166104);
    at(0x42028739);
    if (!zero())
        goto month;
    at(0x4202873b);
    set(dx, 0x421660d0);
month:
    at(0x42028740);
    clear(ax);
    at(0x42028742);
    add(ax, 1, true);
    at(0x42028743);
    compare_data_register(dx, 4, cx);
    at(0x42028746);
    if (!signed_less(*this))
        goto month_found;
next_month:
    at(0x42028748);
    add(ax, 1, true);
    at(0x42028749);
    utc_month_end(*this, false);
    at(0x4202874c);
    if (signed_less(*this))
        goto next_month;
month_found:
    at(0x4202874e);
    sub(ax, 1, true);
    at(0x4202874f);
    write_from(si, 0x10, ax);
    at(0x42028752);
    immediate(0);
    at(0x42028754);
    utc_month_end(*this, true);
    at(0x42028757);
    set(ax, 0x15180);
    at(0x4202875c);
    push(ax);
    at(0x4202875d);
    write_from(si, 0xc, cx);
    // Weekday uses the original time, reloaded after the date stores.
    at(0x42028760);
    push_data(di, 4);
    at(0x42028763);
    push_data(di, 0);
    child(0x42028765, 0x41da7d50);
    at(0x4202876a);
    immediate(7);
    at(0x4202876c);
    add(ax, 4);
    at(0x4202876f);
    set(di, slot(0u - 8));
    at(0x42028772);
    pop(cx);
    at(0x42028773);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x42028774);
    utc_weekday(*this);
    at(0x42028776);
    immediate(0);
    at(0x42028778);
    set(ax, 0xe10);
    at(0x4202877d);
    write_from(si, 0x18, dx);
    at(0x42028780);
    push(ax);
    at(0x42028781);
    push(di);
    at(0x42028782);
    push(bx);
    child(0x42028783, 0x41da7d50);
    at(0x42028788);
    set(cx, 0xe10);
    at(0x4202878d);
    write_from(si, 8, ax);
    at(0x42028790);
    utc_product(*this, cx);
    at(0x42028792);
    immediate(0);
    at(0x42028794);
    sub(bx, reg(ax));
    at(0x42028796);
    immediate(0x3c);
    at(0x42028798);
    utc_borrow(*this, di, dx);
    at(0x4202879a);
    push(di);
    at(0x4202879b);
    push(bx);
    child(0x4202879c, 0x41da7d50);
    at(0x420287a1);
    and_data(reg(si) + 0x20, 0);
    at(0x420287a5);
    write_from(si, 4, ax);
    at(0x420287a8);
    utc_minutes(*this);
    at(0x420287ab);
    sub(bx, reg(ax));
    at(0x420287ad);
    clear(ax);
    at(0x420287af);
    write_from(si, 0, bx);
    at(0x420287b1);
    pop(bx);
restore_di:
    at(0x420287b2);
    pop(di);
return_status:
    at(0x420287b3);
    pop(si);
    at(0x420287b4);
    leave();
    at(0x420287b5);
    ret(call);
}
} // namespace fc::text_detail
