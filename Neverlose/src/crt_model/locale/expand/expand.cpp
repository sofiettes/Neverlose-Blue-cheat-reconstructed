#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U back(U displacement) {
    return 0u - displacement;
}

void xor_frame(const Integer& m, R dst) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(bp);
    const U a = left.read(), b = right.read(), value = a ^ b;
    m.set(dst, value);
    m.logical(value);
}

void subtract_start(const Integer& m, R dst, R src) {
    const auto end = m.cpu.reg(dst), start = m.cpu.reg(src);
    const U a = end.read(), b = start.read();
    m.set(dst, a - b);
    m.arithmetic(a, b, a - b, false);
}

void compare_expand_unit(const NameEngine& m, R left, R base, U offset, bool stack = false) {
    const auto input = m.cpu.reg(left), pointer = m.cpu.reg(base);
    const U value = input.read_masked(0xffff), address = pointer.read() + offset;
    m.cmp16(value, m.load(address, 2, stack));
}

void compare_memory(const NameEngine& m, R base, U offset, R right, bool stack = false) {
    const auto pointer = m.cpu.reg(base), input = m.cpu.reg(right);
    const U address = pointer.read() + offset, value = input.read_masked(0xffff);
    m.cmp16(m.load(address, 2, stack), value);
}

void compare_length(const NameEngine& m) {
    const auto frame = m.cpu.reg(bp), limit = m.cpu.reg(ax);
    const U address = frame.read() - 0x1e8, value = limit.read();
    m.compare(m.load(address, 4, true), value);
}
} // namespace

