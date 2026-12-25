#include "names.hpp"

namespace fc::text_detail {
namespace {
void scale_seconds(const Integer& m, R dst, std::int32_t factor) {
    const auto value = std::bit_cast<std::int32_t>(m.reg(ax));
    const auto product = std::int64_t(value) * factor;
    const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
    m.set(dst, U(product));
    m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | sf | zf});
}

void compare_saved(const NameEngine& m, R src, U offset, bool memory_first) {
    const auto address = m.cpu.reg(bp), value = m.cpu.reg(src);
    const U frame = address.read(), unit = value.read_masked(0xffff);
    const U prior = m.load(frame + offset, 2, true);
    if (memory_first)
        m.cmp16(prior, unit);
    else
        m.cmp16(unit, prior);
}
} // namespace

void NameEngine::zone_name(const Call& call) const {
    prologue(0x420405aa);
    at(0x420405af);
    push_slot(0x14);
    at(0x420405b2);
    push_slot(8);
    at(0x420405b5);
    immediate(0x40);
    at(0x420405b7);
    push_slot(0xc);
    child(0x420405ba, 0x4204d88d);
    at(0x420405bf);
    add(sp, 0x10);
    at(0x420405c2);
    test(ax);
    at(0x420405c4);
    if (!zero())
        goto bad_name;
    // The wrapper converts the requested number of UTF-16 units even
    // when the copied name itself ended earlier.
    at(0x420405c6);
    push(ax);
    at(0x420405c7);
    push(ax);
    at(0x420405c8);
    immediate(0x3f);
    at(0x420405ca);
    push_slot(0x10);
    at(0x420405cd);
    push_slot(0x14);
    at(0x420405d0);
    push_slot(0xc);
    at(0x420405d3);
    push(ax);
    runtime(0x420405d4, 0x4202baae);
    at(0x420405d9);
    push(ax);
    child(0x420405da, 0x4203d982);
    at(0x420405df);
    add(sp, 0x20);
    at(0x420405e2);
    pop(bp);
    at(0x420405e3);
    ret(call);
    return;
bad_name:
    at(0x420405e4);
    clear(ax);
    at(0x420405e6);
    push(ax);
    at(0x420405e7);
    push(ax);
    at(0x420405e8);
    push(ax);
    at(0x420405e9);
    push(ax);
    at(0x420405ea);
    push(ax);
    terminal(0x420405eb, 0x420405f0);
}

