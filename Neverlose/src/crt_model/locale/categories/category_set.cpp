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

void combine(const Integer& m, R dst, R src, bool plus) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U a = left.read(), b = dst == src ? a : right.read(), value = plus ? a + b : a - b;
    m.set(dst, value);
    m.arithmetic(a, b, value, plus);
}

// Capture the original operands before resolving deferred words. Each
// indexed instruction repeats the address calculation with its live inputs.
U element(const Integer& m, R base, R index, U scale, U offset) {
    const auto first = m.cpu.reg(base), second = m.cpu.reg(index);
    const U start = first.read(), position = second.read();
    return start + position * scale + offset;
}

void put_element(const Integer& m, R base, R index, U scale, U offset, R source) {
    const auto input = m.cpu.reg(source);
    const U address = element(m, base, index, scale, offset);
    m.store(address, input.read());
}

void push_element(const Integer& m, R base, R index, U scale, U offset) {
    const auto top = m.cpu.reg(sp), first = m.cpu.reg(base), second = m.cpu.reg(index);
    const U before = top.read(), start = first.read(), position = second.read();
    const U address = start + position * scale + offset;
    m.cpu.push_word_with_captured_esp(before, m.load(address));
}

void compare_page(const Integer& m) {
    const auto page = m.cpu.reg(ax);
    const U address = element(m, si, dx, 8, 0);
    const U value = page.read();
    m.compare(value, m.load(address));
}

void mask_class(const Integer& m) {
    const auto bits = m.cpu.reg(cx);
    const U address = element(m, bp, ax, 2, back(0x20c));
    const U mask = bits.read_masked(0xffff), value = m.load(address, 2, true) & mask;
    m.store(address, value, 2, true);
    m.logical(value, 16);
}

void category_offset(const Integer& m) {
    const U old = m.reg(si), value = old << 4;
    m.set(si, value);
    m.flags.apply(
        {cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | ((old >> 28) & 1), af | of});
}

void initializer_offset(const Integer& m) {
    const auto product = std::int64_t(std::bit_cast<std::int32_t>(m.reg(bx))) * 12;
    const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
    m.set(ax, U(product));
    m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | zf | sf});
}
} // namespace

