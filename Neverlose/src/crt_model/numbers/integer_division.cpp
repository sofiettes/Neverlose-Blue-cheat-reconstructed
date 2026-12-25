#include "division_ops.hpp"

namespace fc::text_detail {
void NameEngine::remainder64(const Call& call) const {
    const DivisionOps op{*this};
    at(0x41e03110);
    push(bx);
    at(0x41e03111);
    set(ax, load(reg(sp) + 20, 4, true));
    at(0x41e03115);
    op.or_self(ax);
    at(0x41e03117);
    if (!zero())
        goto wide;

    // A one-word divisor admits two DIVs, passing the first remainder
    // as the high half of the second dividend.
    at(0x41e03119);
    set(cx, load(reg(sp) + 16, 4, true));
    at(0x41e0311d);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x41e03121);
    clear(dx);
    at(0x41e03123);
    op.divide(cx);
    at(0x41e03125);
    set(ax, load(reg(sp) + 8, 4, true));
    at(0x41e03129);
    op.divide(cx);
    at(0x41e0312b);
    copy(ax, dx);
    at(0x41e0312d);
    clear(dx);
    at(0x41e0312f);
    goto finish;

wide:
    at(0x41e03131);
    copy(cx, ax);
    at(0x41e03133);
    set(bx, load(reg(sp) + 16, 4, true));
    at(0x41e03137);
    set(dx, load(reg(sp) + 12, 4, true));
    at(0x41e0313b);
    set(ax, load(reg(sp) + 8, 4, true));
    do {
        at(0x41e0313f);
        op.shift_high(cx);
        at(0x41e03141);
        op.rotate_low(bx);
        at(0x41e03143);
        op.shift_high(dx);
        at(0x41e03145);
        op.rotate_low(ax);
        at(0x41e03147);
        op.or_self(cx);
        at(0x41e03149);
    } while (!zero());

    // Multiply the trial quotient by the original divisor. The carry
    // from combining the two partial products must be checked first.
    at(0x41e0314b);
    op.divide(bx);
    at(0x41e0314d);
    copy(cx, ax);
    at(0x41e0314f);
    op.multiply_slot(20);
    at(0x41e03153);
    op.exchange();
    at(0x41e03154);
    op.multiply_slot(16);
    at(0x41e03158);
    op.add_high();
    at(0x41e0315a);
    if (flags.read(cf) & cf)
        goto correct;
    at(0x41e0315c);
    op.compare_slot(dx, 12);
    at(0x41e03160);
    if (above())
        goto correct;
    at(0x41e03162);
    if (flags.read(cf) & cf)
        goto difference;
    at(0x41e03164);
    op.compare_slot(ax, 8);
    at(0x41e03168);
    if (!above())
        goto difference;
correct:
    at(0x41e0316a);
    op.subtract_slot(ax, 16);
    at(0x41e0316e);
    op.borrow_slot(dx, 20);
difference:
    // The product is in EDX:EAX. Subtract the dividend, then negate
    // the two-word difference in the original high/low order.
    at(0x41e03172);
    op.subtract_slot(ax, 8);
    at(0x41e03176);
    op.borrow_slot(dx, 12);
    at(0x41e0317a);
    negate(dx);
    at(0x41e0317c);
    negate(ax);
    at(0x41e0317e);
    op.borrow_zero(dx);
finish:
    at(0x41e03181);
    pop(bx);
    at(0x41e03182);
    ret(call, 16);
}

void NameEngine::quotient64(const Call& call) const {
    const DivisionOps op{*this};
    at(0x41da7e00);
    push(bx);
    at(0x41da7e01);
    push(si);
    at(0x41da7e02);
    set(ax, load(reg(sp) + 24, 4, true));
    at(0x41da7e06);
    op.or_self(ax);
    at(0x41da7e08);
    if (!zero())
        goto wide;
    at(0x41da7e0a);
    set(cx, load(reg(sp) + 20, 4, true));
    at(0x41da7e0e);
    set(ax, load(reg(sp) + 16, 4, true));
    at(0x41da7e12);
    clear(dx);
    at(0x41da7e14);
    op.divide(cx);
    at(0x41da7e16);
    copy(bx, ax);
    at(0x41da7e18);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x41da7e1c);
    op.divide(cx);
    at(0x41da7e1e);
    copy(dx, bx);
    at(0x41da7e20);
    goto finish;

wide:
    // Shift both operands together until the scaled divisor fits EBX.
    at(0x41da7e22);
    copy(cx, ax);
    at(0x41da7e24);
    set(bx, load(reg(sp) + 20, 4, true));
    at(0x41da7e28);
    set(dx, load(reg(sp) + 16, 4, true));
    at(0x41da7e2c);
    set(ax, load(reg(sp) + 12, 4, true));
    do {
        at(0x41da7e30);
        op.shift_high(cx);
        at(0x41da7e32);
        op.rotate_low(bx);
        at(0x41da7e34);
        op.shift_high(dx);
        at(0x41da7e36);
        op.rotate_low(ax);
        at(0x41da7e38);
        op.or_self(cx);
        at(0x41da7e3a);
    } while (!zero());

    // ESI retains the candidate while EDX:EAX receives the product.
    at(0x41da7e3c);
    op.divide(bx);
    at(0x41da7e3e);
    copy(si, ax);
    at(0x41da7e40);
    op.multiply_slot(24);
    at(0x41da7e44);
    copy(cx, ax);
    at(0x41da7e46);
    set(ax, load(reg(sp) + 20, 4, true));
    at(0x41da7e4a);
    op.multiply(si);
    at(0x41da7e4c);
    op.add_high();
    at(0x41da7e4e);
    if (flags.read(cf) & cf)
        goto correct;
    at(0x41da7e50);
    op.compare_slot(dx, 16);
    at(0x41da7e54);
    if (above())
        goto correct;
    at(0x41da7e56);
    if (flags.read(cf) & cf)
        goto publish;
    at(0x41da7e58);
    op.compare_slot(ax, 12);
    at(0x41da7e5c);
    if (!above())
        goto publish;
correct:
    at(0x41da7e5e);
    sub(si, 1, true);
publish:
    at(0x41da7e5f);
    clear(dx);
    at(0x41da7e61);
    copy(ax, si);
finish:
    at(0x41da7e63);
    pop(si);
    at(0x41da7e64);
    pop(bx);
    at(0x41da7e65);
    ret(call, 16);
}
} // namespace fc::text_detail
