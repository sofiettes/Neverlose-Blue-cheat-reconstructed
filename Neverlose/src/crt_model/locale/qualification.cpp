#include "names.hpp"

namespace fc::text_detail {
void NameEngine::qualify(const Call& call) const {
    // The thread's scratch block has two input pointers, result bits,
    // and a wide name at +250h. Keep both local slots live across calls.
    prologue(0x4204d9f9);
    at(0x4204d9fe);
    push(cx);
    at(0x4204d9ff);
    push(cx);
    at(0x4204da00);
    push(bx);
    at(0x4204da01);
    push(si);
    at(0x4204da02);
    push(di);
    runtime(0x4204da03, 0x4203dac4);
    at(0x4204da08);
    set(di, slot(8));
    at(0x4204da0b);
    clear(cx);
    at(0x4204da0d);
    save(0u - 8, cx);
    at(0x4204da10);
    set(si, reg(ax) + 0x50);
    at(0x4204da13);
    set(ax, reg(si) + 0x250);
    at(0x4204da19);
    write_from(si, 8, cx);
    at(0x4204da1c);
    write_from(ax, 0, cx, 2);
    at(0x4204da1f);
    set(bx, reg(si) + 4);
    at(0x4204da22);
    save(0u - 4, ax);
    at(0x4204da25);
    set(ax, reg(di) + 0x80);
    at(0x4204da2b);
    write_from(si, 0, di);
    at(0x4204da2d);
    write_from(bx, 0, ax);
    at(0x4204da2f);
    cmp16(load(reg(ax), 2), word(cx));
    at(0x4204da32);
    if (!zero()) {
        at(0x4204da34);
        push(bx);
        at(0x4204da35);
        immediate(0x16);
        at(0x4204da37);
        immediate(0x4216b008);
        child(0x4204da3c, 0x4204dbfe);
        at(0x4204da41);
        add(sp, 12);
        at(0x4204da44);
        clear(cx);
    }
    at(0x4204da46);
    set(ax, load(reg(si)));
    at(0x4204da48);
    push(si);
    at(0x4204da49);
    cmp16(load(reg(ax), 2), word(cx));
    at(0x4204da4c);
    if (zero()) {
        child(0x4204da95, 0x4204e0fd);
    } else {
        at(0x4204da4e);
        set(ax, load(reg(bx)));
        at(0x4204da50);
        cmp16(load(reg(ax), 2), word(cx));
        at(0x4204da53);
        if (!zero()) {
            child(0x4204da55, 0x4204dc6b);
            at(0x4204da5a);
        } else
            child(0x4204da5c, 0x4204dfe5);
        at(0x4204da61);
        clear(ax);
        at(0x4204da63);
        pop(cx);
        at(0x4204da64);
        compare_data_register(si, 8, ax);
        at(0x4204da67);
        if (!zero())
            goto status;
        // A language alias is considered only after the first attempt.
        at(0x4204da69);
        push(si);
        at(0x4204da6a);
        immediate(0x40);
        at(0x4204da6c);
        immediate(0x4216acf8);
        child(0x4204da71, 0x4204dbfe);
        at(0x4204da76);
        add(sp, 12);
        at(0x4204da79);
        test(ax);
        at(0x4204da7b);
        if (zero())
            goto status;
        at(0x4204da7d);
        set(ax, load(reg(bx)));
        at(0x4204da7f);
        clear(cx);
        at(0x4204da81);
        push(si);
        at(0x4204da82);
        cmp16(load(reg(ax), 2), word(cx));
        at(0x4204da85);
        if (!zero()) {
            child(0x4204da87, 0x4204dc6b);
            at(0x4204da8c);
        } else {
            child(0x4204da8e, 0x4204dfe5);
            at(0x4204da93);
        }
    }
    at(0x4204da9a);
    pop(cx);
status:
    at(0x4204da9b);
    clear(bx);
    at(0x4204da9d);
    compare_data_register(si, 8, bx);
    at(0x4204daa0);
    if (zero())
        goto fail;
    at(0x4204daa6);
    test(di);
    at(0x4204daa8);
    if (zero())
        goto named;
    at(0x4204daaa);
    cmp16(load(reg(di), 2), word(bx));
    at(0x4204daad);
    if (!zero())
        goto named;
    at(0x4204daaf);
    cmp16(load(reg(di) + 0x100, 2), word(bx));
    at(0x4204dab6);
    if (!zero())
        goto named;
    indirect(0x4204dab8, 0x421b8d88);
    at(0x4204dabe);
    goto validate;
named:
    at(0x4204dac0);
    set(ax, reg(di) + 0x100);
    at(0x4204dac6);
    negate(di);
    at(0x4204dac8);
    push(si);
    at(0x4204dac9);
    borrow_mask(di);
    at(0x4204dacb);
    set(di, reg(di) & reg(ax));
    logical(reg(di));
    at(0x4204dacd);
    push(di);
    child(0x4204dace, 0x4204e184);
    at(0x4204dad3);
    pop(cx);
    at(0x4204dad4);
    pop(cx);
validate:
    at(0x4204dad5);
    copy(si, ax);
    at(0x4204dad7);
    test(si);
    at(0x4204dad9);
    if (zero())
        goto fail;
    at(0x4204dadf);
    compare(reg(si), 65000);
    at(0x4204dae5);
    if (zero())
        goto fail;
    at(0x4204daeb);
    set(ax, word(si));
    at(0x4204daee);
    push(ax);
    indirect(0x4204daef, 0x421b8eac);
    at(0x4204daf5);
    test(ax);
    at(0x4204daf7);
    if (zero())
        goto fail;
    at(0x4204dafd);
    set(ax, slot(12));
    at(0x4204db00);
    test(ax);
    at(0x4204db02);
    if (!zero()) {
        at(0x4204db04);
        write_from(ax, 0, si);
    }
    at(0x4204db06);
    set(di, slot(16));
    at(0x4204db09);
    test(di);
    at(0x4204db0b);
    if (zero())
        goto success;

    // Fill the optional structured output in the observed order.
    at(0x4204db11);
    set(cx, slot(0u - 4));
    at(0x4204db14);
    set(bx, reg(di) + 0x120);
    at(0x4204db1a);
    clear(ax);
    at(0x4204db1c);
    write_from(bx, 0, ax, 2);
    at(0x4204db1f);
    set(dx, reg(cx) + 2);
    do {
        at(0x4204db22);
        part(ax, load(reg(cx), 2), 16);
        at(0x4204db25);
        add(cx, 2);
        at(0x4204db28);
        cmp16(word(ax), slot(0u - 8, 2));
        at(0x4204db2c);
    } while (!zero());
    at(0x4204db2e);
    sub(cx, reg(dx));
    at(0x4204db30);
    sar1(cx);
    at(0x4204db32);
    set(ax, reg(cx) + 1);
    at(0x4204db35);
    push(ax);
    at(0x4204db36);
    push_slot(0u - 4);
    at(0x4204db39);
    immediate(0x55);
    at(0x4204db3b);
    push(bx);
    child(0x4204db3c, 0x4204d88d);
    at(0x4204db41);
    add(sp, 16);
    at(0x4204db44);
    test(ax);
    at(0x4204db46);
    if (!zero())
        goto invalid;
    at(0x4204db4c);
    immediate(64);
    at(0x4204db4e);
    push(di);
    at(0x4204db4f);
    immediate(0x1001);
    at(0x4204db54);
    push(bx);
    child(0x4204db55, 0x4203fb6a);
    at(0x4204db5a);
    test(ax);
    at(0x4204db5c);
    if (zero())
        goto fail;
    at(0x4204db62);
    immediate(64);
    at(0x4204db64);
    set(bx, reg(di) + 0x80);
    at(0x4204db6a);
    push(bx);
    at(0x4204db6b);
    immediate(0x1002);
    at(0x4204db70);
    set(ax, reg(di) + 0x120);
    at(0x4204db76);
    push(ax);
    child(0x4204db77, 0x4203fb6a);
    at(0x4204db7c);
    test(ax);
    at(0x4204db7e);
    if (zero())
        goto fail;
    at(0x4204db80);
    immediate('_');
    at(0x4204db82);
    push(bx);
    runtime(0x4204db83, 0x42050afc);
    at(0x4204db88);
    pop(cx);
    at(0x4204db89);
    pop(cx);
    at(0x4204db8a);
    test(ax);
    at(0x4204db8c);
    if (!zero())
        goto replace;
    at(0x4204db8e);
    immediate('.');
    at(0x4204db90);
    push(bx);
    runtime(0x4204db91, 0x42050afc);
    at(0x4204db96);
    pop(cx);
    at(0x4204db97);
    pop(cx);
    at(0x4204db98);
    test(ax);
    at(0x4204db9a);
    if (zero())
        goto page;
replace:
    at(0x4204db9c);
    immediate(64);
    at(0x4204db9e);
    push(bx);
    at(0x4204db9f);
    immediate(7);
    at(0x4204dba1);
    set(ax, reg(di) + 0x120);
    at(0x4204dba7);
    push(ax);
    child(0x4204dba8, 0x4203fb6a);
    at(0x4204dbad);
    test(ax);
    at(0x4204dbaf);
    if (zero())
        goto fail;
page:
    at(0x4204dbb1);
    add(di, 0x100);
    at(0x4204dbb7);
    compare(reg(si), 65001);
    at(0x4204dbbd);
    if (!zero())
        goto numeric;
    at(0x4204dbbf);
    immediate(5);
    at(0x4204dbc1);
    immediate(0x421a9e2c);
    at(0x4204dbc6);
    immediate(16);
    at(0x4204dbc8);
    push(di);
    child(0x4204dbc9, 0x4204d88d);
    at(0x4204dbce);
    add(sp, 16);
    at(0x4204dbd1);
    test(ax);
    at(0x4204dbd3);
    if (!zero())
        goto invalid;
success:
    at(0x4204dbd5);
    clear(ax);
    at(0x4204dbd7);
    add(ax, 1, true);
    at(0x4204dbd8);
    goto finish;
numeric:
    at(0x4204dbda);
    immediate(10);
    at(0x4204dbdc);
    immediate(16);
    at(0x4204dbde);
    push(di);
    at(0x4204dbdf);
    push(si);
    child(0x4204dbe0, 0x4204c0b0);
    at(0x4204dbe5);
    add(sp, 16);
    at(0x4204dbe8);
    goto success;
fail:
    at(0x4204dbea);
    clear(ax);
finish:
    at(0x4204dbec);
    pop(di);
    at(0x4204dbed);
    pop(si);
    at(0x4204dbee);
    pop(bx);
    at(0x4204dbef);
    leave();
    at(0x4204dbf0);
    ret(call);
    return;
invalid:
    at(0x4204dbf1);
    clear(ax);
    at(0x4204dbf3);
    push(ax);
    at(0x4204dbf4);
    push(ax);
    at(0x4204dbf5);
    push(ax);
    at(0x4204dbf6);
    push(ax);
    at(0x4204dbf7);
    push(ax);
    terminal(0x4204dbf8, 0x4204dbfd);
}
} // namespace fc::text_detail
