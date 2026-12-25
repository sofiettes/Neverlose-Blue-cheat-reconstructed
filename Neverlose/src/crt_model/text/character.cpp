#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
constexpr U below(U distance) {
    return 0u - distance;
}

struct CharacterOps : MoveOps {
    explicit CharacterOps(const NameEngine& engine) : MoveOps{engine} {}

    void mark_count() const {
        // OR with all ones still reads the original count before the store.
        const U address = m.reg(bx);
        (void)m.load(address);
        m.store(address, full);
        m.logical(full);
    }

    void compare_slot(U offset, R rhs) const {
        const auto frame = m.cpu.reg(bp), other = m.cpu.reg(rhs);
        const U address = frame.read() + offset, value = other.read();
        m.compare(m.load(address, 4, true), value);
    }

    void compare_limit() const {
        const auto left = m.cpu.reg(dx), frame = m.cpu.reg(bp);
        const U value = left.read_masked(0xffff), address = frame.read() - 4;
        m.cmp16(value, m.load(address, 2, true));
    }

    void compare_lead() const {
        const auto base = m.cpu.reg(ax), index = m.cpu.reg(cx), source = m.cpu.reg(dx);
        const U address = base.read(), offset = index.read(), value = source.read_masked(0xffff);
        m.cmp16(m.load(address + 2 * offset, 2), value);
    }
};

bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}
} // namespace

void NameEngine::char_string(const Call& call) const {
    prologue(0x420352d2);
    at(0x420352d7);
    sub(sp, 0x28);
    at(0x420352da);
    set(cx, reg(bp) - 0x28);
    at(0x420352dd);
    push(si);
    at(0x420352de);
    immediate(0);
    child(0x420352e0, 0x420103d0);
    at(0x420352e5);
    set(ax, reg(bp) - 0x28);
    at(0x420352e8);
    push(ax);
    at(0x420352e9);
    push_slot(0x10);
    at(0x420352ec);
    push_slot(0xc);
    at(0x420352ef);
    push_slot(8);
    child(0x420352f2, 0x42035347);
    at(0x420352f7);
    add(sp, 0x10);
    at(0x420352fa);
    set(cx, reg(bp) - 0x28);
    at(0x420352fd);
    copy(si, ax);
    child(0x420352ff, 0x42010430);
    at(0x42035304);
    copy(ax, si);
    at(0x42035306);
    pop(si);
    at(0x42035307);
    leave();
    at(0x42035308);
    ret(call);
}

void NameEngine::char_output(const Call& call) const {
    prologue(0x42042ae3);
    at(0x42042ae8);
    sub(sp, 0x28);
    at(0x42042aeb);
    set(cx, reg(bp) - 0x28);
    at(0x42042aee);
    push(si);
    at(0x42042aef);
    immediate(0);
    child(0x42042af1, 0x420103d0);
    at(0x42042af6);
    set(ax, reg(bp) - 0x28);
    at(0x42042af9);
    push(ax);
    at(0x42042afa);
    push_slot(0x14);
    at(0x42042afd);
    push_slot(0x10);
    at(0x42042b00);
    push_slot(0xc);
    at(0x42042b03);
    push_slot(8);
    child(0x42042b06, 0x42042b1d);
    at(0x42042b0b);
    add(sp, 0x14);
    at(0x42042b0e);
    set(cx, reg(bp) - 0x28);
    at(0x42042b11);
    copy(si, ax);
    child(0x42042b13, 0x42010430);
    at(0x42042b18);
    copy(ax, si);
    at(0x42042b1a);
    pop(si);
    at(0x42042b1b);
    leave();
    at(0x42042b1c);
    ret(call);
}

