#pragma once
#include "wide_pair.hpp"
#include <array>
#include <bit>
#include <cstdint>

namespace fc::text_detail {
using U = std::uint32_t;
using R = CandidateNativeRegister;
using Call = CandidateNativeCallBoundary;
using Reject = UnsupportedCandidateNativeAbiPath;
using Components = RuntimeMathErrorContextComposedSourceNativeComponents;
constexpr U cf = 1, pf = 4, af = 16, zf = 64, sf = 128, of = 2048;
constexpr U all = cf | pf | af | zf | sf | of;
constexpr U full = 0xffffffffu;
constexpr R ax = R::Eax, bx = R::Ebx, cx = R::Ecx, dx = R::Edx;
constexpr R bp = R::Ebp, sp = R::Esp, si = R::Esi, di = R::Edi;

// The addresses on these interfaces are virtual 32-bit data. The stack
// and data paths intentionally use different checked accessors.
struct Integer {
    CandidateNativeAbiState& cpu;
    CandidateNativeConditionState& flags;
    WidePairTrace* trace;

    void at(U pc) const {
        if (trace)
            trace->instruction(pc);
    }

    U reg(R r) const {
        return cpu.reg(r).read();
    }

    U low(R r) const {
        return cpu.reg(r).read_masked(255);
    }

    void set(R r, U v) const {
        cpu.define_register(r, v);
    }

    void copy(R dst, R src) const {
        const auto old = cpu.reg(src);
        cpu.reg(dst) = old;
    }

    void enter(const Call& call) const {
        (void)cpu.primitive_context(call);
        if (reg(sp) != call.entry_esp)
            throw Reject("conversion entry ESP differs from issued call");
    }

    U load(U address, U width = 4, bool stack = false) const {
        const auto data =
            stack ? cpu.read_stack_bytes(address, width) : cpu.storage().read_bytes(address, width);
        if (data.size() != width || width > 4)
            throw Reject("incomplete text conversion operand");
        U value = 0;
        for (U i = 0; i < width; ++i)
            value |= U(data[i]) << (8 * i);
        return value;
    }

    void store(U address, U value, U width = 4, bool stack = false) const {
        if (width > 4)
            throw Reject("unsupported text conversion store width");
        std::array<std::uint8_t, 4> bytes{};
        for (U i = 0; i < width; ++i)
            bytes[i] = static_cast<std::uint8_t>(value >> (8 * i));
        if (stack)
            cpu.write_stack_bytes(address, {bytes.data(), width});
        else
            cpu.storage().write_bytes(address, {bytes.data(), width});
    }

    U slot(U displacement, U width = 4) const {
        return load(reg(bp) + displacement, width, true);
    }

    // Capture both deferred words before resolving either input. A backing
    // provider may update live registers while resolving the first one.
    void write_from(R base, U displacement, R source, U width = 4, bool stack = false) const {
        const auto address_word = cpu.reg(base), source_word = cpu.reg(source);
        const U address = address_word.read() + displacement;
        const U value =
            width == 4 ? source_word.read() : source_word.read_masked(width == 2 ? 0xffffu : 0xffu);
        store(address, value, width, stack);
    }

    void save(U displacement, R source, U width = 4) const {
        write_from(bp, displacement, source, width, true);
    }

    void push(R src) const {
        const auto old_sp = cpu.reg(sp);
        const auto old = cpu.reg(src);
        const U before = old_sp.read();
        cpu.push_word_with_captured_esp(before, old.read());
    }

    void immediate(U v) const {
        cpu.push_word(v);
    }

    void push_slot(U offset) const {
        const auto old_sp = cpu.reg(sp);
        const auto old_bp = cpu.reg(bp);
        const U top = old_sp.read(), address = old_bp.read() + offset;
        const U value = load(address, 4, true);
        cpu.push_word_with_captured_esp(top, value);
    }

