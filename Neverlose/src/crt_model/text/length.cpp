#include "names.hpp"

namespace fc::text_detail {
namespace {
using Xmm = CandidateNativeXmmBits;
using Field = CandidateNativeFpField;

struct Scan {
    const NameEngine& m;

    Xmm read(std::uint8_t i) const {
        return m.fp.read_field({Field::XmmRegister, i}, 0, 16).bytes;
    }

    void write(std::uint8_t i, const Xmm& data) const {
        m.fp.write_field({Field::XmmRegister, i}, 0, data);
    }

    void high(U index, const Xmm& value) const {
        m.upper_writes.high[index] = value;
        m.upper_writes.written |= 1u << index;
    }

    void compare_block(bool wide) const {
        // One checked memory operand per packed comparison. The SSE path
        // has already copied XMM1 to XMM0 before the potentially short read.
        const auto address = m.cpu.reg(di);
        Xmm lo = read(wide ? 1 : 0), hi{};
        if (wide)
            hi = m.upper_writes.high[1];
        const U width = wide ? 32u : 16u;
        const auto bytes = m.cpu.storage().read_bytes(address.read(), width);
        if (bytes.size() != width)
            throw Reject("incomplete packed length operand");
        for (U i = 0; i < width; i += 2) {
            Xmm& half = i < 16 ? lo : hi;
            const U j = i & 15;
            const bool match = half[j] == bytes[i] && half[j + 1] == bytes[i + 1];
            half[j] = half[j + 1] = static_cast<std::uint8_t>(match ? 255 : 0);
        }
        write(0, lo);
        if (wide)
            high(0, hi);
    }

