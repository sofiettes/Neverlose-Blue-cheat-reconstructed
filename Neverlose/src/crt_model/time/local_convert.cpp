#include "names.hpp"
#include "utc_ops.hpp"

namespace fc::text_detail {
namespace {
void local_adc(const Integer& m, R dst, U b) {
    const U carry = m.flags.read(cf) & cf, a = m.reg(dst), result = a + b + carry;
    U bits = Integer::value_flags(result, 0x80000000u) | ((a ^ b ^ result) & af);
    if (result < a || (result == a && carry))
        bits |= cf;
    if (~(a ^ b) & (a ^ result) & 0x80000000u)
        bits |= of;
    m.set(dst, result);
    m.flags.apply({all, bits, 0});
}

// The two halves of the second adjustment are distinct read-modify-write
// instructions. A fault on the high half leaves the low half committed.
void local_subtract_slot(const Integer& m, U offset, R src, bool with_borrow) {
    const auto frame = m.cpu.reg(bp), source = m.cpu.reg(src);
    const U borrow = with_borrow ? (m.flags.read(cf) & cf) : 0u;
    const U address = frame.read() + offset, b = source.read(), a = m.load(address, 4, true);
    const U result = a - b - borrow;
    U bits = Integer::value_flags(result, 0x80000000u) | ((a ^ b ^ result) & af);
    if (a < b || (a == b && borrow))
        bits |= cf;
    if ((a ^ b) & (a ^ result) & 0x80000000u)
        bits |= of;
    m.store(address, result, 4, true);
    m.flags.apply({all, bits, 0});
}

void local_compare_slot(const Integer& m, U offset, R src) {
    const auto frame = m.cpu.reg(bp), source = m.cpu.reg(src);
    const U address = frame.read() + offset, value = source.read();
    m.compare(m.load(address, 4, true), value);
}

void local_add_bias(const Integer& m) {
    const auto left = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U a = left.read(), address = frame.read() - 0xc, b = m.load(address, 4, true);
    m.set(ax, a + b);
    m.arithmetic(a, b, a + b, true);
}

void local_add_days(const Integer& m, U offset) {
    const auto output = m.cpu.reg(si), source = m.cpu.reg(cx);
    const U address = output.read() + offset, b = source.read(), a = m.load(address);
    m.store(address, a + b);
    m.arithmetic(a, b, a + b, true);
}

void local_dec_year(const Integer& m) {
    const U address = m.reg(si) + 0x14, year = m.load(address);
    m.store(address, year - 1);
    m.arithmetic(year, 1, year - 1, false, true);
}

// The signed weekday calculation divides by EBX, leaving ECX available
// for the day-of-month and day-of-year corrections.
void local_weekday(const Integer& m) {
    const auto high = m.cpu.reg(dx), low_word = m.cpu.reg(ax), source = m.cpu.reg(bx);
    const U hi = high.read(), lo = low_word.read(), raw = source.read();
    const auto bits = (std::uint64_t(hi) << 32) | lo;
    const auto dividend = std::bit_cast<std::int64_t>(bits);
    const auto divisor = std::bit_cast<std::int32_t>(raw);
    if (!divisor || (bits == 0x8000000000000000ull && divisor == -1))
        throw Reject("invalid local weekday division");
    const auto quotient = dividend / divisor;
    if (quotient != std::bit_cast<std::int32_t>(U(quotient)))
        throw Reject("local weekday quotient out of range");
    m.set(ax, U(quotient));
    m.set(dx, U(dividend % divisor));
    m.flags.apply({0, 0, all});
}
} // namespace

void NameEngine::local_fields(const Call& call) const {
    prologue(0x42029e82);
    at(0x42029e87);
    sub(sp, 0x14);
    at(0x42029e8a);
    push(si);
    at(0x42029e8b);
    set(si, slot(8));
    at(0x42029e8e);
    test(si);
    at(0x42029e90);
    if (!zero())
        goto initialize;
    runtime(0x42029e92, 0x42026fb4);
    at(0x42029e97);
    immediate(0x16);
    at(0x42029e99);
    pop(si);
    at(0x42029e9a);
    write_from(ax, 0, si);
    child(0x42029e9c, 0x42028cdf);
    at(0x42029ea1);
    copy(ax, si);
    at(0x42029ea3);
    goto return_status;
initialize:
    at(0x42029ea5);
    push(di);
    at(0x42029ea6);
    immediate(9);
    at(0x42029ea8);
    set(ax, full);
    logical(full);
    at(0x42029eab);
    copy(di, si);
    at(0x42029ead);
    pop(cx);
    at(0x42029eae);
    utc_fill(*this);
    at(0x42029eb0);
    set(di, slot(0xc));
    at(0x42029eb3);
    test(di);
    at(0x42029eb5);
    if (!zero())
        goto bounds;
    runtime(0x42029eb7, 0x42026fb4);
    at(0x42029ebc);
    immediate(0x16);
    at(0x42029ebe);
    pop(si);
    at(0x42029ebf);
    write_from(ax, 0, si);
    child(0x42029ec1, 0x42028cdf);
    at(0x42029ec6);
    copy(ax, si);
    at(0x42029ec8);
    goto restore_di;
bounds:
    at(0x42029eca);
    push(bx);
    at(0x42029ecb);
    clear(bx);
    at(0x42029ecd);
    compare_data_register(di, 4, bx);
    at(0x42029ed0);
    if (!signed_le())
        goto upper_bound;
    at(0x42029ed2);
    if (signed_less(*this))
        goto out_of_range;
    at(0x42029ed4);
    compare_data_register(di, 0, bx);
    at(0x42029ed6);
    if (flags.read(cf) & cf)
        goto out_of_range;
upper_bound:
    at(0x42029ed8);
    immediate(7);
    at(0x42029eda);
    pop(ax);
    at(0x42029edb);
    compare_data_register(di, 4, ax);
    at(0x42029ede);
    if (signed_less(*this))
        goto zone;
    at(0x42029ee0);
    if (!signed_le())
        goto out_of_range;
    at(0x42029ee2);
    compare(load(reg(di)), 0x93582affu);
    at(0x42029ee8);
    if (!above())
        goto zone;
out_of_range:
    runtime(0x42029eea, 0x42026fb4);
    at(0x42029eef);
    immediate(0x16);
    at(0x42029ef1);
    pop(si);
    at(0x42029ef2);
    write_from(ax, 0, si);
    at(0x42029ef4);
    copy(ax, si);
restore_bx:
    at(0x42029ef6);
    pop(bx);
restore_di:
    at(0x42029ef7);
    pop(di);
return_status:
    at(0x42029ef8);
    pop(si);
    at(0x42029ef9);
    leave();
    at(0x42029efa);
    ret(call);
    return;

zone:
    child(0x42029efb, 0x4204033a);
    at(0x42029f00);
    set(ax, reg(bp) - 8);
    at(0x42029f03);
    save(0u - 8, bx);
    at(0x42029f06);
    push(ax);
    at(0x42029f07);
    save(0u - 0xc, bx);
    at(0x42029f0a);
    save(0u - 4, bx);
    child(0x42029f0d, 0x42040227);
    at(0x42029f12);
    pop(cx);
    at(0x42029f13);
    test(ax);
    at(0x42029f15);
    if (!zero())
        goto report_error;
    at(0x42029f1b);
    set(ax, reg(bp) - 0xc);
    at(0x42029f1e);
    push(ax);
    child(0x42029f1f, 0x42040253);
    at(0x42029f24);
    pop(cx);
    at(0x42029f25);
    test(ax);
    at(0x42029f27);
    if (!zero())
        goto report_error;
    at(0x42029f2d);
    set(ax, reg(bp) - 4);
    at(0x42029f30);
    push(ax);
    child(0x42029f31, 0x4204027f);
    at(0x42029f36);
    pop(cx);
    at(0x42029f37);
    test(ax);
    at(0x42029f39);
    if (!zero())
        goto report_error;

    // Reload the original time after initialization. The unsigned
    // comparison of time minus 259201 selects the interior interval.
    at(0x42029f3f);
    set(cx, load(reg(di)));
    at(0x42029f41);
    copy(dx, cx);
    at(0x42029f43);
    set(bx, load(reg(di) + 4));
    at(0x42029f46);
    add(dx, 0xfffc0b7fu);
    at(0x42029f4c);
    copy(ax, bx);
    at(0x42029f4e);
    local_adc(*this, ax, full);
    at(0x42029f51);
    compare(reg(ax), 7);
    at(0x42029f54);
    if (above())
        goto boundary;
    at(0x42029f56);
    if (flags.read(cf) & cf)
        goto interior;
    at(0x42029f58);
    compare(reg(dx), 0x935041fdu);
    at(0x42029f5e);
    if (above())
        goto boundary;
interior:
    // Adjust the 64-bit time for standard time first. If daylight is
    // active, subtract the bias in place and convert a second time.
    at(0x42029f60);
    set(ax, slot(0u - 4));
    at(0x42029f63);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x42029f64);
    sub(cx, reg(ax));
    at(0x42029f66);
    set(ax, reg(bp) - 0x14);
    at(0x42029f69);
    push(ax);
    at(0x42029f6a);
    utc_borrow(*this, bx, dx);
    at(0x42029f6c);
    save(0u - 0x14, cx);
    at(0x42029f6f);
    push(si);
    at(0x42029f70);
    save(0u - 0x10, bx);
    child(0x42029f73, 0x42028530);
    at(0x42029f78);
    pop(cx);
    at(0x42029f79);
    pop(cx);
    at(0x42029f7a);
    test(ax);
    at(0x42029f7c);
    if (!zero())
        goto restore_bx;
    at(0x42029f82);
    local_compare_slot(*this, 0u - 8, ax);
    at(0x42029f85);
    if (zero())
        goto success;
    at(0x42029f8b);
    push(si);
    child(0x42029f8c, 0x420402e6);
    at(0x42029f91);
    pop(cx);
    at(0x42029f92);
    test(ax);
    at(0x42029f94);
    if (zero())
        goto success;
    at(0x42029f9a);
    set(ax, slot(0u - 0xc));
    at(0x42029f9d);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x42029f9e);
    local_subtract_slot(*this, 0u - 0x14, ax, false);
    at(0x42029fa1);
    set(ax, reg(bp) - 0x14);
    at(0x42029fa4);
    push(ax);
    at(0x42029fa5);
    local_subtract_slot(*this, 0u - 0x10, dx, true);
    at(0x42029fa8);
    push(si);
    child(0x42029fa9, 0x42028530);
    at(0x42029fae);
    pop(cx);
    at(0x42029faf);
    pop(cx);
    at(0x42029fb0);
    test(ax);
    at(0x42029fb2);
    if (!zero())
        goto restore_bx;
    at(0x42029fb8);
    store(reg(si) + 0x20, 1);
    at(0x42029fbf);
    goto success;