void NameEngine::parse_zone(const Call& call) const {
    prologue(0x420405f1);
    at(0x420405f6);
    sub(sp, 0x1c);
    at(0x420405f9);
    push(bx);
    at(0x420405fa);
    push(si);
    at(0x420405fb);
    push(di);
    child(0x420405fc, 0x42040221);
    at(0x42040601);
    copy(bx, ax);
    at(0x42040603);
    save(0u - 0x10, bx);
    child(0x42040606, 0x420402ab);
    at(0x4204060b);
    save(0u - 0x14, ax);
    // Validate the output locations through the two CRT accessors.
    at(0x4204060e);
    clear(si);
    at(0x42040610);
    set(ax, reg(bp) - 4);
    at(0x42040613);
    save(0u - 0x18, si);
    at(0x42040616);
    push(ax);
    at(0x42040617);
    save(0u - 4, si);
    at(0x4204061a);
    save(0u - 8, si);
    child(0x4204061d, 0x4204027f);
    at(0x42040622);
    pop(cx);
    at(0x42040623);
    test(ax);
    at(0x42040625);
    if (!zero())
        goto report_error;
    at(0x4204062b);
    set(ax, reg(bp) - 8);
    at(0x4204062e);
    push(ax);
    child(0x4204062f, 0x42040227);
    at(0x42040634);
    pop(cx);
    at(0x42040635);
    test(ax);
    at(0x42040637);
    if (!zero())
        goto report_error;
    // Compare against the previous string two units at a time.
    at(0x4204063d);
    set(ax, load(0x425288c4));
    at(0x42040642);
    set(di, slot(8));
    at(0x42040645);
    test(ax);
    at(0x42040647);
    if (zero())
        goto measure;
    at(0x42040649);
    copy(cx, di);
compare_pair:
    at(0x4204064b);
    part(dx, load(reg(cx), 2), 16);
    at(0x4204064e);
    compare_unit(ax, 0, dx, false);
    at(0x42040651);
    if (!zero())
        goto different;
    at(0x42040653);
    logical(word(dx), 16);
    at(0x42040656);
    if (zero())
        goto matched;
    at(0x42040658);
    part(dx, load(reg(cx) + 2, 2), 16);
    at(0x4204065c);
    compare_unit(ax, 2, dx, false);
    at(0x42040660);
    if (!zero())
        goto different;
    at(0x42040662);
    add(cx, 4);
    at(0x42040665);
    add(ax, 4);
    at(0x42040668);
    logical(word(dx), 16);
    at(0x4204066b);
    if (!zero())
        goto compare_pair;
matched:
    at(0x4204066d);
    copy(ax, si);
    at(0x4204066f);
    goto test_match;
different:
    at(0x42040671);
    borrow_mask(ax);
    at(0x42040673);
    set(ax, reg(ax) | 1);
    logical(reg(ax));
test_match:
    at(0x42040676);
    test(ax);
    at(0x42040678);
    if (zero())
        goto finish;
measure:
    // Allocate the replacement before releasing the old text.
    at(0x4204067a);
    copy(cx, di);
    at(0x4204067c);
    set(dx, reg(cx) + 2);
length:
    at(0x4204067f);
    part(ax, load(reg(cx), 2), 16);
    at(0x42040682);
    add(cx, 2);
    at(0x42040685);
    cmp16(word(ax), word(si));
    at(0x42040688);
    if (!zero())
        goto length;
    at(0x4204068a);
    sub(cx, reg(dx));
    at(0x4204068c);
    sar1(cx);
    at(0x4204068e);
    set(ax, reg(cx) * 2 + 2);
    at(0x42040695);
    push(ax);
    runtime(0x42040696, 0x4203d872);
    at(0x4204069b);
    copy(si, ax);
    at(0x4204069d);
    pop(cx);
    at(0x4204069e);
    test(si);
    at(0x420406a0);
    if (!zero())
        goto replace;
release:
    at(0x420406a2);
    clear(ax);
    at(0x420406a4);
    push(ax);
    runtime(0x420406a5, 0x4203d838);
    at(0x420406aa);
    pop(cx);
finish:
    at(0x420406ab);
    pop(di);
    at(0x420406ac);
    pop(si);
    at(0x420406ad);
    pop(bx);
    at(0x420406ae);
    leave();
    at(0x420406af);
    ret(call);
    return;
replace:
    at(0x420406b0);
    push_absolute(0x425288c4);
    runtime(0x420406b6, 0x4203d838);
    at(0x420406bb);
    pop(cx);
    // Publish the new pointer and remeasure the input before copying.
    at(0x420406bc);
    copy(cx, di);
    at(0x420406be);
    store(0x425288c4, reg(si));
    at(0x420406c4);
    set(dx, reg(cx) + 2);
copy_length:
    at(0x420406c7);
    part(ax, load(reg(cx), 2), 16);
    at(0x420406ca);
    add(cx, 2);
    at(0x420406cd);
    compare_saved(*this, ax, 0u - 0x18, false);
    at(0x420406d1);
    if (!zero())
        goto copy_length;
    at(0x420406d3);
    sub(cx, reg(dx));
    at(0x420406d5);
    sar1(cx);
    at(0x420406d7);
    push(di);
    at(0x420406d8);
    set(ax, reg(cx) + 1);
    at(0x420406db);
    push(ax);
    at(0x420406dc);
    push(si);
    child(0x420406dd, 0x4203f854);
    at(0x420406e2);
    add(sp, 0xc);
    at(0x420406e5);
    test(ax);
    at(0x420406e7);
    if (!zero())
        goto copy_failed;
    // Clear both names in both encodings. The four fill calls leave their
    // arguments in place until the first name has been copied.
    at(0x420406ed);
    set(si, slot(0u - 0x14));
    at(0x420406f0);
    immediate(0x80);
    at(0x420406f5);
    push(ax);
    at(0x420406f6);
    push_data(si, 0);
    child(0x420406f8, 0x4200cf20);
    at(0x420406fd);
    immediate(0x80);
    at(0x42040702);
    clear(ax);
    at(0x42040704);
    push(ax);
    at(0x42040705);
    push_data(si, 4);
    child(0x42040708, 0x4200cf20);
    at(0x4204070d);
    immediate(0x40);
    at(0x4204070f);
    clear(ax);
    at(0x42040711);
    push(ax);
    at(0x42040712);
    push_data(bx, 0);
    child(0x42040714, 0x4200cf20);
    at(0x42040719);
    immediate(0x40);
    at(0x4204071b);
    clear(ax);
    at(0x4204071d);
    push(ax);
    at(0x4204071e);
    push_data(bx, 4);
    child(0x42040721, 0x4200cf20);
    at(0x42040726);
    immediate(3);
    at(0x42040728);
    push_data(bx, 0);
    at(0x4204072a);
    push_data(si, 0);
    at(0x4204072c);
    push(di);
    child(0x4204072d, 0x420405aa);
    at(0x42040732);
    add(sp, 0x40);
    // Consume at most three units without moving past the terminator.
    at(0x42040735);
    clear(cx);
    at(0x42040737);
    immediate(3);
    at(0x42040739);
    pop(ax);
skip_standard:
    at(0x4204073a);
    compare_unit(di, 0, cx, true);
    at(0x4204073d);
    if (zero())
        goto count_unit;
    at(0x4204073f);
    add(di, 2);
count_unit:
    at(0x42040742);
    sub(ax, 1);
    at(0x42040745);
    if (!zero())
        goto skip_standard;
    // Save the sign and skip a leading minus before reading the hours.
    at(0x42040747);
    set(ax, load(reg(di), 2));
    at(0x4204074a);
    copy(cx, ax);
    at(0x4204074c);
    immediate(0x2d);
    at(0x4204074e);
    save(0u - 0x1c, cx);
    at(0x42040751);
    pop(cx);
    at(0x42040752);
    cmp16(word(ax), word(cx));
    at(0x42040755);
    if (!zero())
        goto hours;
    at(0x42040757);
    add(di, 2);
hours:
    at(0x4204075a);
    immediate(0xa);
    at(0x4204075c);
    set(ax, reg(bp) - 0xc);
    at(0x4204075f);
    push(ax);
    at(0x42040760);
    push(di);
    child(0x42040761, 0x4202c8a0);
    at(0x42040766);
    add(sp, 0xc);
    at(0x42040769);
    scale_seconds(*this, si, 3600);
    at(0x4204076f);
    save(0u - 4, si);
scan_hours:
    // This scanner accepts a plus anywhere in the hour field. It ignores
    // the end pointer written by the decimal parser.
    at(0x42040772);
    set(cx, load(reg(di), 2));
    at(0x42040775);
    compare(reg(cx), 0x2b);
    at(0x42040778);
    if (zero())
        goto skip_hour_unit;
    at(0x4204077a);
    set(ax, reg(cx) - 0x30);
    at(0x4204077d);
    cmp16(word(ax), 9);
    at(0x42040781);
    if (above())
        goto minutes;
skip_hour_unit:
    at(0x42040783);
    add(di, 2);
    at(0x42040786);
    goto scan_hours;
minutes:
    at(0x42040788);
    immediate(0x3a);
    at(0x4204078a);
    pop(ax);
    at(0x4204078b);
    cmp16(word(cx), word(ax));
    at(0x4204078e);
    if (!zero())
        goto sign;
    at(0x42040794);
    immediate(0xa);
    at(0x42040796);
    set(ax, reg(bp) - 0xc);
    at(0x42040799);
    add(di, 2);
    at(0x4204079c);
    push(ax);
    at(0x4204079d);
    push(di);
    child(0x4204079e, 0x4202c8a0);
    at(0x420407a3);
    set(si, slot(0u - 4));
    at(0x420407a6);
    add(sp, 0xc);
    at(0x420407a9);
    scale_seconds(*this, ax, 60);
    at(0x420407ac);
    immediate(0x30);
    at(0x420407ae);
    pop(cx);
    at(0x420407af);
    add(si, reg(ax));
    at(0x420407b1);
    save(0u - 0x18, cx);
    at(0x420407b4);
    set(ax, load(reg(di), 2));
    at(0x420407b7);
    save(0u - 4, si);
    at(0x420407ba);
    copy(dx, ax);
    at(0x420407bc);
    cmp16(word(ax), word(cx));
    at(0x420407bf);
    if (flags.read(cf) & cf)
        goto seconds;
    at(0x420407c1);
    immediate(0x39);
    at(0x420407c3);
    copy(cx, ax);
    at(0x420407c5);
    pop(bx);
scan_minutes:
    at(0x420407c6);
    set(dx, word(cx));
    at(0x420407c9);
    cmp16(word(cx), word(bx));
    at(0x420407cc);
    if (above())
        goto restore_bytes;
    at(0x420407ce);
    add(di, 2);
    at(0x420407d1);
    set(ax, load(reg(di), 2));
    at(0x420407d4);
    copy(cx, ax);
    at(0x420407d6);
    copy(dx, ax);
    at(0x420407d8);
    compare_saved(*this, ax, 0u - 0x18, false);
    at(0x420407dc);
    if (!(flags.read(cf) & cf))
        goto scan_minutes;
restore_bytes:
    at(0x420407de);
    set(bx, slot(0u - 0x10));
seconds:
    at(0x420407e1);
    immediate(0x3a);
    at(0x420407e3);
    pop(ax);
    at(0x420407e4);
    cmp16(word(dx), word(ax));
    at(0x420407e7);
    if (!zero())
        goto sign;
    at(0x420407e9);
    immediate(0xa);
    at(0x420407eb);
    set(ax, reg(bp) - 0xc);
    at(0x420407ee);
    add(di, 2);
    at(0x420407f1);
    push(ax);
    at(0x420407f2);
    push(di);
    child(0x420407f3, 0x4202c8a0);
    at(0x420407f8);
    set(si, slot(0u - 4));
    at(0x420407fb);
    add(sp, 0xc);
    at(0x420407fe);
    add(si, reg(ax));
    at(0x42040800);
    set(ax, load(reg(di), 2));
    at(0x42040803);
    save(0u - 4, si);
    at(0x42040806);
    immediate(0x30);
    at(0x42040808);
    pop(dx);
    at(0x42040809);
    cmp16(word(ax), word(dx));
    at(0x4204080c);
    if (flags.read(cf) & cf)
        goto sign;
    at(0x4204080e);
    immediate(0x39);
    at(0x42040810);
    copy(cx, ax);
    at(0x42040812);
    pop(bx);
scan_seconds:
    at(0x42040813);
    cmp16(word(cx), word(bx));
    at(0x42040816);
    if (above())
        goto end_seconds;
    at(0x42040818);
    add(di, 2);
    at(0x4204081b);
    set(ax, load(reg(di), 2));
    at(0x4204081e);
    copy(cx, ax);
    at(0x42040820);
    cmp16(word(ax), word(dx));
    at(0x42040823);
    if (!(flags.read(cf) & cf))
        goto scan_seconds;
end_seconds:
    at(0x42040825);
    set(bx, slot(0u - 0x10));
sign:
    // Negate the combined hour, minute and second value just once.
    at(0x42040828);
    immediate(0x2d);
    at(0x4204082a);
    pop(ax);
    at(0x4204082b);
    compare_saved(*this, ax, 0u - 0x1c, true);
    at(0x4204082f);
    if (!zero())
        goto summer;
    at(0x42040831);
    negate(si);
    at(0x42040833);
    save(0u - 4, si);
summer:
    // A nonempty suffix enables the second name.
    at(0x42040836);
    set(cx, load(reg(di), 2));
    at(0x42040839);
    clear(ax);
    at(0x4204083b);
    logical(word(cx), 16);
    at(0x4204083e);
    part(ax, U(!zero()), 8);
    at(0x42040841);
    save(0u - 8, ax);
    at(0x42040844);
    logical(word(cx), 16);
    at(0x42040847);
    if (zero())
        goto publish;
    at(0x42040849);
    set(ax, slot(0u - 0x14));
    at(0x4204084c);
    immediate(3);
    at(0x4204084e);
    push_data(bx, 4);
    at(0x42040851);
    push_data(ax, 4);
    at(0x42040854);
    push(di);
    child(0x42040855, 0x420405aa);
    at(0x4204085a);
    set(si, slot(0u - 4));
    at(0x4204085d);
    add(sp, 0x10);
publish:
    child(0x42040860, 0x4204021b);
    at(0x42040865);
    write_from(ax, 0, si);
    at(0x42040867);
    set(si, slot(0u - 8));
    child(0x4204086a, 0x4204020f);
    at(0x4204086f);
    write_from(ax, 0, si);
    at(0x42040871);
    goto release;
copy_failed:
    at(0x42040876);
    clear(si);
report_error:
    at(0x42040878);
    push(si);
    at(0x42040879);
    push(si);
    at(0x4204087a);
    push(si);
    at(0x4204087b);
    push(si);
    at(0x4204087c);
    push(si);
    terminal(0x4204087d, 0x42040882);
}
} // namespace fc::text_detail
