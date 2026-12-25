#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U mask_slot = 0x58, name_slot = 0x2a0;

constexpr U back(U displacement) {
    return 0u - displacement;
}

void combine(const NameEngine& m, R dest, R source, char op) {
    const auto left = m.cpu.reg(dest), right = m.cpu.reg(source);
    const U a = left.read(), b = right.read();
    if (op == '-') {
        m.set(dest, a - b);
        m.arithmetic(a, b, a - b, false);
    } else {
        const U value = op == '^' ? a ^ b : a & b;
        m.set(dest, value);
        m.logical(value);
    }
}

void select_bits(const NameEngine& m, R dest, U mask, bool keep) {
    const U old = m.reg(dest), value = keep ? (old & mask) : (old | mask);
    m.set(dest, value);
    m.logical(value);
}

void add_status(const NameEngine& m, U bits) {
    const U address = m.reg(si) + mask_slot;
    const U value = m.load(address) | bits;
    m.store(address, value);
    m.logical(value);
}

void retain_status(const NameEngine& m, R source) {
    const auto base = m.cpu.reg(si), value = m.cpu.reg(source);
    const U address = base.read() + mask_slot;
    m.and_data(address, value.read());
}

void compare_saved(const NameEngine& m) {
    const auto left = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U a = left.read_masked(0xffff), offset = frame.read() - 0x88;
    m.cmp16(a, m.load(offset, 2, true));
}

void compare_field(const NameEngine& m, R dest, R source) {
    const auto address = m.cpu.reg(dest), value = m.cpu.reg(source);
    const U base = address.read(), unit = value.read_masked(0xffff);
    m.cmp16(m.load(base, 2), unit);
}

// Both callbacks return the complement of bit two as a single bit.
// SHR by two leaves AF and OF undefined until the subsequent AND.
void continue_bit(const NameEngine& m, U start) {
    m.at(start);
    m.set(ax, m.load(m.reg(si) + mask_slot));
    m.at(start + 3);
    const U value = m.reg(ax);
    m.set(ax, value >> 2);
    m.flags.apply({cf | pf | zf | sf, Integer::value_flags(value >> 2, 0x80000000u) | ((value >> 1) & 1),
                   af | of});
    m.at(start + 6);
    m.set(ax, ~m.reg(ax));
    m.at(start + 8);
    select_bits(m, ax, 1, true);
}

// All three sites scan two-byte units. The address of the last unit
// comes from the live register even when a read has a side effect.
void scan_name(const NameEngine& m, U start, bool saved) {
    do {
        m.at(start);
        m.part(ax, m.load(m.reg(cx), 2), 16);
        m.at(start + 3);
        m.add(cx, 2);
        m.at(start + 6);
        if (saved)
            compare_saved(m);
        else
            m.cmp16(m.word(ax), m.word(bx));
        m.at(start + (saved ? 13u : 9u));
    } while (!m.zero());
}
} // namespace