boundary:
    // Near either bound, convert the unadjusted time first. Apply the
    // zone adjustment to the broken-down fields with signed remainders.
    at(0x42029fc4);
    push(di);
    at(0x42029fc5);
    push(si);
    child(0x42029fc6, 0x42028530);
    at(0x42029fcb);
    pop(cx);
    at(0x42029fcc);
    pop(cx);
    at(0x42029fcd);
    test(ax);
    at(0x42029fcf);
    if (!zero())
        goto restore_bx;
    at(0x42029fd5);
    compare(slot(0u - 8), 0);
    at(0x42029fd9);
    set(ax, load(reg(si)));
    at(0x42029fdb);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x42029fdc);
    copy(di, ax);
    at(0x42029fde);
    copy(bx, dx);
    at(0x42029fe0);
    if (zero())
        goto standard;
    at(0x42029fe2);
    push(si);
    child(0x42029fe3, 0x420402e6);
    at(0x42029fe8);
    pop(cx);
    at(0x42029fe9);
    test(ax);
    at(0x42029feb);
    if (zero())
        goto standard;
    at(0x42029fed);
    set(ax, slot(0u - 4));
    at(0x42029ff0);
    local_add_bias(*this);
    at(0x42029ff3);
    store(reg(si) + 0x20, 1);
    at(0x42029ffa);
    goto adjust;
