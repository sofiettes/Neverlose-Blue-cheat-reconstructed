#include "names.hpp"

namespace fc::text_detail {
namespace {
using Xmm = CandidateNativeXmmBits;
using Field = CandidateNativeFpField;

struct Fill {
    const NameEngine& m;

    void pattern() const {
        const auto product = std::int64_t(std::bit_cast<std::int32_t>(m.reg(ax))) * 0x01010101;
        const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
        m.set(ax, U(product));
        m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | zf | sf});
    }

    void feature(U address) const {
        const U bit = (m.load(address) >> 1) & 1;
        m.flags.apply({cf, bit, of | sf | af | pf});
    }

    void repeat() const {
        // DF is clear under the CRT calling convention. Commit the cursor
        // and count only after the current byte has been stored.
        for (;;) {
            const auto count = m.cpu.reg(cx), cursor = m.cpu.reg(di), source = m.cpu.reg(ax);
            const U remaining = count.read();
            if (!remaining)
                return;
            const U address = cursor.read(), value = source.read_masked(255);
            m.store(address, value, 1);
            m.set(di, address + 1);
            m.set(cx, remaining - 1);
        }
    }

    void movd() const {
        const U value = m.reg(ax);
        Xmm bytes{};
        for (U i = 0; i < 4; ++i)
            bytes[i] = static_cast<std::uint8_t>(value >> (8 * i));
        m.fp.write_field({Field::XmmRegister, 0}, 0, bytes);
    }

    void broadcast() const {
        const auto low = m.fp.read_field({Field::XmmRegister, 0}, 0, 4);
        Xmm bytes{};
        for (U i = 0; i < 16; ++i)
            bytes[i] = low.bytes[i & 3];
        m.fp.write_field({Field::XmmRegister, 0}, 0, bytes);
    }

    void block(U displacement, bool aligned = false) const {
        const U address = m.reg(di) + displacement;
        if (aligned && (address & 15))
            throw Reject("misaligned MOVDQA fill operand");
        const auto source = m.fp.read_field({Field::XmmRegister, 0}, 0, 16);
        m.cpu.storage().write_bytes(address, source.bytes);
    }

    void combine(bool plus) const {
        const auto length = m.cpu.reg(cx), cursor = m.cpu.reg(di);
        const U a = length.read(), b = cursor.read(), result = plus ? a + b : a - b;
        m.set(cx, result);
        m.arithmetic(a, b, result, plus);
    }

    void align() const {
        const U result = m.reg(di) & 0xfffffff0u;
        m.set(di, result);
        m.logical(result);
    }

    void tail() const {
        const auto cursor = m.cpu.reg(di), length = m.cpu.reg(cx);
        const U address = cursor.read(), remaining = length.read();
        m.set(di, address + remaining - 32);
    }
};
} // namespace