void NameEngine::char_encode(const Call& call) const {
    const CharacterOps t{*this};
    prologue(0x42042b1d);
    at(0x42042b22);
    set(cx, slot(0xc));
    at(0x42042b25);
    sub(sp, 0xc);
    at(0x42042b28);
    set(ax, slot(0x10));
    at(0x42042b2b);
    push(bx);
    at(0x42042b2c);
    push(si);
    at(0x42042b2d);
    push(di);
    // A null destination with nonzero capacity clears the optional count
    // before any locale lookup or capacity validation.
    at(0x42042b2e);
    test(cx);
    at(0x42042b30);
    if (!zero())
        goto initialize;
    at(0x42042b32);
    test(ax);
    at(0x42042b34);
    if (zero())
        goto initialize;
    at(0x42042b36);
    set(ax, slot(8));
    at(0x42042b39);
    test(ax);
    at(0x42042b3b);
    if (zero())
        goto success;
    at(0x42042b41);
    and_data(reg(ax), 0);
    at(0x42042b44);
    goto success;
initialize:
    at(0x42042b49);
    set(bx, slot(8));
    at(0x42042b4c);
    test(bx);
    at(0x42042b4e);
    if (zero())
        goto check_capacity;
    at(0x42042b50);
    t.mark_count();
check_capacity:
    at(0x42042b53);
    set(si, slot(0x18));
    at(0x42042b56);
    clear(di);
    at(0x42042b58);
    compare(reg(ax), 0x7fffffff);
    at(0x42042b5d);
    if (!above())
        goto prepare;
    at(0x42042b5f);
    immediate(0x16);
    at(0x42042b61);
    goto report;
prepare:
    at(0x42042b66);
    cmp_byte(load(reg(si) + 0x14, 1));
    at(0x42042b6a);
    if (!zero())
        goto page;
    at(0x42042b6c);
    copy(cx, si);
    child(0x42042b6e, 0x420104d0);
    at(0x42042b73);
    set(cx, slot(0xc));
    at(0x42042b76);
    set(ax, slot(0x10));
page:
    at(0x42042b79);
    set(dx, load(reg(si) + 0xc));
    at(0x42042b7c);
    set(bx, load(reg(dx) + 8));
    at(0x42042b7f);
    compare(reg(bx), 0xfde9);
    at(0x42042b85);
    save(below(8), bx);
    at(0x42042b88);
    set(bx, slot(8));
    at(0x42042b8b);
    if (!zero())
        goto legacy;
    // Use a fresh eight-byte conversion state. The scalar encoder gets
    // the destination and unit directly, without a capacity argument.
    at(0x42042b8d);
    push(si);
    at(0x42042b8e);
    set(ax, reg(bp) - 0xc);
    at(0x42042b91);
    clear(di);
    at(0x42042b93);
    push(ax);
    at(0x42042b94);
    set(ax, slot(0x14, 2));
    at(0x42042b98);
    push(ax);
    at(0x42042b99);
    push(cx);
    at(0x42042b9a);
    save(below(0xc), di);
    at(0x42042b9d);
    save(below(8), di);
    child(0x42042ba0, 0x42050516);
    at(0x42042ba5);
    add(sp, 0x10);
    at(0x42042ba8);
    test(bx);
    at(0x42042baa);
    if (zero())
        goto check_utf8;
    at(0x42042bac);
    write_from(bx, 0, ax);
check_utf8:
    // The signed comparison also accepts negative encoder sentinels.
    // Preserve the raw count even when the status returned here is zero.
    at(0x42042bae);
    compare(reg(ax), 4);
    at(0x42042bb1);
    if (signed_le())
        goto success;
    at(0x42042bb7);
    cmp_byte(load(reg(si) + 0x1c, 1));
    at(0x42042bbb);
    if (zero())
        goto utf8_result;
    at(0x42042bbd);
    set(di, load(reg(si) + 0x18));
utf8_result:
    at(0x42042bc0);
    copy(ax, di);
    at(0x42042bc2);
    goto finish;
legacy:
    at(0x42042bc4);
    compare_data_register(dx, 0xa8, di);
    at(0x42042bca);
    if (!zero())
        goto convert;
    // The basic locale accepts a single byte. Reject larger units and
    // clear the supplied buffer before recording the error.
    at(0x42042bcc);
    part(dx, slot(0x14, 2), 16);
    at(0x42042bd0);
    store(reg(bp) - 4, 0xff, 4, true);
    at(0x42042bd7);
    t.compare_limit();
    at(0x42042bdb);
    if (!above())
        goto byte;
    at(0x42042bdd);
    test(cx);
    at(0x42042bdf);
    if (zero())
        goto invalid_unit;
    at(0x42042be1);
    test(ax);
    at(0x42042be3);
    if (zero())
        goto invalid_unit;
    at(0x42042be5);
    push(ax);
    at(0x42042be6);
    push(di);
    at(0x42042be7);
    push(cx);
    child(0x42042be8, 0x4200cf20);
    at(0x42042bed);
    add(sp, 0xc);
invalid_unit:
    at(0x42042bf0);
    immediate(0x2a);
    at(0x42042bf2);
    pop(ax);
    at(0x42042bf3);
    write_from(si, 0x18, ax);
    at(0x42042bf6);
    store(reg(si) + 0x1c, 1, 1);
finish:
    at(0x42042bfa);
    pop(di);
    at(0x42042bfb);
    pop(si);
    at(0x42042bfc);
    pop(bx);
    at(0x42042bfd);
    leave();
    at(0x42042bfe);
    ret(call);
    return;
byte:
    at(0x42042bff);
    test(cx);
    at(0x42042c01);
    if (zero())
        goto counted;
    at(0x42042c03);
    test(ax);
    at(0x42042c05);
    if (zero())
        goto range_error;
    at(0x42042c07);
    write_from(cx, 0, dx, 1);
counted:
    at(0x42042c09);
    test(bx);
    at(0x42042c0b);
    if (zero())
        goto success;
    at(0x42042c0d);
    store(reg(bx), 1);
    at(0x42042c13);
    goto success;
convert:
    // A successful conversion can still report use of a default character.
    at(0x42042c15);
    set(dx, reg(bp) - 4);
    at(0x42042c18);
    save(below(4), di);
    at(0x42042c1b);
    push(dx);
    at(0x42042c1c);
    push(di);
    at(0x42042c1d);
    push(ax);
    at(0x42042c1e);
    push(cx);
    at(0x42042c1f);
    immediate(1);
    at(0x42042c21);
    set(ax, reg(bp) + 0x14);
    at(0x42042c24);
    push(ax);
    at(0x42042c25);
    push(di);
    at(0x42042c26);
    push_slot(below(8));
    child(0x42042c29, 0x4203d982);
    at(0x42042c2e);
    add(sp, 0x20);
    at(0x42042c31);
    test(ax);
    at(0x42042c33);
    if (zero())
        goto failed;
    at(0x42042c35);
    t.compare_slot(below(4), di);
    at(0x42042c38);
    if (!zero())
        goto invalid_unit;
    at(0x42042c3a);
    test(bx);
    at(0x42042c3c);
    if (zero())
        goto success;
    at(0x42042c3e);
    write_from(bx, 0, ax);
success:
    at(0x42042c40);
    clear(ax);
    at(0x42042c42);
    goto finish;
failed:
    indirect(0x42042c44, 0x421b8de8);
    at(0x42042c4a);
    compare(reg(ax), 0x7a);
    at(0x42042c4d);
    if (!zero())
        goto invalid_unit;
    at(0x42042c4f);
    set(ax, slot(0xc));
    at(0x42042c52);
    test(ax);
    at(0x42042c54);
    if (zero())
        goto range_error;
    at(0x42042c56);
    t.compare_slot(0x10, di);
    at(0x42042c59);
    if (!above())
        goto range_error;
    at(0x42042c5b);
    push_slot(0x10);
    at(0x42042c5e);
    push(di);
    at(0x42042c5f);
    push(ax);
    child(0x42042c60, 0x4200cf20);
    at(0x42042c65);
    add(sp, 0xc);
range_error:
    at(0x42042c68);
    immediate(0x22);
report:
    at(0x42042c6a);
    pop(bx);
    at(0x42042c6b);
    push(si);
    at(0x42042c6c);
    push(di);
    at(0x42042c6d);
    push(di);
    at(0x42042c6e);
    push(di);
    at(0x42042c6f);
    push(di);
    at(0x42042c70);
    write_from(si, 0x18, bx);
    at(0x42042c73);
    push(di);
    at(0x42042c74);
    store(reg(si) + 0x1c, 1, 1);
    child(0x42042c78, 0x42028e88);
    at(0x42042c7d);
    add(sp, 0x18);
    at(0x42042c80);
    copy(ax, bx);
    at(0x42042c82);
    goto finish;
}

