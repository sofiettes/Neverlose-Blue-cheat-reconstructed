#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U back(U displacement) {
    return 0u - displacement;
}

void xor_frame(const NameEngine& m, R dest) {
    const auto input = m.cpu.reg(dest), frame = m.cpu.reg(bp);
    const U a = input.read(), b = frame.read(), result = a ^ b;
    m.set(dest, result);
    m.logical(result);
}

void double_index(const NameEngine& m) {
    const U value = m.reg(ax);
    m.set(ax, value + value);
    m.arithmetic(value, value, value + value, true);
}

void read_category(const NameEngine& m) {
    const auto pointer = m.cpu.reg(di), index = m.cpu.reg(ax);
    const U address = pointer.read() + index.read() * 8u;
    m.set(ax, m.load(address));
}

void subtract_start(const NameEngine& m, R dest, R src) {
    const auto end = m.cpu.reg(dest), start = m.cpu.reg(src);
    const U a = end.read(), b = start.read();
    m.set(dest, a - b);
    m.arithmetic(a, b, a - b, false);
}

void compare_end(const NameEngine& m) {
    const auto input = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U value = input.read_masked(0xffff), address = frame.read() - 0x1d0;
    m.cmp16(value, m.load(address, 2, true));
}

void compare_length(const NameEngine& m) {
    const auto left = m.cpu.reg(di), right = m.cpu.reg(cx);
    const U a = left.read(), b = right.read();
    m.compare(a, b);
}

void increment_category(const NameEngine& m) {
    const U address = m.reg(bp) - 0x1c0, value = m.load(address, 4, true);
    m.store(address, value + 1, 4, true);
    m.arithmetic(value, 1, value + 1, true, true);
}

void terminate_value(const NameEngine& m) {
    const auto frame = m.cpu.reg(bp), offset = m.cpu.reg(ax), source = m.cpu.reg(cx);
    const U address = frame.read() + offset.read() - 0x10c, value = source.read_masked(0xffff);
    m.store(address, value, 2, true);
}

void advance_value(const NameEngine& m) {
    const auto pointer = m.cpu.reg(bx), count = m.cpu.reg(si);
    m.set(si, pointer.read() + count.read() * 2u);
}
} // namespace

