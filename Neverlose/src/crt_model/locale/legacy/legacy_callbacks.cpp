#include "names.hpp"

namespace fc::text_detail {
namespace {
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

void mask_bits(const NameEngine& m, R dest, U mask) {
    const U value = m.reg(dest) & mask;
    m.set(dest, value);
    m.logical(value);
}

void set_bits(const NameEngine& m, R dest, U bits) {
    const U value = m.reg(dest) | bits;
    m.set(dest, value);
    m.logical(value);
}

void publish_bits(const NameEngine& m, U bits) {
    const U address = m.reg(di), value = m.load(address) | bits;
    m.store(address, value);
    m.logical(value);
}

void mask_status(const NameEngine& m) {
    const auto base = m.cpu.reg(di), mask = m.cpu.reg(ax);
    const U address = base.read(), value = mask.read();
    m.and_data(address, value);
}

void compare_saved_unit(const NameEngine& m) {
    const auto left = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U unit = left.read_masked(0xffff), address = frame.read() - 0xf8;
    m.cmp16(unit, m.load(address, 2, true));
}

void subtract_saved_start(const NameEngine& m) {
    const auto left = m.cpu.reg(dx), frame = m.cpu.reg(bp);
    const U end = left.read(), address = frame.read() - 0xfc, start = m.load(address, 4, true);
    m.set(dx, end - start);
    m.arithmetic(end, start, end - start, false);
}

void shift_status(const NameEngine& m) {
    const U value = m.reg(ax);
    m.set(ax, value >> 2);
    m.flags.apply({cf | pf | zf | sf, Integer::value_flags(value >> 2, 0x80000000u) | ((value >> 1) & 1),
                   af | of});
}
} // namespace

void NameEngine::legacy_pair_callback(const Call& call) const {
    prologue(0x4204e5e1);
    at(0x4204e5e6);
    sub(sp, 0xfc);
    at(0x4204e5ec);
    set(ax, load(0x42262700));
    at(0x4204e5f1);
    combine(*this, ax, bp, '^');
    at(0x4204e5f3);
    save(back(4), ax);
    at(0x4204e5f6);
    push(bx);
    at(0x4204e5f7);
    push(si);
    at(0x4204e5f8);
    set(si, slot(8));
    at(0x4204e5fb);
    push(di);
    runtime(0x4204e5fc, 0x4203dac4);
    at(0x4204e601);
    copy(bx, ax);
    runtime(0x4204e603, 0x4203dac4);
    at(0x4204e608);
    push(si);
    at(0x4204e609);
    set(di, load(reg(ax) + 0x34c));
    child(0x4204e60f, 0x4204ebd5);
    at(0x4204e614);
    pop(cx);
    at(0x4204e615);
    set(cx, load(reg(bx) + 0x64));
    at(0x4204e618);
    copy(si, ax);
    at(0x4204e61a);
    negate(cx);
    at(0x4204e61c);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e622);
    immediate(120);
    at(0x4204e624);
    borrow_mask(cx);
    at(0x4204e626);
    mask_bits(*this, cx, 0xfffff005);
    at(0x4204e62c);
    push(ax);
    at(0x4204e62d);
    add(cx, 0x1002);
    at(0x4204e633);
    push(cx);
    at(0x4204e634);
    push(si);
    indirect(0x4204e635, 0x421b8df0);
    at(0x4204e63b);
    clear_local(back(0xf8));
    at(0x4204e642);
    test(ax);
    at(0x4204e644);
    if (zero())
        goto unavailable;
    at(0x4204e64a);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e650);
    push(ax);
    at(0x4204e651);
    push_data(bx, 0x54);
    child(0x4204e654, 0x4202de0b);
    at(0x4204e659);
    pop(cx);
    at(0x4204e65a);
    pop(cx);
    at(0x4204e65b);
    test(ax);
    at(0x4204e65d);
    if (!zero())
        goto check_language;

    // A matching country permits exact, prefix and primary-language candidates.
    at(0x4204e663);
    immediate(120);
    at(0x4204e665);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e66b);
    push(ax);
    at(0x4204e66c);
    set(ax, load(reg(bx) + 0x60));
    at(0x4204e66f);
    negate(ax);
    at(0x4204e671);
    borrow_mask(ax);
    at(0x4204e673);
    mask_bits(*this, ax, 0xfffff002);
    at(0x4204e678);
    add(ax, 0x1001);
    at(0x4204e67d);
    push(ax);
    at(0x4204e67e);
    push(si);
    indirect(0x4204e67f, 0x421b8df0);
    at(0x4204e685);
    test(ax);
    at(0x4204e687);
    if (zero())
        goto unavailable;
    at(0x4204e68d);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e693);
    push(ax);
    at(0x4204e694);
    push_data(bx, 0x50);
    child(0x4204e697, 0x4202de0b);
    at(0x4204e69c);
    pop(cx);
    at(0x4204e69d);
    pop(cx);
    at(0x4204e69e);
    set(cx, load(reg(di)));
    at(0x4204e6a0);
    test(ax);
    at(0x4204e6a2);
    if (!zero())
        goto check_prefix;
    at(0x4204e6a4);
    set_bits(*this, cx, 0x304);
    at(0x4204e6aa);
    write_from(di, 4, si);
    at(0x4204e6ad);
    write_from(di, 0, cx);
    at(0x4204e6af);
    goto publish_country;