void NameEngine::char_input(const Call& call) const {
    prologue(0x42042c87);
    at(0x42042c8c);
    sub(sp, 0x28);
    at(0x42042c8f);
    set(cx, reg(bp) - 0x28);
    at(0x42042c92);
    push(si);
    at(0x42042c93);
    immediate(0);
    child(0x42042c95, 0x420103d0);
    at(0x42042c9a);
    set(ax, reg(bp) - 0x28);
    at(0x42042c9d);
    push(ax);
    at(0x42042c9e);
    push_slot(0x10);
    at(0x42042ca1);
    push_slot(0xc);
    at(0x42042ca4);
    push_slot(8);
    child(0x42042ca7, 0x42042cf6);
    at(0x42042cac);
    add(sp, 0x10);
    at(0x42042caf);
    set(cx, reg(bp) - 0x28);
    at(0x42042cb2);
    copy(si, ax);
    child(0x42042cb4, 0x42010430);
    at(0x42042cb9);
    copy(ax, si);
    at(0x42042cbb);
    pop(si);
    at(0x42042cbc);
    leave();
    at(0x42042cbd);
    ret(call);
}

void NameEngine::char_input_locale(const Call& call) const {
    prologue(0x42042cbe);
    at(0x42042cc3);
    sub(sp, 0x28);
    at(0x42042cc6);
    set(cx, reg(bp) - 0x28);
    at(0x42042cc9);
    push(si);
    at(0x42042cca);
    push_slot(0x14);
    child(0x42042ccd, 0x420103d0);
    at(0x42042cd2);
    set(ax, reg(bp) - 0x28);
    at(0x42042cd5);
    push(ax);
    at(0x42042cd6);
    push_slot(0x10);
    at(0x42042cd9);
    push_slot(0xc);
    at(0x42042cdc);
    push_slot(8);
    child(0x42042cdf, 0x42042cf6);
    at(0x42042ce4);
    add(sp, 0x10);
    at(0x42042ce7);
    set(cx, reg(bp) - 0x28);
    at(0x42042cea);
    copy(si, ax);
    child(0x42042cec, 0x42010430);
    at(0x42042cf1);
    copy(ax, si);
    at(0x42042cf3);
    pop(si);
    at(0x42042cf4);
    leave();
    at(0x42042cf5);
    ret(call);
}

