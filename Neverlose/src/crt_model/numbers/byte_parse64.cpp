#include "names.hpp"

namespace fc::text_detail {
// Common byte operations are defined alongside the 32-bit parser.
namespace byte_parser {
bool signed_less(const Integer&);
void compare_byte(const Integer&, R, U);
void subtract_al(const NameEngine&, U);
void extend_bl(const Integer&, R);
void compare_registers(const Integer&, R, R);
void merge_registers(const Integer&, R, R);
void shift_overflow(const Integer&, R);
void merge_slot(const Integer&, U, R);
} // namespace byte_parser

namespace {
void compare_slot(const Integer& m, R lhs, U offset) {
    const auto left = m.cpu.reg(lhs), frame = m.cpu.reg(bp);
    const U value = left.read(), address = frame.read() + offset;
    m.compare(value, m.load(address, 4, true));
}

void add_product(const Integer& m) {
    const auto digit = m.cpu.reg(cx), frame = m.cpu.reg(bp);
    const U a = digit.read(), address = frame.read() - 16, b = m.load(address, 4, true);
    m.set(cx, a + b);
    m.arithmetic(a, b, a + b, true);
}

void add_with_carry(const Integer& m, R dst, U a, U b, U carry) {
    const U result = a + b + carry;
    U bits = Integer::value_flags(result, 0x80000000u) | ((a ^ b ^ result) & af);
    if (result < a || (result == a && carry))
        bits |= cf;
    if (~(a ^ b) & (a ^ result) & 0x80000000u)
        bits |= of;
    m.set(dst, result);
    m.flags.apply({all, bits, 0});
}

void add_high(const Integer& m) {
    const auto left = m.cpu.reg(ax), right = m.cpu.reg(dx);
    const U carry = m.flags.read(cf) & cf, a = left.read(), b = right.read();
    add_with_carry(m, ax, a, b, carry);
}

void propagate_negation(const Integer& m) {
    const U carry = m.flags.read(cf) & cf;
    add_with_carry(m, di, m.reg(di), 0, carry);
}
} // namespace

void NameEngine::parse_bytes64(const Call& call) const {
    using namespace byte_parser;
    prologue(0x4202cc9d);
    at(0x4202cca2);
    sub(sp, 0x28);
    at(0x4202cca5);
    set(cx, reg(bp) + 12);
    at(0x4202cca8);
    push(bx);
    at(0x4202cca9);
    push(si);
    at(0x4202ccaa);
    push(di);
    child(0x4202ccab, 0x42019a2a);
    at(0x4202ccb0);
    logical(low(ax), 8);
    at(0x4202ccb2);
    if (zero())
        goto invalid_input;
    at(0x4202ccb4);
    set(si, slot(20));
    at(0x4202ccb7);
    test(si);
    at(0x4202ccb9);
    if (zero())
        goto begin;
    at(0x4202ccbb);
    compare(reg(si), 2);
    at(0x4202ccbe);
    if (signed_less(*this))
        goto invalid_base;
    at(0x4202ccc0);
    compare(reg(si), 36);
    at(0x4202ccc3);
    if (signed_le())
        goto begin;

invalid_base:
    at(0x4202ccc5);
    set(ax, slot(8));
    at(0x4202ccc8);
    push(ax);
    at(0x4202ccc9);
    store(reg(ax) + 28, 1, 1);
    at(0x4202cccd);
    store(reg(ax) + 24, 22);
    at(0x4202ccd4);
    clear(ax);
    at(0x4202ccd6);
    push(ax);
    at(0x4202ccd7);
    push(ax);
    at(0x4202ccd8);
    push(ax);
    at(0x4202ccd9);
    push(ax);
    at(0x4202ccda);
    push(ax);
    child(0x4202ccdb, 0x42028e88);
    at(0x4202cce0);
    add(sp, 24);
invalid_input:
    at(0x4202cce3);
    set(cx, slot(16));
    at(0x4202cce6);
    test(cx);
    at(0x4202cce8);
    if (zero())
        goto no_value;
    at(0x4202ccee);
    set(ax, slot(12));
    at(0x4202ccf1);
    write_from(cx, 0, ax);
    at(0x4202ccf3);
    goto no_value;

begin:
    // EDI holds the high half of the accumulator. The low half starts
    // in the local at [EBP-16]. Keep the input pointer for a failed scan.
    at(0x4202ccf8);
    set(ax, slot(12));
    at(0x4202ccfb);
    clear(di);
    at(0x4202ccfd);
    clear_local(0u - 16);
    at(0x4202cd01);
    save(0u - 40, ax);
    at(0x4202cd04);
    part(bx, load(reg(ax), 1), 8);
    at(0x4202cd06);
    add(ax, 1, true);
    at(0x4202cd07);
    save(12, ax);
    at(0x4202cd0a);
    set(ax, slot(8));
    at(0x4202cd0d);
    save(0u - 8, bx, 1);
    at(0x4202cd10);
    cmp_byte(load(reg(ax) + 20, 1));
    at(0x4202cd14);
    if (!zero())
        goto locale_ready;
    at(0x4202cd16);
    copy(cx, ax);
    child(0x4202cd18, 0x420104d0);
    at(0x4202cd1d);
    set(ax, slot(8));
locale_ready:
    at(0x4202cd20);
    add(ax, 12);
    at(0x4202cd23);
    push(ax);
    at(0x4202cd24);
    save(0u - 12, ax);
    at(0x4202cd27);
    set(ax, low(bx));
    at(0x4202cd2a);
    immediate(8);
    at(0x4202cd2c);
    push(ax);
    child(0x4202cd2d, 0x4201b1c1);
    at(0x4202cd32);
    add(sp, 12);
    at(0x4202cd35);
    test(ax);
    at(0x4202cd37);
    if (zero())
        goto sign;

    // ESI temporarily holds the classification context. Reload the
    // requested radix after consuming any leading whitespace.
    at(0x4202cd39);
    set(si, slot(0u - 12));
next_space:
    at(0x4202cd3c);
    set(ax, slot(12));
    at(0x4202cd3f);
    push(si);
    at(0x4202cd40);
    immediate(8);
    at(0x4202cd42);
    part(bx, load(reg(ax), 1), 8);
    at(0x4202cd44);
    add(ax, 1, true);
    at(0x4202cd45);
    save(12, ax);
    at(0x4202cd48);
    set(ax, low(bx));
    at(0x4202cd4b);
    push(ax);
    at(0x4202cd4c);
    save(0u - 8, bx, 1);
    child(0x4202cd4f, 0x4201b1c1);
    at(0x4202cd54);
    add(sp, 12);
    at(0x4202cd57);
    test(ax);
    at(0x4202cd59);
    if (!zero())
        goto next_space;
    at(0x4202cd5b);
    set(si, slot(20));

sign:
    at(0x4202cd5e);
    set(ax, slot(24, 1));
    at(0x4202cd62);
    save(0u - 4, ax);
    at(0x4202cd65);
    compare_byte(*this, bx, 0x2d);
    at(0x4202cd68);
    if (!zero())
        goto check_plus;
    at(0x4202cd6a);
    set(ax, reg(ax) | 2);
    logical(reg(ax));
    at(0x4202cd6d);
    save(0u - 4, ax);
    at(0x4202cd70);
    goto after_sign;
check_plus:
    at(0x4202cd72);
    compare_byte(*this, bx, 0x2b);
    at(0x4202cd75);
    if (!zero())
        goto no_sign;
after_sign:
    at(0x4202cd77);
    set(cx, slot(12));
    at(0x4202cd7a);
    part(bx, load(reg(cx), 1), 8);
    at(0x4202cd7c);
    add(cx, 1, true);
    at(0x4202cd7d);
    save(0u - 8, bx, 1);
    at(0x4202cd80);
    save(12, cx);
    at(0x4202cd83);
    goto select_base;
no_sign:
    at(0x4202cd85);
    set(cx, slot(12));

select_base:
    at(0x4202cd88);
    test(si);
    at(0x4202cd8a);
    if (zero())
        goto probe;
    at(0x4202cd8c);
    compare(reg(si), 16);
    at(0x4202cd8f);
    if (!zero())
        goto cutoff;

probe:
    // Only the zero digit triggers a lookahead for a hexadecimal prefix.
    at(0x4202cd91);
    part(ax, low(bx), 8);
    at(0x4202cd93);
    subtract_al(*this, 0x30);
    at(0x4202cd95);
    compare_byte(*this, ax, 9);
    at(0x4202cd97);
    if (above())
        goto probe_lower;
    at(0x4202cd99);
    extend_bl(*this, ax);
    at(0x4202cd9c);
    add(ax, 0u - 0x30);
    at(0x4202cd9f);
    goto check_zero;
probe_lower:
    at(0x4202cda1);
    part(ax, low(bx), 8);
    at(0x4202cda3);
    subtract_al(*this, 0x61);
    at(0x4202cda5);
    compare_byte(*this, ax, 25);
    at(0x4202cda7);
    if (above())
        goto probe_upper;
    at(0x4202cda9);
    extend_bl(*this, ax);
    at(0x4202cdac);
    add(ax, 0u - 0x57);
    at(0x4202cdaf);
    goto check_zero;
probe_upper:
    at(0x4202cdb1);
    part(ax, low(bx), 8);
    at(0x4202cdb3);
    subtract_al(*this, 0x41);
    at(0x4202cdb5);
    compare_byte(*this, ax, 25);
    at(0x4202cdb7);
    if (above())
        goto decimal;
    at(0x4202cdb9);
    extend_bl(*this, ax);
    at(0x4202cdbc);
    add(ax, 0u - 0x37);
check_zero:
    at(0x4202cdbf);
    test(ax);
    at(0x4202cdc1);
    if (!zero())
        goto decimal;
    at(0x4202cdc3);
    part(ax, load(reg(cx), 1), 8);
    at(0x4202cdc5);
    add(cx, 1, true);
    at(0x4202cdc6);
    save(0u - 12, ax, 1);
    at(0x4202cdc9);
    save(12, cx);
    at(0x4202cdcc);
    compare_byte(*this, ax, 0x78);
    at(0x4202cdce);
    if (zero())
        goto hex;
    at(0x4202cdd0);
    compare_byte(*this, ax, 0x58);
    at(0x4202cdd2);
    if (zero())
        goto hex;
    at(0x4202cdd4);
    test(si);
    at(0x4202cdd6);
    if (!zero())
        goto unread_probe;
    at(0x4202cdd8);
    immediate(8);
    at(0x4202cdda);
    pop(si);

unread_probe:
    // The lookahead replaced only the low byte of the old locale pointer.
    at(0x4202cddb);
    push_slot(0u - 12);
    at(0x4202cdde);
    set(cx, reg(bp) + 12);
    child(0x4202cde1, 0x4201a046);
    at(0x4202cde6);
    goto cutoff;

hex:
    at(0x4202cde8);
    test(si);
    at(0x4202cdea);
    if (!zero())
        goto after_prefix;
    at(0x4202cdec);
    immediate(16);
    at(0x4202cdee);
    pop(si);
after_prefix:
    at(0x4202cdef);
    part(bx, load(reg(cx), 1), 8);
    at(0x4202cdf1);
    set(ax, reg(cx) + 1);
    at(0x4202cdf4);
    save(0u - 8, bx, 1);
    at(0x4202cdf7);
    save(12, ax);
    at(0x4202cdfa);
    goto cutoff;
decimal:
    at(0x4202cdfc);
    test(si);
    at(0x4202cdfe);
    if (!zero())
        goto cutoff;
    at(0x4202ce00);
    immediate(10);
    at(0x4202ce02);
    pop(si);

cutoff:
    // Sign-extend the radix and divide UINT64_MAX by it. The quotient
    // helper removes all four argument words.
    at(0x4202ce03);
    copy(ax, si);
    at(0x4202ce05);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x4202ce06);
    copy(cx, dx);
    at(0x4202ce08);
    save(0u - 24, ax);
    at(0x4202ce0b);
    push(cx);
    at(0x4202ce0c);
    push(ax);
    at(0x4202ce0d);
    immediate(0u - 1);
    at(0x4202ce0f);
    immediate(0u - 1);
    at(0x4202ce11);
    save(0u - 20, cx);
    child(0x4202ce14, 0x41da7e00);
    at(0x4202ce19);
    save(0u - 32, ax);
    at(0x4202ce1c);
    save(0u - 28, dx);

digit:
    at(0x4202ce1f);
    part(ax, low(bx), 8);
    at(0x4202ce21);
    subtract_al(*this, 0x30);
    at(0x4202ce23);
    compare_byte(*this, ax, 9);
    at(0x4202ce25);
    if (above())
        goto lower;
    at(0x4202ce27);
    extend_bl(*this, ax);
    at(0x4202ce2a);
    add(ax, 0u - 0x30);
    at(0x4202ce2d);
    goto check_digit;
lower:
    at(0x4202ce2f);
    part(ax, low(bx), 8);
    at(0x4202ce31);
    subtract_al(*this, 0x61);
    at(0x4202ce33);
    compare_byte(*this, ax, 25);
    at(0x4202ce35);
    if (above())
        goto upper;
    at(0x4202ce37);
    extend_bl(*this, ax);
    at(0x4202ce3a);
    add(ax, 0u - 0x57);
    at(0x4202ce3d);
    goto check_digit;
upper:
    at(0x4202ce3f);
    part(ax, low(bx), 8);
    at(0x4202ce41);
    subtract_al(*this, 0x41);
    at(0x4202ce43);
    compare_byte(*this, ax, 25);
    at(0x4202ce45);
    if (above())
        goto invalid_digit;
    at(0x4202ce47);
    extend_bl(*this, ax);
    at(0x4202ce4a);
    add(ax, 0u - 0x37);
    at(0x4202ce4d);
    goto check_digit;
invalid_digit:
    at(0x4202ce4f);
    set(ax, full);
    logical(full);
check_digit:
    at(0x4202ce52);
    save(0u - 12, ax);
    at(0x4202ce55);
    compare_registers(*this, ax, si);
    at(0x4202ce57);
    if (!(flags.read(cf) & cf))
        goto unread;

