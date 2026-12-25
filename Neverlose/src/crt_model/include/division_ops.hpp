#pragma once
#include "names.hpp"

namespace fc::text_detail {
namespace {
struct DivisionOps {
    const Integer& m;

    void or_self(R dst) const {
        const U value = m.reg(dst);
        m.set(dst, value);
        m.logical(value);
    }

    void shift_high(R dst) const {
        const U old = m.reg(dst), result = old >> 1;
        const U bits = Integer::value_flags(result, 0x80000000u) | (old & 1) | ((old >> 31) * of);
        m.set(dst, result);
        m.flags.apply({all & ~af, bits, af});
    }

    void rotate_low(R dst) const {
        const U old = m.reg(dst), carry = m.flags.read(cf) & cf;
        const U result = (old >> 1) | (carry << 31);
        const U top_pair = result >> 30;
        m.set(dst, result);
        m.flags.apply({cf | of, (old & 1) | (((top_pair ^ (top_pair >> 1)) & 1) * of), 0});
    }

    void divide(R src) const {
        const auto high = m.cpu.reg(dx), low = m.cpu.reg(ax), source = m.cpu.reg(src);
        const U hi = high.read(), lo = low.read(), divisor = source.read();
        // DIV faults before changing either destination. A successful
        // instruction leaves all six arithmetic flags undefined.
        if (!divisor || hi >= divisor)
            throw Reject("unsigned DIV outside the ordinary path");
        const auto dividend = (std::uint64_t(hi) << 32) | lo;
        m.set(ax, U(dividend / divisor));
        m.set(dx, U(dividend % divisor));
        m.flags.apply({0, 0, all});
    }

    void product(U a, U b) const {
        const auto value = std::uint64_t(a) * b;
        const U high = U(value >> 32);
        m.set(ax, U(value));
        m.set(dx, high);
        m.flags.apply({cf | of, high ? cf | of : 0u, pf | af | zf | sf});
    }

    void multiply_slot(U offset) const {
        const auto left = m.cpu.reg(ax), top = m.cpu.reg(sp);
        const U a = left.read(), address = top.read() + offset;
        product(a, m.load(address, 4, true));
    }

    void multiply(R src) const {
        const auto left = m.cpu.reg(ax), right = m.cpu.reg(src);
        const U a = left.read(), b = right.read();
        product(a, b);
    }

    void exchange() const {
        const auto left = m.cpu.reg(cx), right = m.cpu.reg(ax);
        m.cpu.reg(cx) = right;
        m.cpu.reg(ax) = left;
    }

    void add_high() const {
        const auto left = m.cpu.reg(dx), right = m.cpu.reg(cx);
        const U a = left.read(), b = right.read();
        m.set(dx, a + b);
        m.arithmetic(a, b, a + b, true);
    }

    void compare_slot(R src, U offset) const {
        const auto left = m.cpu.reg(src), top = m.cpu.reg(sp);
        const U a = left.read(), address = top.read() + offset;
        m.compare(a, m.load(address, 4, true));
    }

    void subtract_slot(R dst, U offset) const {
        const auto left = m.cpu.reg(dst), top = m.cpu.reg(sp);
        const U a = left.read(), address = top.read() + offset, b = m.load(address, 4, true);
        m.set(dst, a - b);
        m.arithmetic(a, b, a - b, false);
    }

    // SBB uses the original subtrahend in the overflow and auxiliary
    // carry formulas, even when adding the incoming borrow would wrap.
    void subtract_borrow(R dst, U a, U b, U borrow) const {
        const U result = a - b - borrow;
        U bits = Integer::value_flags(result, 0x80000000u) | ((a ^ b ^ result) & af);
        if (a < b || (a == b && borrow))
            bits |= cf;
        if ((a ^ b) & (a ^ result) & 0x80000000u)
            bits |= of;
        m.set(dst, result);
        m.flags.apply({all, bits, 0});
    }

    void borrow_slot(R dst, U offset) const {
        const auto left = m.cpu.reg(dst), top = m.cpu.reg(sp);
        const U borrow = m.flags.read(cf) & cf;
        const U a = left.read(), address = top.read() + offset, b = m.load(address, 4, true);
        subtract_borrow(dst, a, b, borrow);
    }

    void borrow_zero(R dst) const {
        const U borrow = m.flags.read(cf) & cf;
        subtract_borrow(dst, m.reg(dst), 0, borrow);
    }
};
} // namespace

} // namespace fc::text_detail