    void push_data(R src, U offset) const {
        const auto old_sp = cpu.reg(sp);
        const auto pointer = cpu.reg(src);
        const U top = old_sp.read(), address = pointer.read() + offset;
        const U value = load(address);
        cpu.push_word_with_captured_esp(top, value);
    }

    void push_absolute(U address) const {
        const U top = reg(sp), value = load(address);
        cpu.push_word_with_captured_esp(top, value);
    }

    void pop(R r) const {
        set(r, cpu.pop_word());
    }

    void leave() const {
        const U frame = reg(bp);
        const U saved = load(frame, 4, true);
        set(sp, frame + 4);
        set(bp, saved);
    }

    void ret(const Call& call, U n = 0) const {
        cpu.return_from_closed(call.return_eip, n);
    }

    bool zero() const {
        return (flags.read(zf) & zf) != 0;
    }

    bool above() const {
        return (flags.read(cf | zf) & (cf | zf)) == 0;
    }

    static U value_flags(U value, U sign_mask) {
        // Zero and sign use the operand width. Parity always uses the low byte.
        const bool even_parity = std::popcount(value & 0xffu) % 2 == 0;
        const U zero_flag = value == 0 ? zf : 0u;
        const U sign_flag = (value & sign_mask) ? sf : 0u;
        return zero_flag | sign_flag | (even_parity ? pf : 0u);
    }

    void logical(U value, U width = 32) const {
        flags.apply({all & ~af, value_flags(value, U(1) << (width - 1)), af});
    }

    void clear(R r) const {
        set(r, 0);
        logical(0);
    }

    void test(R r) const {
        logical(reg(r));
    }

    // The caller supplies the result truncated to the instruction's operand width.
    void arithmetic(U left, U right, U result, bool adding, bool preserve_cf = false,
                    U sign_mask = 0x80000000u) const {
        const U auxiliary_carry = (left ^ right ^ result) & af;
        U bits = value_flags(result, sign_mask) | auxiliary_carry;

        // CF records an unsigned carry for addition and a borrow for subtraction.
        const bool carry_or_borrow = adding ? result < left : left < right;
        if (!preserve_cf && carry_or_borrow)
            bits |= cf;

        // Signed overflow requires equal input signs for ADD and opposite signs
        // for SUB. In either case the result must change the left operand's sign.
        const U different_bits = left ^ right;
        const U overflow_mask = adding ? ~different_bits : different_bits;
        if (overflow_mask & (left ^ result) & sign_mask)
            bits |= of;

        // INC and DEC leave the previous carry flag untouched.
        const U written_flags = preserve_cf ? all & ~cf : all;
        flags.apply({written_flags, bits, 0});
    }

    void compare(U a, U b) const {
        arithmetic(a, b, a - b, false);
    }

    void compare_data_register(R base, U displacement, R right) const {
        const auto address_word = cpu.reg(base), right_word = cpu.reg(right);
        const U address = address_word.read() + displacement, value = right_word.read();
        compare(load(address), value);
    }

    void compare_register_data(R left, R base, U displacement) const {
        const auto left_word = cpu.reg(left), address_word = cpu.reg(base);
        const U value = left_word.read(), address = address_word.read() + displacement;
        compare(value, load(address));
    }

    void cmp_byte(U byte) const {
        arithmetic(byte, 0, byte, false, false, 0x80u);
    }

    void add(R r, U n, bool keep = false) const {
        const U a = reg(r), value = a + n;
        set(r, value);
        arithmetic(a, n, value, true, keep);
    }

    void sub(R r, U n, bool keep = false) const {
        const U a = reg(r), value = a - n;
        set(r, value);
        arithmetic(a, n, value, false, keep);
    }

    void and_data(U at_address, U mask) const {
        const U v = load(at_address) & mask;
        store(at_address, v);
        logical(v);
    }

    void prologue(U first) const {
        at(first);
        copy(di, di);
        at(first + 2);
        push(bp);
        at(first + 3);
        copy(bp, sp);
    }
};
} // namespace fc::text_detail