void NameEngine::language_callback(const Call& call) const {
    prologue(0x4204e03e);
    at(0x4204e043);
    sub(sp, 0xf4);
    at(0x4204e049);
    set(ax, load(0x42262700));
    at(0x4204e04e);
    combine(*this, ax, bp, '^');
    at(0x4204e050);
    save(back(4), ax);
    at(0x4204e053);
    push(si);
    at(0x4204e054);
    push(di);
    at(0x4204e055);
    set(di, slot(8));
    runtime(0x4204e058, 0x4203dac4);
    at(0x4204e05d);
    copy(si, ax);
    at(0x4204e05f);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e065);
    immediate(120);
    at(0x4204e067);
    push(ax);
    at(0x4204e068);
    set(cx, load(reg(si) + 0x60));
    at(0x4204e06b);
    negate(cx);
    at(0x4204e06d);
    borrow_mask(cx);
    at(0x4204e06f);
    select_bits(*this, cx, 0xfffff002, true);
    at(0x4204e075);
    add(cx, 0x1001);
    at(0x4204e07b);
    push(cx);
    at(0x4204e07c);
    push(di);
    child(0x4204e07d, 0x4203fb6a);
    at(0x4204e082);
    test(ax);
    at(0x4204e084);
    if (zero()) {
        at(0x4204e086);
        retain_status(*this, ax);
        at(0x4204e089);
        add(ax, 1, true);
        at(0x4204e08a);
    } else {
        at(0x4204e08c);
        set(ax, reg(bp) - 0xf4);
        at(0x4204e092);
        push(ax);
        at(0x4204e093);
        push_data(si, 0x50);
        child(0x4204e096, 0x4202de0b);
        at(0x4204e09b);
        pop(cx);
        at(0x4204e09c);
        pop(cx);
        at(0x4204e09d);
        test(ax);
        at(0x4204e09f);
        if (zero()) {
            at(0x4204e0a1);
            copy(cx, di);
            at(0x4204e0a3);
            push(bx);
            at(0x4204e0a4);
            clear(bx);
            at(0x4204e0a6);
            set(dx, reg(cx) + 2);
            scan_name(*this, 0x4204e0a9, false);
            at(0x4204e0b4);
            combine(*this, cx, dx, '-');
            at(0x4204e0b6);
            sar1(cx);
            at(0x4204e0b8);
            set(ax, reg(cx) + 1);
            at(0x4204e0bb);
            push(ax);
            at(0x4204e0bc);
            push(di);
            at(0x4204e0bd);
            set(ax, reg(si) + name_slot);
            at(0x4204e0c3);
            immediate(85);
            at(0x4204e0c5);
            push(ax);
            child(0x4204e0c6, 0x4204d88d);
            at(0x4204e0cb);
            add(sp, 16);
            at(0x4204e0ce);
            test(ax);
            at(0x4204e0d0);
            if (!zero()) {
                at(0x4204e0f2);
                push(bx);
                at(0x4204e0f3);
                push(bx);
                at(0x4204e0f4);
                push(bx);
                at(0x4204e0f5);
                push(bx);
                at(0x4204e0f6);
                push(bx);
                terminal(0x4204e0f7, 0x4204e0fc);
            }
            at(0x4204e0d2);
            add_status(*this, 4);
            at(0x4204e0d6);
            pop(bx);
        }
        continue_bit(*this, 0x4204e0d7);
    }
    at(0x4204e0e2);
    set(cx, slot(back(4)));
    at(0x4204e0e5);
    pop(di);
    at(0x4204e0e6);
    combine(*this, cx, bp, '^');
    at(0x4204e0e8);
    pop(si);
    runtime(0x4204e0e9, 0x41da7c5c);
    at(0x4204e0ee);
    leave();
    at(0x4204e0ef);
    ret(call, 12);
}