standard:
    at(0x42029ffc);
    set(ax, slot(0u - 4));
adjust:
    at(0x42029fff);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x4202a000);
    sub(di, reg(ax));
    at(0x4202a002);
    immediate(0);
    at(0x4202a004);
    immediate(0x3c);
    at(0x4202a006);
    utc_borrow(*this, bx, dx);
    at(0x4202a008);
    push(bx);
    at(0x4202a009);
    push(di);
    child(0x4202a00a, 0x41e3c480);
    at(0x4202a00f);
    write_from(si, 0, ax);
    at(0x4202a011);
    test(ax);
    at(0x4202a013);
    if (!(flags.read(sf) & sf))
        goto carry_seconds;
    at(0x4202a015);
    add(ax, 0x3c);
    at(0x4202a018);
    add(di, 0u - 0x3c);
    at(0x4202a01b);
    write_from(si, 0, ax);
    at(0x4202a01d);
    local_adc(*this, bx, full);
carry_seconds:
    at(0x4202a020);
    immediate(0);
    at(0x4202a022);
    immediate(0x3c);
    at(0x4202a024);
    push(bx);
    at(0x4202a025);
    push(di);
    child(0x4202a026, 0x41da7d50);
    at(0x4202a02b);
    copy(di, ax);
    at(0x4202a02d);
    copy(bx, dx);
    at(0x4202a02f);
    set(ax, load(reg(si) + 4));
    at(0x4202a032);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x4202a033);
    add(di, reg(ax));
    at(0x4202a035);
    immediate(0);
    at(0x4202a037);
    immediate(0x3c);
    at(0x4202a039);
    local_adc(*this, bx, reg(dx));
    at(0x4202a03b);
    push(bx);
    at(0x4202a03c);
    push(di);
    child(0x4202a03d, 0x41e3c480);
    at(0x4202a042);
    write_from(si, 4, ax);
    at(0x4202a045);
    test(ax);
    at(0x4202a047);
    if (!(flags.read(sf) & sf))
        goto carry_minutes;
    at(0x4202a049);
    add(ax, 0x3c);
    at(0x4202a04c);
    add(di, 0u - 0x3c);
    at(0x4202a04f);
    write_from(si, 4, ax);
    at(0x4202a052);
    local_adc(*this, bx, full);