check_prefix:
    at(0x4204e6b1);
    logical(low(cx) & 2, 8);
    at(0x4204e6b4);
    if (!zero())
        goto check_language;
    at(0x4204e6b6);
    compare(load(reg(bx) + 0x5c), 0);
    at(0x4204e6ba);
    if (zero())
        goto primary;
    at(0x4204e6bc);
    push_data(bx, 0x5c);
    at(0x4204e6bf);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e6c5);
    push(ax);
    at(0x4204e6c6);
    push_data(bx, 0x50);
    child(0x4204e6c9, 0x4202df88);
    at(0x4204e6ce);
    add(sp, 12);
    at(0x4204e6d1);
    test(ax);
    at(0x4204e6d3);
    if (!zero())
        goto primary;
    at(0x4204e6d5);
    publish_bits(*this, 2);
    at(0x4204e6d8);
    write_from(di, 8, si);
    at(0x4204e6db);
    set(cx, load(reg(bx) + 0x50));
    at(0x4204e6de);
    set(dx, reg(cx) + 2);
    do {
        at(0x4204e6e1);
        part(ax, load(reg(cx), 2), 16);
        at(0x4204e6e4);
        add(cx, 2);
        at(0x4204e6e7);
        compare_saved_unit(*this);
        at(0x4204e6ee);
    } while (!zero());
    at(0x4204e6f0);
    combine(*this, cx, dx, '-');
    at(0x4204e6f2);
    sar1(cx);
    at(0x4204e6f4);
    compare_register_data(cx, bx, 0x5c);
    at(0x4204e6f7);
    if (!zero())
        goto check_language;
    at(0x4204e6f9);
    write_from(di, 4, si);
    at(0x4204e6fc);
    goto check_language;
primary:
    at(0x4204e6fe);
    set(dx, load(reg(di)));
    at(0x4204e700);
    logical(low(dx) & 1, 8);
    at(0x4204e703);
    if (!zero())
        goto check_language;
    at(0x4204e705);
    push(si);
    child(0x4204e706, 0x4204eb3b);
    at(0x4204e70b);
    pop(cx);
    at(0x4204e70c);
    test(ax);
    at(0x4204e70e);
    if (zero())
        goto check_language;
    at(0x4204e710);
    set_bits(*this, dx, 1);
    at(0x4204e713);
    write_from(di, 0, dx);
publish_country:
    at(0x4204e715);
    write_from(di, 8, si);

check_language:
    at(0x4204e718);
    set(ax, load(reg(di)));
    at(0x4204e71a);
    set(cx, 0x300);
    at(0x4204e71f);
    combine(*this, ax, cx, '&');
    at(0x4204e721);
    compare(reg(ax), reg(cx));
    at(0x4204e723);
    if (zero())
        goto decision;
    at(0x4204e729);
    immediate(120);
    at(0x4204e72b);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e731);
    push(ax);
    at(0x4204e732);
    set(ax, load(reg(bx) + 0x60));
    at(0x4204e735);
    negate(ax);
    at(0x4204e737);
    borrow_mask(ax);
    at(0x4204e739);
    mask_bits(*this, ax, 0xfffff002);
    at(0x4204e73e);
    add(ax, 0x1001);
    at(0x4204e743);
    push(ax);
    at(0x4204e744);
    push(si);
    indirect(0x4204e745, 0x421b8df0);
    at(0x4204e74b);
    test(ax);
    at(0x4204e74d);
    if (zero())
        goto unavailable;
    at(0x4204e753);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e759);
    push(ax);
    at(0x4204e75a);
    push_data(bx, 0x50);
    child(0x4204e75d, 0x4202de0b);
    at(0x4204e762);
    pop(cx);
    at(0x4204e763);
    pop(cx);
    at(0x4204e764);
    test(ax);
    at(0x4204e766);
    if (!zero())
        goto retry;
    at(0x4204e768);
    set(cx, load(reg(di)));
    at(0x4204e76a);
    set_bits(*this, cx, 0x200);
    at(0x4204e770);
    write_from(di, 0, cx);
    at(0x4204e772);
    compare_data_register(bx, 0x60, ax);
    at(0x4204e775);
    if (zero())
        goto full_language;
