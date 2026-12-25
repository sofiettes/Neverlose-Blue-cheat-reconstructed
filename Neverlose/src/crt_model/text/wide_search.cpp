#include "wide_search.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>

namespace fc {
namespace {
using U = std::uint32_t;
using R = CandidateNativeRegister;
using Xmm = CandidateNativeXmmBits;
using Field = CandidateNativeFpField;
using Rejected = UnsupportedCandidateNativeAbiPath;
constexpr U cf = 1, pf = 4, af = 16, zf = 64, sf = 128, of = 2048;
constexpr U all = cf | pf | af | zf | sf | of;

U value_flags(U value, U sign) {
    return (value ? 0u : zf) | ((value & sign) ? sf : 0u) | (std::popcount(value & 255u) % 2 ? 0u : pf);
}

U lane(const Xmm& data, U offset) {
    return U(data[offset]) | (U(data[offset + 1]) << 8);
}

void equal_words(Xmm& left, const Xmm& right) {
    for (U offset = 0; offset < 16; offset += 2) {
        const auto mask = static_cast<std::uint8_t>(lane(left, offset) == lane(right, offset) ? 255 : 0);
        left[offset] = left[offset + 1] = mask;
    }
}

struct Search {
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& flags;
    WideSearchTrace* trace;

    void at(U pc) const {
        if (trace)
            trace->instruction(pc);
    }

    U get(R r) const {
        return cpu.reg(r).read();
    }

    void set(R r, U value) const {
        cpu.define_register(r, value);
    }

    U low(R r) const {
        return cpu.reg(r).read_masked(0xffffu);
    }

    U cursor() const {
        return get(R::Ecx);
    }

    bool zero() const {
        return (flags.read(zf) & zf) != 0;
    }

    void push(R source) const {
        const auto sp = cpu.reg(R::Esp);
        const auto operand = cpu.reg(source);
        const U top = sp.read();
        cpu.push_word_with_captured_esp(top, operand.read());
    }

    void logical(U value, bool word = false) const {
        flags.apply({all & ~af, value_flags(value, word ? 0x8000u : 0x80000000u), af});
    }

    void compare(U a, U b, bool word = false, bool decrement = false) const {
        const U result = (a - b) & (word ? 0xffffu : 0xffffffffu);
        const U sign = word ? 0x8000u : 0x80000000u;
        U bits = value_flags(result, sign) | ((a ^ b ^ result) & af);
        if (!decrement && a < b)
            bits |= cf;
        if ((a ^ b) & (a ^ result) & sign)
            bits |= of;
        flags.apply({decrement ? all & ~cf : all, bits, 0});
    }

    void add(R dst, U amount) const {
        const U before = get(dst);
        const U sum = before + amount;
        U bits = value_flags(sum, 0x80000000u) | ((before ^ amount ^ sum) & af);
        if (sum < before)
            bits |= cf;
        if ((~(before ^ amount) & (before ^ sum)) & 0x80000000u)
            bits |= of;
        set(dst, sum);
        flags.apply({all, bits, 0});
    }

    void clear_eax() const {
        set(R::Eax, 0);
        logical(0);
    }

    void mask_offset(U mask) const {
        const U value = get(R::Eax) & mask;
        set(R::Eax, value);
        logical(value);
    }

    U load(U address, U width, bool stack = false) const {
        const auto bytes =
            stack ? cpu.read_stack_bytes(address, width) : cpu.storage().read_bytes(address, width);
        if (bytes.size() != width)
            throw Rejected("incomplete search operand");
        U value = 0;
        for (U n = 0; n < width; ++n)
            value |= U(bytes[n]) << (8 * n);
        return value;
    }

    U target() const {
        return load(get(R::Ebp) + 12, 2, true);
    }

    Xmm vector_at(U address) const {
        const auto bytes = cpu.storage().read_bytes(address, 16);
        if (bytes.size() != 16)
            throw Rejected("incomplete wide search vector");
        Xmm value{};
        std::copy(bytes.begin(), bytes.end(), value.begin());
        return value;
    }

    Xmm xmm(std::uint8_t index) const {
        return fp.read_field({Field::XmmRegister, index}, 0, 16).bytes;
    }

    void put(std::uint8_t index, const Xmm& value) const {
        fp.write_field({Field::XmmRegister, index}, 0, value);
    }

    // The element immediately preceding the common exit has just executed
    // a 16-bit CMP. SETNE and DEC construct an all-ones or zero address mask.
    void select_pointer() const {
        at(0x42050b37);
        cpu.reg(R::Eax).write_masked(0xffu, zero() ? 0u : 1u);
        at(0x42050b3a);
        const U before = get(R::Eax);
        set(R::Eax, before - 1);
        compare(before, 1, false, true);
        at(0x42050b3b);
        mask_offset(cursor());
        at(0x42050b3d);
        set(R::Ebp, cpu.pop_word());
        at(0x42050b3e);
    }

    void scalar() const {
        at(0x42050b0b);
        set(R::Eax, load(cursor(), 2));
        at(0x42050b0e);
        set(R::Edx, get(R::Eax));
        at(0x42050b10);
        logical(low(R::Eax), true);
        at(0x42050b13);
        if (!zero()) {
            at(0x42050b15);
            push(R::Esi);
            at(0x42050b16);
            set(R::Esi, get(R::Eax));
            for (;;) {
                at(0x42050b18);
                set(R::Edx, low(R::Esi));
                at(0x42050b1b);
                const U candidate = low(R::Esi);
                compare(candidate, target(), true);
                at(0x42050b1f);
                if (zero())
                    break;
                at(0x42050b21);
                add(R::Ecx, 2);
                at(0x42050b24);
                set(R::Eax, load(cursor(), 2));
                at(0x42050b27);
                set(R::Esi, get(R::Eax));
                at(0x42050b29);
                set(R::Edx, get(R::Eax));
                at(0x42050b2b);
                logical(low(R::Eax), true);
                at(0x42050b2e);
                if (zero())
                    break;
            }
            at(0x42050b30);
            set(R::Esi, cpu.pop_word());
        }
        at(0x42050b31);
        clear_eax();
        at(0x42050b33);
        const U candidate = low(R::Edx);
        compare(candidate, target(), true);
        select_pointer();
    }

