#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

struct WideScan : MoveOps {
    explicit WideScan(const NameEngine& engine) : MoveOps{engine} {}

    void load_relative() const {
        const auto delta = m.cpu.reg(di), cursor = m.cpu.reg(si);
        const U from = delta.read(), at = cursor.read();
        m.set(dx, m.load(from + at, 2));
    }

    void subtract_base() const {
        // The aligned and scalar loops reread the argument from the stack.
        const auto cursor = m.cpu.reg(cx), frame = m.cpu.reg(bp);
        const U a = cursor.read(), b = m.load(frame.read() + 8, 4, true);
        m.set(cx, a - b);
        m.arithmetic(a, b, a - b, false);
    }

    void shift_one() const {
        const U old = m.reg(si), value = old >> 1;
        m.set(si, value);
        m.flags.apply(
            {all & ~af, Integer::value_flags(value, 0x80000000u) | (old & 1) | ((old >> 31) * of), af});
    }

    void scaled(R dst, R index) const {
        const auto base = m.cpu.reg(ax), count = m.cpu.reg(index);
        const U start = base.read(), n = count.read();
        m.set(dst, start + 2 * n);
    }

    void high(U index, const Xmm& value) const {
        m.upper_writes.high[index] = value;
        m.upper_writes.written |= 1u << index;
    }

    void clear_vector(bool avx) const {
        m.fp.write_field({field, 1}, 0, Xmm{});
        if (avx)
            high(1, {});
    }

    void compare_block(bool avx) const {
        // Each iteration reads one packed operand. The SSE copy precedes
        // this read, whereas AVX preserves the destination on interruption.
        const auto cursor = m.cpu.reg(cx);
        const std::uint8_t source = avx ? 1 : 0;
        Xmm lo = m.fp.read_field({field, source}, 0, 16).bytes, hi{};
        if (avx)
            hi = m.upper_writes.high[1];
        const U width = avx ? 32u : 16u;
        const auto bytes = m.cpu.storage().read_bytes(cursor.read(), width);
        if (bytes.size() != width)
            throw Reject("incomplete packed wide string operand");
        for (U i = 0; i < width; i += 2) {
            Xmm& half = i < 16 ? lo : hi;
            const U j = i & 15;
            const bool match = half[j] == bytes[i] && half[j + 1] == bytes[i + 1];
            half[j] = half[j + 1] = static_cast<std::uint8_t>(match ? 255 : 0);
        }
        m.fp.write_field({field, 0}, 0, lo);
        if (avx)
            high(0, hi);
    }

    U byte_mask(bool avx) const {
        const auto lo = m.fp.read_field({field, 0}, 0, 16).bytes;
        U bits = 0;
        for (U i = 0; i < 16; ++i) {
            bits |= U(lo[i] >> 7) << i;
            if (avx)
                bits |= U(m.upper_writes.high[0][i] >> 7) << (16 + i);
        }
        return bits;
    }

    void clear_upper() const {
        for (U i = 0; i < 8; ++i)
            high(i, {});
    }
};
} // namespace

void NameEngine::wide_ordinal(const Call& call) const {
    const WideScan s{*this};
    prologue(0x42034e4a);
    at(0x42034e4f);
    push(si);
    at(0x42034e50);
    set(si, slot(0xc));
    at(0x42034e53);
    push(di);
    at(0x42034e54);
    set(di, slot(8));
    at(0x42034e57);
    set(cx, load(reg(si), 2));
    at(0x42034e5a);
    set(dx, load(reg(di), 2));
    at(0x42034e5d);
    s.combine(dx, cx, false);
    at(0x42034e5f);
    if (!zero())
        goto difference;
    at(0x42034e61);
    copy(ax, cx);
    at(0x42034e63);
    s.combine(di, si, false);
equal_unit:
    at(0x42034e65);
    logical(word(ax), 16);
    at(0x42034e68);
    if (zero())
        goto difference;
    at(0x42034e6a);
    add(si, 2);
    at(0x42034e6d);
    set(cx, load(reg(si), 2));
    at(0x42034e70);
    s.load_relative();
    at(0x42034e74);
    copy(ax, cx);
    at(0x42034e76);
    s.combine(dx, cx, false);
    at(0x42034e78);
    if (zero())
        goto equal_unit;
difference:
    at(0x42034e7a);
    copy(ax, dx);
    at(0x42034e7c);
    s.shift(dx, 31);
    at(0x42034e7f);
    negate(ax);
    at(0x42034e81);
    s.shift(ax, 31);
    at(0x42034e84);
    pop(di);
    at(0x42034e85);
    s.combine(ax, dx, false);
    at(0x42034e87);
    pop(si);
    at(0x42034e88);
    pop(bp);
    at(0x42034e89);
    ret(call);
}

