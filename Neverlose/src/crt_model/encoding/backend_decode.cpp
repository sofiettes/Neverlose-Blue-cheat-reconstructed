#include "names.hpp"

namespace fc::text_detail {
namespace {
void xor_frame(const Integer& m) {
    const auto value = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U a = value.read(), b = frame.read(), result = a ^ b;
    m.set(ax, result);
    m.logical(result);
}

U input_byte(const Integer& m) {
    const auto index = m.cpu.reg(si), base = m.cpu.reg(dx);
    const U offset = index.read(), address = base.read() + offset;
    return m.load(address, 1);
}

void compare_count(const Integer& m) {
    const auto index = m.cpu.reg(si), capacity = m.cpu.reg(cx);
    const U a = index.read(), b = capacity.read();
    m.compare(a, b);
}

void compare_class(const NameEngine& m) {
    const auto table = m.cpu.reg(ax), index = m.cpu.reg(cx), source = m.cpu.reg(si);
    const U base = table.read(), offset = index.read() * 2u, value = source.read_masked(0xffff);
    m.cmp16(m.load(base + offset, 2), value);
}

bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

void subtract_input(const Integer& m) {
    const auto cursor = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U a = cursor.read(), address = frame.read() + 12, b = m.load(address, 4, true);
    m.set(ax, a - b);
    m.arithmetic(a, b, a - b, false);
}

void subtract_start(const Integer& m) {
    const auto cursor = m.cpu.reg(dx), start = m.cpu.reg(ax);
    const U a = cursor.read(), b = start.read();
    m.set(dx, a - b);
    m.arithmetic(a, b, a - b, false);
}
} // namespace

void NameEngine::decode_bytes(const Call& call) const {
    // This routine installs its own exception frame. All ordinary exits
    // restore the saved chain head before discarding the cookie.
    prologue(0x420324db);
    at(0x420324e0);
    immediate(0u - 1);
    at(0x420324e2);
    immediate(0x42058dfc);
    at(0x420324e7);
    set(ax, cpu.exception_chain_head());
    at(0x420324ed);
    push(ax);
    at(0x420324ee);
    sub(sp, 12);
    at(0x420324f1);
    push(bx);
    at(0x420324f2);
    push(si);
    at(0x420324f3);
    push(di);
    at(0x420324f4);
    set(ax, load(0x42262700));
    at(0x420324f9);
    xor_frame(*this);
    at(0x420324fb);
    push(ax);
    at(0x420324fc);
    set(ax, reg(bp) - 12);
    at(0x420324ff);
    cpu.define_exception_chain_head(reg(ax));
    at(0x42032505);
    set(bx, slot(8));
    at(0x42032508);
    clear(si);
    at(0x4203250a);
    set(cx, slot(16));
    at(0x4203250d);
    test(bx);
    at(0x4203250f);
    if (zero())
        goto source;
    at(0x42032511);
    clear(ax);
    at(0x42032513);
    test(cx);
    at(0x42032515);
    if (zero())
        goto finish;
    at(0x4203251b);
    write_from(bx, 0, ax, 2);
source:
    at(0x4203251e);
    set(dx, slot(12));
    at(0x42032521);
    test(dx);
    at(0x42032523);
    if (!zero())
        goto locale;
    at(0x42032525);
    set(ax, slot(0x14));
    at(0x42032528);
    push(ax);
    at(0x42032529);
    push(si);
    at(0x4203252a);
    push(si);
    at(0x4203252b);
    push(si);
    at(0x4203252c);
    push(si);
    at(0x4203252d);
    push(si);
    at(0x4203252e);
    store(reg(ax) + 0x1c, 1, 1);
    at(0x42032532);
    store(reg(ax) + 0x18, 0x16);
    child(0x42032539, 0x42028e88);
    at(0x4203253e);
    add(sp, 24);
failure:
    at(0x42032541);
    set(ax, full);
    logical(full);
    at(0x42032544);
    goto finish;

locale:
    at(0x42032549);
    set(di, slot(0x14));
    at(0x4203254c);
    cmp_byte(load(reg(di) + 0x14, 1));
    at(0x42032550);
    if (!zero())
        goto page;
    at(0x42032552);
    copy(cx, di);
    child(0x42032554, 0x420104d0);
    at(0x42032559);
    set(dx, slot(12));
    at(0x4203255c);
    set(cx, slot(16));
page:
    at(0x4203255f);
    set(ax, load(reg(di) + 12));
    at(0x42032562);
    compare(load(reg(ax) + 8), 0xfde9);
    at(0x42032569);
    if (!zero())
        goto legacy;
    // The UTF-8 helper receives a pointer to the source argument and
    // two local DWORDs of conversion state.
    at(0x4203256b);
    push(di);
    at(0x4203256c);
    set(ax, reg(bp) - 0x18);
    at(0x4203256f);
    save(0u - 0x18, si);
    at(0x42032572);
    push(ax);
    at(0x42032573);
    push(cx);
    at(0x42032574);
    set(ax, reg(bp) + 12);
    at(0x42032577);
    save(0u - 0x14, si);
    at(0x4203257a);
    push(ax);
    at(0x4203257b);
    push(bx);
    runtime(0x4203257c, 0x42047487);
    at(0x42032581);
    add(sp, 20);
    at(0x42032584);
    goto finish;
legacy:
    at(0x42032589);
    set(ax, load(reg(ax) + 0xa8));
    at(0x4203258f);
    test(bx);
    at(0x42032591);
    if (zero())
        goto measure;
    at(0x42032597);
    test(ax);
    at(0x42032599);
    if (!zero())
        goto translate;
    at(0x4203259b);
    test(cx);
    at(0x4203259d);
    if (zero())
        goto copied;
    do {
        // The second read follows the output write even for an alias.
        at(0x4203259f);
        set(ax, input_byte(*this));
        at(0x420325a3);
        write_from(bx, 0, ax, 2);
        at(0x420325a6);
        cmp_byte(input_byte(*this));
        at(0x420325aa);
        if (zero())
            break;
        at(0x420325ac);
        add(si, 1, true);
        at(0x420325ad);
        add(bx, 2);
        at(0x420325b0);
        compare_count(*this);
        at(0x420325b2);
    } while (flags.read(cf) & cf);
copied:
    at(0x420325b4);
    copy(ax, si);
    at(0x420325b6);
    goto finish;

translate:
    at(0x420325bb);
    set(ax, load(reg(di) + 12));
    at(0x420325be);
    push(cx);
    at(0x420325bf);
    push(bx);
    at(0x420325c0);
    immediate(0u - 1);
    at(0x420325c2);
    push(dx);
    at(0x420325c3);
    immediate(9);
    at(0x420325c5);
    push_data(ax, 8);
    runtime(0x420325c8, 0x4203d8c0);
    at(0x420325cd);
    add(sp, 24);
    at(0x420325d0);
    test(ax);
    at(0x420325d2);
    if (!zero())
        goto exclude_terminator;
    indirect(0x420325d8, 0x421b8de8);
    at(0x420325de);
    compare(reg(ax), 0x7a);
    at(0x420325e1);
    if (zero())
        goto retry;
invalid:
    at(0x420325e3);
    store(reg(di) + 0x1c, 1, 1);
    at(0x420325e7);
    clear(ax);
    at(0x420325e9);
    store(reg(di) + 0x18, 0x2a);
    at(0x420325f0);
    write_from(bx, 0, ax, 2);
    at(0x420325f3);
    goto failure;

retry:
    // Count complete input characters before retrying with an explicit
    // byte length. The first cursor save uses the flags from TEST EDX.
    at(0x420325f8);
    set(dx, slot(16));
    at(0x420325fb);
    copy(cx, dx);
    at(0x420325fd);
    set(ax, slot(12));
    at(0x42032600);
    test(dx);
    at(0x42032602);
    goto save_cursor;
next:
    at(0x42032604);
    sub(cx, 1, true);
    at(0x42032605);
    save(0u - 0x14, cx);
    at(0x42032608);
    part(cx, load(reg(ax), 1), 8);
    at(0x4203260a);
    logical(low(cx), 8);
    at(0x4203260c);
    if (zero())
        goto counted;
    at(0x4203260e);
    set(ax, load(reg(di) + 12));
    at(0x42032611);
    set(cx, low(cx));
    at(0x42032614);
    set(ax, load(reg(ax)));
    at(0x42032616);
    compare_class(*this);
    at(0x4203261a);
    set(ax, slot(0u - 0x10));
    at(0x4203261d);
    if (signed_less(*this)) {
        at(0x4203261f);
        add(ax, 1, true);
        at(0x42032620);
        cmp_byte(load(reg(ax), 1));
        at(0x42032623);
        if (zero())
            goto invalid;
    }
    at(0x42032625);
    set(cx, slot(0u - 0x14));
    at(0x42032628);
    add(ax, 1, true);
    at(0x42032629);
    test(cx);
save_cursor:
    at(0x4203262b);
    save(0u - 0x10, ax);
    at(0x4203262e);
    if (!zero())
        goto next;
counted:
    at(0x42032630);
    subtract_input(*this);
    at(0x42032633);
    push(dx);
    at(0x42032634);
    push(bx);
    at(0x42032635);
    push(ax);
    at(0x42032636);
    push_slot(12);
    at(0x42032639);
    set(ax, load(reg(di) + 12));
    at(0x4203263c);
    immediate(1);
    at(0x4203263e);
    push_data(ax, 8);
    runtime(0x42032641, 0x4203d8c0);
    at(0x42032646);
    add(sp, 24);
    at(0x42032649);
    test(ax);
    at(0x4203264b);
    if (!zero())
        goto finish;
    at(0x4203264d);
    goto invalid;

measure:
    at(0x4203264f);
    test(ax);
    at(0x42032651);
    if (!zero())
        goto measure_translated;
    at(0x42032653);
    set(ax, reg(dx) + 1);
    do {
        at(0x42032656);
        part(cx, load(reg(dx), 1), 8);
        at(0x42032658);
        add(dx, 1, true);
        at(0x42032659);
        logical(low(cx), 8);
        at(0x4203265b);
    } while (!zero());
    at(0x4203265d);
    subtract_start(*this);
    at(0x4203265f);
    copy(ax, dx);
    at(0x42032661);
    goto finish;
measure_translated:
    at(0x42032663);
    set(ax, load(reg(di) + 12));
    at(0x42032666);
    push(si);
    at(0x42032667);
    push(si);
    at(0x42032668);
    immediate(0u - 1);
    at(0x4203266a);
    push(dx);
    at(0x4203266b);
    immediate(9);
    at(0x4203266d);
    push_data(ax, 8);
    runtime(0x42032670, 0x4203d8c0);
    at(0x42032675);
    add(sp, 24);
    at(0x42032678);
    test(ax);
    at(0x4203267a);
    if (!zero())
        goto exclude_terminator;
    at(0x4203267c);
    store(reg(di) + 0x1c, 1, 1);
    at(0x42032680);
    store(reg(di) + 0x18, 0x2a);
    at(0x42032687);
    goto failure;
exclude_terminator:
    at(0x4203268c);
    sub(ax, 1, true);
finish:
    at(0x4203268d);
    set(cx, slot(0u - 12));
    at(0x42032690);
    cpu.define_exception_chain_head(reg(cx));
    at(0x42032697);
    pop(cx);
    at(0x42032698);
    pop(di);
    at(0x42032699);
    pop(si);
    at(0x4203269a);
    pop(bx);
    at(0x4203269b);
    leave();
    at(0x4203269c);
    ret(call);
}
} // namespace fc::text_detail