void NameEngine::expand_name(const Call& call) const {
    prologue(0x4203e27d);
    at(0x4203e282);
    sub(sp, 0x1fc);
    at(0x4203e288);
    set(ax, load(0x42262700));
    at(0x4203e28d);
    xor_frame(*this, ax);
    at(0x4203e28f);
    save(back(4), ax);
    at(0x4203e292);
    set(ax, slot(0x1c));
    at(0x4203e295);
    push(bx);
    at(0x4203e296);
    set(bx, slot(12));
    at(0x4203e299);
    push(si);
    at(0x4203e29a);
    set(si, slot(8));
    at(0x4203e29d);
    save(back(0x1e4), ax);
    at(0x4203e2a3);
    clear(ax);
    at(0x4203e2a5);
    save(back(0x1ec), bx);
    at(0x4203e2ab);
    push(di);
    at(0x4203e2ac);
    set(di, slot(0x14));
    at(0x4203e2af);
    test(si);
    at(0x4203e2b1);
    if (zero())
        goto finish;
    at(0x4203e2b7);
    cmp16(load(reg(si), 2), 0x43);
    at(0x4203e2bb);
    save(back(0x1e0), ax);
    at(0x4203e2c1);
    if (!zero())
        goto cached;
    at(0x4203e2c3);
    compare_memory(*this, si, 2, ax);
    at(0x4203e2c7);
    if (!zero())
        goto cached;
    at(0x4203e2c9);
    immediate(0x421a9d28);
    at(0x4203e2ce);
    push_slot(16);
    at(0x4203e2d1);
    push(bx);
    child(0x4203e2d2, 0x4203f854);
    at(0x4203e2d7);
    add(sp, 12);
    at(0x4203e2da);
    test(ax);
    at(0x4203e2dc);
    if (!zero())
        goto invalid;
    at(0x4203e2e2);
    set(cx, slot(back(0x1e4)));
    at(0x4203e2e8);
    write_from(cx, 0, ax);
    at(0x4203e2ea);
    goto result;

cached:
    // The thread scratch area holds a page, the original spelling, and
    // the expanded spelling. Keep their pointers live across qualification.
    runtime(0x4203e2ef, 0x4203dac4);
    at(0x4203e2f4);
    add(ax, 0x50);
    at(0x4203e2f7);
    push(ax);
    at(0x4203e2f8);
    push_slot(0x18);
    at(0x4203e2fb);
    set(cx, reg(ax) + 0x18);
    at(0x4203e2fe);
    save(back(0x1d4), cx);
    at(0x4203e304);
    set(bx, reg(ax) + 0x122);
    at(0x4203e30a);
    set(cx, reg(ax) + 0x1c);
    at(0x4203e30d);
    save(back(0x1d8), bx);
    at(0x4203e313);
    save(back(0x1dc), cx);
    at(0x4203e319);
    set(cx, reg(bp) - 0x1fc);
    at(0x4203e31f);
    push(di);
    child(0x4203e320, 0x4203f661);
    at(0x4203e325);
    copy(di, si);
    at(0x4203e327);
    clear(dx);
    at(0x4203e329);
    set(cx, reg(di) + 2);
    do {
        at(0x4203e32c);
        part(ax, load(reg(di), 2), 16);
        at(0x4203e32f);
        add(di, 2);
        at(0x4203e332);
        cmp16(word(ax), word(dx));
        at(0x4203e335);
    } while (!zero());
    at(0x4203e337);
    subtract_start(*this, di, cx);
    at(0x4203e339);
    sar1(di);
    at(0x4203e33b);
    save(back(0x1e8), di);
    at(0x4203e341);
    compare(reg(di), 0x83);
    at(0x4203e347);
    if (!(flags.read(cf) & cf))
        goto qualify_input;

    at(0x4203e349);
    copy(cx, si);
    at(0x4203e34b);
    copy(ax, bx);
    do {
        at(0x4203e34d);
        part(dx, load(reg(ax), 2), 16);
        at(0x4203e350);
        compare_expand_unit(*this, dx, cx, 0);
        at(0x4203e353);
        if (!zero())
            goto expanded_mismatch;
        at(0x4203e355);
        logical(word(dx), 16);
        at(0x4203e358);
        if (zero())
            break;
        at(0x4203e35a);
        part(dx, load(reg(ax) + 2, 2), 16);
        at(0x4203e35e);
        compare_expand_unit(*this, dx, cx, 2);
        at(0x4203e362);
        if (!zero())
            goto expanded_mismatch;
        at(0x4203e364);
        add(ax, 4);
        at(0x4203e367);
        add(cx, 4);
        at(0x4203e36a);
        logical(word(dx), 16);
        at(0x4203e36d);
    } while (!zero());
    at(0x4203e36f);
    clear(ax);
    at(0x4203e371);
    goto expanded_result;
expanded_mismatch:
    at(0x4203e373);
    borrow_mask(ax);
    at(0x4203e375);
    set(ax, reg(ax) | 1u);
    logical(reg(ax));
expanded_result:
    at(0x4203e378);
    test(ax);
    at(0x4203e37a);
    if (zero())
        goto publish;
    at(0x4203e380);
    set(ax, slot(back(0x1dc)));
    at(0x4203e386);
    copy(cx, si);
    do {
        at(0x4203e388);
        part(dx, load(reg(ax), 2), 16);
        at(0x4203e38b);
        compare_expand_unit(*this, dx, cx, 0);
        at(0x4203e38e);
        if (!zero())
            goto spelling_mismatch;
        at(0x4203e390);
        logical(word(dx), 16);
        at(0x4203e393);
        if (zero())
            break;
        at(0x4203e395);
        part(dx, load(reg(ax) + 2, 2), 16);
        at(0x4203e399);
        compare_expand_unit(*this, dx, cx, 2);
        at(0x4203e39d);
        if (!zero())
            goto spelling_mismatch;
        at(0x4203e39f);
        add(ax, 4);
        at(0x4203e3a2);
        add(cx, 4);
        at(0x4203e3a5);
        logical(word(dx), 16);
        at(0x4203e3a8);
    } while (!zero());
    at(0x4203e3aa);
    clear(ax);
    at(0x4203e3ac);
    goto spelling_result;
spelling_mismatch:
    at(0x4203e3ae);
    borrow_mask(ax);
    at(0x4203e3b0);
    set(ax, reg(ax) | 1u);
    logical(reg(ax));
spelling_result:
    at(0x4203e3b3);
    test(ax);
    at(0x4203e3b5);
    if (zero())
        goto publish;

qualify_input:
    child(0x4203e3bb, 0x4203fea3);
    at(0x4203e3c0);
    clear(bx);
    at(0x4203e3c2);
    logical(low(ax), 8);
    at(0x4203e3c4);
    set(ax, reg(bp) - 0x1d0);
    at(0x4203e3ca);
    push(si);
    at(0x4203e3cb);
    push(ax);
    at(0x4203e3cc);
    part(bx, zero() ? 1u : 0u, 8);
    child(0x4203e3cf, 0x4203e6f4);
    at(0x4203e3d4);
    pop(cx);
    at(0x4203e3d5);
    pop(cx);
    at(0x4203e3d6);
    test(ax);
    at(0x4203e3d8);
    if (!zero())
        goto unparsed;
    at(0x4203e3da);
    set(ax, reg(bp) - 0x1d0);
    at(0x4203e3e0);
    test(bx);
    at(0x4203e3e2);
    set(bx, slot(back(0x1d4)));
    at(0x4203e3e8);
    push(ax);
    at(0x4203e3e9);
    push(bx);
    at(0x4203e3ea);
    push(ax);
    at(0x4203e3eb);
    if (!zero()) {
        child(0x4203e3ed, 0x4204e2f5);
        at(0x4203e3f2);
    } else {
        child(0x4203e3f4, 0x4204d9f9);
    }
    at(0x4203e3f9);
    add(sp, 12);
    at(0x4203e3fc);
    test(ax);
    at(0x4203e3fe);
    if (zero())
        goto validate;
    at(0x4203e400);
    set(bx, slot(back(0x1d8)));
    at(0x4203e406);
    set(ax, reg(bp) - 0x1d0);
    at(0x4203e40c);
    push(ax);
    at(0x4203e40d);
    immediate(0x83);
    at(0x4203e412);
    push(bx);
    child(0x4203e413, 0x4203e684);
    at(0x4203e418);
    set(cx, reg(bp) - 0xb0);
    at(0x4203e41e);
    add(sp, 12);
    at(0x4203e421);
    set(dx, reg(cx) + 2);
    do {
        at(0x4203e424);
        part(ax, load(reg(cx), 2), 16);
        at(0x4203e427);
        add(cx, 2);
        at(0x4203e42a);
        compare_expand_unit(*this, ax, bp, back(0x1e0), true);
        at(0x4203e431);
    } while (!zero());
    at(0x4203e433);
    subtract_start(*this, cx, dx);
    at(0x4203e435);
    sar1(cx);
    at(0x4203e437);
    set(ax, reg(cx) + 1);
    at(0x4203e43a);
    push(ax);
    at(0x4203e43b);
    set(ax, reg(bp) - 0xb0);
    at(0x4203e441);
    push(ax);
    at(0x4203e442);
    set(cx, reg(bp) - 0x1fc);
    child(0x4203e448, 0x4203f71f);
    at(0x4203e44d);
    add(di, 1, true);
    at(0x4203e44e);
    goto save_spelling;

unparsed:
    at(0x4203e453);
    set(bx, slot(back(0x1d4)));
validate:
    at(0x4203e459);
    push(si);
    child(0x4203e45a, 0x4203fc75);
    at(0x4203e45f);
    push(si);
    at(0x4203e460);
    test(ax);
    at(0x4203e462);
    if (zero())
        goto parse_suffix;
    // The expand_page argument remains below the next four arguments.
    child(0x4203e464, 0x4203f632);
    at(0x4203e469);
    add(di, 1, true);
    at(0x4203e46a);
    set(ax, word(ax));
    at(0x4203e46d);
    push(di);
    at(0x4203e46e);
    push(si);
    at(0x4203e46f);
    write_from(bx, 0, ax);
    at(0x4203e471);
    set(bx, slot(back(0x1d8)));
    at(0x4203e477);
    immediate(0x83);
    at(0x4203e47c);
    push(bx);
    child(0x4203e47d, 0x4204d88d);
    at(0x4203e482);
    add(sp, 20);
    at(0x4203e485);
    test(ax);
    at(0x4203e487);
    if (!zero())
        goto invalid;
    at(0x4203e48d);
    push(di);
    at(0x4203e48e);
    push(si);
    at(0x4203e48f);
    goto save_name;
parse_suffix:
    at(0x4203e494);
    set(ax, reg(bp) - 0x1d0);
    at(0x4203e49a);
    push(ax);
    child(0x4203e49b, 0x4203f458);
    at(0x4203e4a0);
    pop(cx);
    at(0x4203e4a1);
    pop(cx);
    at(0x4203e4a2);
    logical(low(ax), 8);
    at(0x4203e4a4);
    if (zero())
        goto fail;
    at(0x4203e4aa);
    set(ax, reg(bp) - 0xb0);
    at(0x4203e4b0);
    push(ax);
    child(0x4203e4b1, 0x4203fc75);
    at(0x4203e4b6);
    test(ax);
    at(0x4203e4b8);
    if (zero())
        goto fail;
    at(0x4203e4be);
    part(ax, slot(back(0xd0), 2), 16);
    at(0x4203e4c5);
    logical(word(ax), 16);
    at(0x4203e4c8);
    if (zero())
        goto query_page;
    at(0x4203e4ce);
    set(cx, word(ax));
    at(0x4203e4d1);
    set(ax, reg(cx) - 0x41);
    at(0x4203e4d4);
    compare(reg(ax), 0x19);
    at(0x4203e4d7);
    if (!above()) {
        at(0x4203e4d9);
        add(cx, 0x20);
    }
    at(0x4203e4dc);
    immediate(0x38);
    at(0x4203e4de);
    pop(dx);
    at(0x4203e4df);
    compare(reg(cx), 0x75);
    at(0x4203e4e2);
    if (!zero())
        goto hyphen;
    at(0x4203e4e4);
    set(cx, slot(back(0xce), 2));
    at(0x4203e4eb);
    set(ax, reg(cx) - 0x41);
    at(0x4203e4ee);
    compare(reg(ax), 0x19);
    at(0x4203e4f1);
    if (!above()) {
        at(0x4203e4f3);
        add(cx, 0x20);
    }
    at(0x4203e4f6);
    compare(reg(cx), 0x74);
    at(0x4203e4f9);
    if (!zero())
        goto hyphen;
    at(0x4203e4fb);
    set(cx, slot(back(0xcc), 2));
    at(0x4203e502);
    set(ax, reg(cx) - 0x41);
    at(0x4203e505);
    compare(reg(ax), 0x19);
    at(0x4203e508);
    if (!above()) {
        at(0x4203e50a);
        add(cx, 0x20);
    }
    at(0x4203e50d);
    compare(reg(cx), 0x66);
    at(0x4203e510);
    if (!zero())
        goto hyphen;
    at(0x4203e512);
    compare_memory(*this, bp, back(0xca), dx, true);
    at(0x4203e519);
    if (!zero())
        goto hyphen;
    at(0x4203e51b);
    cmp16(slot(back(0xc8), 2), 0);
    at(0x4203e523);
    if (zero())
        goto utf8;
hyphen:
    // The original re-enters this suffix test on any prefix mismatch.
    at(0x4203e525);
    cmp16(slot(back(0xca), 2), 0x2d);
    at(0x4203e52d);
    if (!zero())
        goto fail;
    at(0x4203e533);
    compare_memory(*this, bp, back(0xc8), dx, true);
    at(0x4203e53a);
    if (!zero())
        goto fail;
    at(0x4203e540);
    cmp16(slot(back(0xc6), 2), 0);
    at(0x4203e548);
    if (!zero())
        goto fail;
utf8:
    at(0x4203e54e);
    set(ax, 65001);
    at(0x4203e553);
    goto copy_input;
query_page:
    at(0x4203e555);
    set(ax, reg(bp) - 0xb0);
    at(0x4203e55b);
    push(ax);
    child(0x4203e55c, 0x4203f632);
    at(0x4203e561);
    pop(cx);
copy_input:
    at(0x4203e562);
    add(di, 1, true);
    at(0x4203e563);
    set(ax, word(ax));
    at(0x4203e566);
    push(di);
    at(0x4203e567);
    push(si);
    at(0x4203e568);
    write_from(bx, 0, ax);
    at(0x4203e56a);
    set(bx, slot(back(0x1d8)));
    at(0x4203e570);
    immediate(0x83);
    at(0x4203e575);
    push(bx);
    child(0x4203e576, 0x4204d88d);
    at(0x4203e57b);
    add(sp, 16);
    at(0x4203e57e);
    test(ax);
    at(0x4203e580);
    if (!zero())
        goto invalid;
    at(0x4203e586);
    set(cx, reg(bp) - 0xb0);
    at(0x4203e58c);
    set(dx, reg(cx) + 2);
    do {
        at(0x4203e58f);
        part(ax, load(reg(cx), 2), 16);
        at(0x4203e592);
        add(cx, 2);
        at(0x4203e595);
        compare_expand_unit(*this, ax, bp, back(0x1e0), true);
        at(0x4203e59c);
    } while (!zero());
    at(0x4203e59e);
    subtract_start(*this, cx, dx);
    at(0x4203e5a0);
    sar1(cx);
    at(0x4203e5a2);
    set(ax, reg(cx) + 1);
    at(0x4203e5a5);
    push(ax);
    at(0x4203e5a6);
    set(ax, reg(bp) - 0xb0);
    at(0x4203e5ac);
    push(ax);
save_name:
    at(0x4203e5ad);
    set(cx, reg(bp) - 0x1fc);
    child(0x4203e5b3, 0x4203f6db);
save_spelling:
    at(0x4203e5b8);
    clear(ax);
    at(0x4203e5ba);
    compare_memory(*this, si, 0, ax);
    at(0x4203e5bd);
    if (zero())
        goto clear_spelling;
    at(0x4203e5bf);
    set(ax, 0x83);
    at(0x4203e5c4);
    compare_length(*this);
    at(0x4203e5ca);
    if (!(flags.read(cf) & cf))
        goto clear_spelling;
    at(0x4203e5cc);
    push(di);
    at(0x4203e5cd);
    push(si);
    at(0x4203e5ce);
    push(ax);
    at(0x4203e5cf);
    push_slot(back(0x1dc));
    child(0x4203e5d5, 0x4204d88d);
    at(0x4203e5da);
    add(sp, 16);
    at(0x4203e5dd);
    test(ax);
    at(0x4203e5df);
    if (!zero())
        goto invalid;
    at(0x4203e5e1);
    goto publish;
clear_spelling:
    at(0x4203e5e3);
    set(ax, slot(back(0x1dc)));
    at(0x4203e5e9);
    clear(cx);
    at(0x4203e5eb);
    write_from(ax, 0, cx, 2);
publish:
    at(0x4203e5ee);
    set(ax, slot(back(0x1d4)));
    at(0x4203e5f4);
    set(cx, slot(back(0x1e4)));
    at(0x4203e5fa);
    push(bx);
    at(0x4203e5fb);
    push_slot(16);
    at(0x4203e5fe);
    set(ax, load(reg(ax)));
    at(0x4203e600);
    push_slot(back(0x1ec));
    at(0x4203e606);
    write_from(cx, 0, ax);
    child(0x4203e608, 0x4203f854);
    at(0x4203e60d);
    add(sp, 12);
    at(0x4203e610);
    test(ax);
    at(0x4203e612);
    if (!zero())
        goto invalid;
    at(0x4203e614);
    goto restore;
fail:
    at(0x4203e616);
    clear(ax);
    at(0x4203e618);
    copy(bx, ax);
restore:
    at(0x4203e61a);
    set(cx, reg(bp) - 0x1fc);
    child(0x4203e620, 0x4203f6ab);
result:
    at(0x4203e625);
    copy(ax, bx);
finish:
    at(0x4203e627);
    set(cx, slot(back(4)));
    at(0x4203e62a);
    pop(di);
    at(0x4203e62b);
    pop(si);
    at(0x4203e62c);
    xor_frame(*this, cx);
    at(0x4203e62e);
    pop(bx);
    runtime(0x4203e62f, 0x41da7c5c);
    at(0x4203e634);
    leave();
    at(0x4203e635);
    ret(call);
    return;
invalid:
    at(0x4203e636);
    clear(ax);
    at(0x4203e638);
    push(ax);
    at(0x4203e639);
    push(ax);
    at(0x4203e63a);
    push(ax);
    at(0x4203e63b);
    push(ax);
    at(0x4203e63c);
    push(ax);
    terminal(0x4203e63d, 0x4203e642);
}
} // namespace fc::text_detail