void NameEngine::region_callback(const Call& call) const {
    // Look up the region first. Three-letter requests use the short form.
    prologue(0x4204dd04);
    at(0x4204dd09);
    sub(sp, 0x88);
    at(0x4204dd0f);
    set(ax, load(0x42262700));
    at(0x4204dd14);
    combine(*this, ax, bp, '^');
    at(0x4204dd16);
    save(back(4), ax);
    at(0x4204dd19);
    push(si);
    at(0x4204dd1a);
    push(di);
    at(0x4204dd1b);
    set(di, slot(8));
    runtime(0x4204dd1e, 0x4203dac4);
    at(0x4204dd23);
    copy(si, ax);
    at(0x4204dd25);
    set(ax, reg(bp) - 0x84);
    at(0x4204dd2b);
    immediate(64);
    at(0x4204dd2d);
    push(ax);
    at(0x4204dd2e);
    set(cx, load(reg(si) + 0x64));
    at(0x4204dd31);
    negate(cx);
    at(0x4204dd33);
    borrow_mask(cx);
    at(0x4204dd35);
    select_bits(*this, cx, 0xfffff005, true);
    at(0x4204dd3b);
    add(cx, 0x1002);
    at(0x4204dd41);
    push(cx);
    at(0x4204dd42);
    push(di);
    child(0x4204dd43, 0x4203fb6a);
    at(0x4204dd48);
    test(ax);
    at(0x4204dd4a);
    if (zero()) {
        at(0x4204dd4c);
        retain_status(*this, ax);
        at(0x4204dd4f);
        add(ax, 1, true);
        at(0x4204dd50);
        goto finish;
    }
    at(0x4204dd55);
    push(bx);
    at(0x4204dd56);
    set(ax, reg(bp) - 0x84);
    at(0x4204dd5c);
    push(ax);
    at(0x4204dd5d);
    push_data(si, 0x54);
    child(0x4204dd60, 0x4202de0b);
    at(0x4204dd65);
    clear(bx);
    at(0x4204dd67);
    save(back(0x88), bx);
    at(0x4204dd6d);
    pop(cx);
    at(0x4204dd6e);
    pop(cx);
    at(0x4204dd6f);
    test(ax);
    at(0x4204dd71);
    if (!zero())
        goto check_language;

    // Matching region. Try exact language, bounded prefix and the
    // nine-unit locale comparison in priority order.
    at(0x4204dd77);
    immediate(64);
    at(0x4204dd79);
    set(ax, reg(bp) - 0x84);
    at(0x4204dd7f);
    push(ax);
    at(0x4204dd80);
    set(ax, load(reg(si) + 0x60));
    at(0x4204dd83);
    negate(ax);
    at(0x4204dd85);
    borrow_mask(ax);
    at(0x4204dd87);
    select_bits(*this, ax, 0xfffff002, true);
    at(0x4204dd8c);
    add(ax, 0x1001);
    at(0x4204dd91);
    push(ax);
    at(0x4204dd92);
    push(di);
    child(0x4204dd93, 0x4203fb6a);
    at(0x4204dd98);
    test(ax);
    at(0x4204dd9a);
    if (zero()) {
        at(0x4204dd9c);
        retain_status(*this, bx);
        at(0x4204dd9f);
        goto failed_language;
    }
    at(0x4204dda4);
    set(ax, reg(bp) - 0x84);
    at(0x4204ddaa);
    push(ax);
    at(0x4204ddab);
    push_data(si, 0x50);
    child(0x4204ddae, 0x4202de0b);
    at(0x4204ddb3);
    pop(cx);
    at(0x4204ddb4);
    pop(cx);
    at(0x4204ddb5);
    set(cx, load(reg(si) + mask_slot));
    at(0x4204ddb8);
    test(ax);
    at(0x4204ddba);
    if (zero()) {
        at(0x4204ddbc);
        select_bits(*this, cx, 0x304, false);
        at(0x4204ddc2);
        write_from(si, mask_slot, cx);
        at(0x4204ddc5);
        copy(cx, di);
        at(0x4204ddc7);
        set(dx, reg(cx) + 2);
        scan_name(*this, 0x4204ddca, false);
        at(0x4204ddd5);
        goto store_match;
    }
    at(0x4204ddd7);
    logical(low(cx) & 2, 8);
    at(0x4204ddda);
    if (!zero())
        goto check_language;
    at(0x4204dddc);
    compare_data_register(si, 0x5c, bx);
    at(0x4204dddf);
    if (zero())
        goto try_name;
    at(0x4204dde1);
    push_data(si, 0x5c);
    at(0x4204dde4);
    set(ax, reg(bp) - 0x84);
    at(0x4204ddea);
    push(ax);
    at(0x4204ddeb);
    push_data(si, 0x50);
    child(0x4204ddee, 0x4202df88);
    at(0x4204ddf3);
    add(sp, 12);
    at(0x4204ddf6);
    test(ax);
    at(0x4204ddf8);
    if (!zero())
        goto try_name;
    at(0x4204ddfa);
    add_status(*this, 2);
    at(0x4204ddfe);
    copy(cx, di);
    at(0x4204de00);
    set(dx, reg(cx) + 2);
    scan_name(*this, 0x4204de03, false);
    at(0x4204de0e);
    goto store_match;
try_name:
    at(0x4204de10);
    logical(load(reg(si) + mask_slot, 1) & 1, 8);
    at(0x4204de14);
    if (!zero())
        goto check_language;
    at(0x4204de16);
    push(di);
    child(0x4204de17, 0x4204e274);
    at(0x4204de1c);
    pop(cx);
    at(0x4204de1d);
    test(ax);
    at(0x4204de1f);
    if (zero())
        goto check_language;
    at(0x4204de21);
    add_status(*this, 1);
    at(0x4204de25);
    copy(cx, di);
    at(0x4204de27);
    set(dx, reg(cx) + 2);
    scan_name(*this, 0x4204de2a, false);
store_match:
    at(0x4204de35);
    combine(*this, cx, dx, '-');
    at(0x4204de37);
    sar1(cx);
    at(0x4204de39);
    set(ax, reg(cx) + 1);
    at(0x4204de3c);
    push(ax);
    at(0x4204de3d);
    push(di);
    at(0x4204de3e);
    set(ax, reg(si) + name_slot);
    at(0x4204de44);
    immediate(85);
    at(0x4204de46);
    push(ax);
    child(0x4204de47, 0x4204d88d);
    at(0x4204de4c);
    add(sp, 16);
    at(0x4204de4f);
    test(ax);
    at(0x4204de51);
    if (!zero())
        goto invalid;

check_language:
    // The second language request can produce a different value. Never
    // cache an earlier successful reply across this call.
    at(0x4204de57);
    set(ax, load(reg(si) + mask_slot));
    at(0x4204de5a);
    set(cx, 0x300);
    at(0x4204de5f);
    combine(*this, ax, cx, '&');
    at(0x4204de61);
    compare(reg(ax), reg(cx));
    at(0x4204de63);
    if (zero())
        goto decide;
    at(0x4204de69);
    set(cx, load(reg(si) + 0x60));
    at(0x4204de6c);
    set(ax, reg(bp) - 0x84);
    at(0x4204de72);
    negate(cx);
    at(0x4204de74);
    immediate(64);
    at(0x4204de76);
    borrow_mask(cx);
    at(0x4204de78);
    select_bits(*this, cx, 0xfffff002, true);
    at(0x4204de7e);
    push(ax);
    at(0x4204de7f);
    add(cx, 0x1001);
    at(0x4204de85);
    push(cx);
    at(0x4204de86);
    push(di);
    child(0x4204de87, 0x4203fb6a);
    at(0x4204de8c);
    test(ax);
    at(0x4204de8e);
    if (!zero())
        goto second_compare;
    at(0x4204de90);
    write_from(si, mask_slot, bx);
failed_language:
    at(0x4204de93);
    clear(ax);
    at(0x4204de95);
    add(ax, 1, true);
    at(0x4204de96);
    goto restore;
second_compare:
    at(0x4204de9b);
    set(ax, reg(bp) - 0x84);
    at(0x4204dea1);
    push(ax);
    at(0x4204dea2);
    push_data(si, 0x50);
    child(0x4204dea5, 0x4202de0b);
    at(0x4204deaa);
    pop(cx);
    at(0x4204deab);
    pop(cx);
    at(0x4204deac);
    test(ax);
    at(0x4204deae);
    if (!zero())
        goto decide;
    at(0x4204deb4);
    set(cx, load(reg(si) + mask_slot));
    at(0x4204deb7);
    select_bits(*this, cx, 0x200, false);
    at(0x4204debd);
    write_from(si, mask_slot, cx);
    at(0x4204dec0);
    compare_data_register(si, 0x60, bx);
    at(0x4204dec3);
    if (zero())
        goto full_language;
    at(0x4204dec5);
    select_bits(*this, cx, 0x100, false);
    at(0x4204decb);
    set(dx, reg(si) + name_slot);
    at(0x4204ded1);
    write_from(si, mask_slot, cx);
    at(0x4204ded4);
    compare_field(*this, dx, bx);
    at(0x4204ded7);
    if (!zero())
        goto decide;
    at(0x4204dedd);
    copy(cx, di);
    at(0x4204dedf);
    set(bx, reg(cx) + 2);
    scan_name(*this, 0x4204dee2, true);
    at(0x4204def1);
    goto store_first;
full_language:
    at(0x4204def6);
    compare_data_register(si, 0x5c, bx);
    at(0x4204def9);
    if (zero())
        goto mark_first;
    at(0x4204deff);
    set(dx, load(reg(si) + 0x50));
    at(0x4204df02);
    set(bx, reg(dx) + 2);
    do {
        at(0x4204df05);
        part(ax, load(reg(dx), 2), 16);
        at(0x4204df08);
        add(dx, 2);
        at(0x4204df0b);
        compare_saved(*this);
        at(0x4204df12);
    } while (!zero());
    at(0x4204df14);
    combine(*this, dx, bx, '-');
    at(0x4204df16);
    sar1(dx);
    at(0x4204df18);
    compare_register_data(dx, si, 0x5c);
    at(0x4204df1b);
    if (!zero())
        goto clear_first;
    at(0x4204df21);
    push(di);
    child(0x4204df22, 0x4204e274);
    at(0x4204df27);
    pop(cx);
    at(0x4204df28);
    test(ax);
    at(0x4204df2a);
    if (!zero())
        goto mark_matched;
    at(0x4204df2c);
    set(bx, load(reg(si) + 0x50));
    at(0x4204df2f);
    clear(dx);
    at(0x4204df31);
    set(cx, reg(bx) + 2);
    do {
        at(0x4204df34);
        part(ax, load(reg(bx), 2), 16);
        at(0x4204df37);
        add(bx, 2);
        at(0x4204df3a);
        cmp16(word(ax), word(dx));
        at(0x4204df3d);
    } while (!zero());
    at(0x4204df3f);
    push_data(si, 0x50);
    at(0x4204df42);
    combine(*this, bx, cx, '-');
    at(0x4204df44);
    sar1(bx);
    child(0x4204df46, 0x4204e2c1);
    at(0x4204df4b);
    pop(cx);
    at(0x4204df4c);
    compare(reg(ax), reg(bx));
    at(0x4204df4e);
    if (zero())
        goto decide;
mark_matched:
    at(0x4204df50);
    add_status(*this, 0x100);
    at(0x4204df57);
    set(dx, reg(si) + name_slot);
    at(0x4204df5d);
    clear(ax);
    at(0x4204df5f);
    compare_field(*this, dx, ax);
    at(0x4204df62);
    if (!zero())
        goto decide;
    at(0x4204df64);
    copy(cx, di);
    at(0x4204df66);
    set(bx, reg(cx) + 2);
    scan_name(*this, 0x4204df69, true);
store_first:
    at(0x4204df78);
    combine(*this, cx, bx, '-');
    at(0x4204df7a);
    sar1(cx);
    at(0x4204df7c);
    set(ax, reg(cx) + 1);
    at(0x4204df7f);
    push(ax);
    at(0x4204df80);
    push(di);
    at(0x4204df81);
    immediate(85);
    at(0x4204df83);
    push(dx);
    child(0x4204df84, 0x4204d88d);
    at(0x4204df89);
    add(sp, 16);
    at(0x4204df8c);
    test(ax);
    at(0x4204df8e);
    if (!zero())
        goto invalid_first;
decide:
    continue_bit(*this, 0x4204df90);
restore:
    at(0x4204df9b);
    pop(bx);
finish:
    at(0x4204df9c);
    set(cx, slot(back(4)));
    at(0x4204df9f);
    pop(di);
    at(0x4204dfa0);
    combine(*this, cx, bp, '^');
    at(0x4204dfa2);
    pop(si);
    runtime(0x4204dfa3, 0x41da7c5c);
    at(0x4204dfa8);
    leave();
    at(0x4204dfa9);
    ret(call, 12);
    return;
clear_first:
    at(0x4204dfac);
    clear(bx);
mark_first:
    at(0x4204dfae);
    select_bits(*this, cx, 0x100, false);
    at(0x4204dfb4);
    set(dx, reg(si) + name_slot);
    at(0x4204dfba);
    write_from(si, mask_slot, cx);
    at(0x4204dfbd);
    compare_field(*this, dx, bx);
    at(0x4204dfc0);
    if (!zero())
        goto decide;
    at(0x4204dfc2);
    copy(cx, di);
    at(0x4204dfc4);
    set(bx, reg(cx) + 2);
    scan_name(*this, 0x4204dfc7, true);
    at(0x4204dfd6);
    goto store_first;
invalid_first:
    at(0x4204dfd8);
    clear(bx);
invalid:
    at(0x4204dfda);
    push(bx);
    at(0x4204dfdb);
    push(bx);
    at(0x4204dfdc);
    push(bx);
    at(0x4204dfdd);
    push(bx);
    at(0x4204dfde);
    push(bx);
    terminal(0x4204dfdf, 0x4204dfe4);
}
} // namespace fc::text_detail
