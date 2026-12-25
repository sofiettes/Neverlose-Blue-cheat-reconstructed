#include "names.hpp"

namespace fc::text_detail {
namespace {
void shift_scalar(const Integer& m) {
    const U scalar = m.reg(cx), result = scalar >> 6;
    m.set(cx, result);
    m.flags.apply(
        {cf | pf | zf | sf, Integer::value_flags(result, 0x80000000u) | ((scalar >> 5) & 1), af | of});
}

void shift_surrogate(const Integer& m) {
    const U high = m.reg(ax), result = high << 10;
    m.set(ax, result);
    m.flags.apply(
        {cf | pf | zf | sf, Integer::value_flags(result, 0x80000000u) | ((high >> 22) & 1), af | of});
}

void mask_scalar(const Integer& m, U mask) {
    const U value = m.reg(ax) & mask;
    m.set(ax, value);
    m.logical(value);
}

void merge_lead(const NameEngine& m) {
    const auto high = m.cpu.reg(cx), lead = m.cpu.reg(bx);
    const U a = high.read_masked(255), b = lead.read_masked(255), value = a | b;
    m.part(cx, value, 8);
    m.logical(value, 8);
}

void store_continuation(const Integer& m) {
    const auto index = m.cpu.reg(di), base = m.cpu.reg(dx), source = m.cpu.reg(ax);
    const U offset = index.read(), address = base.read() + offset, value = source.read_masked(255);
    m.store(address, value, 1);
}

void compare_units(const NameEngine& m, R right) {
    const auto unit = m.cpu.reg(ax), limit = m.cpu.reg(right);
    const U a = unit.read_masked(0xffff), b = limit.read_masked(0xffff);
    m.cmp16(a, b);
}

void add_pending(const Integer& m) {
    const auto low_part = m.cpu.reg(ax), state = m.cpu.reg(si);
    const U a = low_part.read(), address = state.read(), b = m.load(address);
    m.set(ax, a + b);
    m.arithmetic(a, b, a + b, true);
}
} // namespace

void NameEngine::unicode_scalar(const Call& call) const {
    prologue(0x42050516);
    at(0x4205051b);
    set(dx, slot(8));
    at(0x4205051e);
    test(dx);
    at(0x42050520);
    if (!zero())
        goto input;
    at(0x42050522);
    clear(cx);
reset:
    at(0x42050524);
    set(ax, slot(16));
    at(0x42050527);
    write_from(ax, 0, cx);
    at(0x42050529);
    write_from(ax, 4, cx);
one:
    at(0x4205052c);
    clear(ax);
    at(0x4205052e);
    add(ax, 1, true);
    at(0x4205052f);
    pop(bp);
    at(0x42050530);
    ret(call);
    return;
input:
    at(0x42050531);
    set(cx, slot(12));
    at(0x42050534);
    test(cx);
    at(0x42050536);
    if (!zero())
        goto nonzero;
    at(0x42050538);
    write_from(dx, 0, cx, 1);
    at(0x4205053a);
    goto reset;
nonzero:
    at(0x4205053c);
    logical(reg(cx) & 0xffffff80u);
    at(0x42050542);
    if (!zero())
        goto multibyte;
    at(0x42050544);
    write_from(dx, 0, cx, 1);
    at(0x42050546);
    goto one;

multibyte:
    at(0x42050548);
    push(bx);
    at(0x42050549);
    push(si);
    at(0x4205054a);
    logical(reg(cx) & 0xfffff800u);
    at(0x42050550);
    if (!zero())
        goto longer;
    at(0x42050552);
    clear(si);
    at(0x42050554);
    part(bx, 0xc0, 8);
    at(0x42050556);
    add(si, 1, true);
    at(0x42050557);
    goto emit;
longer:
    at(0x42050559);
    logical(reg(cx) & 0xffff0000u);
    at(0x4205055f);
    if (!zero())
        goto supplementary;
    at(0x42050561);
    compare(reg(cx), 0xd800);
    at(0x42050567);
    if (flags.read(cf) & cf)
        goto three;
    at(0x42050569);
    compare(reg(cx), 0xdfff);
    at(0x4205056f);
    if (!above())
        goto invalid;
three:
    at(0x42050571);
    immediate(2);
    at(0x42050573);
    part(bx, 0xe0, 8);
    at(0x42050575);
    goto count;
supplementary:
    at(0x42050577);
    logical(reg(cx) & 0xffe00000u);
    at(0x4205057d);
    if (!zero())
        goto invalid;
    at(0x4205057f);
    compare(reg(cx), 0x10ffff);
    at(0x42050585);
    if (above())
        goto invalid;
    at(0x42050587);
    immediate(3);
    at(0x42050589);
    part(bx, 0xf0, 8);
count:
    at(0x4205058b);
    pop(si);
emit:
    // The continuation bytes are written from the end back to the front.
    // The first byte is stored only after pushing both finish arguments.
    at(0x4205058c);
    push(di);
    at(0x4205058d);
    copy(di, si);
    do {
        at(0x4205058f);
        part(ax, low(cx), 8);
        at(0x42050591);
        shift_scalar(*this);
        at(0x42050594);
        part(ax, low(ax) & 0x3f, 8);
        logical(low(ax), 8);
        at(0x42050596);
        part(ax, low(ax) | 0x80, 8);
        logical(low(ax), 8);
        at(0x42050598);
        store_continuation(*this);
        at(0x4205059b);
        sub(di, 1);
        at(0x4205059e);
    } while (!zero());
    at(0x420505a0);
    push_slot(16);
    at(0x420505a3);
    set(ax, reg(si) + 1);
    at(0x420505a6);
    merge_lead(*this);
    at(0x420505a8);
    push(ax);
    at(0x420505a9);
    write_from(dx, 0, cx, 1);
    child(0x420505ab, 0x42051f60);
    at(0x420505b0);
    pop(cx);
    at(0x420505b1);
    pop(cx);
    at(0x420505b2);
    pop(di);
    at(0x420505b3);
    goto done;
invalid:
    at(0x420505b5);
    push_slot(20);
    at(0x420505b8);
    push_slot(16);
    child(0x420505bb, 0x42051f3e);
    at(0x420505c0);
    pop(cx);
    at(0x420505c1);
    pop(cx);
done:
    at(0x420505c2);
    pop(si);
    at(0x420505c3);
    pop(bx);
    at(0x420505c4);
    pop(bp);
    at(0x420505c5);
    ret(call);
}

void NameEngine::unicode_encode(const Call& call) const {
    prologue(0x42051d7f);
    at(0x42051d84);
    push(cx);
    at(0x42051d85);
    push(cx);
    at(0x42051d86);
    set(dx, slot(12));
    at(0x42051d89);
    push(si);
    at(0x42051d8a);
    set(si, slot(16));
    at(0x42051d8d);
    set(cx, word(dx));
    at(0x42051d90);
    push(di);
    at(0x42051d91);
    test(si);
    at(0x42051d93);
    if (!zero())
        goto state;
    at(0x42051d95);
    set(si, 0x42528b64);
state:
    at(0x42051d9a);
    compare(load(reg(si)), 0);
    at(0x42051d9d);
    set(ax, reg(cx) + 0x2400);
    at(0x42051da3);
    set(ax, word(ax));
    at(0x42051da6);
    if (!zero())
        goto pending;
    at(0x42051da8);
    set(di, 0x3ff);
    at(0x42051dad);
    compare_units(*this, di);
    at(0x42051db0);
    if (above())
        goto check_high;
    at(0x42051db2);
    push_slot(20);
invalid:
    at(0x42051db5);
    push(si);
    child(0x42051db6, 0x42051f3e);
    at(0x42051dbb);
    pop(cx);
    at(0x42051dbc);
    pop(cx);
    at(0x42051dbd);
    goto done;
check_high:
    at(0x42051dbf);
    set(ax, reg(dx) + 0x2800);
    at(0x42051dc5);
    compare_units(*this, di);
    at(0x42051dc8);
    copy(ax, cx);
    at(0x42051dca);
    if (above())
        goto scalar;
    // A high surrogate stores the upper contribution including 0x10000.
    // The second state word survives until the pair finishes.
    at(0x42051dcc);
    mask_scalar(*this, 0xffff27ffu);
    at(0x42051dd1);
    add(ax, 0x40);
    at(0x42051dd4);
    shift_surrogate(*this);
    at(0x42051dd7);
    write_from(si, 0, ax);
    at(0x42051dd9);
    clear(ax);
    at(0x42051ddb);
    goto done;
scalar:
    at(0x42051ddd);
    push_slot(20);
    at(0x42051de0);
    push(si);
    at(0x42051de1);
    push(ax);
    at(0x42051de2);
    push_slot(8);
    child(0x42051de5, 0x42050516);
    at(0x42051dea);
    add(sp, 16);
    at(0x42051ded);
    goto done;
pending:
    // The low unit uses a temporary state. Clear the saved high unit only
    // after the scalar call returns, including its ordinary failure result.
    at(0x42051def);
    push_slot(20);
    at(0x42051df2);
    set(cx, 0x3ff);
    at(0x42051df7);
    compare_units(*this, cx);
    at(0x42051dfa);
    if (above())
        goto invalid;
    at(0x42051dfc);
    clear_local(0u - 8);
    at(0x42051e00);
    set(ax, reg(bp) - 8);
    at(0x42051e03);
    clear_local(0u - 4);
    at(0x42051e07);
    push(ax);
    at(0x42051e08);
    set(ax, word(dx));
    at(0x42051e0b);
    mask_scalar(*this, 0xffff23ffu);
    at(0x42051e10);
    add_pending(*this);
    at(0x42051e12);
    push(ax);
    at(0x42051e13);
    push_slot(8);
    child(0x42051e16, 0x42050516);
    at(0x42051e1b);
    push(si);
    at(0x42051e1c);
    push(ax);
    child(0x42051e1d, 0x42051f60);
    at(0x42051e22);
    add(sp, 24);
done:
    at(0x42051e25);
    pop(di);
    at(0x42051e26);
    pop(si);
    at(0x42051e27);
    leave();
    at(0x42051e28);
    ret(call);
}

void NameEngine::unicode_error(const Call& call) const {
    prologue(0x42051f3e);
    at(0x42051f43);
    set(ax, slot(8));
    at(0x42051f46);
    and_data(reg(ax), 0);
    at(0x42051f49);
    and_data(reg(ax) + 4, 0);
    at(0x42051f4d);
    set(ax, slot(12));
    at(0x42051f50);
    store(reg(ax) + 0x1c, 1, 1);
    at(0x42051f54);
    store(reg(ax) + 0x18, 42);
    at(0x42051f5b);
    set(ax, full);
    logical(full);
    at(0x42051f5e);
    pop(bp);
    at(0x42051f5f);
    ret(call);
}

void NameEngine::unicode_finish(const Call& call) const {
    prologue(0x42051f60);
    at(0x42051f65);
    set(ax, slot(12));
    at(0x42051f68);
    and_data(reg(ax), 0);
    at(0x42051f6b);
    and_data(reg(ax) + 4, 0);
    at(0x42051f6f);
    set(ax, slot(8));
    at(0x42051f72);
    pop(bp);
    at(0x42051f73);
    ret(call);
}
} // namespace fc::text_detail