    void broadcast() const {
        at(0x42050b3f);
        cpu.reg(R::Edx).write_masked(0xffffu, target());
        at(0x42050b43);
        set(R::Eax, low(R::Edx));
        at(0x42050b46);
        Xmm moved{};
        const U value = get(R::Eax);
        for (U n = 0; n < 4; ++n)
            moved[n] = static_cast<std::uint8_t>(value >> (8 * n));
        put(0, moved);
        at(0x42050b4a);
        auto shuffled = xmm(0);
        for (U n = 2; n < 8; ++n)
            shuffled[n] = shuffled[n % 2];
        put(0, shuffled);
        at(0x42050b4f);
        const auto low_words = xmm(0);
        Xmm repeated{};
        for (U n = 0; n < 16; ++n)
            repeated[n] = low_words[n % 4];
        put(2, repeated);
    }

    void compare_eight() const {
        at(0x42050b62);
        put(1, vector_at(cursor()));
        at(0x42050b65);
        put(0, vector_at(0x4205a640));
        at(0x42050b6c);
        auto end = xmm(0);
        equal_words(end, xmm(1));
        put(0, end);
        at(0x42050b70);
        auto match = xmm(1);
        equal_words(match, xmm(2));
        put(1, match);
        at(0x42050b74);
        auto combined = xmm(0);
        const auto found = xmm(1);
        for (U n = 0; n < 16; ++n)
            combined[n] |= found[n];
        put(0, combined);
        at(0x42050b77);
        const auto source = xmm(0);
        U bits = 0;
        for (U n = 0; n < 16; ++n)
            bits |= U(source[n] >> 7) << n;
        set(R::Eax, bits);
        at(0x42050b7b);
        logical(get(R::Eax));
    }

    void check_first_match() const {
        at(0x42050b97);
        const U bits = get(R::Eax);
        if (!bits)
            throw Rejected("undefined BSF destination on changed zero mask");
        set(R::Eax, static_cast<U>(std::countr_zero(bits)));
        flags.apply({zf, 0, all & ~zf});
        at(0x42050b9a);
        add(R::Ecx, get(R::Eax));
        at(0x42050b9c);
        clear_eax();
        at(0x42050b9e);
        const auto address = cursor();
        const U needle = low(R::Edx);
        compare(load(address, 2), needle, true);
        at(0x42050ba1);
        select_pointer();
    }

    void packed() const {
        broadcast();
        for (;;) {
            at(0x42050b54);
            set(R::Eax, cursor());
            at(0x42050b56);
            mask_offset(0xfffu);
            at(0x42050b5b);
            compare(get(R::Eax), 0xff0u);
            at(0x42050b60);
            if ((flags.read(cf | zf) & (cf | zf)) == 0) {
                at(0x42050b83);
                set(R::Eax, load(cursor(), 2));
                at(0x42050b86);
                compare(low(R::Eax), low(R::Edx), true);
                at(0x42050b89);
                if (zero()) {
                    at(0x42050ba7);
                    set(R::Eax, cursor());
                    at(0x42050ba9);
                    set(R::Ebp, cpu.pop_word());
                    at(0x42050baa);
                    return;
                }
                at(0x42050b8b);
                logical(low(R::Eax), true);
                at(0x42050b8e);
                if (zero()) {
                    at(0x42050ba3);
                    clear_eax();
                    at(0x42050ba5);
                    set(R::Ebp, cpu.pop_word());
                    at(0x42050ba6);
                    return;
                }
                at(0x42050b90);
                cpu.push_word(2);
            } else {
                compare_eight();
                at(0x42050b7d);
                if (!zero()) {
                    check_first_match();
                    return;
                }
                at(0x42050b7f);
                cpu.push_word(16);
                at(0x42050b81);
            }
            at(0x42050b92);
            set(R::Eax, cpu.pop_word());
            at(0x42050b93);
            add(R::Ecx, get(R::Eax));
            at(0x42050b95);
        }
    }

    void run(const CandidateNativeCallBoundary& call) const {
        (void)cpu.primitive_context(call);
        if (get(R::Esp) != call.entry_esp)
            throw Rejected("wide search entry stack differs from issued call");
        at(0x42050afc);
        push(R::Ebp);
        at(0x42050afd);
        cpu.reg(R::Ebp) = cpu.reg(R::Esp);
        at(0x42050aff);
        compare(load(0x42523914, 4), 1);
        at(0x42050b06);
        set(R::Ecx, load(get(R::Ebp) + 8, 4, true));
        at(0x42050b09);
        const U sign_flags = flags.read(sf | of);
        if (((sign_flags & sf) != 0) == ((sign_flags & of) != 0))
            packed();
        else
            scalar();
        cpu.return_from_closed(call.return_eip, 0);
    }
};
} // namespace

void find_wide_unit_42050afc_ordinary(const CandidateNativeCallBoundary& call,
                                      CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                                      CandidateNativeConditionState& flags, WideSearchTrace* trace) {
    Search{cpu, fp, flags, trace}.run(call);
}
} // namespace fc