carry_minutes:
    at(0x4202a055);
    immediate(0);
    at(0x4202a057);
    immediate(0x3c);
    at(0x4202a059);
    push(bx);
    at(0x4202a05a);
    push(di);
    child(0x4202a05b, 0x41da7d50);
    at(0x4202a060);
    copy(di, ax);
    at(0x4202a062);
    copy(bx, dx);
    at(0x4202a064);
    set(ax, load(reg(si) + 8));
    at(0x4202a067);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x4202a068);
    add(di, reg(ax));
    at(0x4202a06a);
    immediate(0);
    at(0x4202a06c);
    immediate(0x18);
    at(0x4202a06e);
    local_adc(*this, bx, reg(dx));
    at(0x4202a070);
    push(bx);
    at(0x4202a071);
    push(di);
    child(0x4202a072, 0x41e3c480);
    at(0x4202a077);
    write_from(si, 8, ax);
    at(0x4202a07a);
    test(ax);
    at(0x4202a07c);
    if (!(flags.read(sf) & sf))
        goto carry_hours;
    at(0x4202a07e);
    add(ax, 0x18);
    at(0x4202a081);
    add(di, 0u - 0x18);
    at(0x4202a084);
    write_from(si, 8, ax);
    at(0x4202a087);
    local_adc(*this, bx, full);