void NameEngine::char_decode(const Call& call) const {
    const CharacterOps t{*this};
    prologue(0x42042cf6);
    at(0x42042cfb);
    push(cx);
    at(0x42042cfc);
    push(bx);
    at(0x42042cfd);
    push(si);
    at(0x42042cfe);
    push(di);
    at(0x42042cff);
    set(di, slot(0xc));
    at(0x42042d02);
    test(di);
    at(0x42042d04);
    if (zero())
        goto reset;
    at(0x42042d0a);
    set(bx, slot(0x10));
    at(0x42042d0d);
    test(bx);
    at(0x42042d0f);
    if (zero())
        goto reset;
    // An explicit NUL can write the destination. A missing input or zero
    // bound instead clears the persistent conversion state below.
    at(0x42042d15);
    cmp_byte(load(reg(di), 1));
    at(0x42042d18);
    if (!zero())
        goto prepare;
    at(0x42042d1a);
    set(ax, slot(8));
    at(0x42042d1d);
    test(ax);
    at(0x42042d1f);
    if (zero())
        goto empty;
    at(0x42042d25);
    clear(cx);
    at(0x42042d27);
    write_from(ax, 0, cx, 2);
    at(0x42042d2a);
    goto empty;
prepare:
    at(0x42042d2f);
    set(si, slot(0x14));
    at(0x42042d32);
    cmp_byte(load(reg(si) + 0x14, 1));
    at(0x42042d36);
    if (!zero())
        goto page;
    at(0x42042d38);
    copy(cx, si);
    child(0x42042d3a, 0x420104d0);
page:
    at(0x42042d3f);
    set(ax, load(reg(si) + 0xc));
    at(0x42042d42);
    set(cx, load(reg(ax) + 8));
    at(0x42042d45);
    save(below(4), cx);
    at(0x42042d48);
    compare(reg(cx), 0xfde9);
    at(0x42042d4e);
    if (!zero())
        goto legacy;
    // The UTF-8 path shares a persistent state and collapses negative
    // decoder results to the same failure value.
    at(0x42042d50);
    push(si);
    at(0x42042d51);
    immediate(0x42528b0c);
    at(0x42042d56);
    push(bx);
    at(0x42042d57);
    push(di);
    at(0x42042d58);
    push_slot(8);
    child(0x42042d5b, 0x42047444);
    at(0x42042d60);
    add(sp, 0x14);
    at(0x42042d63);
    test(ax);
    at(0x42042d65);
    if (!(flags.read(sf) & sf))
        goto done;
failed:
    at(0x42042d6b);
    set(ax, full);
    logical(full);
    at(0x42042d6e);
    goto done;
legacy:
    at(0x42042d73);
    clear(dx);
    at(0x42042d75);
    compare_data_register(ax, 0xa8, dx);
    at(0x42042d7b);
    if (!zero())
        goto classify;
    at(0x42042d7d);
    set(cx, slot(8));
    at(0x42042d80);
    test(cx);
    at(0x42042d82);
    if (zero())
        goto one;
    at(0x42042d88);
    set(ax, load(reg(di), 1));
    at(0x42042d8b);
    write_from(cx, 0, ax, 2);
    at(0x42042d8e);
    goto one;
classify:
    at(0x42042d90);
    set(cx, load(reg(di), 1));
    at(0x42042d93);
    set(ax, load(reg(ax)));
    at(0x42042d95);
    t.compare_lead();
    at(0x42042d99);
    if (!signed_less(*this))
        goto single;
    at(0x42042d9b);
    set(ax, load(reg(si) + 0xc));
    at(0x42042d9e);
    set(cx, load(reg(ax) + 4));
    at(0x42042da1);
    compare(reg(cx), 1);
    at(0x42042da4);
    if (signed_le())
        goto incomplete;
    at(0x42042da6);
    t.compare(bx, cx);
    at(0x42042da8);
    if (signed_less(*this))
        goto incomplete;
    at(0x42042daa);
    clear(ax);
    at(0x42042dac);
    t.compare_slot(8, ax);
    at(0x42042daf);
    part(ax, U(!zero()), 8);
    at(0x42042db2);
    push(ax);
    at(0x42042db3);
    push_slot(8);
    at(0x42042db6);
    push(cx);
    at(0x42042db7);
    push(di);
    at(0x42042db8);
    immediate(9);
    at(0x42042dba);
    push_slot(below(4));
    runtime(0x42042dbd, 0x4203d8c0);
    at(0x42042dc2);
    add(sp, 0x18);
    at(0x42042dc5);
    test(ax);
    at(0x42042dc7);
    if (!zero())
        goto width;
incomplete:
    // The unsigned width check precedes the second-byte read.
    // A nonzero second byte can still yield the configured width after
    // a failed conversion.
    at(0x42042dc9);
    set(ax, load(reg(si) + 0xc));
    at(0x42042dcc);
    compare_register_data(bx, ax, 4);
    at(0x42042dcf);
    if (flags.read(cf) & cf)
        goto invalid;
    at(0x42042dd1);
    cmp_byte(load(reg(di) + 1, 1));
    at(0x42042dd5);
    if (zero())
        goto invalid;
width:
    at(0x42042dd7);
    set(ax, load(reg(si) + 0xc));
    at(0x42042dda);
    set(ax, load(reg(ax) + 4));
    at(0x42042ddd);
    goto done;
invalid:
    at(0x42042ddf);
    store(reg(si) + 0x1c, 1, 1);
    at(0x42042de3);
    store(reg(si) + 0x18, 0x2a);
    at(0x42042dea);
    goto failed;
single:
    at(0x42042def);
    clear(ax);
    at(0x42042df1);
    t.compare_slot(8, ax);
    at(0x42042df4);
    part(ax, U(!zero()), 8);
    at(0x42042df7);
    push(ax);
    at(0x42042df8);
    push_slot(8);
    at(0x42042dfb);
    immediate(1);
    at(0x42042dfd);
    push(di);
    at(0x42042dfe);
    immediate(9);
    at(0x42042e00);
    push_slot(below(4));
    runtime(0x42042e03, 0x4203d8c0);
    at(0x42042e08);
    add(sp, 0x18);
    at(0x42042e0b);
    test(ax);
    at(0x42042e0d);
    if (zero())
        goto invalid;
one:
    at(0x42042e0f);
    clear(ax);
    at(0x42042e11);
    add(ax, 1, true);
    at(0x42042e12);
    goto done;
reset:
    at(0x42042e14);
    clear(dx);
    at(0x42042e16);
    store(0x42528b0c, reg(dx));
    at(0x42042e1c);
    store(0x42528b10, reg(dx));
empty:
    at(0x42042e22);
    clear(ax);
done:
    at(0x42042e24);
    pop(di);
    at(0x42042e25);
    pop(si);
    at(0x42042e26);
    pop(bx);
    at(0x42042e27);
    leave();
    at(0x42042e28);
    ret(call);
}