void NameEngine::set_category(const Call& call) const {
    prologue(0x4203e831);
    at(0x4203e836);
    sub(sp, 0x2e8);
    at(0x4203e83c);
    set(ax, load(0x42262700));
    at(0x4203e841);
    xor_frame(*this, ax);
    at(0x4203e843);
    save(back(4), ax);
    at(0x4203e846);
    push(bx);
    at(0x4203e847);
    set(bx, slot(12));
    at(0x4203e84a);
    push(si);
    at(0x4203e84b);
    set(si, slot(16));
    at(0x4203e84e);
    push(di);
    at(0x4203e84f);
    set(di, slot(8));
    at(0x4203e852);
    save(back(0x2e0), bx);
    runtime(0x4203e858, 0x4203dac4);
    at(0x4203e85d);
    add(ax, 0x278);
    at(0x4203e862);
    save(back(0x2dc), ax);
    at(0x4203e868);
    set(ax, reg(bp) - 0x2c4);
    at(0x4203e86e);
    push(ax);
    at(0x4203e86f);
    immediate(0x55);
    at(0x4203e871);
    set(ax, reg(bp) - 0x2b8);
    at(0x4203e877);
    push(ax);
    at(0x4203e878);
    immediate(0x83);
    at(0x4203e87d);
    set(ax, reg(bp) - 0x10c);
    at(0x4203e883);
    push(ax);
    at(0x4203e884);
    push(si);
    child(0x4203e885, 0x4203e27d);
    at(0x4203e88a);
    add(sp, 0x18);
    at(0x4203e88d);
    test(ax);
    at(0x4203e88f);
    if (zero())
        goto fail;

    // Compare the expanded name with the category's current string. The
    // first unit is read again for the NUL test. The second uses a spill.
    at(0x4203e895);
    set(si, reg(bx) + 2);
    at(0x4203e898);
    store(reg(bp) - 0x2cc, 4, 4, true);
    at(0x4203e8a2);
    category_offset(*this);
    at(0x4203e8a5);
    set(ax, reg(bp) - 0x10c);
    at(0x4203e8ab);
    save(back(0x2c8), si);
    at(0x4203e8b1);
    set(dx, load(element(*this, si, di, 1, 0)));
    at(0x4203e8b4);
    copy(cx, dx);
    do {
        at(0x4203e8b6);
        part(si, load(reg(ax), 2), 16);
        at(0x4203e8b9);
        clear_local(back(0x2bc));
        at(0x4203e8c0);
        compare_unit(cx, 0, si, false);
        at(0x4203e8c3);
        set(si, slot(back(0x2c8)));
        at(0x4203e8c9);
        if (!zero())
            goto mismatch;
        at(0x4203e8cb);
        cmp16(load(reg(ax), 2), 0);
        at(0x4203e8cf);
        if (zero())
            break;
        at(0x4203e8d1);
        part(si, load(reg(ax) + 2, 2), 16);
        at(0x4203e8d5);
        compare_unit(cx, 2, si, false);
        at(0x4203e8d9);
        save(back(0x2be), si, 2);
        at(0x4203e8e0);
        set(si, slot(back(0x2c8)));
        at(0x4203e8e6);
        if (!zero())
            goto mismatch;
        at(0x4203e8e8);
        add(ax, 4);
        at(0x4203e8eb);
        add(cx, 4);
        at(0x4203e8ee);
        cmp16(slot(back(0x2be), 2), 0);
        at(0x4203e8f6);
    } while (!zero());
    at(0x4203e8f8);
    set(ax, slot(back(0x2bc)));
    at(0x4203e8fe);
    goto compared;
mismatch:
    at(0x4203e900);
    borrow_mask(ax);
    at(0x4203e902);
    set(ax, reg(ax) | 1u);
    logical(reg(ax));
compared:
    at(0x4203e905);
    test(ax);
    at(0x4203e907);
    if (!zero())
        goto allocate;
    at(0x4203e909);
    copy(ax, dx);
    at(0x4203e90b);
    goto finish;

allocate:
    at(0x4203e910);
    set(cx, reg(bp) - 0x10c);
    at(0x4203e916);
    set(dx, reg(cx) + 2);
    do {
        at(0x4203e919);
        part(ax, load(reg(cx), 2), 16);
        at(0x4203e91c);
        add(cx, 2);
        at(0x4203e91f);
        const auto unit = cpu.reg(ax), frame = cpu.reg(bp);
        const U value = unit.read_masked(0xffff), address = frame.read() - 0x2bc;
        cmp16(value, load(address, 2, true));
        at(0x4203e926);
    } while (!zero());
    at(0x4203e928);
    combine(*this, cx, dx, false);
    at(0x4203e92a);
    sar1(cx);
    at(0x4203e92c);
    set(ax, reg(cx) + 1);
    at(0x4203e92f);
    save(back(0x2c0), ax);
    at(0x4203e935);
    set(ax, reg(ax) * 2 + 4);
    at(0x4203e93c);
    push(ax);
    runtime(0x4203e93d, 0x4203d872);
    at(0x4203e942);
    save(back(0x2d4), ax);
    at(0x4203e948);
    pop(cx);
    at(0x4203e949);
    test(ax);
    at(0x4203e94b);
    if (zero())
        goto fail;

    // Save the current fields after the allocation. The four-byte count
    // directly precedes the replacement string in this allocation.
    at(0x4203e951);
    set(cx, load(element(*this, si, di, 1, 0)));
    at(0x4203e954);
    add(ax, 4);
    at(0x4203e957);
    save(back(0x2d0), cx);
    at(0x4203e95d);
    set(cx, load(element(*this, di, bx, 4, 0xa0)));
    at(0x4203e964);
    save(back(0x2e4), cx);
    at(0x4203e96a);
    set(cx, load(reg(di) + 8));
    at(0x4203e96d);
    save(back(0x2e8), cx);
    at(0x4203e973);
    set(cx, reg(bp) - 0x10c);
    at(0x4203e979);
    push(cx);
    at(0x4203e97a);
    push_slot(back(0x2c0));
    at(0x4203e980);
    save(back(0x2d8), ax);
    at(0x4203e986);
    push(ax);
    child(0x4203e987, 0x4203f854);
    at(0x4203e98c);
    add(sp, 12);
    at(0x4203e98f);
    test(ax);
    at(0x4203e991);
    if (!zero())
        goto invalid;
    at(0x4203e997);
    cmp16(slot(back(0x10c), 2), 0x43);
    at(0x4203e99f);
    set(ax, slot(back(0x2d8)));
    at(0x4203e9a5);
    put_element(*this, si, di, 1, 0, ax);
    at(0x4203e9a8);
    if (!zero())
        goto duplicate;
    at(0x4203e9aa);
    cmp16(slot(back(0x10a), 2), 0);
    at(0x4203e9b2);
    if (!zero())
        goto duplicate;
    at(0x4203e9b4);
    set(ax, slot(back(0x2bc)));
    at(0x4203e9ba);
    goto identifier;
duplicate:
    at(0x4203e9bc);
    set(ax, reg(bp) - 0x2b8);
    at(0x4203e9c2);
    push(ax);
    child(0x4203e9c3, 0x4203e18f);
    at(0x4203e9c8);
    pop(cx);
identifier:
    at(0x4203e9c9);
    put_element(*this, di, bx, 4, 0xa0, ax);
    at(0x4203e9d0);
    compare(reg(bx), 2);
    at(0x4203e9d3);
    if (!zero())
        goto other;

    // Rotate five (page, classification) pairs. On a hit beyond slot zero
    // the displaced pair is written back into the matched position.
    at(0x4203e9d9);
    set(si, slot(back(0x2dc)));
    at(0x4203e9df);
    set(ax, slot(back(0x2c4)));
    at(0x4203e9e5);
    set(dx, slot(back(0x2bc)));
    at(0x4203e9eb);
    write_from(di, 8, ax);
    at(0x4203e9ee);
    set(ax, load(reg(si) + 0x20));
    at(0x4203e9f1);
    set(cx, load(reg(si) + 0x24));
    at(0x4203e9f4);
    save(back(0x2c0), ax);
    at(0x4203e9fa);
    save(back(0x2c4), cx);
    do {
        at(0x4203ea00);
        set(ax, load(reg(di) + 8));
        at(0x4203ea03);
        compare_page(*this);
        at(0x4203ea06);
        if (zero())
            goto found;
        at(0x4203ea08);
        set(ax, load(element(*this, si, dx, 8, 0)));
        at(0x4203ea0b);
        set(bx, slot(back(0x2c0)));
        at(0x4203ea11);
        set(cx, load(element(*this, si, dx, 8, 4)));
        at(0x4203ea15);
        put_element(*this, si, dx, 8, 0, bx);
        at(0x4203ea18);
        set(bx, slot(back(0x2c4)));
        at(0x4203ea1e);
        put_element(*this, si, dx, 8, 4, bx);
        at(0x4203ea22);
        add(dx, 1, true);
        at(0x4203ea23);
        set(bx, slot(back(0x2e0)));
        at(0x4203ea29);
        save(back(0x2c0), ax);
        at(0x4203ea2f);
        save(back(0x2c4), cx);
        at(0x4203ea35);
        compare(reg(dx), 5);
        at(0x4203ea38);
    } while (bool(flags.read(sf) & sf) != bool(flags.read(of) & of));
    at(0x4203ea3a);
    goto check_cache;
found:
    at(0x4203ea3c);
    test(dx);
    at(0x4203ea3e);
    if (zero())
        goto check_cache;
    at(0x4203ea40);
    set(ax, load(element(*this, si, dx, 8, 0)));
    at(0x4203ea43);
    set(cx, load(element(*this, si, dx, 8, 4)));
    at(0x4203ea47);
    write_from(si, 0, ax);
    at(0x4203ea49);
    set(ax, slot(back(0x2c0)));
    at(0x4203ea4f);
    write_from(si, 4, cx);
    at(0x4203ea52);
    put_element(*this, si, dx, 8, 0, ax);
    at(0x4203ea55);
    set(ax, slot(back(0x2c4)));
    at(0x4203ea5b);
    put_element(*this, si, dx, 8, 4, ax);
check_cache:
    at(0x4203ea5f);
    compare(reg(dx), 5);
    at(0x4203ea62);
    if (!zero())
        goto cached;
    at(0x4203ea64);
    immediate(1);
    at(0x4203ea66);
    push_data(di, 8);
    at(0x4203ea69);
    set(ax, reg(bp) - 0x20c);
    at(0x4203ea6f);
    push(ax);
    at(0x4203ea70);
    immediate(0x7f);
    at(0x4203ea72);
    immediate(0x42165cc0);
    at(0x4203ea77);
    immediate(1);
    at(0x4203ea79);
    push_slot(back(0x2bc));
    child(0x4203ea7f, 0x42040f42);
    at(0x4203ea84);
    add(sp, 0x1c);
    at(0x4203ea87);
    test(ax);
    at(0x4203ea89);
    if (zero())
        goto unavailable;
    at(0x4203ea8b);
    set(ax, slot(back(0x2bc)));
    do {
        at(0x4203ea91);
        set(cx, 0x1ff);
        at(0x4203ea96);
        mask_class(*this);
        at(0x4203ea9e);
        add(ax, 1, true);
        at(0x4203ea9f);
        compare(reg(ax), 0x7f);
        at(0x4203eaa2);
    } while (flags.read(cf) & cf);
    at(0x4203eaa4);
    immediate(0xfe);
    at(0x4203eaa9);
    push_absolute(0x424ae0d4);
    at(0x4203eaaf);
    set(ax, reg(bp) - 0x20c);
    at(0x4203eab5);
    push(ax);
    runtime(0x4203eab6, 0x4200b31d);
    at(0x4203eabb);
    clear(dx);
    at(0x4203eabd);
    add(sp, 12);
    at(0x4203eac0);
    test(ax);
    at(0x4203eac2);
    part(dx, zero() ? 1u : 0u, 8);
    at(0x4203eac5);
    goto remember;
unavailable:
    at(0x4203eac7);
    set(dx, slot(back(0x2bc)));
remember:
    at(0x4203eacd);
    set(cx, slot(back(0x2cc)));
    at(0x4203ead3);
    copy(ax, si);
    at(0x4203ead5);
    combine(*this, cx, ax, true);
    at(0x4203ead7);
    write_from(cx, 0, dx);
    at(0x4203ead9);
    set(ax, load(reg(di) + 8));
    at(0x4203eadc);
    write_from(si, 0, ax);
    at(0x4203eade);
    goto publish;
cached:
    at(0x4203eae0);
    set(cx, reg(si) + 4);
publish:
    at(0x4203eae3);
    set(ax, load(reg(cx)));
    at(0x4203eae5);
    write_from(di, 0x18, ax);
    at(0x4203eae8);
    goto initialize;
other:
    at(0x4203eaea);
    compare(reg(bx), 1);
    at(0x4203eaed);
    if (zero()) {
        at(0x4203eaef);
        set(ax, slot(back(0x2c4)));
        at(0x4203eaf5);
        write_from(di, 0x10, ax);
        at(0x4203eaf8);
        goto initialize;
    }
    at(0x4203eafa);
    compare(reg(bx), 5);
    at(0x4203eafd);
    if (!zero())
        goto initialize;
    at(0x4203eaff);
    set(ax, slot(back(0x2c4)));
    at(0x4203eb05);
    write_from(di, 0x14, ax);
initialize:
    at(0x4203eb08);
    initializer_offset(*this);
    at(0x4203eb0b);
    push(di);
    at(0x4203eb0c);
    set(si, load(reg(ax) + 0x42165d48));
    at(0x4203eb12);
    copy(cx, si);
    indirect(0x4203eb14, 0x42529000);
    at(0x4203eb1a);
    {
        const auto top = cpu.reg(sp), address = cpu.reg(si);
        const U before = top.read(), target = address.read();
        const auto nested = cpu.begin_call_with_captured_esp(0x4203eb1a, 2, before);
        external(nested, target, false);
    }
    at(0x4203eb1c);
    pop(cx);
    at(0x4203eb1d);
    set(cx, slot(back(0x2d0)));
    at(0x4203eb23);
    test(ax);
    at(0x4203eb25);
    if (zero())
        goto commit;

    // Failure restores the old string first. Each cleanup sees the
    // identifier and page values still installed at that point.
    at(0x4203eb27);
    set(ax, slot(back(0x2c8)));
    at(0x4203eb2d);
    put_element(*this, ax, di, 1, 0, cx);
    at(0x4203eb30);
    push_element(*this, di, bx, 4, 0xa0);
    runtime(0x4203eb37, 0x4203d838);
    at(0x4203eb3c);
    set(cx, slot(back(0x2d4)));
    at(0x4203eb42);
    set(ax, slot(back(0x2e4)));
    at(0x4203eb48);
    push(cx);
    at(0x4203eb49);
    put_element(*this, di, bx, 4, 0xa0, ax);
    runtime(0x4203eb50, 0x4203d838);
    at(0x4203eb55);
    set(ax, slot(back(0x2e8)));
    at(0x4203eb5b);
    pop(cx);
    at(0x4203eb5c);
    pop(cx);
    at(0x4203eb5d);
    write_from(di, 8, ax);
fail:
    at(0x4203eb60);
    clear(ax);
finish:
    at(0x4203eb62);
    set(cx, slot(back(4)));
    at(0x4203eb65);
    pop(di);
    at(0x4203eb66);
    pop(si);
    at(0x4203eb67);
    xor_frame(*this, cx);
    at(0x4203eb69);
    pop(bx);
    runtime(0x4203eb6a, 0x41da7c5c);
    at(0x4203eb6f);
    leave();
    at(0x4203eb70);
    ret(call);
    return;

commit:
    at(0x4203eb71);
    compare(reg(cx), 0x424ae198);
    at(0x4203eb77);
    if (zero())
        goto retain;
    at(0x4203eb79);
    copy(si, bx);
    at(0x4203eb7b);
    set(cx, full);
    logical(full);
    at(0x4203eb7e);
    combine(*this, si, si, true);
    at(0x4203eb80);
    set(ax, load(element(*this, di, si, 8, 0x28)));
    at(0x4203eb84);
    locked_xadd(reg(ax), cx);
    at(0x4203eb88);
    if (!zero())
        goto retain;
    at(0x4203eb8a);
    push_element(*this, di, si, 8, 0x28);
    runtime(0x4203eb8e, 0x4203d838);
    at(0x4203eb93);
    push_element(*this, di, si, 8, 0x24);
    runtime(0x4203eb97, 0x4203d838);
    at(0x4203eb9c);
    push_element(*this, di, bx, 4, 0xa0);
    runtime(0x4203eba3, 0x4203d838);
    at(0x4203eba8);
    set(ax, slot(back(0x2c8)));
    at(0x4203ebae);
    add(sp, 12);
    at(0x4203ebb1);
    set(cx, slot(back(0x2bc)));
    at(0x4203ebb7);
    put_element(*this, ax, di, 1, 0, cx);
    at(0x4203ebba);
    put_element(*this, di, bx, 4, 0xa0, cx);
    at(0x4203ebc1);
    goto install;
retain:
    at(0x4203ebc3);
    set(ax, slot(back(0x2c8)));
install:
    // Reload the current string after the potential last-reference clears.
    at(0x4203ebc9);
    set(cx, slot(back(0x2d4)));
    at(0x4203ebcf);
    combine(*this, bx, bx, true);
    at(0x4203ebd1);
    store(reg(cx), 1);
    at(0x4203ebd7);
    set(ax, load(element(*this, ax, di, 1, 0)));
    at(0x4203ebda);
    put_element(*this, di, bx, 8, 0x28, cx);
    at(0x4203ebde);
    goto finish;
invalid:
    at(0x4203ebe0);
    set(ax, slot(back(0x2bc)));
    at(0x4203ebe6);
    push(ax);
    at(0x4203ebe7);
    push(ax);
    at(0x4203ebe8);
    push(ax);
    at(0x4203ebe9);
    push(ax);
    at(0x4203ebea);
    push(ax);
    terminal(0x4203ebeb, 0x4203ebf0);
}
} // namespace fc::text_detail