void NameEngine::dispatch_category(const Call& call) const {
    prologue(0x4203ed8c);
    at(0x4203ed91);
    sub(sp, 0x1d0);
    at(0x4203ed97);
    set(ax, load(0x42262700));
    at(0x4203ed9c);
    xor_frame(*this, ax);
    at(0x4203ed9e);
    save(back(4), ax);
    at(0x4203eda1);
    set(ax, slot(12));
    at(0x4203eda4);
    push(bx);
    at(0x4203eda5);
    push(si);
    at(0x4203eda6);
    set(si, slot(16));
    at(0x4203eda9);
    push(di);
    at(0x4203edaa);
    set(di, slot(8));
    at(0x4203edad);
    save(back(0x1c8), di);
    at(0x4203edb3);
    test(ax);
    at(0x4203edb5);
    if (zero())
        goto all_categories;
    at(0x4203edb7);
    test(si);
    at(0x4203edb9);
    if (zero())
        goto query;
    at(0x4203edbb);
    push(si);
    at(0x4203edbc);
    push(ax);
    at(0x4203edbd);
    push(di);
    child(0x4203edbe, 0x4203e831);
    at(0x4203edc3);
    add(sp, 12);
    at(0x4203edc6);
    goto finish;
query:
    at(0x4203edcb);
    add(ax, 2);
    at(0x4203edce);
    double_index(*this);
    at(0x4203edd0);
    read_category(*this);
    at(0x4203edd3);
    goto finish;

all_categories:
    at(0x4203edd8);
    clear(ax);
    at(0x4203edda);
    store(reg(bp) - 0x1c4, 1, 4, true);
    at(0x4203ede4);
    save(back(0x1d0), ax);
    at(0x4203edea);
    copy(bx, ax);
    at(0x4203edec);
    save(back(0x1bc), bx);
    at(0x4203edf2);
    test(si);
    at(0x4203edf4);
    if (zero())
        goto join;
    at(0x4203edfa);
    cmp16(load(reg(si), 2), 0x4c);
    at(0x4203edfe);
    if (!zero())
        goto single_name;
    at(0x4203ee04);
    cmp16(load(reg(si) + 2, 2), 0x43);
    at(0x4203ee09);
    if (!zero())
        goto single_name;
    at(0x4203ee0f);
    cmp16(load(reg(si) + 4, 2), 0x5f);
    at(0x4203ee14);
    if (!zero())
        goto single_name;

    // In a list of LC_ assignments, the first delimiter must be '='.
    // The following iterations resume immediately past the semicolon.
assignment:
    at(0x4203ee1a);
    immediate(0x421a9e1c);
    at(0x4203ee1f);
    push(si);
    child(0x4203ee20, 0x42035284);
    at(0x4203ee25);
    copy(bx, ax);
    at(0x4203ee27);
    save(back(0x1cc), bx);
    at(0x4203ee2d);
    pop(cx);
    at(0x4203ee2e);
    pop(cx);
    at(0x4203ee2f);
    test(bx);
    at(0x4203ee31);
    if (zero())
        goto invalid;
    at(0x4203ee37);
    subtract_start(*this, ax, si);
    at(0x4203ee39);
    sar1(ax);
    at(0x4203ee3b);
    save(back(0x1c4), ax);
    at(0x4203ee41);
    if (zero())
        goto invalid;
    at(0x4203ee47);
    immediate(0x3b);
    at(0x4203ee49);
    pop(ax);
    at(0x4203ee4a);
    compare_unit(bx, 0, ax, true);
    at(0x4203ee4d);
    if (zero())
        goto invalid;
    at(0x4203ee53);
    set(di, slot(back(0x1c4)));
    at(0x4203ee59);
    set(bx, 0x42165d4c);
    at(0x4203ee5e);
    store(reg(bp) - 0x1c0, 1, 4, true);

    // A matching prefix must also have the full category name length.
    do {
        at(0x4203ee68);
        push(di);
        at(0x4203ee69);
        push(si);
        at(0x4203ee6a);
        push_data(bx, 0);
        child(0x4203ee6c, 0x4204d9bf);
        at(0x4203ee71);
        add(sp, 12);
        at(0x4203ee74);
        test(ax);
        at(0x4203ee76);
        if (!zero())
            goto next_name;
        at(0x4203ee78);
        set(cx, load(reg(bx)));
        at(0x4203ee7a);
        set(dx, reg(cx) + 2);
        do {
            at(0x4203ee7d);
            part(ax, load(reg(cx), 2), 16);
            at(0x4203ee80);
            add(cx, 2);
            at(0x4203ee83);
            compare_end(*this);
            at(0x4203ee8a);
        } while (!zero());
        at(0x4203ee8c);
        subtract_start(*this, cx, dx);
        at(0x4203ee8e);
        sar1(cx);
        at(0x4203ee90);
        compare_length(*this);
        at(0x4203ee92);
        if (zero())
            break;
    next_name:
        at(0x4203ee94);
        increment_category(*this);
        at(0x4203ee9a);
        add(bx, 12);
        at(0x4203ee9d);
        compare(reg(bx), 0x42165d7c);
        at(0x4203eea3);
    } while (signed_le());

    at(0x4203eea5);
    set(bx, slot(back(0x1cc)));
    at(0x4203eeab);
    add(bx, 2);
    at(0x4203eeae);
    immediate(0x421a9e24);
    at(0x4203eeb3);
    push(bx);
    child(0x4203eeb4, 0x4204d966);
    at(0x4203eeb9);
    set(di, slot(back(0x1c8)));
    at(0x4203eebf);
    copy(si, ax);
    at(0x4203eec1);
    pop(cx);
    at(0x4203eec2);
    pop(cx);
    at(0x4203eec3);
    test(si);
    at(0x4203eec5);
    if (!zero())
        goto have_value;
    at(0x4203eec7);
    immediate(0x3b);
    at(0x4203eec9);
    pop(ax);
    at(0x4203eeca);
    compare_unit(bx, 0, ax, true);
    at(0x4203eecd);
    if (!zero())
        goto invalid;
have_value:
    at(0x4203eed3);
    compare(slot(back(0x1c0)), 5);
    at(0x4203eeda);
    if (!signed_le())
        goto unknown;
    at(0x4203eedc);
    push(si);
    at(0x4203eedd);
    push(bx);
    at(0x4203eede);
    set(ax, reg(bp) - 0x10c);
    at(0x4203eee4);
    immediate(0x83);
    at(0x4203eee9);
    push(ax);
    child(0x4203eeea, 0x4204d88d);
    at(0x4203eeef);
    add(sp, 16);
    at(0x4203eef2);
    test(ax);
    at(0x4203eef4);
    if (!zero())
        goto failure;
    at(0x4203eefa);
    set(ax, reg(si) * 2u);
    at(0x4203eefd);
    compare(reg(ax), 0x106);
    at(0x4203ef02);
    if (!(flags.read(cf) & cf))
        goto bounds;
    at(0x4203ef08);
    clear(cx);
    at(0x4203ef0a);
    terminate_value(*this);
    at(0x4203ef12);
    set(ax, reg(bp) - 0x10c);
    at(0x4203ef18);
    push(ax);
    at(0x4203ef19);
    push_slot(back(0x1c0));
    at(0x4203ef1f);
    push(di);
    child(0x4203ef20, 0x4203e831);
    at(0x4203ef25);
    set(cx, slot(back(0x1bc)));
    at(0x4203ef2b);
    add(sp, 12);
    at(0x4203ef2e);
    test(ax);
    at(0x4203ef30);
    if (zero())
        goto next_value;
    at(0x4203ef32);
    add(cx, 1, true);
    at(0x4203ef33);
    save(back(0x1bc), cx);
    at(0x4203ef39);
    goto next_value;
unknown:
    at(0x4203ef3b);
    set(cx, slot(back(0x1bc)));
next_value:
    at(0x4203ef41);
    advance_value(*this);
    at(0x4203ef44);
    set(ax, load(reg(si), 2));
    at(0x4203ef47);
    copy(dx, ax);
    at(0x4203ef49);
    logical(word(ax), 16);
    at(0x4203ef4c);
    if (zero())
        goto check_next;
    at(0x4203ef4e);
    add(si, 2);
    at(0x4203ef51);
    set(dx, load(reg(si), 2));
check_next:
    at(0x4203ef54);
    logical(word(dx), 16);
    at(0x4203ef57);
    if (!zero())
        goto assignment;
    at(0x4203ef5d);
    test(cx);
    at(0x4203ef5f);
    if (!zero())
        goto join;
invalid:
    at(0x4203ef65);
    clear(ax);
    at(0x4203ef67);
    goto finish;

single_name:
    // Expand once for all categories. Skip the aggregate slot at index
    // zero and count existing matches alongside successful changes.
    at(0x4203ef6c);
    set(ax, reg(bp) - 0x1cc);
    at(0x4203ef72);
    push(ax);
    at(0x4203ef73);
    immediate(0x55);
    at(0x4203ef75);
    set(ax, reg(bp) - 0x1b8);
    at(0x4203ef7b);
    push(ax);
    at(0x4203ef7c);
    immediate(0x83);
    at(0x4203ef81);
    set(ax, reg(bp) - 0x10c);
    at(0x4203ef87);
    push(ax);
    at(0x4203ef88);
    push(si);
    child(0x4203ef89, 0x4203e27d);
    at(0x4203ef8e);
    add(sp, 24);
    at(0x4203ef91);
    test(ax);
    at(0x4203ef93);
    if (zero())
        goto finish;
    at(0x4203ef99);
    clear(cx);
    at(0x4203ef9b);
    set(dx, reg(di) + 0x20);
    at(0x4203ef9e);
    copy(si, cx);
    at(0x4203efa0);
    save(back(0x1bc), dx);
    do {
        at(0x4203efa6);
        test(si);
        at(0x4203efa8);
        if (zero())
            goto current_status;
        at(0x4203efae);
        set(cx, load(reg(dx)));
        at(0x4203efb0);
        set(ax, reg(bp) - 0x10c);
        do {
            at(0x4203efb6);
            part(di, load(reg(ax), 2), 16);
            at(0x4203efb9);
            compare_unit(cx, 0, di, false);
            at(0x4203efbc);
            set(di, slot(back(0x1c8)));
            at(0x4203efc2);
            if (!zero())
                goto mismatch;
            at(0x4203efc4);
            cmp16(load(reg(ax), 2), 0);
            at(0x4203efc8);
            if (zero())
                break;
            at(0x4203efca);
            part(dx, load(reg(ax) + 2, 2), 16);
            at(0x4203efce);
            compare_unit(cx, 2, dx, false);
            at(0x4203efd2);
            save(back(0x1be), dx, 2);
            at(0x4203efd9);
            set(dx, slot(back(0x1bc)));
            at(0x4203efdf);
            if (!zero())
                goto mismatch;
            at(0x4203efe1);
            add(ax, 4);
            at(0x4203efe4);
            add(cx, 4);
            at(0x4203efe7);
            cmp16(slot(back(0x1be), 2), 0);
            at(0x4203efef);
        } while (!zero());
        at(0x4203eff1);
        clear(cx);
        at(0x4203eff3);
        copy(ax, cx);
        at(0x4203eff5);
        goto compared;
    mismatch:
        at(0x4203eff7);
        borrow_mask(ax);
        at(0x4203eff9);
        set(ax, reg(ax) | 1u);
        logical(reg(ax));
        at(0x4203effc);
        clear(cx);
    compared:
        at(0x4203effe);
        test(ax);
        at(0x4203f000);
        if (zero())
            goto unchanged;
        at(0x4203f002);
        set(ax, reg(bp) - 0x10c);
        at(0x4203f008);
        push(ax);
        at(0x4203f009);
        push(si);
        at(0x4203f00a);
        push(di);
        child(0x4203f00b, 0x4203e831);
        at(0x4203f010);
        set(dx, slot(back(0x1bc)));
        at(0x4203f016);
        add(sp, 12);
        at(0x4203f019);
        test(ax);
        at(0x4203f01b);
        if (zero())
            goto failed_category;
        at(0x4203f01d);
        add(bx, 1, true);
        at(0x4203f01e);
        clear(cx);
        at(0x4203f020);
        goto current_status;
    failed_category:
        at(0x4203f022);
        clear(cx);
        at(0x4203f024);
        copy(ax, cx);
        at(0x4203f026);
        save(back(0x1c4), ax);
        at(0x4203f02c);
        goto next_category;
    unchanged:
        at(0x4203f02e);
        add(bx, 1, true);
    current_status:
        at(0x4203f02f);
        set(ax, slot(back(0x1c4)));
    next_category:
        at(0x4203f035);
        add(si, 1, true);
        at(0x4203f036);
        add(dx, 0x10);
        at(0x4203f039);
        save(back(0x1bc), dx);
        at(0x4203f03f);
        compare(reg(si), 5);
        at(0x4203f042);
    } while (signed_le());
    at(0x4203f048);
    test(ax);
    at(0x4203f04a);
    if (!zero())
        goto join;
    at(0x4203f04c);
    test(bx);
    at(0x4203f04e);
    if (!zero())
        goto join;
    at(0x4203f050);
    copy(ax, cx);
    at(0x4203f052);
    goto finish;
join:
    at(0x4203f054);
    push(di);
    child(0x4203f055, 0x4203ebf1);
    at(0x4203f05a);
    pop(cx);
finish:
    at(0x4203f05b);
    set(cx, slot(back(4)));
    at(0x4203f05e);
    pop(di);
    at(0x4203f05f);
    pop(si);
    at(0x4203f060);
    xor_frame(*this, cx);
    at(0x4203f062);
    pop(bx);
    runtime(0x4203f063, 0x41da7c5c);
    at(0x4203f068);
    leave();
    at(0x4203f069);
    ret(call);
    return;
bounds:
    runtime(0x4203f06a, 0x41e025d8);
failure:
    at(0x4203f06f);
    clear(ax);
    at(0x4203f071);
    push(ax);
    at(0x4203f072);
    push(ax);
    at(0x4203f073);
    push(ax);
    at(0x4203f074);
    push(ax);
    at(0x4203f075);
    push(ax);
    terminal(0x4203f076, 0x4203f07b);
}
} // namespace fc::text_detail
