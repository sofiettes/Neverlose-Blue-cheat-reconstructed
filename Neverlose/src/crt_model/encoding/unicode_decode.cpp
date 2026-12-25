#include "names.hpp"

namespace fc::text_detail {
namespace {
void xor_frame(const Integer& m, R dst) {
    const auto value = m.cpu.reg(dst), frame = m.cpu.reg(bp);
    const U a = value.read(), b = frame.read(), result = a ^ b;
    m.set(dst, result);
    m.logical(result);
}

U high_byte(const Integer& m, R src) {
    return m.cpu.reg(src).read_masked(0xff00) >> 8;
}

void set_high(const Integer& m, R dst, U value) {
    m.cpu.reg(dst).write_masked(0xff00, value << 8);
}

void save_width(const Integer& m) {
    const auto frame = m.cpu.reg(bp), width = m.cpu.reg(bx);
    const U address = frame.read() - 0x11, value = width.read_masked(0xff00) >> 8;
    m.store(address, value, 1, true);
}

void mask_al(const NameEngine& m, U mask) {
    const U value = m.low(ax) & mask;
    m.part(ax, value, 8);
    m.logical(value, 8);
}

void compare_byte(const Integer& m, U a, U b) {
    m.arithmetic(a, b, (a - b) & 255u, false, false, 0x80);
}

void compare_width(const NameEngine& m) {
    const U pair = m.word(bx);
    compare_byte(m, pair & 255u, pair >> 8);
}

void subtract_byte(const NameEngine& m, R dst, U a, U b) {
    const U result = (a - b) & 255u;
    m.part(dst, result, 8);
    m.arithmetic(a, b, result, false, false, 0x80);
}

void subtract_used(const NameEngine& m) {
    const auto length = m.cpu.reg(bx), used = m.cpu.reg(cx);
    const U a = length.read_masked(255), b = used.read_masked(255);
    subtract_byte(m, bx, a, b);
}

void compare_size(const Integer& m) {
    const auto frame = m.cpu.reg(bp), other = m.cpu.reg(bx);
    const U address = frame.read() + 16, value = other.read();
    m.compare(m.load(address, 4, true), value);
}

void compare_registers(const Integer& m, R lhs, R rhs) {
    const auto left = m.cpu.reg(lhs), right = m.cpu.reg(rhs);
    const U a = left.read(), b = right.read();
    m.compare(a, b);
}

void subtract_width(const Integer& m) {
    const auto bits = m.cpu.reg(cx), width = m.cpu.reg(ax);
    const U a = bits.read(), b = width.read();
    m.set(cx, a - b);
    m.arithmetic(a, b, a - b, false);
}

void subtract_start(const Integer& m) {
    const auto cursor = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U a = cursor.read(), address = frame.read() - 0x20, b = m.load(address, 4, true);
    m.set(ax, a - b);
    m.arithmetic(a, b, a - b, false);
}

void shift_scalar(const Integer& m, U old, U count) {
    if (!count)
        return;
    const U value = old << count;
    const U bits = Integer::value_flags(value, 0x80000000u) | ((old >> (32 - count)) & 1);
    m.set(dx, value);
    if (count == 1)
        m.flags.apply({all & ~af, bits | (((old ^ value) >> 31) * of), af});
    else
        m.flags.apply({cf | pf | zf | sf, bits, af | of});
}

void shift_by_cl(const Integer& m) {
    const auto scalar = m.cpu.reg(dx), length = m.cpu.reg(cx);
    const U old = scalar.read(), count = length.read_masked(31);
    shift_scalar(m, old, count);
}

void mask_scalar(const Integer& m, R src) {
    const auto scalar = m.cpu.reg(dx), mask = m.cpu.reg(src);
    const U a = scalar.read(), b = mask.read(), result = a & b;
    m.set(dx, result);
    m.logical(result);
}

void append_bits(const Integer& m) {
    const auto scalar = m.cpu.reg(dx), bits = m.cpu.reg(ax);
    const U a = scalar.read(), b = bits.read(), result = a | b;
    m.set(dx, result);
    m.logical(result);
}

void compare_minimum(const Integer& m) {
    const auto scalar = m.cpu.reg(dx), frame = m.cpu.reg(bp), width = m.cpu.reg(ax);
    const U base = frame.read(), index = width.read(), value = scalar.read();
    m.compare(value, m.load(base + index * 4 - 0x18, 4, true));
}
} // namespace

void NameEngine::unicode_decode(const Call& call) const {
    prologue(0x420511c8);
    at(0x420511cd);
    sub(sp, 0x24);
    at(0x420511d0);
    set(ax, load(0x42262700));
    at(0x420511d5);
    xor_frame(*this, ax);
    at(0x420511d7);
    save(0u - 4, ax);
    at(0x420511da);
    set(cx, slot(8));
    at(0x420511dd);
    set(ax, slot(12));
    at(0x420511e0);
    push(bx);
    at(0x420511e1);
    push(si);
    at(0x420511e2);
    set(si, slot(20));
    at(0x420511e5);
    save(0u - 0x18, cx);
    at(0x420511e8);
    set(cx, slot(24));
    at(0x420511eb);
    save(0u - 0x20, ax);
    at(0x420511ee);
    save(0u - 0x1c, cx);
    at(0x420511f1);
    push(di);
    at(0x420511f2);
    test(si);
    at(0x420511f4);
    if (zero()) {
        at(0x420511f6);
        set(si, 0x42528b5c);
    }
    at(0x420511fb);
    clear(dx);
    at(0x420511fd);
    clear(bx);
    at(0x420511ff);
    add(dx, 1, true);
    at(0x42051200);
    test(ax);
    at(0x42051202);
    if (!zero())
        goto input;

    // A null input substitutes a one-byte string and suppresses output.
    at(0x42051204);
    copy(ax, dx);
    at(0x42051206);
    set(di, 0x4217f180);
    at(0x4205120b);
    save(16, ax);
    at(0x4205120e);
    copy(ax, bx);
    at(0x42051210);
    save(0u - 0x18, ax);
    at(0x42051213);
    goto inspect_state;
input:
    at(0x42051215);
    copy(di, ax);
    at(0x42051217);
    compare_size(*this);
    at(0x4205121a);
    if (!zero())
        goto output;
incomplete:
    at(0x4205121c);
    immediate(0u - 2);
    at(0x4205121e);
    pop(ax);
    at(0x4205121f);
    goto finish;
output:
    at(0x42051224);
    set(ax, slot(0u - 0x18));
inspect_state:
    at(0x42051227);
    compare_unit(si, 6, bx, true);
    at(0x4205122b);
    if (!zero())
        goto resume;
    at(0x4205122d);
    part(bx, load(reg(di), 1), 8);
    at(0x4205122f);
    add(di, 1, true);
    at(0x42051230);
    logical(low(bx), 8);
    at(0x42051232);
    if (flags.read(sf) & sf)
        goto multibyte;
    at(0x42051234);
    test(ax);
    at(0x42051236);
    if (!zero()) {
        at(0x42051238);
        set(cx, slot(0u - 0x18));
        at(0x4205123b);
        set(ax, low(bx));
        at(0x4205123e);
        write_from(cx, 0, ax);
    }
    at(0x42051240);
    clear(ax);
    at(0x42051242);
    logical(low(bx), 8);
    at(0x42051244);
    part(ax, U(!zero()), 8);
    at(0x42051247);
    goto finish;

multibyte:
    // BH holds the full width. The first byte contributes 7-width
    // payload bits, then each continuation contributes six.
    at(0x4205124c);
    part(ax, low(bx), 8);
    at(0x4205124e);
    mask_al(*this, 0xe0);
    at(0x42051250);
    compare_byte(*this, low(ax), 0xc0);
    at(0x42051252);
    if (zero()) {
        at(0x42051254);
        set_high(*this, bx, 2);
        at(0x42051256);
        goto lead_bits;
    }
    at(0x42051258);
    part(ax, low(bx), 8);
    at(0x4205125a);
    mask_al(*this, 0xf0);
    at(0x4205125c);
    compare_byte(*this, low(ax), 0xe0);
    at(0x4205125e);
    if (zero()) {
        at(0x42051260);
        set_high(*this, bx, 3);
        at(0x42051262);
        goto lead_bits;
    }
    at(0x42051264);
    part(ax, low(bx), 8);
    at(0x42051266);
    mask_al(*this, 0xf8);
    at(0x42051268);
    compare_byte(*this, low(ax), 0xf0);
    at(0x4205126a);
    if (!zero())
        goto invalid_state;
    at(0x42051270);
    set_high(*this, bx, 4);
lead_bits:
    at(0x42051272);
    immediate(7);
    at(0x42051274);
    set(ax, high_byte(*this, bx));
    at(0x42051277);
    pop(cx);
    at(0x42051278);
    subtract_width(*this);
    at(0x4205127a);
    save_width(*this);
    at(0x4205127d);
    shift_by_cl(*this);
    at(0x4205127f);
    set(ax, low(bx));
    at(0x42051282);
    sub(dx, 1, true);
    at(0x42051283);
    mask_scalar(*this, ax);
    at(0x42051285);
    part(bx, high_byte(*this, bx), 8);
    at(0x42051287);
    goto limit;

resume:
    // The presence check above reads a word. The saved width and
    // remaining count are each reloaded as a single byte here.
    at(0x42051289);
    set_high(*this, bx, load(reg(si) + 4, 1));
    at(0x4205128c);
    part(bx, load(reg(si) + 6, 1), 8);
    at(0x4205128f);
    part(ax, high_byte(*this, bx), 8);
    at(0x42051291);
    set(dx, load(reg(si)));
    at(0x42051293);
    subtract_byte(*this, ax, low(ax), 2);
    at(0x42051295);
    save(0u - 0x11, bx, 1);
    at(0x42051298);
    compare_byte(*this, low(ax), 2);
    at(0x4205129a);
    if (above())
        goto invalid_state;
    at(0x420512a0);
    compare_byte(*this, low(bx), 1);
    at(0x420512a3);
    if (flags.read(cf) & cf)
        goto invalid_state;
    at(0x420512a9);
    compare_width(*this);
    at(0x420512ab);
    if (!(flags.read(cf) & cf))
        goto invalid_state;

limit:
    // Count only bytes available in this call. On fresh input the
    // initial EDI distance already includes the leading byte.
    at(0x420512b1);
    set(cx, slot(16));
    at(0x420512b4);
    set(ax, low(bx));
    at(0x420512b7);
    save(0u - 0x24, ax);
    at(0x420512ba);
    compare_registers(*this, ax, cx);
    at(0x420512bc);
    if (flags.read(cf) & cf) {
        at(0x420512be);
        copy(cx, ax);
    }
    at(0x420512c0);
    copy(ax, di);
    at(0x420512c2);
    subtract_start(*this);
    at(0x420512c5);
    goto check_count;
continuation:
    at(0x420512c7);
    part(bx, load(reg(di), 1), 8);
    at(0x420512c9);
    add(di, 1, true);
    at(0x420512ca);
    add(ax, 1, true);
    at(0x420512cb);
    save(0u - 0x12, bx, 1);
    at(0x420512ce);
    save(0u - 0x20, ax);
    at(0x420512d1);
    set_high(*this, ax, low(bx));
    at(0x420512d3);
    part(bx, slot(0u - 0x11, 1), 8);
    at(0x420512d6);
    part(ax, high_byte(*this, ax), 8);
    at(0x420512d8);
    mask_al(*this, 0xc0);
    at(0x420512da);
    compare_byte(*this, low(ax), 0x80);
    at(0x420512dc);
    if (!zero())
        goto invalid_scalar;
    at(0x420512de);
    set(ax, high_byte(*this, ax));
    at(0x420512e1);
    set(ax, reg(ax) & 0x3f);
    logical(reg(ax));
    at(0x420512e4);
    shift_scalar(*this, reg(dx), 6);
    at(0x420512e7);
    append_bits(*this);
    at(0x420512e9);
    set(ax, slot(0u - 0x20));
check_count:
    at(0x420512ec);
    compare_registers(*this, ax, cx);
    at(0x420512ee);
    if (flags.read(cf) & cf)
        goto continuation;
    at(0x420512f0);
    set(di, slot(0u - 0x24));
    at(0x420512f3);
    compare_registers(*this, cx, di);
    at(0x420512f5);
    if (!(flags.read(cf) & cf))
        goto validate;
    at(0x420512f7);
    set(ax, high_byte(*this, bx));
    at(0x420512fa);
    subtract_used(*this);
    at(0x420512fc);
    write_from(si, 4, ax, 2);
    at(0x42051300);
    set(ax, low(bx));
    at(0x42051303);
    write_from(si, 0, dx);
    at(0x42051305);
    write_from(si, 6, ax, 2);
    at(0x42051309);
    goto incomplete;
invalid_scalar:
    at(0x4205130e);
    push_slot(0u - 0x1c);
    at(0x42051311);
    goto reject;

validate:
    // Reject surrogate values, out-of-range scalars and overlong forms.
    // The width-indexed minimum table is materialized in the frame.
    at(0x42051313);
    compare(reg(dx), 0xd800);
    at(0x42051319);
    if (!(flags.read(cf) & cf)) {
        at(0x4205131b);
        compare(reg(dx), 0xdfff);
        at(0x42051321);
        if (!above())
            goto invalid_scalar;
    }
    at(0x42051323);
    compare(reg(dx), 0x10ffff);
    at(0x42051329);
    if (above())
        goto invalid_scalar;
    at(0x4205132b);
    set(ax, high_byte(*this, bx));
    at(0x4205132e);
    store(reg(bp) - 0x10, 0x80, 4, true);
    at(0x42051335);
    store(reg(bp) - 0x0c, 0x800, 4, true);
    at(0x4205133c);
    store(reg(bp) - 8, 0x10000, 4, true);
    at(0x42051343);
    compare_minimum(*this);
    at(0x42051347);
    if (flags.read(cf) & cf)
        goto invalid_scalar;
    at(0x42051349);
    set(cx, slot(0u - 0x18));
    at(0x4205134c);
    test(cx);
    at(0x4205134e);
    if (!zero()) {
        at(0x42051350);
        write_from(cx, 0, dx);
    }
    at(0x42051352);
    negate(dx);
    at(0x42051354);
    push(si);
    at(0x42051355);
    borrow_mask(dx);
    at(0x42051357);
    mask_scalar(*this, di);
    at(0x42051359);
    push(dx);
    child(0x4205135a, 0x42051f60);
    at(0x4205135f);
    goto cleanup;
invalid_state:
    at(0x42051361);
    push(cx);
reject:
    at(0x42051362);
    push(si);
    child(0x42051363, 0x42051f3e);
cleanup:
    at(0x42051368);
    pop(cx);
    at(0x42051369);
    pop(cx);
finish:
    at(0x4205136a);
    set(cx, slot(0u - 4));
    at(0x4205136d);
    pop(di);
    at(0x4205136e);
    pop(si);
    at(0x4205136f);
    xor_frame(*this, cx);
    at(0x42051371);
    pop(bx);
    runtime(0x42051372, 0x41da7c5c);
    at(0x42051377);
    leave();
    at(0x42051378);
    ret(call);
}
} // namespace fc::text_detail
