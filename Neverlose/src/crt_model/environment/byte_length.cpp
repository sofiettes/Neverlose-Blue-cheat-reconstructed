#include "names.hpp"

namespace fc::text_detail {
namespace {
using Xmm = CandidateNativeXmmBits;
using Field = CandidateNativeFpField;

struct ByteScan {
    const NameEngine& m;

    Xmm read(std::uint8_t index) const {
        return m.fp.read_field({Field::XmmRegister, index}, 0, 16).bytes;
    }

    void write(std::uint8_t index, const Xmm& data) const {
        m.fp.write_field({Field::XmmRegister, index}, 0, data);
    }

    void high(U index, const Xmm& value) const {
        m.upper_writes.high[index] = value;
        m.upper_writes.written |= 1u << index;
    }

    void compare_block(bool avx) const {
        const auto address = m.cpu.reg(cx);
        Xmm lo = read(avx ? 1 : 0), hi{};
        if (avx)
            hi = m.upper_writes.high[1];
        const U width = avx ? 32u : 16u;
        const auto bytes = m.cpu.storage().read_bytes(address.read(), width);
        if (bytes.size() != width)
            throw Reject("incomplete packed byte length operand");
        for (U i = 0; i < width; ++i) {
            auto& byte = i < 16 ? lo[i] : hi[i - 16];
            byte = static_cast<std::uint8_t>(byte == bytes[i] ? 255 : 0);
        }
        write(0, lo);
        if (avx)
            high(0, hi);
    }

    U byte_mask(bool avx) const {
        const auto lo = read(0);
        U bits = 0;
        for (U i = 0; i < 16; ++i) {
            bits |= U(lo[i] >> 7) << i;
            if (avx)
                bits |= U(m.upper_writes.high[0][i] >> 7) << (16 + i);
        }
        return bits;
    }

    void combine(R destination, R source, bool plus = false) const {
        const auto left = m.cpu.reg(destination), right = m.cpu.reg(source);
        const U a = left.read(), b = right.read(), value = plus ? a + b : a - b;
        m.set(destination, value);
        m.arithmetic(a, b, value, plus);
    }

    void compare_registers(R left, R right) const {
        const auto a = m.cpu.reg(left), b = m.cpu.reg(right);
        const U x = a.read(), y = b.read();
        m.compare(x, y);
    }

    void mask(R dest, U bits) const {
        const U next = m.reg(dest) & bits;
        m.set(dest, next);
        m.logical(next);
    }

    void prefix_end() const {
        const auto count = m.cpu.reg(dx), base = m.cpu.reg(si);
        m.set(cx, count.read() + base.read());
    }

