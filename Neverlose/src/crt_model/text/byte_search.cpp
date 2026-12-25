#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
struct SearchOps : MoveOps {
    explicit SearchOps(const NameEngine& engine) : MoveOps{engine} {}

    void bit_or(R dst, R src) const {
        const auto x = m.cpu.reg(dst), y = m.cpu.reg(src);
        const U a = x.read(), b = y.read(), value = a | b;
        m.set(dst, value);
        m.logical(value);
    }

    void bit_and(R dst, R src) const {
        const auto x = m.cpu.reg(dst), y = m.cpu.reg(src);
        const U a = x.read(), b = y.read(), value = a & b;
        m.set(dst, value);
        m.logical(value);
    }

    void bit_xor(R dst, R src) const {
        const auto x = m.cpu.reg(dst), y = m.cpu.reg(src);
        const U a = x.read(), b = y.read(), value = a ^ b;
        m.set(dst, value);
        m.logical(value);
    }

    void invert(R dst) const {
        const U value = ~m.reg(dst);
        m.set(dst, value);
        m.logical(value);
    }

    void shift_left(R dst, U old, U count) const {
        if (!count)
            return;
        const U value = old << count, carry = (old >> (32 - count)) & 1;
        U bits = Integer::value_flags(value, 0x80000000u) | carry;
        if (count == 1 && ((value >> 31) ^ carry))
            bits |= of;
        const U undefined = af | (count == 1 ? 0u : of);
        m.set(dst, value);
        m.flags.apply({all & ~undefined, bits, undefined});
    }

    void shl(R dst, U count) const {
        shift_left(dst, m.reg(dst), count);
    }

    void shl_cl(R dst) const {
        const auto left = m.cpu.reg(dst), right = m.cpu.reg(cx);
        const U old = left.read(), count = right.read_masked(31);
        shift_left(dst, old, count);
    }

    void scan(R dst, R src, bool reverse) const {
        const U mask = m.reg(src);
        if (mask) {
            m.set(dst, reverse ? 31u - U(std::countl_zero(mask)) : U(std::countr_zero(mask)));
        } else if (!reverse) {
            throw Reject("unexpected empty forward bit scan");
        }
        // Zero BSR input leaves its destination undefined. Retain the old
        // EAX for that transient value. Both reverse paths discard it and
        // overwrite the dependent ADD flags before the next storage access.
        m.flags.apply({zf, mask ? 0u : zf, all & ~zf});
    }

    void cmp8(U a, U b) const {
        m.arithmetic(a, b, (a - b) & 255u, false, false, 0x80);
    }

    void low_cmp(R lhs, R rhs) const {
        const auto left = m.cpu.reg(lhs), right = m.cpu.reg(rhs);
        const U a = left.read_masked(255), b = right.read_masked(255);
        cmp8(a, b);
    }

    void high_cmp(R lhs, R rhs) const {
        const auto left = m.cpu.reg(lhs), right = m.cpu.reg(rhs);
        const U a = left.read_masked(0xff00) >> 8, b = right.read_masked(255);
        cmp8(a, b);
    }

    void high_test(R src) const {
        m.logical(m.cpu.reg(src).read_masked(0xff00) >> 8, 8);
    }

    void compare_byte(R src, R base, bool memory_first) const {
        const auto byte = m.cpu.reg(src), pointer = m.cpu.reg(base);
        const U value = byte.read_masked(255), address = pointer.read(), data = m.load(address, 1);
        if (memory_first)
            cmp8(data, value);
        else
            cmp8(value, data);
    }

    // One trace marker per REPNE SCASB. A failed load leaves EDI and
    // ECX identifying the pending byte, including on the descending pass.
    void scan_bytes() const {
        for (;;) {
            const auto count = m.cpu.reg(cx), pointer = m.cpu.reg(di), needle = m.cpu.reg(ax);
            const U remaining = count.read();
            if (!remaining)
                return;
            const U address = pointer.read(), value = needle.read_masked(255);
            const U next = address + (m.upper_writes.backward ? full : 1u);
            const U data = m.load(address, 1);
            cmp8(value, data);
            m.set(di, next);
            m.set(cx, remaining - 1);
            if (value == data)
                return;
        }
    }