void NameEngine::fill_bytes(const Call& call) const {
    const Fill f{*this};
    at(0x4200cf20);
    set(cx, load(reg(sp) + 12, 4, true));
    at(0x4200cf24);
    set(ax, load(reg(sp) + 8, 1, true));
    at(0x4200cf29);
    copy(dx, di);
    at(0x4200cf2b);
    set(di, load(reg(sp) + 4, 4, true));
    at(0x4200cf2f);
    test(cx);
    at(0x4200cf31);
    if (zero())
        goto done;
    at(0x4200cf37);
    f.pattern();
    at(0x4200cf3d);
    compare(reg(cx), 32);
    at(0x4200cf40);
    if (!above())
        goto scalar;
    at(0x4200cf46);
    compare(reg(cx), 128);
    at(0x4200cf4c);
    if (flags.read(cf) & cf)
        goto check_vector;
    at(0x4200cf52);
    f.feature(0x42523918);
    at(0x4200cf5a);
    if (!(flags.read(cf) & cf))
        goto large;
    at(0x4200cf5c);
    f.repeat();
    at(0x4200cf5e);
    set(ax, load(reg(sp) + 4, 4, true));
    at(0x4200cf62);
    copy(di, dx);
    at(0x4200cf64);
    ret(call);
    return;

large:
    at(0x4200cf65);
    f.feature(0x424aa08c);
    at(0x4200cf6d);
    if (!(flags.read(cf) & cf))
        goto scalar;
    at(0x4200cf73);
    f.movd();
    at(0x4200cf77);
    f.broadcast();
    // ECX holds the end address during the first unaligned store. The
    // aligned body can overlap that store when the start is unaligned.
    at(0x4200cf7c);
    f.combine(true);
    at(0x4200cf7e);
    f.block(0);
    at(0x4200cf81);
    add(di, 16);
    at(0x4200cf84);
    f.align();
    at(0x4200cf87);
    f.combine(false);
    at(0x4200cf89);
    compare(reg(cx), 128);
    at(0x4200cf8f);
    if (!above())
        goto check_vector;
    at(0x4200cf91);
    copy(sp, sp);
    at(0x4200cf98);
    copy(sp, sp);
    at(0x4200cf9f);
    do {
        at(0x4200cfa0);
        f.block(0, true);
        at(0x4200cfa4);
        f.block(16, true);
        at(0x4200cfa9);
        f.block(32, true);
        at(0x4200cfae);
        f.block(48, true);
        at(0x4200cfb3);
        f.block(64, true);
        at(0x4200cfb8);
        f.block(80, true);
        at(0x4200cfbd);
        f.block(96, true);
        at(0x4200cfc2);
        f.block(112, true);
        at(0x4200cfc7);
        set(di, reg(di) + 128);
        at(0x4200cfcd);
        sub(cx, 128);
        at(0x4200cfd3);
        logical(reg(cx) & 0xffffff00u);
        at(0x4200cfd9);
    } while (!zero());
    at(0x4200cfdb);
    goto pairs;

check_vector:
    at(0x4200cfdd);
    f.feature(0x424aa08c);
    at(0x4200cfe5);
    if (!(flags.read(cf) & cf))
        goto scalar;
    at(0x4200cfe7);
    f.movd();
    at(0x4200cfeb);
    f.broadcast();
pairs:
    at(0x4200cff0);
    compare(reg(cx), 32);
    at(0x4200cff3);
    if (flags.read(cf) & cf)
        goto tail;
    do {
        at(0x4200cff5);
        f.block(0);
        at(0x4200cff9);
        f.block(16);
        at(0x4200cffe);
        add(di, 32);
        at(0x4200d001);
        sub(cx, 32);
        at(0x4200d004);
        compare(reg(cx), 32);
        at(0x4200d007);
    } while (!(flags.read(cf) & cf));
    at(0x4200d009);
    logical(reg(cx) & 31);
    at(0x4200d00f);
    if (zero())
        goto done;
tail:
    // Cover the last 32 bytes even when only one byte remains.
    at(0x4200d011);
    f.tail();
    at(0x4200d015);
    f.block(0);
    at(0x4200d019);
    f.block(16);
    at(0x4200d01e);
    set(ax, load(reg(sp) + 4, 4, true));
    at(0x4200d022);
    copy(di, dx);
    at(0x4200d024);
    ret(call);
    return;

scalar:
    at(0x4200d025);
    logical(reg(cx) & 3);
    at(0x4200d02b);
    if (zero())
        goto dword;
    do {
        at(0x4200d02d);
        write_from(di, 0, ax, 1);
        at(0x4200d02f);
        add(di, 1, true);
        at(0x4200d030);
        sub(cx, 1);
        at(0x4200d033);
        logical(reg(cx) & 3);
        at(0x4200d039);
    } while (!zero());
dword:
    at(0x4200d03b);
    logical(reg(cx) & 4);
    at(0x4200d041);
    if (zero())
        goto dword_pairs;
    at(0x4200d043);
    write_from(di, 0, ax);
    at(0x4200d045);
    add(di, 4);
    at(0x4200d048);
    sub(cx, 4);
dword_pairs:
    at(0x4200d04b);
    logical(reg(cx) & 0xfffffff8u);
    at(0x4200d051);
    if (zero())
        goto done;
    at(0x4200d053);
    copy(sp, sp);
    at(0x4200d05a);
    copy(bx, bx);
    do {
        at(0x4200d060);
        write_from(di, 0, ax);
        at(0x4200d062);
        write_from(di, 4, ax);
        at(0x4200d065);
        add(di, 8);
        at(0x4200d068);
        sub(cx, 8);
        at(0x4200d06b);
        logical(reg(cx) & 0xfffffff8u);
        at(0x4200d071);
    } while (!zero());
done:
    at(0x4200d073);
    set(ax, load(reg(sp) + 4, 4, true));
    at(0x4200d077);
    copy(di, dx);
    at(0x4200d079);
    ret(call);
}
} // namespace fc::text_detail
