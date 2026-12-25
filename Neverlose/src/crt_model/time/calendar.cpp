#include "names.hpp"

namespace fc::text_detail {
namespace {
void sign_extend_year(const Integer& m) {
    m.set(dx, 0u - (m.reg(ax) >> 31));
}

// Both callers use CDQ and a positive divisor. Read the actual register
// pair so the division still honors the checked stack and register state.
void divide_year(const Integer& m, R src) {
    const auto high = m.cpu.reg(dx), low = m.cpu.reg(ax), source = m.cpu.reg(src);
    const U hi = high.read(), lo = low.read();
    const auto divisor = std::bit_cast<std::int32_t>(source.read());
    const auto dividend = std::bit_cast<std::int64_t>((std::uint64_t(hi) << 32) | lo);
    if (!divisor || (hi == 0x80000000u && !lo && divisor == -1))
        throw Reject("invalid year division");
    const auto quotient = dividend / divisor;
    if (quotient != std::bit_cast<std::int32_t>(U(quotient)))
        throw Reject("year quotient out of range");
    m.set(ax, U(quotient));
    m.set(dx, U(dividend % divisor));
    m.flags.apply({0, 0, all});
}

void year_mask(const Integer& m, R dest, U mask) {
    const U value = m.reg(dest) & mask;
    m.set(dest, value);
    m.logical(value);
}

void fill_high_bits(const Integer& m) {
    const U value = m.reg(ax) | 0xfffffffcu;
    m.set(ax, value);
    m.logical(value);
}

void remainder_mask(const NameEngine& m) {
    // SBB DL,DL leaves the upper 24 bits of the negated remainder intact.
    const U borrow = m.flags.read(cf) & cf;
    m.part(dx, 0u - borrow, 8);
    m.flags.apply({all, borrow ? sf | pf | af | cf : zf | pf, 0});
}

void signed_quarters(const Integer& m) {
    const U value = m.reg(ax), sign = value & 0x80000000u;
    const U shifted = (value >> 2) | (sign ? 0xc0000000u : 0);
    m.set(ax, shifted);
    m.flags.apply(
        {all & ~(af | of), Integer::value_flags(shifted, 0x80000000u) | ((value >> 1) & 1), af | of});
}
} // namespace

// Arguments use years since 1900. Only AL reports the Boolean result.
void NameEngine::leap_year(const Call& call) const {
    prologue(0x4200dc01);
    at(0x4200dc06);
    set(cx, slot(8));
    at(0x4200dc09);
    copy(ax, cx);
    at(0x4200dc0b);
    year_mask(*this, ax, 0x80000003u);
    at(0x4200dc10);
    if (!(flags.read(sf) & sf))
        goto test_four;
    at(0x4200dc12);
    sub(ax, 1, true);
    at(0x4200dc13);
    fill_high_bits(*this);
    at(0x4200dc16);
    add(ax, 1);
test_four:
    at(0x4200dc19);
    if (!zero())
        goto century;
    at(0x4200dc1b);
    push(si);
    at(0x4200dc1c);
    immediate(100);
    at(0x4200dc1e);
    copy(ax, cx);
    at(0x4200dc20);
    pop(si);
    at(0x4200dc21);
    sign_extend_year(*this);
    at(0x4200dc22);
    divide_year(*this, si);
    at(0x4200dc24);
    pop(si);
    at(0x4200dc25);
    test(dx);
    at(0x4200dc27);
    if (zero())
        goto century;
    at(0x4200dc29);
    part(ax, 1, 8);
    at(0x4200dc2b);
    pop(bp);
    at(0x4200dc2c);
    ret(call);
    return;
century:
    at(0x4200dc2d);
    set(ax, reg(cx) + 1900);
    at(0x4200dc33);
    set(cx, 400);
    at(0x4200dc38);
    sign_extend_year(*this);
    at(0x4200dc39);
    divide_year(*this, cx);
    at(0x4200dc3b);
    negate(dx);
    at(0x4200dc3d);
    remainder_mask(*this);
    at(0x4200dc3f);
    set(ax, reg(dx) + 1);
    at(0x4200dc42);
    pop(bp);
    at(0x4200dc43);
    ret(call);
}

// Leap days up to the start of the supplied year relative to 1970.
// The quarter term rounds toward zero, including for negative inputs.
void NameEngine::leap_adjustment(const Call& call) const {
    prologue(0x42028632);
    at(0x42028637);
    set(ax, slot(8));
    at(0x4202863a);
    push(si);
    at(0x4202863b);
    set(si, 400);
    at(0x42028640);
    push(di);
    at(0x42028641);
    set(cx, reg(ax) - 1);
    at(0x42028644);
    add(ax, 299);
    at(0x42028649);
    sign_extend_year(*this);
    at(0x4202864a);
    divide_year(*this, si);
    at(0x4202864c);
    immediate(100);
    at(0x4202864e);
    copy(si, ax);
    at(0x42028650);
    copy(ax, cx);
    at(0x42028652);
    sign_extend_year(*this);
    at(0x42028653);
    pop(di);
    at(0x42028654);
    divide_year(*this, di);
    at(0x42028656);
    pop(di);
    at(0x42028657);
    sub(si, reg(ax));
    at(0x42028659);
    copy(ax, cx);
    at(0x4202865b);
    sign_extend_year(*this);
    at(0x4202865c);
    year_mask(*this, dx, 3);
    at(0x4202865f);
    add(ax, reg(dx));
    at(0x42028661);
    signed_quarters(*this);
    at(0x42028664);
    add(ax, 0xffffffefu);
    at(0x42028667);
    add(ax, reg(si));
    at(0x42028669);
    pop(si);
    at(0x4202866a);
    pop(bp);
    at(0x4202866b);
    ret(call);
}
} // namespace fc::text_detail