accept:
    at(0x4204e777);
    set_bits(*this, cx, 0x100);
    at(0x4204e77d);
    write_from(di, 0, cx);
try_id:
    at(0x4204e77f);
    compare_data_register(di, 4, ax);
    at(0x4204e782);
    goto preserve_id;
full_language:
    at(0x4204e787);
    compare_data_register(bx, 0x5c, ax);
    at(0x4204e78a);
    if (zero())
        goto accept;
    at(0x4204e78c);
    set(dx, load(reg(bx) + 0x50));
    at(0x4204e78f);
    set(ax, reg(dx) + 2);
    at(0x4204e792);
    save(back(0xfc), ax);
    do {
        at(0x4204e798);
        part(ax, load(reg(dx), 2), 16);
        at(0x4204e79b);
        add(dx, 2);
        at(0x4204e79e);
        compare_saved_unit(*this);
        at(0x4204e7a5);
    } while (!zero());
    at(0x4204e7a7);
    subtract_saved_start(*this);
    at(0x4204e7ad);
    sar1(dx);
    at(0x4204e7af);
    compare_register_data(dx, bx, 0x5c);
    at(0x4204e7b2);
    if (!zero())
        goto accept_full;
    at(0x4204e7b4);
    push(di);
    at(0x4204e7b5);
    immediate(1);
    at(0x4204e7b7);
    push(si);
    child(0x4204e7b8, 0x4204eb60);
    at(0x4204e7bd);
    add(sp, 12);
    at(0x4204e7c0);
    test(ax);
    at(0x4204e7c2);
    if (zero())
        goto decision;
    at(0x4204e7c4);
    publish_bits(*this, 0x100);
    at(0x4204e7ca);
    clear(ax);
    at(0x4204e7cc);
    goto try_id;
accept_full:
    at(0x4204e7ce);
    clear(ax);
    at(0x4204e7d0);
    goto accept;

retry:
    // The full comparison is repeated with the current source pointer.
    at(0x4204e7d2);
    clear(ax);
    at(0x4204e7d4);
    compare_data_register(bx, 0x60, ax);
    at(0x4204e7d7);
    if (!zero())
        goto decision;
    at(0x4204e7d9);
    compare_data_register(bx, 0x5c, ax);
    at(0x4204e7dc);
    if (zero())
        goto decision;
    at(0x4204e7de);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e7e4);
    push(ax);
    at(0x4204e7e5);
    push_data(bx, 0x50);
    child(0x4204e7e8, 0x4202de0b);
    at(0x4204e7ed);
    pop(cx);
    at(0x4204e7ee);
    pop(cx);
    at(0x4204e7ef);
    test(ax);
    at(0x4204e7f1);
    if (!zero())
        goto decision;
    at(0x4204e7f3);
    push(di);
    at(0x4204e7f4);
    clear(bx);
    at(0x4204e7f6);
    push(bx);
    at(0x4204e7f7);
    push(si);
    child(0x4204e7f8, 0x4204eb60);
    at(0x4204e7fd);
    add(sp, 12);
    at(0x4204e800);
    test(ax);
    at(0x4204e802);
    if (zero())
        goto decision;
    at(0x4204e804);
    publish_bits(*this, 0x100);
    at(0x4204e80a);
    compare_data_register(di, 4, bx);
preserve_id:
    at(0x4204e80d);
    if (!zero())
        goto decision;
    at(0x4204e80f);
    write_from(di, 4, si);
decision:
    at(0x4204e812);
    set(ax, load(reg(di)));
    at(0x4204e814);
    shift_status(*this);
    at(0x4204e817);
    set(ax, ~reg(ax));
    at(0x4204e819);
    mask_bits(*this, ax, 1);
    at(0x4204e81c);
    goto finish;
unavailable:
    at(0x4204e81e);
    clear(ax);
    at(0x4204e820);
    write_from(di, 0, ax);
    at(0x4204e822);
    add(ax, 1, true);
