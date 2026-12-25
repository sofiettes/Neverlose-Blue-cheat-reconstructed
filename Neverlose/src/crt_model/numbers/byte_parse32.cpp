#include "names.hpp"

namespace fc::text_detail {
// The byte parsers share the ASCII comparisons and the two status bits
// accumulated for each accepted digit. Their frame layouts differ.
namespace byte_parser {
bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

void compare_byte(const Integer& m, R src, U b) {
    const U a = m.low(src);
    m.arithmetic(a, b, (a - b) & 255u, false, false, 0x80);
}

void subtract_al(const NameEngine& m, U b) {
    const U a = m.low(ax), result = (a - b) & 255u;
    m.part(ax, result, 8);
    m.arithmetic(a, b, result, false, false, 0x80);
}

void extend_bl(const Integer& m, R dst) {
    const U byte = m.low(bx);
    m.set(dst, (byte ^ 0x80u) - 0x80u);
}

void compare_registers(const Integer& m, R lhs, R rhs) {
    const auto left = m.cpu.reg(lhs), right = m.cpu.reg(rhs);
    const U a = left.read(), b = right.read();
    m.compare(a, b);
}

void merge_registers(const Integer& m, R dst, R src) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U a = left.read(), b = right.read(), value = a | b;
    m.set(dst, value);
    m.logical(value);
}

void shift_overflow(const Integer& m, R dst) {
    const U old = m.reg(dst), value = old << 2;
    m.set(dst, value);
    m.flags.apply(
        {cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | ((old >> 30) & 1), af | of});
}

void merge_slot(const Integer& m, U offset, R src) {
    const auto frame = m.cpu.reg(bp), source = m.cpu.reg(src);
    const U address = frame.read() + offset, bits = source.read();
    const U value = m.load(address, 4, true) | bits;
    m.store(address, value, 4, true);
    m.logical(value);
}
} // namespace byte_parser

namespace {
void divide_by_base(const Integer& m) {
    const auto high = m.cpu.reg(dx), low = m.cpu.reg(ax), base = m.cpu.reg(si);
    const U hi = high.read(), lo = low.read(), divisor = base.read();
    if (!divisor || hi >= divisor)
        throw Reject("invalid integer conversion divisor");
    const auto dividend = (std::uint64_t(hi) << 32) | lo;
    m.set(ax, U(dividend / divisor));
    m.set(dx, U(dividend % divisor));
    m.flags.apply({0, 0, all});
}

void multiply_by_base(const Integer& m) {
    const auto left = m.cpu.reg(ax), right = m.cpu.reg(si);
    const auto a = std::bit_cast<std::int32_t>(left.read());
    const auto b = std::bit_cast<std::int32_t>(right.read());
    const auto product = std::int64_t(a) * b;
    const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
    m.set(ax, U(product));
    m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | zf | sf});
}

void sum_digit(const Integer& m) {
    const auto product = m.cpu.reg(ax), digit = m.cpu.reg(cx);
    const U a = product.read(), b = digit.read();
    m.set(dx, a + b);
}

void compare_cutoff(const Integer& m) {
    const auto frame = m.cpu.reg(bp), previous = m.cpu.reg(bx);
    const U address = frame.read() - 16, value = previous.read();
    m.compare(m.load(address, 4, true), value);
}
} // namespace

