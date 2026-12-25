#include "names.hpp"

namespace fc::text_detail {
namespace {
void primary_test(const NameEngine& m) {
    const auto candidate = m.cpu.reg(cx), index = m.cpu.reg(ax);
    const U value = candidate.read_masked(0xffff), offset = index.read();
    m.cmp16(value, m.load(0x4216b120 + offset, 2));
}

void compare_default(const NameEngine& m) {
    const auto candidate = m.cpu.reg(si), frame = m.cpu.reg(bp);
    const U value = candidate.read(), address = frame.read() - 4;
    m.compare(value, m.load(address, 4, true));
}

void subtract_start(const NameEngine& m) {
    const auto end = m.cpu.reg(si), start = m.cpu.reg(cx);
    const U a = end.read(), b = start.read();
    m.set(si, a - b);
    m.arithmetic(a, b, a - b, false);
}

void shift_digit(const NameEngine& m) {
    const U old = m.reg(si), value = old << 4;
    m.set(si, value);
    m.flags.apply(
        {cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | ((old >> 28) & 1), af | of});
}

void add_digit(const NameEngine& m) {
    const auto high = m.cpu.reg(si), digit = m.cpu.reg(ax);
    const U a = high.read(), b = digit.read();
    m.set(si, a + b);
    m.arithmetic(a, b, a + b, true);
}
} // namespace

// The original list contains ten WORDs. Matching any entry returns zero.
void NameEngine::legacy_primary(const Call& call) const {
    prologue(0x4204eb3b);
    at(0x4204eb40);
    set(cx, slot(8, 2));
    at(0x4204eb44);
    clear(ax);
    do {
        at(0x4204eb46);
        primary_test(*this);
        at(0x4204eb4d);
        if (zero())
            goto match;
        at(0x4204eb4f);
        add(ax, 2);
        at(0x4204eb52);
        compare(reg(ax), 20);
        at(0x4204eb55);
    } while (flags.read(cf) & cf);
    at(0x4204eb57);
    clear(ax);
    at(0x4204eb59);
    add(ax, 1, true);
    at(0x4204eb5a);
    pop(bp);
    at(0x4204eb5b);
    ret(call);
    return;
match:
    at(0x4204eb5c);
    clear(ax);
    at(0x4204eb5e);
    pop(bp);
    at(0x4204eb5f);
    ret(call);
}

void NameEngine::legacy_default_language(const Call& call) const {
    prologue(0x4204eb60);
    at(0x4204eb65);
    push(cx);
    at(0x4204eb66);
    push(si);
    at(0x4204eb67);
    push(di);
    runtime(0x4204eb68, 0x4203dac4);
    at(0x4204eb6d);
    set(si, slot(8));
    at(0x4204eb70);
    copy(di, ax);
    at(0x4204eb72);
    immediate(2);
    at(0x4204eb74);
    set(ax, reg(bp) - 4);
    at(0x4204eb77);
    copy(cx, si);
    at(0x4204eb79);
    push(ax);
    at(0x4204eb7a);
    set(cx, reg(cx) & 0x3ffu);
    logical(reg(cx));
    at(0x4204eb80);
    immediate(0x20000001);
    at(0x4204eb85);
    set(cx, reg(cx) | 0x400u);
    logical(reg(cx));
    at(0x4204eb8b);
    push(cx);
    indirect(0x4204eb8c, 0x421b8df0);
    at(0x4204eb92);
    test(ax);
    at(0x4204eb94);
    if (zero())
        goto unavailable;
    at(0x4204eb96);
    compare_default(*this);
    at(0x4204eb99);
    if (zero())
        goto accept;
    at(0x4204eb9b);
    compare(slot(12), 0);
    at(0x4204eb9f);
    if (zero())
        goto accept;

    // On a different default, compare the full length with the number
    // of leading ASCII letters. The pointer is loaded again for the call.
    at(0x4204eba1);
    set(si, load(reg(di) + 0x50));
    at(0x4204eba4);
    set(cx, reg(si) + 2);
    do {
        at(0x4204eba7);
        part(ax, load(reg(si), 2), 16);
        at(0x4204ebaa);
        add(si, 2);
        at(0x4204ebad);
        logical(word(ax), 16);
        at(0x4204ebb0);
    } while (!zero());
    at(0x4204ebb2);
    push_data(di, 0x50);
    at(0x4204ebb5);
    subtract_start(*this);
    at(0x4204ebb7);
    sar1(si);
    child(0x4204ebb9, 0x4204ec29);
    at(0x4204ebbe);
    pop(cx);
    at(0x4204ebbf);
    clear(cx);
    at(0x4204ebc1);
    compare(reg(ax), reg(si));
    at(0x4204ebc3);
    part(cx, zero() ? 0u : 1u, 8);
    at(0x4204ebc6);
    copy(ax, cx);
    at(0x4204ebc8);
    goto finish;
accept:
    at(0x4204ebca);
    clear(ax);
    at(0x4204ebcc);
    add(ax, 1, true);
    at(0x4204ebcd);
    goto finish;
unavailable:
    at(0x4204ebcf);
    clear(ax);
finish:
    at(0x4204ebd1);
    pop(di);
    at(0x4204ebd2);
    pop(si);
    at(0x4204ebd3);
    leave();
    at(0x4204ebd4);
    ret(call);
}

void NameEngine::legacy_parse_id(const Call& call) const {
    prologue(0x4204ebd5);
    at(0x4204ebda);
    set(dx, slot(8));
    at(0x4204ebdd);
    push(si);
    at(0x4204ebde);
    clear(si);
    at(0x4204ebe0);
    set(cx, load(reg(dx), 2));
    at(0x4204ebe3);
    add(dx, 2);
    at(0x4204ebe6);
    logical(word(cx), 16);
    at(0x4204ebe9);
    if (zero())
        goto finish;
    at(0x4204ebeb);
    push(di);
    at(0x4204ebec);
    immediate(5);
    at(0x4204ebee);
    pop(di);
    do {
        at(0x4204ebef);
        set(ax, reg(cx) - 0x61);
        at(0x4204ebf2);
        cmp16(word(ax), word(di));
        at(0x4204ebf5);
        if (!above()) {
            at(0x4204ebf7);
            add(cx, 0xffd9);
            at(0x4204ebfd);
        } else {
            at(0x4204ebff);
            set(ax, reg(cx) - 0x41);
            at(0x4204ec02);
            cmp16(word(ax), word(di));
            at(0x4204ec05);
            if (!above()) {
                at(0x4204ec07);
                add(cx, 0xfff9);
            }
        }
        // Every nonzero unit contributes to the accumulator. Other units
        // take the same subtraction as '0' through '9', including punctuation.
        at(0x4204ec0d);
        shift_digit(*this);
        at(0x4204ec10);
        set(ax, word(cx));
        at(0x4204ec13);
        add(si, 0u - 0x30);
        at(0x4204ec16);
        set(cx, load(reg(dx), 2));
        at(0x4204ec19);
        add_digit(*this);
        at(0x4204ec1b);
        add(dx, 2);
        at(0x4204ec1e);
        logical(word(cx), 16);
        at(0x4204ec21);
    } while (!zero());
    at(0x4204ec23);
    pop(di);
finish:
    at(0x4204ec24);
    copy(ax, si);
    at(0x4204ec26);
    pop(si);
    at(0x4204ec27);
    pop(bp);
    at(0x4204ec28);
    ret(call);
}

void NameEngine::legacy_prefix(const Call& call) const {
    prologue(0x4204ec29);
    at(0x4204ec2e);
    set(cx, slot(8));
    at(0x4204ec31);
    clear(dx);
    for (;;) {
        at(0x4204ec33);
        set(ax, load(reg(cx), 2));
        at(0x4204ec36);
        add(cx, 2);
        at(0x4204ec39);
        cmp16(word(ax), 0x41);
        at(0x4204ec3d);
        if (flags.read(cf) & cf)
            goto lower;
        at(0x4204ec3f);
        cmp16(word(ax), 0x5a);
        at(0x4204ec43);
        if (!above())
            goto next;
    lower:
        at(0x4204ec45);
        add(ax, 0u - 0x61);
        at(0x4204ec48);
        cmp16(word(ax), 25);
        at(0x4204ec4c);
        if (above())
            break;
    next:
        at(0x4204ec4e);
        add(dx, 1, true);
        at(0x4204ec4f);
    }
    at(0x4204ec51);
    copy(ax, dx);
    at(0x4204ec53);
    pop(bp);
    at(0x4204ec54);
    ret(call);
}
} // namespace fc::text_detail
