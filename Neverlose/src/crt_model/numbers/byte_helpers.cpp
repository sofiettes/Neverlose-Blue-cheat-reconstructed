#include "names.hpp"

namespace fc::text_detail {
namespace {
bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

void compare_byte(const Integer& m, R base, U offset, R other, bool stack) {
    const auto source = m.cpu.reg(base), right = m.cpu.reg(other);
    const U address = source.read() + offset, b = right.read_masked(255);
    const U a = m.load(address, 1, stack);
    m.arithmetic(a, b, (a - b) & 255u, false, false, 0x80);
}

struct ProductOps {
    const Integer& m;

    void or_high() const {
        const auto left = m.cpu.reg(cx), right = m.cpu.reg(ax);
        const U a = left.read(), b = right.read(), value = a | b;
        m.set(cx, value);
        m.logical(value);
    }

    void product(U a, U b) const {
        const auto value = std::uint64_t(a) * b;
        const U high = U(value >> 32);
        m.set(ax, U(value));
        m.set(dx, high);
        m.flags.apply({cf | of, high ? cf | of : 0u, pf | af | zf | sf});
    }

    void multiply(R src) const {
        const auto left = m.cpu.reg(ax), right = m.cpu.reg(src);
        const U a = left.read(), b = right.read();
        product(a, b);
    }

    void multiply_slot(U offset) const {
        const auto left = m.cpu.reg(ax), top = m.cpu.reg(sp);
        const U a = left.read(), address = top.read() + offset;
        product(a, m.load(address, 4, true));
    }

    void add_words(R dst, R src) const {
        const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
        const U a = left.read(), b = right.read();
        m.set(dst, a + b);
        m.arithmetic(a, b, a + b, true);
    }
};

struct ClassOps {
    const NameEngine& m;

    void xor_frame(R dst) const {
        const auto value = m.cpu.reg(dst), frame = m.cpu.reg(bp);
        const U a = value.read(), b = frame.read(), result = a ^ b;
        m.set(dst, result);
        m.logical(result);
    }

    void load_mask() const {
        const auto base = m.cpu.reg(ax), index = m.cpu.reg(dx);
        const U address = base.read(), unit = index.read();
        m.set(ax, m.load(address + unit * 2, 2));
    }

    void filter() const {
        const auto bits = m.cpu.reg(ax), frame = m.cpu.reg(bp);
        const U value = bits.read(), address = frame.read() + 12;
        const U result = value & m.load(address, 4, true);
        m.set(ax, result);
        m.logical(result);
    }

    void shift_high_byte() const {
        const U old = m.reg(bx);
        const U result = (old >> 8) | ((0u - (old >> 31)) << 24);
        m.set(bx, result);
        m.flags.apply(
            {cf | pf | zf | sf, Integer::value_flags(result, 0x80000000u) | ((old >> 7) & 1), af | of});
    }