void NameEngine::char_unit(const Call& call) const {
    prologue(0x42047444);
    at(0x42047449);
    push(cx);
    at(0x4204744a);
    push_slot(0x18);
    at(0x4204744d);
    set(ax, reg(bp) - 4);
    at(0x42047450);
    push_slot(0x14);
    at(0x42047453);
    push_slot(0x10);
    at(0x42047456);
    push_slot(0xc);
    at(0x42047459);
    push(ax);
    child(0x4204745a, 0x420511c8);
    at(0x4204745f);
    copy(dx, ax);
    at(0x42047461);
    add(sp, 0x14);
    // Only counts zero through four publish a unit. A scalar beyond the
    // BMP becomes the single replacement character.
    at(0x42047464);
    compare(reg(dx), 4);
    at(0x42047467);
    if (above())
        goto done;
    at(0x42047469);
    set(cx, slot(below(4)));
    at(0x4204746c);
    compare(reg(cx), 0xffff);
    at(0x42047472);
    if (!above())
        goto output;
    at(0x42047474);
    set(cx, 0xfffd);
output:
    at(0x42047479);
    set(ax, slot(8));
    at(0x4204747c);
    test(ax);
    at(0x4204747e);
    if (zero())
        goto done;
    at(0x42047480);
    write_from(ax, 0, cx, 2);
done:
    at(0x42047483);
    copy(ax, dx);
    at(0x42047485);
    leave();
    at(0x42047486);
    ret(call);
}
} // namespace fc::text_detail