carry_hours:
    at(0x4202a08a);
    immediate(0);
    at(0x4202a08c);
    immediate(0x18);
    at(0x4202a08e);
    push(bx);
    at(0x4202a08f);
    push(di);
    child(0x4202a090, 0x41da7d50);
    at(0x4202a095);
    copy(cx, ax);
    at(0x4202a097);
    test(dx);
    at(0x4202a099);
    if (signed_less(*this))
        goto previous_day;
    at(0x4202a09b);
    if (!signed_le())
        goto next_day;
    at(0x4202a09d);
    test(cx);
    at(0x4202a09f);
    if (zero())
        goto no_carry;
next_day:
    at(0x4202a0a1);
    set(ax, load(reg(si) + 0x18));
    at(0x4202a0a4);
    add(ax, reg(cx));
    at(0x4202a0a6);
    local_add_days(*this, 0xc);
    at(0x4202a0a9);
    immediate(7);
    at(0x4202a0ab);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x4202a0ac);
    pop(bx);
    at(0x4202a0ad);
    local_weekday(*this);
    at(0x4202a0af);
    local_add_days(*this, 0x1c);
    at(0x4202a0b2);
    write_from(si, 0x18, dx);
    at(0x4202a0b5);
    goto success;
no_carry:
    at(0x4202a0b7);
    test(dx);
    at(0x4202a0b9);
    if (!signed_le())
        goto success;
    at(0x4202a0bb);
    if (signed_less(*this))
        goto previous_day;
    at(0x4202a0bd);
    test(cx);
    at(0x4202a0bf);
    if (!(flags.read(cf) & cf))
        goto success;
previous_day:
    at(0x4202a0c1);
    set(ax, load(reg(si) + 0x18));
    at(0x4202a0c4);
    add(ax, 7);
    at(0x4202a0c7);
    add(ax, reg(cx));
    at(0x4202a0c9);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x4202a0ca);
    immediate(7);
    at(0x4202a0cc);
    pop(bx);
    at(0x4202a0cd);
    local_weekday(*this);
    at(0x4202a0cf);
    set(ax, load(reg(si) + 0xc));
    at(0x4202a0d2);
    write_from(si, 0x18, dx);
    at(0x4202a0d5);
    add(ax, reg(cx));
    at(0x4202a0d7);
    set(dx, load(reg(si) + 0x1c));
    at(0x4202a0da);
    add(dx, reg(cx));
    at(0x4202a0dc);
    write_from(si, 0xc, ax);
    at(0x4202a0df);
    test(ax);
    at(0x4202a0e1);
    if (!signed_le())
        goto save_day;
    // The boundary path handles a crossing into the prior December
    // using a fixed 365-day year.
    at(0x4202a0e3);
    add(ax, 0x1f);
    at(0x4202a0e6);
    store(reg(si) + 0x10, 0xb);
    at(0x4202a0ed);
    local_dec_year(*this);
    at(0x4202a0f0);
    write_from(si, 0xc, ax);
    at(0x4202a0f3);
    set(ax, reg(dx) + 0x16d);
    at(0x4202a0f9);
    write_from(si, 0x1c, ax);
    at(0x4202a0fc);
    goto success;
save_day:
    at(0x4202a0fe);
    write_from(si, 0x1c, dx);
success:
    at(0x4202a101);
    clear(ax);
    at(0x4202a103);
    goto restore_bx;
report_error:
    at(0x4202a108);
    push(bx);
    at(0x4202a109);
    push(bx);
    at(0x4202a10a);
    push(bx);
    at(0x4202a10b);
    push(bx);
    at(0x4202a10c);
    push(bx);
    terminal(0x4202a10d, 0x4202a112);
}
} // namespace fc::text_detail