void NameEngine::parse_bytes32(const Call& call) const {
    using namespace byte_parser;
    prologue(0x4202ca56);
    at(0x4202ca5b);
    sub(sp, 20);
    at(0x4202ca5e);
    set(cx, reg(bp) + 12);
    at(0x4202ca61);
    push(bx);
    at(0x4202ca62);
    push(si);
    child(0x4202ca63, 0x42019a2a);
    at(0x4202ca68);
    logical(low(ax), 8);
    at(0x4202ca6a);
    if (zero())
        goto invalid_input;
    at(0x4202ca6c);
    set(si, slot(20));
    at(0x4202ca6f);
    test(si);
    at(0x4202ca71);
    if (zero())
        goto begin;
    at(0x4202ca73);
    compare(reg(si), 2);
    at(0x4202ca76);
    if (signed_less(*this))
        goto invalid_base;
    at(0x4202ca78);
    compare(reg(si), 36);
    at(0x4202ca7b);
    if (signed_le())
        goto begin;

invalid_base:
    at(0x4202ca7d);
    set(ax, slot(8));
    at(0x4202ca80);
    push(ax);
    at(0x4202ca81);
    store(reg(ax) + 28, 1, 1);
    at(0x4202ca85);
    store(reg(ax) + 24, 22);
    at(0x4202ca8c);
    clear(ax);
    at(0x4202ca8e);
    push(ax);
    at(0x4202ca8f);
    push(ax);
    at(0x4202ca90);
    push(ax);
    at(0x4202ca91);
    push(ax);
    at(0x4202ca92);
    push(ax);
    child(0x4202ca93, 0x42028e88);
    at(0x4202ca98);
    add(sp, 24);
invalid_input:
    at(0x4202ca9b);
    set(cx, slot(16));
    at(0x4202ca9e);
    test(cx);
    at(0x4202caa0);
    if (zero())
        goto no_value;
    at(0x4202caa6);
    set(ax, slot(12));
    at(0x4202caa9);
    write_from(cx, 0, ax);
    at(0x4202caab);
    goto no_value;

begin:
    // The original input pointer is kept separately for the no-digit case.
    // Save only BL here. The other three bytes in this local survive.
    at(0x4202cab0);
    set(ax, slot(12));
    at(0x4202cab3);
    clear_local(0u - 12);
    at(0x4202cab7);
    push(di);
    at(0x4202cab8);
    set(di, slot(8));
    at(0x4202cabb);
    part(bx, load(reg(ax), 1), 8);
    at(0x4202cabd);
    save(0u - 20, ax);
    at(0x4202cac0);
    add(ax, 1, true);
    at(0x4202cac1);
    save(0u - 4, bx, 1);
    at(0x4202cac4);
    cmp_byte(load(reg(di) + 20, 1));
    at(0x4202cac8);
    save(12, ax);

    // The locale is initialized lazily before the first whitespace test.
    at(0x4202cacb);
    if (!zero())
        goto locale_ready;
    at(0x4202cacd);
    copy(cx, di);
    child(0x4202cacf, 0x420104d0);
locale_ready:
    at(0x4202cad4);
    add(di, 12);
    at(0x4202cad7);
    goto classify;
next_space:
    at(0x4202cad9);
    set(ax, slot(12));
    at(0x4202cadc);
    part(bx, load(reg(ax), 1), 8);
    at(0x4202cade);
    add(ax, 1, true);
    at(0x4202cadf);
    save(0u - 4, bx, 1);
    at(0x4202cae2);
    save(12, ax);
classify:
    at(0x4202cae5);
    push(di);
    at(0x4202cae6);
    set(ax, low(bx));
    at(0x4202cae9);
    immediate(8);
    at(0x4202caeb);
    push(ax);
    child(0x4202caec, 0x4201b1c1);
    at(0x4202caf1);
    add(sp, 12);
    at(0x4202caf4);
    test(ax);
    at(0x4202caf6);
    if (!zero())
        goto next_space;

    at(0x4202caf8);
    set(ax, slot(24, 1));
    at(0x4202cafc);
    save(0u - 8, ax);
    at(0x4202caff);
    compare_byte(*this, bx, 0x2d);
    at(0x4202cb02);
    if (!zero())
        goto check_plus;
    at(0x4202cb04);
    set(ax, reg(ax) | 2);
    logical(reg(ax));
    at(0x4202cb07);
    save(0u - 8, ax);
    at(0x4202cb0a);
    goto after_sign;
check_plus:
    at(0x4202cb0c);
    compare_byte(*this, bx, 0x2b);
    at(0x4202cb0f);
    if (!zero())
        goto no_sign;
after_sign:
    at(0x4202cb11);
    set(di, slot(12));
    at(0x4202cb14);
    part(bx, load(reg(di), 1), 8);
    at(0x4202cb16);
    add(di, 1, true);
    at(0x4202cb17);
    save(0u - 4, bx, 1);
    at(0x4202cb1a);
    save(12, di);
    at(0x4202cb1d);
    goto select_base;
no_sign:
    at(0x4202cb1f);
    set(di, slot(12));

select_base:
    at(0x4202cb22);
    test(si);
    at(0x4202cb24);
    if (zero())
        goto probe;
    at(0x4202cb26);
    compare(reg(si), 16);
    at(0x4202cb29);
    if (!zero())
        goto cutoff;

probe:
    // Probe the first digit for radix zero or sixteen. The three ASCII
    // ranges are checked with wrapping byte subtraction.
    at(0x4202cb2b);
    part(ax, low(bx), 8);
    at(0x4202cb2d);
    subtract_al(*this, 0x30);
    at(0x4202cb2f);
    compare_byte(*this, ax, 9);
    at(0x4202cb31);
    if (above())
        goto probe_lower;
    at(0x4202cb33);
    extend_bl(*this, ax);
    at(0x4202cb36);
    add(ax, 0u - 0x30);
    at(0x4202cb39);
    goto check_zero;
probe_lower:
    at(0x4202cb3b);
    part(ax, low(bx), 8);
    at(0x4202cb3d);
    subtract_al(*this, 0x61);
    at(0x4202cb3f);
    compare_byte(*this, ax, 25);
    at(0x4202cb41);
    if (above())
        goto probe_upper;
    at(0x4202cb43);
    extend_bl(*this, ax);
    at(0x4202cb46);
    add(ax, 0u - 0x57);
    at(0x4202cb49);
    goto check_zero;
probe_upper:
    at(0x4202cb4b);
    part(ax, low(bx), 8);
    at(0x4202cb4d);
    subtract_al(*this, 0x41);
    at(0x4202cb4f);
    compare_byte(*this, ax, 25);
    at(0x4202cb51);
    if (above())
        goto decimal;
    at(0x4202cb53);
    extend_bl(*this, ax);
    at(0x4202cb56);
    add(ax, 0u - 0x37);
check_zero:
    at(0x4202cb59);
    test(ax);
    at(0x4202cb5b);
    if (!zero())
        goto decimal;
    at(0x4202cb5d);
    part(ax, load(reg(di), 1), 8);
    at(0x4202cb5f);
    add(di, 1, true);
    at(0x4202cb60);
    save(0u - 16, ax, 1);
    at(0x4202cb63);
    save(12, di);
    at(0x4202cb66);
    compare_byte(*this, ax, 0x78);
    at(0x4202cb68);
    if (zero())
        goto hex;
    at(0x4202cb6a);
    compare_byte(*this, ax, 0x58);
    at(0x4202cb6c);
    if (zero())
        goto hex;
    at(0x4202cb6e);
    test(si);
    at(0x4202cb70);
    if (!zero())
        goto unread_probe;
    at(0x4202cb72);
    immediate(8);
    at(0x4202cb74);
    pop(si);

unread_probe:
    // The unread helper consumes a full stack word even though only its
    // low byte was just written.
    at(0x4202cb75);
    push_slot(0u - 16);
    at(0x4202cb78);
    set(cx, reg(bp) + 12);
    child(0x4202cb7b, 0x4201a046);
    at(0x4202cb80);
    set(di, slot(12));
    at(0x4202cb83);
    goto cutoff;

hex:
    at(0x4202cb85);
    test(si);
    at(0x4202cb87);
    if (!zero())
        goto after_prefix;
    at(0x4202cb89);
    immediate(16);
    at(0x4202cb8b);
    pop(si);
after_prefix:
    at(0x4202cb8c);
    part(bx, load(reg(di), 1), 8);
    at(0x4202cb8e);
    add(di, 1, true);
    at(0x4202cb8f);
    save(0u - 4, bx, 1);
    at(0x4202cb92);
    save(12, di);
    at(0x4202cb95);
    goto cutoff;
decimal:
    at(0x4202cb97);
    test(si);
    at(0x4202cb99);
    if (!zero())
        goto cutoff;
    at(0x4202cb9b);
    immediate(10);
    at(0x4202cb9d);
    pop(si);

cutoff:
    // The cutoff is UINT32_MAX divided by the radix. Preserve the DIV
    // outputs and flags before reusing AL for the digit test.
    at(0x4202cb9e);
    set(ax, full);
    logical(full);
    at(0x4202cba1);
    clear(dx);
    at(0x4202cba3);
    divide_by_base(*this);
    at(0x4202cba5);
    save(0u - 16, ax);

digit:
    at(0x4202cba8);
    part(ax, low(bx), 8);
    at(0x4202cbaa);
    subtract_al(*this, 0x30);
    at(0x4202cbac);
    compare_byte(*this, ax, 9);
    at(0x4202cbae);
    if (above())
        goto lower;
    at(0x4202cbb0);
    extend_bl(*this, cx);
    at(0x4202cbb3);
    add(cx, 0u - 0x30);
    at(0x4202cbb6);
    goto check_digit;
lower:
    at(0x4202cbb8);
    part(ax, low(bx), 8);
    at(0x4202cbba);
    subtract_al(*this, 0x61);
    at(0x4202cbbc);
    compare_byte(*this, ax, 25);
    at(0x4202cbbe);
    if (above())
        goto upper;
    at(0x4202cbc0);
    extend_bl(*this, cx);
    at(0x4202cbc3);
    add(cx, 0u - 0x57);
    at(0x4202cbc6);
    goto check_digit;
upper:
    at(0x4202cbc8);
    part(ax, low(bx), 8);
    at(0x4202cbca);
    subtract_al(*this, 0x41);
    at(0x4202cbcc);
    compare_byte(*this, ax, 25);
    at(0x4202cbce);
    if (above())
        goto invalid_digit;
    at(0x4202cbd0);
    extend_bl(*this, cx);
    at(0x4202cbd3);
    add(cx, 0u - 0x37);
    at(0x4202cbd6);
    goto check_digit;
invalid_digit:
    at(0x4202cbd8);
    set(cx, full);
    logical(full);
check_digit:
    at(0x4202cbdb);
    compare_registers(*this, cx, si);
    at(0x4202cbdd);
    if (!(flags.read(cf) & cf))
        goto unread;

    // There are two overflow checks. Compare the sum with the wrapped
    // product and the old magnitude with the cutoff. Keep scanning after
    // overflow so that the end pointer includes every valid digit.
    at(0x4202cbdf);
    set(bx, slot(0u - 12));
    at(0x4202cbe2);
    copy(ax, bx);
    at(0x4202cbe4);
    multiply_by_base(*this);
    at(0x4202cbe7);
    sum_digit(*this);
    at(0x4202cbea);
    compare_registers(*this, dx, ax);
    at(0x4202cbec);
    save(0u - 12, dx);
    at(0x4202cbef);
    borrow_mask(cx);
    at(0x4202cbf1);
    negate(cx);
    at(0x4202cbf3);
    compare_cutoff(*this);
    at(0x4202cbf6);
    part(bx, load(reg(di), 1), 8);
    at(0x4202cbf8);
    borrow_mask(ax);
    at(0x4202cbfa);
    save(0u - 4, bx, 1);
    at(0x4202cbfd);
    negate(ax);
    at(0x4202cbff);
    merge_registers(*this, cx, ax);
    at(0x4202cc01);
    shift_overflow(*this, cx);
    at(0x4202cc04);
    set(cx, reg(cx) | 8);
    logical(reg(cx));
    at(0x4202cc07);
    merge_slot(*this, 0u - 8, cx);
    at(0x4202cc0a);
    add(di, 1, true);
    at(0x4202cc0b);
    save(12, di);
    at(0x4202cc0e);
    goto digit;

unread:
    // Return the first rejected byte to the stream. The byte local is
    // pushed as a full DWORD, just like the prefix lookahead.
    at(0x4202cc10);
    push_slot(0u - 4);
    at(0x4202cc13);
    set(cx, reg(bp) + 12);
    child(0x4202cc16, 0x4201a046);
    at(0x4202cc1b);
    set(bx, slot(0u - 8));
    at(0x4202cc1e);
    pop(di);
    at(0x4202cc1f);
    logical(low(bx) & 8, 8);
    at(0x4202cc22);
    if (!zero())
        goto check_range;
    at(0x4202cc24);
    set(ax, slot(16));
    at(0x4202cc27);
    test(ax);
    at(0x4202cc29);
    if (zero())
        goto no_value;
    at(0x4202cc2b);
    set(cx, slot(0u - 20));
    at(0x4202cc2e);
    write_from(ax, 0, cx);
no_value:
    at(0x4202cc30);
    clear(ax);
    at(0x4202cc32);
    goto finish;

check_range:
    // A range failure sets the error flag before publishing the unsigned
    // or signed limit and the final input pointer.
    at(0x4202cc34);
    set(si, slot(0u - 12));
    at(0x4202cc37);
    push(si);
    at(0x4202cc38);
    push(bx);
    child(0x4202cc39, 0x4201b174);
    at(0x4202cc3e);
    pop(cx);
    at(0x4202cc3f);
    pop(cx);
    at(0x4202cc40);
    logical(low(ax), 8);
    at(0x4202cc42);
    if (zero())
        goto apply_sign;
    at(0x4202cc44);
    set(ax, slot(8));
    at(0x4202cc47);
    store(reg(ax) + 28, 1, 1);
    at(0x4202cc4b);
    store(reg(ax) + 24, 34);
    at(0x4202cc52);
    logical(low(bx) & 1, 8);
    at(0x4202cc55);
    if (!zero())
        goto signed_limit;
    at(0x4202cc57);
    set(si, full);
    logical(full);
    at(0x4202cc5a);
    goto publish;
signed_limit:
    at(0x4202cc5c);
    set(cx, slot(16));
    at(0x4202cc5f);
    logical(low(bx) & 2, 8);
    at(0x4202cc62);
    if (zero())
        goto positive_limit;
    at(0x4202cc64);
    test(cx);
    at(0x4202cc66);
    if (zero())
        goto minimum;
    at(0x4202cc68);
    set(ax, slot(12));
    at(0x4202cc6b);
    write_from(cx, 0, ax);
minimum:
    at(0x4202cc6d);
    set(ax, 0x80000000);
    at(0x4202cc72);
    goto finish;
positive_limit:
    at(0x4202cc74);
    test(cx);
    at(0x4202cc76);
    if (zero())
        goto maximum;
    at(0x4202cc78);
    set(ax, slot(12));
    at(0x4202cc7b);
    write_from(cx, 0, ax);
maximum:
    at(0x4202cc7d);
    set(ax, 0x7fffffff);
    at(0x4202cc82);
    goto finish;

apply_sign:
    at(0x4202cc84);
    logical(low(bx) & 2, 8);
    at(0x4202cc87);
    if (zero())
        goto publish;
    at(0x4202cc89);
    negate(si);
publish:
    at(0x4202cc8b);
    set(dx, slot(16));
    at(0x4202cc8e);
    test(dx);
    at(0x4202cc90);
    if (zero())
        goto result;
    at(0x4202cc92);
    set(cx, slot(12));
    at(0x4202cc95);
    write_from(dx, 0, cx);
result:
    at(0x4202cc97);
    copy(ax, si);
finish:
    at(0x4202cc99);
    pop(si);
    at(0x4202cc9a);
    pop(bx);
    at(0x4202cc9b);
    leave();
    at(0x4202cc9c);
    ret(call);
}
} // namespace fc::text_detail