    Xmm read(std::uint8_t index) const {
        return m.fp.read_field({field, index}, 0, 16).bytes;
    }

    void write(std::uint8_t index, const Xmm& value) const {
        m.fp.write_field({field, index}, 0, value);
    }

    Xmm block(U address) const {
        const auto bytes = m.cpu.storage().read_bytes(address, 16);
        if (bytes.size() != 16)
            throw Reject("incomplete search operand");
        Xmm value{};
        std::copy(bytes.begin(), bytes.end(), value.begin());
        return value;
    }

    void load_block(std::uint8_t dst, R base, U offset) const {
        write(dst, block(m.reg(base) + offset));
    }

    void movd(std::uint8_t dst, R src) const {
        Xmm data{};
        const U value = m.reg(src);
        for (U i = 0; i < 4; ++i)
            data[i] = std::uint8_t(value >> (8 * i));
        write(dst, data);
    }

    void extract(R dst, std::uint8_t src) const {
        const auto data = m.fp.read_field({field, src}, 0, 4).bytes;
        U word = 0;
        for (U i = 0; i < 4; ++i)
            word |= U(data[i]) << (8 * i);
        m.set(dst, word);
    }

    void shuffle(std::uint8_t dst) const {
        auto data = read(dst);
        for (U i = 2; i < 8; ++i)
            data[i] = data[i % 2];
        write(dst, data);
    }

    void duplicate(std::uint8_t dst) const {
        auto data = read(dst);
        for (U i = 8; i < 16; ++i)
            data[i] = data[i - 8];
        write(dst, data);
    }

    void clear_xmm(std::uint8_t dst) const {
        write(dst, {});
    }

    void equal(std::uint8_t dst, std::uint8_t src) const {
        auto left = read(dst);
        const auto right = read(src);
        for (U i = 0; i < 16; ++i)
            left[i] = left[i] == right[i] ? 255 : 0;
        write(dst, left);
    }

    void equal_block(std::uint8_t dst, R base, U offset) const {
        const auto pointer = m.cpu.reg(base);
        auto left = read(dst);
        const auto right = block(pointer.read() + offset);
        for (U i = 0; i < 16; ++i)
            left[i] = left[i] == right[i] ? 255 : 0;
        write(dst, left);
    }

    void merge(std::uint8_t dst, std::uint8_t src) const {
        auto left = read(dst);
        const auto right = read(src);
        for (U i = 0; i < 16; ++i)
            left[i] |= right[i];
        write(dst, left);
    }

    void mask_bits(R dst, std::uint8_t src) const {
        const auto bytes = read(src);
        U bits = 0;
        for (U i = 0; i < 16; ++i)
            bits |= U(bytes[i] >> 7) << i;
        m.set(dst, bits);
    }

    // PCMPISTRI 40h selects the highest matching byte before the first
    // zero. The first operand has one nonzero byte followed by zeros.
    void test_match() const {
        const auto pointer = m.cpu.reg(di);
        const auto needle = read(0);
        const auto data = block(pointer.read() - 16);
        U index = 16, bits = sf;
        for (U i = 0; i < 16; ++i) {
            if (!data[i]) {
                bits |= zf;
                break;
            }
            if (data[i] == needle[0]) {
                index = i;
                bits |= cf;
                if (!i)
                    bits |= of;
            }
        }
        m.set(cx, index);
        m.flags.apply({all, bits, 0});
    }

    void match_address() const {
        const auto offset = m.cpu.reg(cx), end = m.cpu.reg(di);
        const U index = offset.read(), limit = end.read();
        m.set(cx, index + limit - 16);
    }
};
} // namespace

