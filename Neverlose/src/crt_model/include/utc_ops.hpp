#pragma once
#include "names.hpp"

namespace fc::text_detail {
namespace {
inline bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

inline void utc_product_flags(const Integer& m, std::int64_t product) {
    const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
    m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | sf | zf});
}

// The single-operand IMUL writes EDX:EAX, even when EDX was the factor.
inline void utc_product(const Integer& m, R src) {
    const auto left = m.cpu.reg(ax), right = m.cpu.reg(src);
    const auto a = std::bit_cast<std::int32_t>(left.read());
    const auto b = std::bit_cast<std::int32_t>(right.read());
    const auto product = std::int64_t(a) * b;
    m.set(ax, U(product));
    m.set(dx, U(std::uint64_t(product) >> 32));
    utc_product_flags(m, product);
}

inline void utc_minutes(const Integer& m) {
    const auto product = std::int64_t(std::bit_cast<std::int32_t>(m.reg(ax))) * 60;
    m.set(ax, U(product));
    utc_product_flags(m, product);
}

inline void utc_borrow(const Integer& m, R dst, R src) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U borrow = m.flags.read(cf) & cf, a = left.read(), b = right.read();
    const U result = a - b - borrow;
    U bits = Integer::value_flags(result, 0x80000000u) | ((a ^ b ^ result) & af);
    if (a < b || (a == b && borrow))
        bits |= cf;
    if ((a ^ b) & (a ^ result) & 0x80000000u)
        bits |= of;
    m.set(dst, result);
    m.flags.apply({all, bits, 0});
}

// Keep the count and cursor at the first incomplete dword on a fault.
inline void utc_fill(const NameEngine& m) {
    const U step = m.upper_writes.backward ? 0u - 4 : 4u;
    for (;;) {
        const auto count = m.cpu.reg(cx), cursor = m.cpu.reg(di), source = m.cpu.reg(ax);
        const U remaining = count.read();
        if (!remaining)
            return;
        const U address = cursor.read(), value = source.read();
        m.store(address, value);
        m.set(di, address + step);
        m.set(cx, remaining - 1);
    }
}

inline void utc_month_end(const Integer& m, bool subtract) {
    const auto table = m.cpu.reg(dx), index = m.cpu.reg(ax), day = m.cpu.reg(cx);
    const U base = table.read(), offset = index.read() * 4, value = day.read();
    const U last = m.load(base + offset);
    if (subtract) {
        m.set(cx, value - last);
        m.arithmetic(value, last, value - last, false);
    } else {
        m.compare(last, value);
    }
}

inline void utc_weekday(const Integer& m) {
    const auto high = m.cpu.reg(dx), low_word = m.cpu.reg(ax), source = m.cpu.reg(cx);
    const U hi = high.read(), lo = low_word.read(), raw = source.read();
    const auto bits = (std::uint64_t(hi) << 32) | lo;
    const auto dividend = std::bit_cast<std::int64_t>(bits);
    const auto divisor = std::bit_cast<std::int32_t>(raw);
    if (!divisor || (bits == 0x8000000000000000ull && divisor == -1))
        throw Reject("invalid UTC weekday division");
    const auto quotient = dividend / divisor;
    if (quotient != std::bit_cast<std::int32_t>(U(quotient)))
        throw Reject("UTC weekday quotient out of range");
    m.set(ax, U(quotient));
    m.set(dx, U(dividend % divisor));
    m.flags.apply({0, 0, all});
}
} // namespace

} // namespace fc::text_detail
