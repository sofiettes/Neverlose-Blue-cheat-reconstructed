#include "names.hpp"
#include "division_ops.hpp"

namespace fc::text_detail {
namespace {
using SignedDivisionOps = DivisionOps;

bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}
} // namespace

void NameEngine::signed_quotient(const Call& call) const {
    const SignedDivisionOps op{*this};
    at(0x41da7d50);
    push(di);
    at(0x41da7d51);
    push(si);
    at(0x41da7d52);
    push(bx);
    // EDI counts negative inputs. Replace each negative argument with
    // its magnitude in the caller's stack slots, high word first.
    at(0x41da7d53);
    clear(di);
    at(0x41da7d55);
    set(ax, load(reg(sp) + 20, 4, true));
    at(0x41da7d59);
    op.or_self(ax);
    at(0x41da7d5b);
    if (!signed_less(*this))
        goto divisor;
    at(0x41da7d5d);
    add(di, 1, true);
    at(0x41da7d5e);
    set(dx, load(reg(sp) + 16, 4, true));
    at(0x41da7d62);
    negate(ax);
    at(0x41da7d64);
    negate(dx);
    at(0x41da7d66);
    op.borrow_zero(ax);
    at(0x41da7d69);
    write_from(sp, 20, ax, 4, true);
    at(0x41da7d6d);
    write_from(sp, 16, dx, 4, true);
divisor:
    at(0x41da7d71);
    set(ax, load(reg(sp) + 28, 4, true));
    at(0x41da7d75);
    op.or_self(ax);
    at(0x41da7d77);
    if (!signed_less(*this))
        goto divide;
    at(0x41da7d79);
    add(di, 1, true);
    at(0x41da7d7a);
    set(dx, load(reg(sp) + 24, 4, true));
    at(0x41da7d7e);
    negate(ax);
    at(0x41da7d80);
    negate(dx);
    at(0x41da7d82);
    op.borrow_zero(ax);
    at(0x41da7d85);
    write_from(sp, 28, ax, 4, true);
    at(0x41da7d89);
    write_from(sp, 24, dx, 4, true);
divide:
    at(0x41da7d8d);
    op.or_self(ax);
    at(0x41da7d8f);
    if (!zero())
        goto wide;
    at(0x41da7d91);
    set(cx, load(reg(sp) + 24, 4, true));
    at(0x41da7d95);
    set(ax, load(reg(sp) + 20, 4, true));
    at(0x41da7d99);
    clear(dx);
    at(0x41da7d9b);
    op.divide(cx);
    at(0x41da7d9d);
    copy(bx, ax);
    at(0x41da7d9f);
    set(ax, load(reg(sp) + 16, 4, true));
    at(0x41da7da3);
    op.divide(cx);
    at(0x41da7da5);
    copy(dx, bx);
    at(0x41da7da7);
    goto apply_sign;
wide:
    at(0x41da7da9);
    copy(bx, ax);
    at(0x41da7dab);
    set(cx, load(reg(sp) + 24, 4, true));
    at(0x41da7daf);
    set(dx, load(reg(sp) + 20, 4, true));
    at(0x41da7db3);
    set(ax, load(reg(sp) + 16, 4, true));
    do {
        at(0x41da7db7);
        op.shift_high(bx);
        at(0x41da7db9);
        op.rotate_low(cx);
        at(0x41da7dbb);
        op.shift_high(dx);
        at(0x41da7dbd);
        op.rotate_low(ax);
        at(0x41da7dbf);
        op.or_self(bx);
        at(0x41da7dc1);
    } while (!zero());

    // ESI retains the trial quotient while EDX:EAX receives the product
    // of that quotient and the unshifted divisor.
    at(0x41da7dc3);
    op.divide(cx);
    at(0x41da7dc5);
    copy(si, ax);
    at(0x41da7dc7);
    op.multiply_slot(28);
    at(0x41da7dcb);
    copy(cx, ax);
    at(0x41da7dcd);
    set(ax, load(reg(sp) + 24, 4, true));
    at(0x41da7dd1);
    op.multiply(si);
    at(0x41da7dd3);
    op.add_high();
    at(0x41da7dd5);
    if (flags.read(cf) & cf)
        goto correct;
    at(0x41da7dd7);
    op.compare_slot(dx, 20);
    at(0x41da7ddb);
    if (above())
        goto correct;
    at(0x41da7ddd);
    if (flags.read(cf) & cf)
        goto publish;
    at(0x41da7ddf);
    op.compare_slot(ax, 16);
    at(0x41da7de3);
    if (!above())
        goto publish;
correct:
    at(0x41da7de5);
    sub(si, 1, true);
publish:
    at(0x41da7de6);
    clear(dx);
    at(0x41da7de8);
    copy(ax, si);
apply_sign:
    // Only one negative input requires a two-word negation.
    at(0x41da7dea);
    sub(di, 1, true);
    at(0x41da7deb);
    if (!zero())
        goto finish;
    at(0x41da7ded);
    negate(dx);
    at(0x41da7def);
    negate(ax);
    at(0x41da7df1);
    op.borrow_zero(dx);
finish:
    at(0x41da7df4);
    pop(bx);
    at(0x41da7df5);
    pop(si);
    at(0x41da7df6);
    pop(di);
    at(0x41da7df7);
    ret(call, 16);
}