    U byte_mask(bool wide) const {
        const auto lo = read(0);
        U bits = 0;
        for (U i = 0; i < 16; ++i) {
            bits |= U(lo[i] >> 7) << i;
            if (wide)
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

    void scaled(R dest, R base, R index) const {
        const auto p = m.cpu.reg(base), n = m.cpu.reg(index);
        m.set(dest, p.read() + n.read() * 2);
    }

    void compare_registers(R left, R right) const {
        const auto a = m.cpu.reg(left), b = m.cpu.reg(right);
        const U x = a.read(), y = b.read();
        m.compare(x, y);
    }

    void compare_unit(R cursor) const {
        const auto p = m.cpu.reg(cursor), v = m.cpu.reg(ax);
        const U address = p.read(), word = v.read_masked(0xffff);
        m.cmp16(m.load(address, 2), word);
    }

    void mask(R dest, U bits) const {
        const U next = m.reg(dest) & bits;
        m.set(dest, next);
        m.logical(next);
    }

    void shift_one() const {
        const U old = m.reg(dx), next = old >> 1;
        m.set(dx, next);
        m.flags.apply(
            {all & ~af, Integer::value_flags(next, 0x80000000u) | (old & 1) | ((old >> 31) * of), af});
    }

    bool less() const {
        const U f = m.flags.read(sf | of);
        return bool(f & sf) != bool(f & of);
    }

    // Shared scalar prefix of the two aligned loops. Instruction offsets
    // are identical through the short-prefix comparison at start+57.
    bool prefix(U start, U width) const {
        m.at(start);
        m.copy(dx, cx);
        m.at(start + 2);
        mask(dx, width - 1);
        m.at(start + 5);
        m.immediate(width);
        m.at(start + 7);
        m.pop(ax);
        m.at(start + 8);
        combine(ax, dx);
        m.at(start + 10);
        m.negate(dx);
        m.at(start + 12);
        m.borrow_mask(dx);
        m.at(start + 14);
        mask(dx, m.reg(ax));
        m.at(start + 16);
        m.set(ax, m.slot(12));
        m.at(start + 19);
        shift_one();
        m.at(start + 21);
        compare_registers(ax, dx);
        m.at(start + 23);
        if (m.flags.read(cf) & cf) {
            m.at(start + 25);
            m.copy(dx, ax);
        }
        m.at(start + 27);
        m.set(si, m.slot(8));
        m.at(start + 30);
        scaled(di, cx, dx);
        m.at(start + 33);
        m.clear(ax);
        m.at(start + 35);
        compare_registers(si, di);
        m.at(start + 37);
        if (!m.zero()) {
            do {
                m.at(start + 39);
                compare_unit(cx);
                m.at(start + 42);
                if (m.zero())
                    break;
                m.at(start + 44);
                m.add(cx, 2);
                m.at(start + 47);
                compare_registers(cx, di);
                m.at(start + 49);
            } while (!m.zero());
        }
        m.at(start + 51);
        combine(cx, si);
        m.at(start + 53);
        m.sar1(cx);
        m.at(start + 55);
        compare_registers(cx, dx);
        m.at(start + 57);
        return m.zero();
    }

    // The scan stops on a nonzero byte mask. A scalar pass then locates
    // the first zero unit, starting at that same block.
    void suffix(U start) const {
        m.at(start);
        m.set(ax, m.slot(12));
        m.at(start + 3);
        scaled(cx, si, ax);
        m.at(start + 6);
        compare_registers(di, cx);
        m.at(start + 8);
        if (!m.zero()) {
            m.at(start + 10);
            m.clear(ax);
            do {
                m.at(start + 12);
                compare_unit(di);
                m.at(start + 15);
                if (m.zero())
                    break;
                m.at(start + 17);
                m.add(di, 2);
                m.at(start + 20);
                compare_registers(di, cx);
                m.at(start + 22);
            } while (!m.zero());
        }
        m.at(start + 24);
        m.copy(cx, di);
    }

    void packed32() const {
        m.at(0x4203502f);
        m.set(ax, m.slot(12));
        m.at(0x42035032);
        scaled(di, si, cx);
        m.at(0x42035035);
        combine(ax, dx);
        m.at(0x42035037);
        mask(ax, 0xffffffe0);
        m.at(0x4203503a);
        combine(ax, cx, true);
        m.at(0x4203503c);
        write(1, {});
        high(1, {});
        m.at(0x42035040);
        scaled(cx, si, ax);
        m.at(0x42035043);
        for (;;) {
            m.at(0x42035054);
            compare_registers(di, cx);
            m.at(0x42035056);
            if (m.zero())
                break;
            m.at(0x42035045);
            compare_block(true);
            m.at(0x42035049);
            m.set(ax, byte_mask(true));
            m.at(0x4203504d);
            m.test(ax);
            m.at(0x4203504f);
            if (!m.zero())
                break;
            m.at(0x42035051);
            m.add(di, 32);
        }
        suffix(0x42035058);
        m.at(0x42035072);
        combine(cx, si);
        m.at(0x42035074);
        m.sar1(cx);
        m.at(0x42035076);
        for (U i = 0; i < 8; ++i)
            high(i, {});
        m.at(0x42035079);
    }

    void packed16() const {
        m.at(0x420350f1);
        m.set(ax, m.slot(12));
        m.at(0x420350f4);
        scaled(di, si, cx);
        m.at(0x420350f7);
        combine(ax, dx);
        m.at(0x420350f9);
        write(1, {});
        m.at(0x420350fc);
        mask(ax, 0xfffffff0);
        m.at(0x420350ff);
        combine(ax, cx, true);
        m.at(0x42035101);
        scaled(cx, si, ax);
        m.at(0x42035104);
        for (;;) {
            m.at(0x42035118);
            compare_registers(di, cx);
            m.at(0x4203511a);
            if (m.zero())
                break;
            m.at(0x42035106);
            write(0, read(1));
            m.at(0x42035109);
            compare_block(false);
            m.at(0x4203510d);
            m.set(ax, byte_mask(false));
            m.at(0x42035111);
            m.test(ax);
            m.at(0x42035113);
            if (!m.zero())
                break;
            m.at(0x42035115);
            m.add(di, 16);
        }
        suffix(0x4203511c);
        m.at(0x42035136);
    }
};
} // namespace

void NameEngine::bounded_length(const Call& call) const {
    const Scan s{*this};
    prologue(0x42034fb2);
    at(0x42034fb7);
    set(ax, load(0x42523914));
    at(0x42034fbc);
    push(si);
    at(0x42034fbd);
    push(di);
    at(0x42034fbe);
    compare(reg(ax), 5);
    at(0x42034fc1);
    if (s.less())
        goto check16;
    at(0x42034fc7);
    set(cx, slot(8));
    at(0x42034fca);
    logical(low(cx) & 1, 8);
    at(0x42034fcd);
    if (zero()) {
        if (s.prefix(0x42034ff0, 32))
            s.packed32();
        goto done;
    }
    at(0x42034fcf);
    set(ax, slot(12));
    at(0x42034fd2);
    copy(si, cx);
    at(0x42034fd4);
    s.scaled(dx, cx, ax);
    at(0x42034fd7);
    s.compare_registers(si, dx);
    at(0x42034fd9);
    if (zero())
        goto distance;
    at(0x42034fdb);
    clear(ax);
    do {
        at(0x42034fdd);
        s.compare_unit(cx);
        at(0x42034fe0);
        if (zero())
            goto distance;
        at(0x42034fe2);
        add(cx, 2);
        at(0x42034fe5);
        s.compare_registers(cx, dx);
        at(0x42034fe7);
    } while (!zero());
distance:
    at(0x42034fe9);
    s.combine(cx, si);
    at(0x42034feb);
    goto units;
check16:
    at(0x4203507e);
    compare(reg(ax), 1);
    at(0x42035081);
    if (s.less())
        goto scalar;
    at(0x42035087);
    set(cx, slot(8));
    at(0x4203508a);
    logical(low(cx) & 1, 8);
    at(0x4203508d);
    if (zero()) {
        if (!s.prefix(0x420350b6, 16))
            goto done;
        s.packed16();
        goto distance;
    }
    at(0x4203508f);
    set(ax, slot(12));
    at(0x42035092);
    copy(si, cx);
    at(0x42035094);
    s.scaled(dx, cx, ax);
    at(0x42035097);
    s.compare_registers(si, dx);
    at(0x42035099);
    if (zero())
        goto distance;
    at(0x4203509f);
    clear(ax);
    do {
        at(0x420350a1);
        s.compare_unit(cx);
        at(0x420350a4);
        if (zero())
            goto distance;
        at(0x420350aa);
        add(cx, 2);
        at(0x420350ad);
        s.compare_registers(cx, dx);
        at(0x420350af);
    } while (!zero());
    at(0x420350b1);
    goto distance;
scalar:
    at(0x4203513b);
    set(dx, slot(8));
    at(0x4203513e);
    copy(cx, dx);
    at(0x42035140);
    set(ax, slot(12));
    at(0x42035143);
    s.scaled(si, dx, ax);
    at(0x42035146);
    s.compare_registers(dx, si);
    at(0x42035148);
    if (!zero()) {
        at(0x4203514a);
        clear(ax);
        do {
            at(0x4203514c);
            s.compare_unit(cx);
            at(0x4203514f);
            if (zero())
                goto bytes;
            at(0x42035151);
            add(cx, 2);
            at(0x42035154);
            s.compare_registers(cx, si);
            at(0x42035156);
        } while (!zero());
    }
bytes:
    at(0x42035158);
    s.combine(cx, dx);
units:
    at(0x4203515a);
    sar1(cx);
done:
    at(0x4203515c);
    pop(di);
    at(0x4203515d);
    copy(ax, cx);
    at(0x4203515f);
    pop(si);
    at(0x42035160);
    pop(bp);
    at(0x42035161);
    ret(call);
}
} // namespace fc::text_detail