void NameEngine::find_byte_unit(const Call& call) const {
    const SearchOps s{*this};
    at(0x4200d080);
    compare(load(0x42523914), 1);
    at(0x4200d087);
    if (flags.read(cf) & cf)
        goto scalar;
    at(0x4200d089);
    set(ax, load(reg(sp) + 8, 1, true));
    at(0x4200d08e);
    copy(dx, ax);
    at(0x4200d090);
    s.shl(ax, 8);
    at(0x4200d093);
    s.bit_or(dx, ax);
    at(0x4200d095);
    s.movd(3, dx);
    at(0x4200d099);
    s.shuffle(3);
    at(0x4200d09e);
    s.duplicate(3);
    // Mask bytes before the requested pointer in the first aligned block.
    at(0x4200d0a1);
    set(dx, load(reg(sp) + 4, 4, true));
    at(0x4200d0a5);
    set(cx, 0xf);
    at(0x4200d0aa);
    set(ax, full);
    logical(full);
    at(0x4200d0ad);
    s.bit_and(cx, dx);
    at(0x4200d0af);
    s.shl_cl(ax);
    at(0x4200d0b1);
    s.combine(dx, cx, false);
vector_loop:
    at(0x4200d0b3);
    s.load_block(1, dx, 0);
    at(0x4200d0b7);
    s.clear_xmm(2);
    at(0x4200d0bb);
    s.equal(2, 1);
    at(0x4200d0bf);
    s.equal(1, 3);
    at(0x4200d0c3);
    s.merge(2, 1);
    at(0x4200d0c7);
    s.mask_bits(cx, 2);
    at(0x4200d0cb);
    s.bit_and(cx, ax);
    at(0x4200d0cd);
    if (!zero())
        goto first_candidate;
    at(0x4200d0cf);
    set(ax, full);
    logical(full);
    at(0x4200d0d2);
    add(dx, 0x10);
    at(0x4200d0d5);
    goto vector_loop;
first_candidate:
    // The first set bit can indicate a zero or a match. Recheck that byte.
    at(0x4200d0d7);
    s.scan(ax, cx, false);
    at(0x4200d0da);
    s.combine(ax, dx, true);
    at(0x4200d0dc);
    s.extract(dx, 3);
    at(0x4200d0e0);
    clear(cx);
    at(0x4200d0e2);
    s.compare_byte(dx, ax, false);
    at(0x4200d0e4);
    if (!zero())
        copy(ax, cx);
    at(0x4200d0e7);
    ret(call);
    return;
scalar:
    at(0x4200d0e8);
    clear(ax);
    at(0x4200d0ea);
    part(ax, load(reg(sp) + 8, 1, true), 8);
    at(0x4200d0ee);
    push(bx);
    at(0x4200d0ef);
    copy(bx, ax);
    at(0x4200d0f1);
    s.shl(ax, 8);
    at(0x4200d0f4);
    set(dx, load(reg(sp) + 8, 4, true));
    at(0x4200d0f8);
    logical(reg(dx) & 3);
    at(0x4200d0fe);
    if (zero())
        goto broadcast;
align_bytes:
    at(0x4200d100);
    part(cx, load(reg(dx), 1), 8);
    at(0x4200d102);
    add(dx, 1);
    at(0x4200d105);
    s.low_cmp(cx, bx);
    at(0x4200d107);
    if (zero())
        goto prefix_match;
    at(0x4200d109);
    logical(low(cx), 8);
    at(0x4200d10b);
    if (zero())
        goto missing;
    at(0x4200d10d);
    logical(reg(dx) & 3);
    at(0x4200d113);
    if (!zero())
        goto align_bytes;
broadcast:
    // Repeat the search byte across a word before the aligned loads.
    at(0x4200d115);
    s.bit_or(bx, ax);
    at(0x4200d117);
    push(di);
    at(0x4200d118);
    copy(ax, bx);
    at(0x4200d11a);
    s.shl(bx, 0x10);
    at(0x4200d11d);
    push(si);
    at(0x4200d11e);
    s.bit_or(bx, ax);
word_loop:
    // Probe both the word and its XOR with the repeated target. A high byte of
    // 0x80 can trigger a false positive, so retain the original follow-up tests.
    at(0x4200d120);
    set(cx, load(reg(dx)));
    at(0x4200d122);
    set(di, 0x7efefeff);
    at(0x4200d127);
    copy(ax, cx);
    at(0x4200d129);
    copy(si, di);
    at(0x4200d12b);
    s.bit_xor(cx, bx);
    at(0x4200d12d);
    s.combine(si, ax, true);
    at(0x4200d12f);
    s.combine(di, cx, true);
    at(0x4200d131);
    s.invert(cx);
    at(0x4200d134);
    s.invert(ax);
    at(0x4200d137);
    s.bit_xor(cx, di);
    at(0x4200d139);
    s.bit_xor(ax, si);
    at(0x4200d13b);
    add(dx, 4);
    at(0x4200d13e);
    s.mask(cx, 0x81010100u);
    at(0x4200d144);
    if (!zero())
        goto inspect_word;
    at(0x4200d146);
    s.mask(ax, 0x81010100u);
    at(0x4200d14b);
    if (zero())
        goto word_loop;
    at(0x4200d14d);
    s.mask(ax, 0x1010100u);
    at(0x4200d152);
    if (!zero())
        goto restore;
    at(0x4200d154);
    s.mask(si, 0x80000000u);
    at(0x4200d15a);
    if (!zero())
        goto word_loop;
restore:
    at(0x4200d15c);
    pop(si);
    at(0x4200d15d);
    pop(di);
missing:
    at(0x4200d15e);
    pop(bx);
    at(0x4200d15f);
    clear(ax);
    at(0x4200d161);
    ret(call);
    return;
prefix_match:
    at(0x4200d162);
    set(ax, reg(dx) - 1);
    at(0x4200d165);
    pop(bx);
    at(0x4200d166);
    ret(call);
    return;
inspect_word:
    // Re-read the candidate word, checking each target before its zero test.
    at(0x4200d167);
    set(ax, load(reg(dx) - 4));
    at(0x4200d16a);
    s.low_cmp(ax, bx);
    at(0x4200d16c);
    if (zero())
        goto first;
    at(0x4200d16e);
    logical(low(ax), 8);
    at(0x4200d170);
    if (zero())
        goto restore;
    at(0x4200d172);
    s.high_cmp(ax, bx);
    at(0x4200d174);
    if (zero())
        goto second;
    at(0x4200d176);
    s.high_test(ax);
    at(0x4200d178);
    if (zero())
        goto restore;
    at(0x4200d17a);
    s.shift(ax, 0x10);
    at(0x4200d17d);
    s.low_cmp(ax, bx);
    at(0x4200d17f);
    if (zero())
        goto third;
    at(0x4200d181);
    logical(low(ax), 8);
    at(0x4200d183);
    if (zero())
        goto restore;
    at(0x4200d185);
    s.high_cmp(ax, bx);
    at(0x4200d187);
    if (zero())
        goto fourth;
    at(0x4200d189);
    s.high_test(ax);
    at(0x4200d18b);
    if (zero())
        goto restore;
    at(0x4200d18d);
    goto word_loop;
fourth:
    at(0x4200d18f);
    pop(si);
    at(0x4200d190);
    pop(di);
    at(0x4200d191);
    set(ax, reg(dx) - 1);
    at(0x4200d194);
    pop(bx);
    at(0x4200d195);
    ret(call);
    return;
third:
    at(0x4200d196);
    set(ax, reg(dx) - 2);
    at(0x4200d199);
    pop(si);
    at(0x4200d19a);
    pop(di);
    at(0x4200d19b);
    pop(bx);
    at(0x4200d19c);
    ret(call);
    return;
second:
    at(0x4200d19d);
    set(ax, reg(dx) - 3);
    at(0x4200d1a0);
    pop(si);
    at(0x4200d1a1);
    pop(di);
    at(0x4200d1a2);
    pop(bx);
    at(0x4200d1a3);
    ret(call);
    return;
first:
    at(0x4200d1a4);
    set(ax, reg(dx) - 4);
    at(0x4200d1a7);
    pop(si);
    at(0x4200d1a8);
    pop(di);
    at(0x4200d1a9);
    pop(bx);
    at(0x4200d1aa);
    ret(call);
}