void NameEngine::signed_remainder(const Call& call) const {
    const SignedDivisionOps op{*this};
    at(0x41e3c480);
    push(bx);
    at(0x41e3c481);
    push(di);
    // Only the dividend contributes to the sign of the remainder.
    at(0x41e3c482);
    clear(di);
    at(0x41e3c484);
    set(ax, load(reg(sp) + 16, 4, true));
    at(0x41e3c488);
    op.or_self(ax);
    at(0x41e3c48a);
    if (!signed_less(*this))
        goto divisor;
    at(0x41e3c48c);
    add(di, 1, true);
    at(0x41e3c48d);
    set(dx, load(reg(sp) + 12, 4, true));
    at(0x41e3c491);
    negate(ax);
    at(0x41e3c493);
    negate(dx);
    at(0x41e3c495);
    op.borrow_zero(ax);
    at(0x41e3c498);
    write_from(sp, 16, ax, 4, true);
    at(0x41e3c49c);
    write_from(sp, 12, dx, 4, true);
divisor:
    at(0x41e3c4a0);
    set(ax, load(reg(sp) + 24, 4, true));
    at(0x41e3c4a4);
    op.or_self(ax);
    at(0x41e3c4a6);
    if (!signed_less(*this))
        goto divide;
    at(0x41e3c4a8);
    set(dx, load(reg(sp) + 20, 4, true));
    at(0x41e3c4ac);
    negate(ax);
    at(0x41e3c4ae);
    negate(dx);
    at(0x41e3c4b0);
    op.borrow_zero(ax);
    at(0x41e3c4b3);
    write_from(sp, 24, ax, 4, true);
    at(0x41e3c4b7);
    write_from(sp, 20, dx, 4, true);
divide:
    at(0x41e3c4bb);
    op.or_self(ax);
    at(0x41e3c4bd);
    if (!zero())
        goto wide;
    at(0x41e3c4bf);
    set(cx, load(reg(sp) + 20, 4, true));
    at(0x41e3c4c3);
    set(ax, load(reg(sp) + 16, 4, true));
    at(0x41e3c4c7);
    clear(dx);
    at(0x41e3c4c9);
    op.divide(cx);
    at(0x41e3c4cb);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x41e3c4cf);
    op.divide(cx);
    at(0x41e3c4d1);
    copy(ax, dx);
    at(0x41e3c4d3);
    clear(dx);
    at(0x41e3c4d5);
    sub(di, 1, true);
    at(0x41e3c4d6);
    if (!(flags.read(sf) & sf))
        goto change_sign;
    at(0x41e3c4d8);
    goto finish;
wide:
    at(0x41e3c4da);
    copy(bx, ax);
    at(0x41e3c4dc);
    set(cx, load(reg(sp) + 20, 4, true));
    at(0x41e3c4e0);
    set(dx, load(reg(sp) + 16, 4, true));
    at(0x41e3c4e4);
    set(ax, load(reg(sp) + 12, 4, true));
    do {
        at(0x41e3c4e8);
        op.shift_high(bx);
        at(0x41e3c4ea);
        op.rotate_low(cx);
        at(0x41e3c4ec);
        op.shift_high(dx);
        at(0x41e3c4ee);
        op.rotate_low(ax);
        at(0x41e3c4f0);
        op.or_self(bx);
        at(0x41e3c4f2);
    } while (!zero());

    at(0x41e3c4f4);
    op.divide(cx);
    at(0x41e3c4f6);
    copy(cx, ax);
    at(0x41e3c4f8);
    op.multiply_slot(24);
    at(0x41e3c4fc);
    op.exchange();
    at(0x41e3c4fd);
    op.multiply_slot(20);
    at(0x41e3c501);
    op.add_high();
    at(0x41e3c503);
    if (flags.read(cf) & cf)
        goto correct;
    at(0x41e3c505);
    op.compare_slot(dx, 16);
    at(0x41e3c509);
    if (above())
        goto correct;
    at(0x41e3c50b);
    if (flags.read(cf) & cf)
        goto difference;
    at(0x41e3c50d);
    op.compare_slot(ax, 12);
    at(0x41e3c511);
    if (!above())
        goto difference;
correct:
    at(0x41e3c513);
    op.subtract_slot(ax, 20);
    at(0x41e3c517);
    op.borrow_slot(dx, 24);
difference:
    // The wide path computes product minus dividend. A negative dividend
    // already has the desired sign here, reversing the earlier JNS choice.
    at(0x41e3c51b);
    op.subtract_slot(ax, 12);
    at(0x41e3c51f);
    op.borrow_slot(dx, 16);
    at(0x41e3c523);
    sub(di, 1, true);
    at(0x41e3c524);
    if (!(flags.read(sf) & sf))
        goto finish;
change_sign:
    at(0x41e3c526);
    negate(dx);
    at(0x41e3c528);
    negate(ax);
    at(0x41e3c52a);
    op.borrow_zero(dx);
finish:
    at(0x41e3c52d);
    pop(di);
    at(0x41e3c52e);
    pop(bx);
    at(0x41e3c52f);
    ret(call, 16);
}
} // namespace fc::text_detail