    bool less() const {
        const U f = m.flags.read(sf | of);
        return bool(f & sf) != bool(f & of);
    }
};
} // namespace

void NameEngine::bounded_byte_length(const Call& call) const {
    const ByteScan s{*this};
    prologue(0x42035162);
    at(0x42035167);
    set(ax, load(0x42523914));
    at(0x4203516c);
    push(si);
    at(0x4203516d);
    push(di);
    at(0x4203516e);
    compare(reg(ax), 5);
    at(0x42035171);
    if (s.less())
        goto check16;

    // The scalar prefix covers at most the bytes before the next
    // alignment boundary. A zero there bypasses all vector writes.
    at(0x42035173);
    set(si, slot(8));
    at(0x42035176);
    copy(dx, si);
    at(0x42035178);
    set(di, slot(0xc));
    at(0x4203517b);
    s.mask(dx, 0x1f);
    at(0x4203517e);
    immediate(0x20);
    at(0x42035180);
    pop(ax);
    at(0x42035181);
    s.combine(ax, dx);
    at(0x42035183);
    negate(dx);
    at(0x42035185);
    borrow_mask(dx);
    at(0x42035187);
    s.mask(dx, reg(ax));
    at(0x42035189);
    s.compare_registers(di, dx);
    at(0x4203518b);
    if (!(flags.read(cf) & cf))
        goto prefix32;
    at(0x4203518d);
    copy(dx, di);
prefix32:
    at(0x4203518f);
    s.prefix_end();
    at(0x42035192);
    copy(ax, si);
    at(0x42035194);
    s.compare_registers(si, cx);
    at(0x42035196);
    if (zero())
        goto aligned32;
    do {
        at(0x42035198);
        cmp_byte(load(reg(ax), 1));
        at(0x4203519b);
        if (zero())
            break;
        at(0x4203519d);
        add(ax, 1, true);
        at(0x4203519e);
        s.compare_registers(ax, cx);
        at(0x420351a0);
    } while (!zero());
aligned32:
    at(0x420351a2);
    copy(cx, ax);
    at(0x420351a4);
    s.combine(cx, si);
    at(0x420351a6);
    s.compare_registers(cx, dx);
    at(0x420351a8);
    if (!zero())
        goto finish;
    at(0x420351ae);
    s.combine(di, dx);
    at(0x420351b0);
    copy(cx, ax);
    at(0x420351b2);
    s.mask(di, 0xffffffe0u);
    at(0x420351b5);
    s.combine(di, ax, true);
    at(0x420351b7);
    s.write(1, {});
    s.high(1, {});
    at(0x420351bb);
    s.compare_registers(ax, di);
    at(0x420351bd);
    if (zero())
        goto tail32;
    do {
        at(0x420351bf);
        s.compare_block(true);
        at(0x420351c3);
        set(ax, s.byte_mask(true));
        at(0x420351c7);
        test(ax);
        at(0x420351c9);
        if (!zero())
            break;
        at(0x420351cb);
        add(cx, 0x20);
        at(0x420351ce);
        s.compare_registers(cx, di);
        at(0x420351d0);
    } while (!zero());
tail32:
    // Re-read from the beginning of a matching block or the first
    // leftover byte. The mask only decides whether the vector loop stops.
    at(0x420351d2);
    set(ax, slot(0xc));
    at(0x420351d5);
    s.combine(ax, si, true);
    at(0x420351d7);
    goto check_tail32;
next32:
    at(0x420351d9);
    cmp_byte(load(reg(cx), 1));
    at(0x420351dc);
    if (zero())
        goto found32;
    at(0x420351de);
    add(cx, 1, true);
check_tail32:
    at(0x420351df);
    s.compare_registers(cx, ax);
    at(0x420351e1);
    if (!zero())
        goto next32;
found32:
    at(0x420351e3);
    s.combine(cx, si);
    at(0x420351e5);
    for (U i = 0; i < 8; ++i)
        s.high(i, {});
    at(0x420351e8);
    goto finish;

check16:
    at(0x420351ed);
    compare(reg(ax), 1);
    at(0x420351f0);
    if (s.less())
        goto scalar;
    at(0x420351f2);
    set(si, slot(8));
    at(0x420351f5);
    copy(dx, si);
    at(0x420351f7);
    set(di, slot(0xc));
    at(0x420351fa);
    s.mask(dx, 0xf);
    at(0x420351fd);
    immediate(0x10);
    at(0x420351ff);
    pop(ax);
    at(0x42035200);
    s.combine(ax, dx);
    at(0x42035202);
    negate(dx);
    at(0x42035204);
    borrow_mask(dx);
    at(0x42035206);
    s.mask(dx, reg(ax));
    at(0x42035208);
    s.compare_registers(di, dx);
    at(0x4203520a);
    if (!(flags.read(cf) & cf))
        goto prefix16;
    at(0x4203520c);
    copy(dx, di);
prefix16:
    at(0x4203520e);
    s.prefix_end();
    at(0x42035211);
    copy(ax, si);
    at(0x42035213);
    s.compare_registers(si, cx);
    at(0x42035215);
    if (zero())
        goto aligned16;
    do {
        at(0x42035217);
        cmp_byte(load(reg(ax), 1));
        at(0x4203521a);
        if (zero())
            break;
        at(0x4203521c);
        add(ax, 1, true);
        at(0x4203521d);
        s.compare_registers(ax, cx);
        at(0x4203521f);
    } while (!zero());
aligned16:
    at(0x42035221);
    copy(cx, ax);
    at(0x42035223);
    s.combine(cx, si);
    at(0x42035225);
    s.compare_registers(cx, dx);
    at(0x42035227);
    if (!zero())
        goto finish;
    at(0x42035229);
    s.combine(di, dx);
    at(0x4203522b);
    copy(cx, ax);
    at(0x4203522d);
    s.mask(di, 0xfffffff0u);
    at(0x42035230);
    s.write(1, {});
    at(0x42035233);
    s.combine(di, ax, true);
    at(0x42035235);
    s.compare_registers(ax, di);
    at(0x42035237);
    if (zero())
        goto tail16;
    do {
        at(0x42035239);
        s.write(0, s.read(1));
        at(0x4203523c);
        s.compare_block(false);
        at(0x42035240);
        set(ax, s.byte_mask(false));
        at(0x42035244);
        test(ax);
        at(0x42035246);
        if (!zero())
            break;
        at(0x42035248);
        add(cx, 0x10);
        at(0x4203524b);
        s.compare_registers(cx, di);
        at(0x4203524d);
    } while (!zero());
tail16:
    at(0x4203524f);
    set(ax, slot(0xc));
    at(0x42035252);
    s.combine(ax, si, true);
    at(0x42035254);
    goto check_tail16;
next16:
    at(0x42035256);
    cmp_byte(load(reg(cx), 1));
    at(0x42035259);
    if (zero())
        goto found16;
    at(0x4203525b);
    add(cx, 1, true);
check_tail16:
    at(0x4203525c);
    s.compare_registers(cx, ax);
    at(0x4203525e);
    if (!zero())
        goto next16;
found16:
    at(0x42035260);
    s.combine(cx, si);
    at(0x42035262);
    goto finish;
scalar:
    at(0x42035264);
    set(dx, slot(8));
    at(0x42035267);
    copy(cx, dx);
    at(0x42035269);
    set(ax, slot(0xc));
    at(0x4203526c);
    s.combine(ax, dx, true);
    at(0x4203526e);
    s.compare_registers(dx, ax);
    at(0x42035270);
    if (zero())
        goto found_scalar;
    do {
        at(0x42035272);
        cmp_byte(load(reg(cx), 1));
        at(0x42035275);
        if (zero())
            break;
        at(0x42035277);
        add(cx, 1, true);
        at(0x42035278);
        s.compare_registers(cx, ax);
        at(0x4203527a);
    } while (!zero());
found_scalar:
    at(0x4203527c);
    s.combine(cx, dx);
finish:
    at(0x4203527e);
    pop(di);
    at(0x4203527f);
    copy(ax, cx);
    at(0x42035281);
    pop(si);
    at(0x42035282);
    pop(bp);
    at(0x42035283);
    ret(call);
}
} // namespace fc::text_detail