void NameEngine::find_last_byte_unit(const Call& call) const {
    const SearchOps s{*this};
    at(0x4200d1b0);
    push(bp);
    at(0x4200d1b1);
    copy(bp, sp);
    at(0x4200d1b3);
    push(di);
    at(0x4200d1b4);
    compare(load(0x42523914), 1);
    at(0x4200d1bb);
    if (flags.read(cf) & cf)
        goto scalar;
    at(0x4200d1c1);
    set(di, slot(8));
    at(0x4200d1c4);
    if (above())
        goto strings;
    // The SSE2 loop carries the previous match in EDX until the block with a zero.
    at(0x4200d1c6);
    set(dx, slot(0xc, 1));
    at(0x4200d1ca);
    copy(ax, dx);
    at(0x4200d1cc);
    s.shl(dx, 8);
    at(0x4200d1cf);
    s.bit_or(dx, ax);
    at(0x4200d1d1);
    s.movd(3, dx);
    at(0x4200d1d5);
    s.shuffle(3);
    at(0x4200d1da);
    s.duplicate(3);
    at(0x4200d1dd);
    set(cx, 0xf);
    at(0x4200d1e2);
    s.bit_and(cx, di);
    at(0x4200d1e4);
    set(ax, full);
    logical(full);
    at(0x4200d1e7);
    s.shl_cl(ax);
    at(0x4200d1e9);
    s.combine(di, cx, false);
    at(0x4200d1eb);
    clear(dx);
vector_loop:
    at(0x4200d1ed);
    s.load_block(1, di, 0);
    at(0x4200d1f1);
    s.clear_xmm(2);
    at(0x4200d1f5);
    s.equal(2, 1);
    at(0x4200d1f9);
    s.equal(1, 3);
    at(0x4200d1fd);
    s.mask_bits(cx, 2);
    at(0x4200d201);
    s.bit_and(cx, ax);
    at(0x4200d203);
    if (!zero())
        goto last_block;
    at(0x4200d205);
    s.mask_bits(cx, 1);
    at(0x4200d209);
    s.bit_and(cx, ax);
    at(0x4200d20b);
    s.scan(ax, cx, true);
    at(0x4200d20e);
    s.combine(ax, di, true);
    at(0x4200d210);
    test(cx);
    at(0x4200d212);
    if (!zero())
        copy(dx, ax);
    at(0x4200d215);
    set(ax, full);
    logical(full);
    at(0x4200d218);
    add(di, 0x10);
    at(0x4200d21b);
    goto vector_loop;
last_block:
    // Build an inclusive mask through the first terminator. This also handles
    // a request for the final zero itself.
    at(0x4200d21d);
    push(bx);
    at(0x4200d21e);
    s.mask_bits(bx, 1);
    at(0x4200d222);
    s.bit_and(bx, ax);
    at(0x4200d224);
    s.shl(cx, 1);
    at(0x4200d226);
    clear(ax);
    at(0x4200d228);
    s.combine(ax, cx, false);
    at(0x4200d22a);
    s.bit_and(cx, ax);
    at(0x4200d22c);
    sub(cx, 1, true);
    at(0x4200d22d);
    s.bit_and(cx, bx);
    at(0x4200d22f);
    pop(bx);
    at(0x4200d230);
    s.scan(ax, cx, true);
    at(0x4200d233);
    s.combine(ax, di, true);
    at(0x4200d235);
    test(cx);
    at(0x4200d237);
    if (zero())
        copy(ax, dx);
    at(0x4200d23a);
    pop(di);
    at(0x4200d23b);
    leave();
    at(0x4200d23c);
    ret(call);
    return;
strings:
    at(0x4200d23d);
    set(dx, slot(0xc, 1));
    at(0x4200d241);
    test(dx);
    at(0x4200d243);
    if (zero())
        goto find_zero;
    at(0x4200d245);
    clear(ax);
    at(0x4200d247);
    logical(reg(di) & 0xf);
    at(0x4200d24d);
    if (zero())
        goto packed;
prefix:
    at(0x4200d24f);
    set(cx, load(reg(di), 1));
    at(0x4200d252);
    s.compare(cx, dx);
    at(0x4200d254);
    if (zero())
        copy(ax, di);
    at(0x4200d257);
    test(cx);
    at(0x4200d259);
    if (zero())
        goto return_result;
    at(0x4200d25b);
    add(di, 1, true);
    at(0x4200d25c);
    logical(reg(di) & 0xf);
    at(0x4200d262);
    if (!zero())
        goto prefix;
packed:
    // After the scalar prefix, each PCMPISTRI sees one complete aligned block.
    at(0x4200d264);
    s.movd(0, dx);
scan_block:
    at(0x4200d268);
    add(di, 0x10);
    at(0x4200d26b);
    s.test_match();
    at(0x4200d272);
    s.match_address();
    at(0x4200d276);
    if (flags.read(cf) & cf)
        copy(ax, cx);
    at(0x4200d279);
    if (!zero())
        goto scan_block;
return_result:
    at(0x4200d27b);
    pop(di);
    at(0x4200d27c);
    leave();
    at(0x4200d27d);
    ret(call);
    return;
find_zero:
    // A zero needle takes a separate path because PCMPISTRI uses implicit lengths.
    at(0x4200d27e);
    set(ax, 0xfffffff0u);
    at(0x4200d283);
    s.bit_and(ax, di);
    at(0x4200d285);
    s.clear_xmm(0);
    at(0x4200d289);
    s.equal_block(0, ax, 0);
    at(0x4200d28d);
    set(cx, 0xf);
    at(0x4200d292);
    s.bit_and(cx, di);
    at(0x4200d294);
    set(dx, full);
    at(0x4200d299);
    s.shl_cl(dx);
    at(0x4200d29b);
    s.mask_bits(di, 0);
    at(0x4200d29f);
    s.bit_and(di, dx);
    at(0x4200d2a1);
    if (!zero())
        goto found_zero;
next_block:
    at(0x4200d2a3);
    s.clear_xmm(0);
    at(0x4200d2a7);
    s.equal_block(0, ax, 0x10);
    at(0x4200d2ac);
    add(ax, 0x10);
    at(0x4200d2af);
    s.mask_bits(di, 0);
    at(0x4200d2b3);
    test(di);
    at(0x4200d2b5);
    if (zero())
        goto next_block;
found_zero:
    at(0x4200d2b7);
    s.scan(dx, di, false);
    at(0x4200d2ba);
    s.combine(ax, dx, true);
    at(0x4200d2bc);
    goto return_result;
scalar:
    // Scan through the terminator, then search backward including that final byte.
    at(0x4200d2be);
    set(di, slot(8));
    at(0x4200d2c1);
    clear(ax);
    at(0x4200d2c3);
    set(cx, full);
    logical(full);
    at(0x4200d2c6);
    s.scan_bytes();
    at(0x4200d2c8);
    add(cx, 1);
    at(0x4200d2cb);
    negate(cx);
    at(0x4200d2cd);
    sub(di, 1);
    at(0x4200d2d0);
    part(ax, slot(0xc, 1), 8);
    at(0x4200d2d3);
    upper_writes.backward = true;
    at(0x4200d2d4);
    s.scan_bytes();
    at(0x4200d2d6);
    add(di, 1);
    at(0x4200d2d9);
    s.compare_byte(ax, di, true);
    at(0x4200d2db);
    if (zero())
        goto scalar_match;
    at(0x4200d2dd);
    clear(ax);
    at(0x4200d2df);
    goto restore_direction;
scalar_match:
    at(0x4200d2e1);
    copy(ax, di);
restore_direction:
    at(0x4200d2e3);
    upper_writes.backward = false;
    at(0x4200d2e4);
    pop(di);
    at(0x4200d2e5);
    leave();
    at(0x4200d2e6);
    ret(call);
}
} // namespace fc::text_detail