    void compare_lead() const {
        const auto base = m.cpu.reg(ax), index = m.cpu.reg(cx), right = m.cpu.reg(di);
        const U address = base.read(), unit = index.read(), value = right.read_masked(0xffff);
        m.cmp16(m.load(address + unit * 2, 2), value);
    }
};
} // namespace

void NameEngine::byte_source(const Call& call) const {
    prologue(0x42019a0f);
    at(0x42019a14);
    set(ax, slot(8));
    at(0x42019a17);
    set(cx, slot(16));
    at(0x42019a1a);
    set(dx, slot(12));
    at(0x42019a1d);
    write_from(ax, 0, dx);
    at(0x42019a1f);
    write_from(ax, 4, cx);
    at(0x42019a22);
    test(cx);
    at(0x42019a24);
    if (zero())
        goto done;
    at(0x42019a26);
    write_from(cx, 0, dx);
done:
    at(0x42019a28);
    pop(bp);
    at(0x42019a29);
    ret(call);
}

void NameEngine::unread_byte(const Call& call) const {
    prologue(0x4201a046);
    at(0x4201a04b);
    set(ax, load(reg(cx)));
    at(0x4201a04d);
    sub(ax, 1, true);
    at(0x4201a04e);
    write_from(cx, 0, ax);
    at(0x4201a050);
    part(cx, slot(8, 1), 8);
    at(0x4201a053);
    logical(low(cx), 8);
    at(0x4201a055);
    if (zero())
        goto done;
    at(0x4201a057);
    compare_byte(*this, ax, 0, cx, false);
    at(0x4201a059);
    if (zero())
        goto done;
    runtime(0x4201a05b, 0x42026fb4);
    at(0x4201a060);
    store(reg(ax), 0x16);
    child(0x4201a066, 0x42028cdf);
done:
    at(0x4201a06b);
    pop(bp);
    at(0x4201a06c);
    ret(call, 4);
}

void NameEngine::byte_range64(const Call& call) const {
    prologue(0x42023dab);
    at(0x42023db0);
    logical(slot(8, 1) & 4, 8);
    at(0x42023db4);
    if (!zero())
        goto overflow;
    at(0x42023db6);
    logical(slot(8, 1) & 1, 8);
    at(0x42023dba);
    if (zero())
        goto fits;
    at(0x42023dbc);
    logical(slot(8, 1) & 2, 8);
    at(0x42023dc0);
    if (zero())
        goto positive;
    // Signed negative magnitudes include exactly 0x80000000:00000000.
    at(0x42023dc2);
    compare(slot(16), 0x80000000u);
    at(0x42023dc9);
    if (above())
        goto overflow;
    at(0x42023dcb);
    if (flags.read(cf) & cf)
        goto fits;
    at(0x42023dcd);
    compare(slot(12), 0);
    at(0x42023dd1);
    goto check_low;
positive:
    at(0x42023dd3);
    compare(slot(16), 0x7fffffffu);
    at(0x42023dda);
    if (above())
        goto overflow;
    at(0x42023ddc);
    if (flags.read(cf) & cf)
        goto fits;
    at(0x42023dde);
    compare(slot(12), full);
check_low:
    at(0x42023de2);
    if (above())
        goto overflow;
fits:
    at(0x42023de4);
    part(ax, 0, 8);
    logical(0, 8);
    at(0x42023de6);
    pop(bp);
    at(0x42023de7);
    ret(call);
    return;
overflow:
    at(0x42023de8);
    part(ax, 1, 8);
    at(0x42023dea);
    pop(bp);
    at(0x42023deb);
    ret(call);
}

void NameEngine::multiply64(const Call& call) const {
    const ProductOps op{*this};
    at(0x41e3c440);
    set(ax, load(reg(sp) + 8, 4, true));
    at(0x41e3c444);
    set(cx, load(reg(sp) + 16, 4, true));
    at(0x41e3c448);
    op.or_high();
    at(0x41e3c44a);
    set(cx, load(reg(sp) + 12, 4, true));
    at(0x41e3c44e);
    if (!zero())
        goto cross_terms;
    at(0x41e3c450);
    set(ax, load(reg(sp) + 4, 4, true));
    at(0x41e3c454);
    op.multiply(cx);
    at(0x41e3c456);
    ret(call, 16);
    return;
cross_terms:
    // Only the low words of the two cross products enter the result.
    at(0x41e3c459);
    push(bx);
    at(0x41e3c45a);
    op.multiply(cx);
    at(0x41e3c45c);
    copy(bx, ax);
    at(0x41e3c45e);
    set(ax, load(reg(sp) + 8, 4, true));
    at(0x41e3c462);
    op.multiply_slot(20);
    at(0x41e3c466);
    op.add_words(bx, ax);
    at(0x41e3c468);
    set(ax, load(reg(sp) + 8, 4, true));
    at(0x41e3c46c);
    op.multiply(cx);
    at(0x41e3c46e);
    op.add_words(dx, bx);
    at(0x41e3c470);
    pop(bx);
    at(0x41e3c471);
    ret(call, 16);
}

void NameEngine::byte_mask(const Call& call) const {
    const ClassOps op{*this};
    prologue(0x4201b1c1);
    at(0x4201b1c6);
    set(cx, slot(16));
    at(0x4201b1c9);
    test(cx);
    at(0x4201b1cb);
    if (!zero())
        goto locale;
    at(0x4201b1cd);
    push_slot(12);
    at(0x4201b1d0);
    push_slot(8);
    child(0x4201b1d3, 0x4200fd1d);
    at(0x4201b1d8);
    push(ax);
    child(0x4201b1d9, 0x4200fd41);
    at(0x4201b1de);
    add(sp, 12);
    at(0x4201b1e1);
    pop(bp);
    at(0x4201b1e2);
    ret(call);
    return;
locale:
    at(0x4201b1e3);
    set(dx, slot(8));
    at(0x4201b1e6);
    push(si);
    at(0x4201b1e7);
    set(si, load(reg(cx)));
    at(0x4201b1e9);
    set(ax, reg(dx) + 1);
    at(0x4201b1ec);
    compare(reg(ax), 0x100);
    at(0x4201b1f1);
    if (above())
        goto extended;
    at(0x4201b1f3);
    set(ax, load(reg(si)));
    at(0x4201b1f5);
    op.load_mask();
    at(0x4201b1f9);
    op.filter();
    at(0x4201b1fc);
    goto done;
extended:
    at(0x4201b1fe);
    compare(load(reg(si) + 4), 1);
    at(0x4201b202);
    if (signed_le())
        goto unmatched;
    at(0x4201b204);
    push(cx);
    at(0x4201b205);
    push_slot(12);
    at(0x4201b208);
    push(dx);
    child(0x4201b209, 0x42043013);
    at(0x4201b20e);
    add(sp, 12);
    at(0x4201b211);
    goto done;
unmatched:
    at(0x4201b213);
    clear(ax);
done:
    at(0x4201b215);
    pop(si);
    at(0x4201b216);
    pop(bp);
    at(0x4201b217);
    ret(call);
}

void NameEngine::classify_pair(const Call& call) const {
    const ClassOps op{*this};
    prologue(0x42043013);
    at(0x42043018);
    sub(sp, 0x20);
    at(0x4204301b);
    set(ax, load(0x42262700));
    at(0x42043020);
    op.xor_frame(ax);
    at(0x42043022);
    save(0u - 4, ax);
    at(0x42043025);
    push_slot(16);
    at(0x42043028);
    set(cx, reg(bp) - 0x20);
    runtime(0x4204302b, 0x4200d7bb);
    at(0x42043030);
    set(dx, slot(8));
    at(0x42043033);
    compare(reg(dx), full);
    at(0x42043036);
    if (signed_less(*this))
        goto extended;
    at(0x42043038);
    compare(reg(dx), 255);
    at(0x4204303e);
    if (!signed_le())
        goto extended;
    at(0x42043040);
    set(ax, slot(0u - 0x1c));
    at(0x42043043);
    set(ax, load(reg(ax)));
    at(0x42043045);
    op.load_mask();
    at(0x42043049);
    goto filter;

extended:
    at(0x4204304b);
    push(bx);
    at(0x4204304c);
    push(si);
    at(0x4204304d);
    set(si, slot(0u - 0x1c));
    at(0x42043050);
    copy(bx, dx);
    at(0x42043052);
    op.shift_high_byte();
    at(0x42043055);
    set(cx, low(bx));
    at(0x42043058);
    push(di);
    at(0x42043059);
    set(ax, load(reg(si)));
    at(0x4204305b);
    clear(di);
    at(0x4204305d);
    op.compare_lead();
    // A negative classification word marks the lead byte. Otherwise
    // only the low byte and its terminator are written to the frame.
    at(0x42043061);
    if (signed_less(*this)) {
        at(0x42043063);
        clear(cx);
        at(0x42043065);
        save(0u - 0x10, bx, 1);
        at(0x42043068);
        immediate(2);
        at(0x4204306a);
        save(0u - 0x0f, dx, 1);
        at(0x4204306d);
        save(0u - 0x0e, cx, 1);
        at(0x42043070);
        pop(ax);
        at(0x42043071);
        goto classify;
    }
    at(0x42043073);
    clear(cx);
    at(0x42043075);
    save(0u - 0x10, dx, 1);
    at(0x42043078);
    clear(ax);
    at(0x4204307a);
    save(0u - 0x0f, cx, 1);
    at(0x4204307d);
    add(ax, 1, true);
classify:
    at(0x4204307e);
    immediate(1);
    at(0x42043080);
    save(0u - 0x0c, cx);
    at(0x42043083);
    save(0u - 8, cx, 2);
    at(0x42043087);
    set(cx, reg(bp) - 0x0c);
    at(0x4204308a);
    push_data(si, 8);
    at(0x4204308d);
    push(cx);
    at(0x4204308e);
    push(ax);
    at(0x4204308f);
    set(ax, reg(bp) - 0x10);
    at(0x42043092);
    push(ax);
    at(0x42043093);
    set(ax, reg(bp) - 0x1c);
    at(0x42043096);
    immediate(1);
    at(0x42043098);
    push(ax);
    child(0x42043099, 0x42040f42);
    at(0x4204309e);
    add(sp, 0x1c);
    at(0x420430a1);
    pop(di);
    at(0x420430a2);
    pop(si);
    at(0x420430a3);
    pop(bx);
    at(0x420430a4);
    test(ax);
    at(0x420430a6);
    if (!zero())
        goto classified;
    at(0x420430a8);
    compare_byte(*this, bp, 0u - 0x14, ax, true);
    at(0x420430ab);
    if (zero())
        goto unmatched;
    at(0x420430ad);
    set(ax, slot(0u - 0x20));
    at(0x420430b0);
    and_data(reg(ax) + 0x350, 0xfffffffdu);
unmatched:
    at(0x420430b7);
    clear(ax);
    at(0x420430b9);
    goto done;
classified:
    at(0x420430bb);
    set(ax, slot(0u - 0x0c, 2));
filter:
    at(0x420430bf);
    op.filter();
    at(0x420430c2);
    cmp_byte(slot(0u - 0x14, 1));
    at(0x420430c6);
    if (zero())
        goto done;
    at(0x420430c8);
    set(cx, slot(0u - 0x20));
    at(0x420430cb);
    and_data(reg(cx) + 0x350, 0xfffffffdu);
done:
    at(0x420430d2);
    set(cx, slot(0u - 4));
    at(0x420430d5);
    op.xor_frame(cx);
    runtime(0x420430d7, 0x41da7c5c);
    at(0x420430dc);
    leave();
    at(0x420430dd);
    ret(call);
}
} // namespace fc::text_detail