finish:
    at(0x4204e823);
    set(cx, slot(back(4)));
    at(0x4204e826);
    pop(di);
    at(0x4204e827);
    pop(si);
    at(0x4204e828);
    combine(*this, cx, bp, '^');
    at(0x4204e82a);
    pop(bx);
    runtime(0x4204e82b, 0x41da7c5c);
    at(0x4204e830);
    leave();
    at(0x4204e831);
    ret(call, 4);
}

void NameEngine::legacy_language_callback(const Call& call) const {
    prologue(0x4204e893);
    at(0x4204e898);
    sub(sp, 0xf4);
    at(0x4204e89e);
    set(ax, load(0x42262700));
    at(0x4204e8a3);
    combine(*this, ax, bp, '^');
    at(0x4204e8a5);
    save(back(4), ax);
    at(0x4204e8a8);
    push(bx);
    at(0x4204e8a9);
    push(si);
    at(0x4204e8aa);
    set(si, slot(8));
    at(0x4204e8ad);
    push(di);
    runtime(0x4204e8ae, 0x4203dac4);
    at(0x4204e8b3);
    copy(bx, ax);
    runtime(0x4204e8b5, 0x4203dac4);
    at(0x4204e8ba);
    push(si);
    at(0x4204e8bb);
    set(di, load(reg(ax) + 0x34c));
    child(0x4204e8c1, 0x4204ebd5);
    at(0x4204e8c6);
    pop(cx);
    at(0x4204e8c7);
    set(cx, load(reg(bx) + 0x60));
    at(0x4204e8ca);
    copy(si, ax);
    at(0x4204e8cc);
    negate(cx);
    at(0x4204e8ce);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e8d4);
    immediate(120);
    at(0x4204e8d6);
    borrow_mask(cx);
    at(0x4204e8d8);
    mask_bits(*this, cx, 0xfffff002);
    at(0x4204e8de);
    push(ax);
    at(0x4204e8df);
    add(cx, 0x1001);
    at(0x4204e8e5);
    push(cx);
    at(0x4204e8e6);
    push(si);
    indirect(0x4204e8e7, 0x421b8df0);
    at(0x4204e8ed);
    test(ax);
    at(0x4204e8ef);
    if (!zero())
        goto compare_language;
    at(0x4204e8f1);
    mask_status(*this);
    at(0x4204e8f3);
    add(ax, 1, true);
    at(0x4204e8f4);
    goto finish;
compare_language:
    at(0x4204e8f6);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e8fc);
    push(ax);
    at(0x4204e8fd);
    push_data(bx, 0x50);
    child(0x4204e900, 0x4202de0b);
    at(0x4204e905);
    pop(cx);
    at(0x4204e906);
    pop(cx);
    at(0x4204e907);
    set(cx, load(reg(bx) + 0x60));
    at(0x4204e90a);
    test(ax);
    at(0x4204e90c);
    if (!zero())
        goto retry;
    at(0x4204e90e);
    test(cx);
    at(0x4204e910);
    if (!zero())
        goto accept;
    at(0x4204e912);
    push(di);
    at(0x4204e913);
    immediate(1);
    at(0x4204e915);
    goto default_language;
retry:
    at(0x4204e917);
    test(cx);
    at(0x4204e919);
    if (!zero())
        goto decision;
    at(0x4204e91b);
    compare_data_register(bx, 0x5c, cx);
    at(0x4204e91e);
    if (zero())
        goto decision;
    at(0x4204e920);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e926);
    push(ax);
    at(0x4204e927);
    push_data(bx, 0x50);
    child(0x4204e92a, 0x4202de0b);
    at(0x4204e92f);
    pop(cx);
    at(0x4204e930);
    pop(cx);
    at(0x4204e931);
    test(ax);
    at(0x4204e933);
    if (!zero())
        goto decision;
    at(0x4204e935);
    push(di);
    at(0x4204e936);
    push(ax);
default_language:
    at(0x4204e937);
    push(si);
    child(0x4204e938, 0x4204eb60);
    at(0x4204e93d);
    add(sp, 12);
    at(0x4204e940);
    test(ax);
    at(0x4204e942);
    if (zero())
        goto decision;
accept:
    at(0x4204e944);
    publish_bits(*this, 4);
    at(0x4204e947);
    write_from(di, 4, si);
    at(0x4204e94a);
    write_from(di, 8, si);
