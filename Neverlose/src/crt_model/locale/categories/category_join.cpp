#include "names.hpp"

namespace fc::text_detail {
namespace {
void merge_comparison(const NameEngine& m) {
    const auto frame = m.cpu.reg(bp), mask = m.cpu.reg(ax);
    const U address = frame.read() - 8, bits = mask.read();
    const U result = m.load(address, 4, true) & bits;
    m.store(address, result, 4, true);
    m.logical(result);
}

bool signed_less(const NameEngine& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}
} // namespace

void NameEngine::join_categories(const Call& call) const {
    prologue(0x4203ebf1);
    at(0x4203ebf6);
    sub(sp, 0x10);
    at(0x4203ebf9);
    push(bx);
    at(0x4203ebfa);
    push(si);
    at(0x4203ebfb);
    clear(si);
    at(0x4203ebfd);
    add(si, 1, true);
    at(0x4203ebfe);
    immediate(0x6a6);
    at(0x4203ec03);
    save(0u - 8, si);
    runtime(0x4203ec06, 0x4203d872);
    at(0x4203ec0b);
    copy(bx, ax);
    at(0x4203ec0d);
    clear(ax);
    at(0x4203ec0f);
    pop(cx);
    at(0x4203ec10);
    test(bx);
    at(0x4203ec12);
    if (zero())
        goto finish;

    // The count precedes the UTF-16 buffer. Start with the first
    // category and then append each remaining name and value.
    at(0x4203ec18);
    push(di);
    at(0x4203ec19);
    write_from(bx, 0, si);
    at(0x4203ec1b);
    set(di, reg(bx) + 4);
    at(0x4203ec1e);
    set(si, slot(8));
    at(0x4203ec21);
    write_from(di, 0, ax, 2);
    at(0x4203ec24);
    set(ax, reg(si) + 0x30);
    at(0x4203ec27);
    push_data(ax, 0);
    at(0x4203ec29);
    save(0u - 12, ax);
    at(0x4203ec2c);
    immediate(0x421a9e18);
    at(0x4203ec31);
    push_absolute(0x42165d4c);
    at(0x4203ec37);
    immediate(3);
    at(0x4203ec39);
    immediate(0x351);
    at(0x4203ec3e);
    push(di);
    child(0x4203ec3f, 0x4203e643);
    at(0x4203ec44);
    set(ax, 0x42165d4c);
    at(0x4203ec49);
    add(sp, 24);
    at(0x4203ec4c);
    save(0u - 4, ax);
    do {
        at(0x4203ec4f);
        immediate(0x421a9e24);
        at(0x4203ec54);
        immediate(0x351);
        at(0x4203ec59);
        push(di);
        child(0x4203ec5a, 0x4204636e);
        at(0x4203ec5f);
        add(sp, 12);
        at(0x4203ec62);
        test(ax);
        at(0x4203ec64);
        if (!zero())
            goto failure;
        at(0x4203ec6a);
        set(ax, slot(0u - 12));
        at(0x4203ec6d);
        set(cx, reg(ax) + 0x10);
        at(0x4203ec70);
        set(ax, load(reg(ax)));
        at(0x4203ec72);
        save(0u - 12, cx);
        at(0x4203ec75);
        set(cx, load(reg(cx)));
        at(0x4203ec77);
        save(0u - 16, cx);

        // Compare adjacent values, two WORDs per pass. The local at
        // EBP-8 stays set only while all pairs have compared equal.
        do {
            at(0x4203ec7a);
            part(dx, load(reg(ax), 2), 16);
            at(0x4203ec7d);
            compare_unit(cx, 0, dx, false);
            at(0x4203ec80);
            if (!zero())
                goto mismatch;
            at(0x4203ec82);
            logical(word(dx), 16);
            at(0x4203ec85);
            if (zero())
                break;
            at(0x4203ec87);
            part(dx, load(reg(ax) + 2, 2), 16);
            at(0x4203ec8b);
            compare_unit(cx, 2, dx, false);
            at(0x4203ec8f);
            if (!zero())
                goto mismatch;
            at(0x4203ec91);
            add(ax, 4);
            at(0x4203ec94);
            add(cx, 4);
            at(0x4203ec97);
            logical(word(dx), 16);
            at(0x4203ec9a);
        } while (!zero());
        at(0x4203ec9c);
        clear(ax);
        at(0x4203ec9e);
        goto compared;
    mismatch:
        at(0x4203eca0);
        borrow_mask(ax);
        at(0x4203eca2);
        set(ax, reg(ax) | 1u);
        logical(reg(ax));
    compared:
        at(0x4203eca5);
        push_slot(0u - 16);
        at(0x4203eca8);
        negate(ax);
        at(0x4203ecaa);
        immediate(0x421a9e18);
        at(0x4203ecaf);
        borrow_mask(ax);
        at(0x4203ecb1);
        set(ax, ~reg(ax));
        at(0x4203ecb3);
        merge_comparison(*this);
        at(0x4203ecb6);
        set(ax, slot(0u - 12));
        at(0x4203ecb9);
        save(0u - 12, ax);
        at(0x4203ecbc);
        set(ax, slot(0u - 4));
        at(0x4203ecbf);
        add(ax, 12);
        at(0x4203ecc2);
        save(0u - 4, ax);
        at(0x4203ecc5);
        push_data(ax, 0);
        at(0x4203ecc7);
        immediate(3);
        at(0x4203ecc9);
        immediate(0x351);
        at(0x4203ecce);
        push(di);
        child(0x4203eccf, 0x4203e643);
        at(0x4203ecd4);
        set(ax, slot(0u - 4));
        at(0x4203ecd7);
        add(sp, 24);
        at(0x4203ecda);
        compare(reg(ax), 0x42165d7c);
        at(0x4203ecdf);
    } while (signed_less(*this));
    at(0x4203ece5);
    compare(slot(0u - 8), 0);
    at(0x4203ece9);
    if (!zero())
        goto common;

    // The two old references are released independently. The first
    // branch uses XADD flags and the second decrements its old count.
    at(0x4203eceb);
    set(cx, load(reg(si) + 0x28));
    at(0x4203ecee);
    set(di, full);
    logical(full);
    at(0x4203ecf1);
    test(cx);
    at(0x4203ecf3);
    if (zero())
        goto second;
    at(0x4203ecf5);
    copy(ax, di);
    at(0x4203ecf7);
    locked_xadd(reg(cx), ax);
    at(0x4203ecfb);
    if (!zero())
        goto second;
    at(0x4203ecfd);
    push_data(si, 0x28);
    runtime(0x4203ed00, 0x4203d838);
    at(0x4203ed05);
    pop(cx);
second:
    at(0x4203ed06);
    set(ax, load(reg(si) + 0x24));
    at(0x4203ed09);
    test(ax);
    at(0x4203ed0b);
    if (zero())
        goto publish;
    at(0x4203ed0d);
    locked_xadd(reg(ax), di);
    at(0x4203ed11);
    sub(di, 1, true);
    at(0x4203ed12);
    if (!zero())
        goto publish;
    at(0x4203ed14);
    push_data(si, 0x24);
    runtime(0x4203ed17, 0x4203d838);
    at(0x4203ed1c);
    pop(cx);
publish:
    at(0x4203ed1d);
    and_data(reg(si) + 0x24, 0);
    at(0x4203ed21);
    set(ax, reg(bx) + 4);
    at(0x4203ed24);
    and_data(reg(si) + 0x1c, 0);
    at(0x4203ed28);
    write_from(si, 0x28, bx);
    at(0x4203ed2b);
    write_from(si, 0x20, ax);
restore:
    at(0x4203ed2e);
    pop(di);
finish:
    at(0x4203ed2f);
    pop(si);
    at(0x4203ed30);
    pop(bx);
    at(0x4203ed31);
    leave();
    at(0x4203ed32);
    ret(call);
    return;

common:
    // Equal values use the existing category string. Free the temporary
    // buffer before reloading either old reference from the locale.
    at(0x4203ed33);
    push(bx);
    runtime(0x4203ed34, 0x4203d838);
    at(0x4203ed39);
    pop(cx);
    at(0x4203ed3a);
    set(cx, load(reg(si) + 0x28));
    at(0x4203ed3d);
    set(di, full);
    logical(full);
    at(0x4203ed40);
    test(cx);
    at(0x4203ed42);
    if (zero())
        goto common_second;
    at(0x4203ed44);
    copy(ax, di);
    at(0x4203ed46);
    locked_xadd(reg(cx), ax);
    at(0x4203ed4a);
    if (!zero())
        goto common_second;
    at(0x4203ed4c);
    push_data(si, 0x28);
    runtime(0x4203ed4f, 0x4203d838);
    at(0x4203ed54);
    pop(cx);
common_second:
    at(0x4203ed55);
    set(ax, load(reg(si) + 0x24));
    at(0x4203ed58);
    test(ax);
    at(0x4203ed5a);
    if (zero())
        goto clear_fields;
    at(0x4203ed5c);
    locked_xadd(reg(ax), di);
    at(0x4203ed60);
    sub(di, 1, true);
    at(0x4203ed61);
    if (!zero())
        goto clear_fields;
    at(0x4203ed63);
    push_data(si, 0x24);
    runtime(0x4203ed66, 0x4203d838);
    at(0x4203ed6b);
    pop(cx);
clear_fields:
    at(0x4203ed6c);
    clear(ax);
    at(0x4203ed6e);
    write_from(si, 0x24, ax);
    at(0x4203ed71);
    write_from(si, 0x1c, ax);
    at(0x4203ed74);
    write_from(si, 0x28, ax);
    at(0x4203ed77);
    write_from(si, 0x20, ax);
    at(0x4203ed7a);
    set(ax, load(reg(si) + 0x40));
    at(0x4203ed7d);
    goto restore;
failure:
    at(0x4203ed7f);
    clear(ax);
    at(0x4203ed81);
    push(ax);
    at(0x4203ed82);
    push(ax);
    at(0x4203ed83);
    push(ax);
    at(0x4203ed84);
    push(ax);
    at(0x4203ed85);
    push(ax);
    terminal(0x4203ed86, 0x4203ed8b);
}
} // namespace fc::text_detail
