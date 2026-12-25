#pragma once
#include "names.hpp"
#include <algorithm>

namespace fc::text_detail {
struct MoveOps {
    const NameEngine& m;

    void compare(R lhs, R rhs) const {
        const auto left = m.cpu.reg(lhs), right = m.cpu.reg(rhs);
        const U a = left.read(), b = right.read();
        m.compare(a, b);
    }

    void combine(R dst, R src, bool plus) const {
        const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
        const U a = left.read(), b = right.read(), value = plus ? a + b : a - b;
        m.set(dst, value);
        m.arithmetic(a, b, value, plus);
    }

    void xor_source() const {
        const auto dest = m.cpu.reg(ax), source = m.cpu.reg(si);
        const U a = dest.read(), b = source.read(), value = a ^ b;
        m.set(ax, value);
        m.logical(value);
    }

    void mask(R dst, U bits) const {
        const U result = m.reg(dst) & bits;
        m.set(dst, result);
        m.logical(result);
    }

    // Only the multi-bit SHR counts 2, 5 and 7 occur in this routine.
    void shift(R dst, U count) const {
        const U old = m.reg(dst), value = old >> count;
        const U carry = (old >> (count - 1)) & 1;
        m.set(dst, value);
        m.flags.apply({cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | carry, af | of});
    }

    void feature(U address, U bit) const {
        const U value = m.load(address);
        m.flags.apply({cf, (value >> bit) & 1, of | sf | af | pf});
    }

    void end_pointer(R dst) const {
        const auto start = m.cpu.reg(dst), count = m.cpu.reg(cx);
        const U address = start.read(), length = count.read();
        m.set(dst, address + length);
    }

    U tail(R index, U table) const {
        return m.load(table + m.reg(index) * 4);
    }

    // The trace records one REP instruction. Retire each transfer only
    // after its store succeeds so the registers identify an interrupted
    // element, including on the backward STD / REP MOVSD / CLD path.
    void repeat(U width) const {
        const U step = m.upper_writes.backward ? 0u - width : width;
        for (;;) {
            const auto count = m.cpu.reg(cx), source = m.cpu.reg(si), destination = m.cpu.reg(di);
            const U remaining = count.read();
            if (!remaining)
                return;
            const U from = source.read(), to = destination.read();
            const U element = m.load(from, width);
            m.store(to, element, width);
            m.set(si, from + step);
            m.set(di, to + step);
            m.set(cx, remaining - 1);
        }
    }

    using Xmm = CandidateNativeXmmBits;
    static constexpr auto field = CandidateNativeFpField::XmmRegister;

    void load_vector(std::uint8_t dst, U offset, U width, bool aligned) const {
        const U address = m.reg(si) + offset;
        if (aligned && (address & 15))
            throw Reject("misaligned MOVDQA source");
        const auto bytes = m.cpu.storage().read_bytes(address, width);
        if (bytes.size() != width)
            throw Reject("incomplete packed copy operand");
        // MOVQ clears the upper eight bytes of the XMM destination.
        Xmm value{};
        std::copy(bytes.begin(), bytes.end(), value.begin());
        m.fp.write_field({field, dst}, 0, value);
    }

    void store_vector(std::uint8_t src, U offset, U width, bool aligned) const {
        const U address = m.reg(di) + offset;
        if (aligned && (address & 15))
            throw Reject("misaligned MOVDQA destination");
        const auto value = m.fp.read_field({field, src}, 0, width);
        m.cpu.storage().write_bytes(address, {value.bytes.data(), width});
    }

    void copy_vector(std::uint8_t dst, std::uint8_t src) const {
        m.fp.copy_field({field, dst}, 0, {field, src}, 0, 16);
    }

    // PALIGNR shifts the concatenation of the old destination above the
    // source. The low 16 bytes become the replacement destination.
    void align_right(std::uint8_t dst, std::uint8_t src, U offset) const {
        const auto high = m.fp.read_field({field, dst}, 0, 16).bytes;
        const auto low = m.fp.read_field({field, src}, 0, 16).bytes;
        Xmm value{};
        for (U i = 0; i < 16; ++i) {
            const U position = i + offset;
            value[i] = position < 16 ? low[position] : high[position - 16];
        }
        m.fp.write_field({field, dst}, 0, value);
    }
};
} // namespace fc::text_detail