decision:
    at(0x4204e94d);
    set(ax, load(reg(di)));
    at(0x4204e94f);
    shift_status(*this);
    at(0x4204e952);
    set(ax, ~reg(ax));
    at(0x4204e954);
    mask_bits(*this, ax, 1);
finish:
    at(0x4204e957);
    set(cx, slot(back(4)));
    at(0x4204e95a);
    pop(di);
    at(0x4204e95b);
    pop(si);
    at(0x4204e95c);
    combine(*this, cx, bp, '^');
    at(0x4204e95e);
    pop(bx);
    runtime(0x4204e95f, 0x41da7c5c);
    at(0x4204e964);
    leave();
    at(0x4204e965);
    ret(call, 4);
}

void NameEngine::legacy_country_callback(const Call& call) const {
    prologue(0x4204e9b3);
    at(0x4204e9b8);
    sub(sp, 0xf4);
    at(0x4204e9be);
    set(ax, load(0x42262700));
    at(0x4204e9c3);
    combine(*this, ax, bp, '^');
    at(0x4204e9c5);
    save(back(4), ax);
    at(0x4204e9c8);
    push(bx);
    at(0x4204e9c9);
    push(si);
    at(0x4204e9ca);
    set(si, slot(8));
    at(0x4204e9cd);
    push(di);
    runtime(0x4204e9ce, 0x4203dac4);
    at(0x4204e9d3);
    copy(bx, ax);
    runtime(0x4204e9d5, 0x4203dac4);
    at(0x4204e9da);
    push(si);
    at(0x4204e9db);
    set(di, load(reg(ax) + 0x34c));
    child(0x4204e9e1, 0x4204ebd5);
    at(0x4204e9e6);
    pop(cx);
    at(0x4204e9e7);
    set(cx, load(reg(bx) + 0x64));
    at(0x4204e9ea);
    copy(si, ax);
    at(0x4204e9ec);
    negate(cx);
    at(0x4204e9ee);
    set(ax, reg(bp) - 0xf4);
    at(0x4204e9f4);
    immediate(120);
    at(0x4204e9f6);
    borrow_mask(cx);
    at(0x4204e9f8);
    mask_bits(*this, cx, 0xfffff005);
    at(0x4204e9fe);
    push(ax);
    at(0x4204e9ff);
    add(cx, 0x1002);
    at(0x4204ea05);
    push(cx);
    at(0x4204ea06);
    push(si);
    indirect(0x4204ea07, 0x421b8df0);
    at(0x4204ea0d);
    test(ax);
    at(0x4204ea0f);
    if (!zero())
        goto compare_country;
    at(0x4204ea11);
    mask_status(*this);
    at(0x4204ea13);
    add(ax, 1, true);
    at(0x4204ea14);
    goto finish;
compare_country:
    at(0x4204ea16);
    set(ax, reg(bp) - 0xf4);
    at(0x4204ea1c);
    push(ax);
    at(0x4204ea1d);
    push_data(bx, 0x54);
    child(0x4204ea20, 0x4202de0b);
    at(0x4204ea25);
    pop(cx);
    at(0x4204ea26);
    pop(cx);
    at(0x4204ea27);
    test(ax);
    at(0x4204ea29);
    if (!zero())
        goto decision;
    at(0x4204ea2b);
    push(si);
    child(0x4204ea2c, 0x4204eb3b);
    at(0x4204ea31);
    pop(cx);
    at(0x4204ea32);
    test(ax);
    at(0x4204ea34);
    if (zero())
        goto decision;
    // Country-only publication places the country ID before the language ID.
    at(0x4204ea36);
    publish_bits(*this, 4);
    at(0x4204ea39);
    write_from(di, 8, si);
    at(0x4204ea3c);
    write_from(di, 4, si);
decision:
    at(0x4204ea3f);
    set(ax, load(reg(di)));
    at(0x4204ea41);
    shift_status(*this);
    at(0x4204ea44);
    set(ax, ~reg(ax));
    at(0x4204ea46);
    mask_bits(*this, ax, 1);
finish:
    at(0x4204ea49);
    set(cx, slot(back(4)));
    at(0x4204ea4c);
    pop(di);
    at(0x4204ea4d);
    pop(si);
    at(0x4204ea4e);
    combine(*this, cx, bp, '^');
    at(0x4204ea50);
    pop(bx);
    runtime(0x4204ea51, 0x41da7c5c);
    at(0x4204ea56);
    leave();
    at(0x4204ea57);
    ret(call, 4);
}
} // namespace fc::text_detail