    // Multiply the old magnitude by the radix and add the digit with
    // carry. The multiplication helper removes its argument words.
    at(0x4202ce59);
    set(bx, slot(0u - 16));
    at(0x4202ce5c);
    push(di);
    at(0x4202ce5d);
    push(bx);
    at(0x4202ce5e);
    push_slot(0u - 20);
    at(0x4202ce61);
    push_slot(0u - 24);
    child(0x4202ce64, 0x41e3c440);
    at(0x4202ce69);
    set(cx, slot(0u - 12));
    at(0x4202ce6c);
    save(0u - 16, ax);
    at(0x4202ce6f);
    clear(ax);
    at(0x4202ce71);
    add_product(*this);
    at(0x4202ce74);
    save(0u - 36, dx);
    at(0x4202ce77);
    add_high(*this);
    at(0x4202ce79);
    save(0u - 12, ax);

    // Check multiplication overflow against the saved two-word cutoff.
    at(0x4202ce7c);
    compare_slot(*this, di, 0u - 28);
    at(0x4202ce7f);
    if (flags.read(cf) & cf)
        goto product_fits;
    at(0x4202ce81);
    if (above())
        goto product_overflow;
    at(0x4202ce83);
    compare_slot(*this, bx, 0u - 32);
    at(0x4202ce86);
    if (!above())
        goto product_fits;
product_overflow:
    at(0x4202ce88);
    clear(dx);
    at(0x4202ce8a);
    add(dx, 1, true);
    at(0x4202ce8b);
    goto check_sum;
product_fits:
    at(0x4202ce8d);
    clear(dx);

check_sum:
    // Check addition overflow against the product before merging both
    // indicators into the running status.
    at(0x4202ce8f);
    compare_slot(*this, ax, 0u - 36);
    at(0x4202ce92);
    if (above())
        goto sum_fits;
    at(0x4202ce94);
    if (flags.read(cf) & cf)
        goto sum_overflow;
    at(0x4202ce96);
    compare_slot(*this, cx, 0u - 16);
    at(0x4202ce99);
    if (!(flags.read(cf) & cf))
        goto sum_fits;
sum_overflow:
    at(0x4202ce9b);
    clear(ax);
    at(0x4202ce9d);
    add(ax, 1, true);
    at(0x4202ce9e);
    goto accumulate;
sum_fits:
    at(0x4202cea0);
    clear(ax);
accumulate:
    at(0x4202cea2);
    set(di, slot(0u - 12));
    at(0x4202cea5);
    merge_registers(*this, ax, dx);
    at(0x4202cea7);
    shift_overflow(*this, ax);
    at(0x4202ceaa);
    set(ax, reg(ax) | 8);
    logical(reg(ax));
    at(0x4202cead);
    save(0u - 16, cx);
    at(0x4202ceb0);
    merge_slot(*this, 0u - 4, ax);
    at(0x4202ceb3);
    set(ax, slot(12));
    at(0x4202ceb6);
    part(bx, load(reg(ax), 1), 8);
    at(0x4202ceb8);
    add(ax, 1, true);
    at(0x4202ceb9);
    save(0u - 8, bx, 1);
    at(0x4202cebc);
    save(12, ax);
    at(0x4202cebf);
    goto digit;

unread:
    // Unread the first rejected byte, then distinguish a failed scan
    // from a successfully parsed zero.
    at(0x4202cec4);
    push_slot(0u - 8);
    at(0x4202cec7);
    set(cx, reg(bp) + 12);
    child(0x4202ceca, 0x4201a046);
    at(0x4202cecf);
    set(ax, slot(0u - 4));
    at(0x4202ced2);
    logical(low(ax) & 8, 8);
    at(0x4202ced4);
    if (!zero())
        goto check_range;
    at(0x4202ced6);
    set(ax, slot(16));
    at(0x4202ced9);
    test(ax);
    at(0x4202cedb);
    if (zero())
        goto no_value;
    at(0x4202cedd);
    set(cx, slot(0u - 40));
    at(0x4202cee0);
    write_from(ax, 0, cx);
no_value:
    at(0x4202cee2);
    clear(ax);
    at(0x4202cee4);
    clear(dx);
    at(0x4202cee6);
    goto finish;

check_range:
    // Check the signed or unsigned limit only after the digit loop ends.
    at(0x4202cee8);
    set(bx, slot(0u - 16));
    at(0x4202ceeb);
    push(di);
    at(0x4202ceec);
    push(bx);
    at(0x4202ceed);
    push(ax);
    child(0x4202ceee, 0x42023dab);
    at(0x4202cef3);
    add(sp, 12);
    at(0x4202cef6);
    logical(low(ax), 8);
    at(0x4202cef8);
    if (zero())
        goto apply_sign;
    at(0x4202cefa);
    set(ax, slot(8));
    at(0x4202cefd);
    store(reg(ax) + 28, 1, 1);
    at(0x4202cf01);
    store(reg(ax) + 24, 34);
    at(0x4202cf08);
    set(ax, slot(0u - 4));
    at(0x4202cf0b);
    logical(low(ax) & 1, 8);
    at(0x4202cf0d);
    if (!zero())
        goto signed_limit;
    at(0x4202cf0f);
    set(bx, full);
    logical(full);
    at(0x4202cf12);
    set(di, full);
    logical(full);
    at(0x4202cf15);
    goto publish;
signed_limit:
    at(0x4202cf17);
    set(cx, slot(16));
    at(0x4202cf1a);
    logical(low(ax) & 2, 8);
    at(0x4202cf1c);
    if (zero())
        goto positive_limit;
    at(0x4202cf1e);
    test(cx);
    at(0x4202cf20);
    if (zero())
        goto minimum;
    at(0x4202cf22);
    set(ax, slot(12));
    at(0x4202cf25);
    write_from(cx, 0, ax);
minimum:
    at(0x4202cf27);
    clear(ax);
    at(0x4202cf29);
    set(dx, 0x80000000);
    at(0x4202cf2e);
    goto finish;
positive_limit:
    at(0x4202cf30);
    test(cx);
    at(0x4202cf32);
    if (zero())
        goto maximum;
    at(0x4202cf34);
    set(ax, slot(12));
    at(0x4202cf37);
    write_from(cx, 0, ax);
maximum:
    at(0x4202cf39);
    set(ax, full);
    logical(full);
    at(0x4202cf3c);
    set(dx, 0x7fffffff);
    at(0x4202cf41);
    goto finish;

apply_sign:
    at(0x4202cf43);
    logical(slot(0u - 4, 1) & 2, 8);
    at(0x4202cf47);
    if (zero())
        goto publish;

    // Negate the complete two-word result through the carry from NEG.
    at(0x4202cf49);
    negate(bx);
    at(0x4202cf4b);
    propagate_negation(*this);
    at(0x4202cf4e);
    negate(di);
publish:
    at(0x4202cf50);
    set(si, slot(16));
    at(0x4202cf53);
    test(si);
    at(0x4202cf55);
    if (zero())
        goto result;
    at(0x4202cf57);
    set(cx, slot(12));
    at(0x4202cf5a);
    write_from(si, 0, cx);
result:
    at(0x4202cf5c);
    copy(ax, bx);
    at(0x4202cf5e);
    copy(dx, di);
finish:
    at(0x4202cf60);
    pop(di);
    at(0x4202cf61);
    pop(si);
    at(0x4202cf62);
    pop(bx);
    at(0x4202cf63);
    leave();
    at(0x4202cf64);
    ret(call);
}
} // namespace fc::text_detail