void NameEngine::wide_length(const Call& call) const {
    const WideScan s{*this};
    prologue(0x42034e8a);
    at(0x42034e8f);
    set(ax, load(0x42523914));
    at(0x42034e94);
    push(si);
    at(0x42034e95);
    push(di);
    at(0x42034e96);
    compare(reg(ax), 5);
    at(0x42034e99);
    if (signed_less(*this))
        goto check16;
    at(0x42034e9f);
    set(ax, slot(8));
    at(0x42034ea2);
    logical(low(ax) & 1, 8);
    at(0x42034ea4);
    if (zero())
        goto align32;
    at(0x42034ea6);
    copy(cx, ax);
    at(0x42034ea8);
    clear(dx);
odd32:
    at(0x42034eaa);
    compare_unit(cx, 0, dx, true);
    at(0x42034ead);
    if (zero())
        goto odd_distance;
    at(0x42034eaf);
    add(cx, 2);
    at(0x42034eb2);
    goto odd32;
odd_distance:
    at(0x42034eb4);
    s.combine(cx, ax, false);
    at(0x42034eb6);
    goto units;

align32:
    at(0x42034ebb);
    copy(si, ax);
    at(0x42034ebd);
    s.mask(si, 0x1f);
    at(0x42034ec0);
    immediate(0x20);
    at(0x42034ec2);
    pop(ax);
    at(0x42034ec3);
    s.combine(ax, si, false);
    at(0x42034ec5);
    negate(si);
    at(0x42034ec7);
    borrow_mask(si);
    at(0x42034ec9);
    clear(dx);
    at(0x42034ecb);
    s.mask(si, reg(ax));
    at(0x42034ecd);
    set(ax, slot(8));
    at(0x42034ed0);
    s.shift_one();
    at(0x42034ed2);
    copy(cx, ax);
    at(0x42034ed4);
    s.scaled(di, si);
    at(0x42034ed7);
    s.compare(ax, di);
    at(0x42034ed9);
    if (zero())
        goto prefix32_end;
prefix32:
    at(0x42034edb);
    compare_unit(cx, 0, dx, true);
    at(0x42034ede);
    if (zero())
        goto prefix32_end;
    at(0x42034ee0);
    add(cx, 2);
    at(0x42034ee3);
    s.compare(cx, di);
    at(0x42034ee5);
    if (!zero())
        goto prefix32;
prefix32_end:
    at(0x42034ee7);
    s.combine(cx, ax, false);
    at(0x42034ee9);
    sar1(cx);
    at(0x42034eeb);
    s.compare(cx, si);
    at(0x42034eed);
    if (!zero())
        goto finish;
    at(0x42034ef3);
    s.scaled(cx, cx);
    at(0x42034ef6);
    s.clear_vector(true);
packed32:
    at(0x42034efa);
    s.compare_block(true);
    at(0x42034efe);
    set(ax, s.byte_mask(true));
    at(0x42034f02);
    test(ax);
    at(0x42034f04);
    if (!zero())
        goto tail32;
    at(0x42034f06);
    add(cx, 0x20);
    at(0x42034f09);
    goto packed32;
tail32:
    at(0x42034f0b);
    compare_unit(cx, 0, dx, true);
    at(0x42034f0e);
    if (zero())
        goto distance32;
    at(0x42034f10);
    add(cx, 2);
    at(0x42034f13);
    goto tail32;
distance32:
    at(0x42034f15);
    s.subtract_base();
    at(0x42034f18);
    sar1(cx);
    at(0x42034f1a);
    s.clear_upper();
    at(0x42034f1d);
    goto finish;

check16:
    at(0x42034f22);
    compare(reg(ax), 1);
    at(0x42034f25);
    if (signed_less(*this))
        goto scalar;
    at(0x42034f27);
    set(ax, slot(8));
    at(0x42034f2a);
    logical(low(ax) & 1, 8);
    at(0x42034f2c);
    if (zero())
        goto align16;
    at(0x42034f2e);
    copy(cx, ax);
    at(0x42034f30);
    clear(dx);
odd16:
    at(0x42034f32);
    compare_unit(cx, 0, dx, true);
    at(0x42034f35);
    if (zero())
        goto odd_distance;
    at(0x42034f3b);
    add(cx, 2);
    at(0x42034f3e);
    goto odd16;
align16:
    at(0x42034f40);
    copy(si, ax);
    at(0x42034f42);
    s.mask(si, 0xf);
    at(0x42034f45);
    immediate(0x10);
    at(0x42034f47);
    pop(ax);
    at(0x42034f48);
    s.combine(ax, si, false);
    at(0x42034f4a);
    negate(si);
    at(0x42034f4c);
    borrow_mask(si);
    at(0x42034f4e);
    clear(dx);
    at(0x42034f50);
    s.mask(si, reg(ax));
    at(0x42034f52);
    set(ax, slot(8));
    at(0x42034f55);
    s.shift_one();
    at(0x42034f57);
    copy(cx, ax);
    at(0x42034f59);
    s.scaled(di, si);
    at(0x42034f5c);
    s.compare(ax, di);
    at(0x42034f5e);
    if (zero())
        goto prefix16_end;
prefix16:
    at(0x42034f60);
    compare_unit(cx, 0, dx, true);
    at(0x42034f63);
    if (zero())
        goto prefix16_end;
    at(0x42034f65);
    add(cx, 2);
    at(0x42034f68);
    s.compare(cx, di);
    at(0x42034f6a);
    if (!zero())
        goto prefix16;
prefix16_end:
    at(0x42034f6c);
    s.combine(cx, ax, false);
    at(0x42034f6e);
    sar1(cx);
    at(0x42034f70);
    s.compare(cx, si);
    at(0x42034f72);
    if (!zero())
        goto finish;
    at(0x42034f74);
    s.scaled(cx, cx);
    at(0x42034f77);
    s.clear_vector(false);
packed16:
    at(0x42034f7a);
    s.copy_vector(0, 1);
    at(0x42034f7d);
    s.compare_block(false);
    at(0x42034f81);
    set(ax, s.byte_mask(false));
    at(0x42034f85);
    test(ax);
    at(0x42034f87);
    if (!zero())
        goto tail16;
    at(0x42034f89);
    add(cx, 0x10);
    at(0x42034f8c);
    goto packed16;
tail16:
    at(0x42034f8e);
    compare_unit(cx, 0, dx, true);
    at(0x42034f91);
    if (zero())
        goto distance;
    at(0x42034f93);
    add(cx, 2);
    at(0x42034f96);
    goto tail16;

scalar:
    at(0x42034f98);
    set(cx, slot(8));
    at(0x42034f9b);
    clear(dx);
scalar_loop:
    at(0x42034f9d);
    compare_unit(cx, 0, dx, true);
    at(0x42034fa0);
    if (zero())
        goto distance;
    at(0x42034fa2);
    add(cx, 2);
    at(0x42034fa5);
    goto scalar_loop;
distance:
    at(0x42034fa7);
    s.subtract_base();
units:
    at(0x42034faa);
    sar1(cx);
finish:
    at(0x42034fac);
    pop(di);
    at(0x42034fad);
    copy(ax, cx);
    at(0x42034faf);
    pop(si);
    at(0x42034fb0);
    pop(bp);
    at(0x42034fb1);
    ret(call);
}
} // namespace fc::text_detail
