#include "names.hpp"

namespace fc::text_detail {
namespace {
bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

void compare_registers(const Integer& m, R lhs, R rhs) {
    const auto left = m.cpu.reg(lhs), right = m.cpu.reg(rhs);
    const U a = left.read(), b = right.read();
    m.compare(a, b);
}

// Capture the register operands before the checked stack or data access.
void compare_local(const Integer& m, U offset, R rhs) {
    const auto frame = m.cpu.reg(bp), right = m.cpu.reg(rhs);
    const U address = frame.read() + offset, value = right.read();
    m.compare(m.load(address, 4, true), value);
}

void compare_absolute(const Integer& m, R lhs, U address) {
    const U value = m.reg(lhs);
    m.compare(value, m.load(address));
}

void compare_source(const Integer& m, U address) {
    const U value = m.reg(si);
    m.compare(m.load(address), value);
}

void compare_year(const NameEngine& m, U address) {
    const U value = m.word(si);
    m.cmp16(m.load(address, 2), value);
}

void scale_time(const Integer& m, R dst, U raw, U scale) {
    const auto product = std::int64_t(std::bit_cast<std::int32_t>(raw)) * scale;
    const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
    m.set(dst, U(product));
    m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | sf | zf});
}

void add_time(const Integer& m, U offset) {
    const auto left = m.cpu.reg(ax), date = m.cpu.reg(bx);
    const U a = left.read(), address = date.read() + offset, b = m.load(address);
    m.set(ax, a + b);
    m.arithmetic(a, b, a + b, true);
}
} // namespace

void NameEngine::daylight_status(const Call& call) const {
    prologue(0x42040a3c);
    at(0x42040a41);
    sub(sp, 0x1c);
    at(0x42040a44);
    push(bx);
    at(0x42040a45);
    push(si);
    at(0x42040a46);
    set(ax, reg(bp) - 4);
    at(0x42040a49);
    clear(si);
    at(0x42040a4b);
    push(ax);
    at(0x42040a4c);
    save(0u - 4, si);
    child(0x42040a4f, 0x42040227);
    at(0x42040a54);
    pop(cx);
    at(0x42040a55);
    test(ax);
    at(0x42040a57);
    if (!zero())
        goto report_error;
    at(0x42040a5d);
    compare_local(*this, 0u - 4, si);
    at(0x42040a60);
    if (zero())
        goto standard;
    at(0x42040a66);
    set(bx, slot(8));
    at(0x42040a69);
    push(di);
    at(0x42040a6a);
    set(di, load(reg(bx) + 0x14));
    at(0x42040a6d);
    compare_absolute(*this, di, 0x424ae330);
    at(0x42040a73);
    if (!zero())
        goto refresh;
    at(0x42040a75);
    compare_absolute(*this, di, 0x424ae33c);
    at(0x42040a7b);
    if (zero())
        goto compare_days;
refresh:
    // Rebuild both transitions if either cached year differs.
    at(0x42040a81);
    compare_source(*this, 0x42528810);
    at(0x42040a87);
    if (zero())
        goto fallback;
    at(0x42040a8d);
    set(cx, load(0x425288b2, 2));
    at(0x42040a94);
    compare_year(*this, 0x425288b0);
    at(0x42040a9b);
    if (!zero())
        goto fixed_start;
    at(0x42040a9d);
    set(bx, load(0x425288b4, 2));
    at(0x42040aa4);
    clear(ax);
    at(0x42040aa6);
    set(dx, load(0x425288b6, 2));
    at(0x42040aad);
    add(ax, 1, true);
    at(0x42040aae);
    save(0u - 0x1c, bx);
    at(0x42040ab1);
    save(0u - 0x18, si);
    at(0x42040ab4);
    goto start_time;
fixed_start:
    at(0x42040ab6);
    set(bx, load(0x425288b6, 2));
    at(0x42040abd);
    copy(ax, si);
    at(0x42040abf);
    copy(dx, si);
    at(0x42040ac1);
    save(0u - 0x1c, si);
    at(0x42040ac4);
    save(0u - 0x18, bx);
start_time:
    at(0x42040ac7);
    set(bx, load(0x425288b8, 2));
    at(0x42040ace);
    save(0u - 0x14, bx);
    at(0x42040ad1);
    set(bx, load(0x425288ba, 2));
    at(0x42040ad8);
    save(0u - 0x10, bx);
    at(0x42040adb);
    set(bx, load(0x425288bc, 2));
    at(0x42040ae2);
    save(0u - 0xc, bx);
    at(0x42040ae5);
    set(bx, load(0x425288be, 2));
    at(0x42040aec);
    push(bx);
    at(0x42040aed);
    push_slot(0u - 0xc);
    at(0x42040af0);
    save(0u - 8, bx);
    at(0x42040af3);
    push_slot(0u - 0x10);
    at(0x42040af6);
    push_slot(0u - 0x14);
    at(0x42040af9);
    push_slot(0u - 0x18);
    at(0x42040afc);
    push_slot(0u - 0x1c);
    at(0x42040aff);
    push(dx);
    at(0x42040b00);
    push(cx);
    at(0x42040b01);
    push(di);
    at(0x42040b02);
    push(ax);
    at(0x42040b03);
    push(si);
    child(0x42040b04, 0x420408f9);
    at(0x42040b09);
    set(bx, load(0x42528864, 2));
    at(0x42040b10);
    add(sp, 0x2c);
    at(0x42040b13);
    set(cx, load(0x4252885e, 2));
    at(0x42040b1a);
    save(0u - 0x10, bx);
    at(0x42040b1d);
    set(bx, load(0x42528866, 2));
    at(0x42040b24);
    save(0u - 0x14, bx);
    at(0x42040b27);
    set(bx, load(0x42528868, 2));
    at(0x42040b2e);
    save(0u - 0x18, bx);
    at(0x42040b31);
    set(bx, load(0x4252886a, 2));
    at(0x42040b38);
    save(0u - 0x1c, bx);
    at(0x42040b3b);
    set(bx, slot(8));
    at(0x42040b3e);
    compare_year(*this, 0x4252885c);
    at(0x42040b45);
    if (!zero())
        goto fixed_end;
    at(0x42040b47);
    set(dx, load(0x42528862, 2));
    at(0x42040b4e);
    clear(ax);
    at(0x42040b50);
    set(di, load(0x42528860, 2));
    at(0x42040b57);
    add(ax, 1, true);
    at(0x42040b58);
    goto end_time;
fixed_end:
    at(0x42040b5a);
    copy(ax, si);
    at(0x42040b5c);
    copy(dx, si);
    at(0x42040b5e);
    copy(di, si);
    at(0x42040b60);
    set(si, load(0x42528862, 2));
end_time:
    at(0x42040b67);
    push_slot(0u - 0x1c);
    at(0x42040b6a);
    push_slot(0u - 0x18);
    at(0x42040b6d);
    push_slot(0u - 0x14);
    at(0x42040b70);
    push_slot(0u - 0x10);
    at(0x42040b73);
    push(si);
    at(0x42040b74);
    push(di);
    at(0x42040b75);
    push(dx);
    at(0x42040b76);
    push(cx);
    at(0x42040b77);
    push_data(bx, 0x14);
    at(0x42040b7a);
    push(ax);
    at(0x42040b7b);
    immediate(1);
    child(0x42040b7d, 0x420408f9);
    at(0x42040b82);
    add(sp, 0x2c);
    at(0x42040b85);
    goto compare_days;
fallback:
    // tm_year counts from 1900. The fallback changes in 2007, and both
    // calls' arguments stay on the stack until the second call returns.
    at(0x42040b87);
    push(si);
    at(0x42040b88);
    push(si);
    at(0x42040b89);
    push(si);
    at(0x42040b8a);
    clear(ax);
    at(0x42040b8c);
    compare(reg(di), 0x6b);
    at(0x42040b8f);
    immediate(2);
    at(0x42040b91);
    push(si);
    at(0x42040b92);
    part(ax, U(!signed_less(*this)), 8);
    at(0x42040b95);
    add(ax, 1, true);
    at(0x42040b96);
    push(si);
    at(0x42040b97);
    push(ax);
    at(0x42040b98);
    clear(ax);
    at(0x42040b9a);
    compare(reg(di), 0x6b);
    at(0x42040b9d);
    part(ax, U(signed_less(*this)), 8);
    at(0x42040ba0);
    add(ax, 3);
    at(0x42040ba3);
    push(ax);
    at(0x42040ba4);
    push(di);
    at(0x42040ba5);
    immediate(1);
    at(0x42040ba7);
    push(si);
    child(0x42040ba8, 0x420408f9);
    at(0x42040bad);
    push(si);
    at(0x42040bae);
    push(si);
    at(0x42040baf);
    clear(ax);
    at(0x42040bb1);
    compare(reg(di), 0x6b);
    at(0x42040bb4);
    push(si);
    at(0x42040bb5);
    immediate(2);
    at(0x42040bb7);
    part(ax, U(signed_less(*this)), 8);
    at(0x42040bba);
    push(si);
    at(0x42040bbb);
    push(si);
    at(0x42040bbc);
    set(ax, reg(ax) * 4 + 1);
    at(0x42040bc3);
    push(ax);
    at(0x42040bc4);
    clear(ax);
    at(0x42040bc6);
    compare(reg(di), 0x6b);
    at(0x42040bc9);
    part(ax, U(!signed_less(*this)), 8);
    at(0x42040bcc);
    add(ax, 0xa);
    at(0x42040bcf);
    push(ax);
    at(0x42040bd0);
    push_data(bx, 0x14);
    at(0x42040bd3);
    immediate(1);
    at(0x42040bd5);
    immediate(1);
    child(0x42040bd7, 0x420408f9);
    at(0x42040bdc);
    add(sp, 0x58);
compare_days:
    at(0x42040bdf);
    set(dx, load(0x424ae334));
    at(0x42040be5);
    set(ax, load(0x424ae340));
    at(0x42040bea);
    set(cx, load(reg(bx) + 0x1c));
    at(0x42040bed);
    pop(di);
    at(0x42040bee);
    compare_registers(*this, dx, ax);
    at(0x42040bf0);
    if (!signed_less(*this))
        goto wraps;
    at(0x42040bf2);
    compare_registers(*this, cx, dx);
    at(0x42040bf4);
    if (signed_less(*this))
        goto standard;
    at(0x42040bf6);
    compare_registers(*this, cx, ax);
    at(0x42040bf8);
    if (!signed_le())
        goto standard;
    at(0x42040bfa);
    compare_registers(*this, cx, dx);
    at(0x42040bfc);
    if (signed_le())
        goto boundary;
    at(0x42040bfe);
    compare_registers(*this, cx, ax);
    at(0x42040c00);
    if (!signed_less(*this))
        goto boundary;
summer:
    at(0x42040c02);
    clear(ax);
    at(0x42040c04);
    add(ax, 1, true);
done:
    at(0x42040c05);
    pop(si);
    at(0x42040c06);
    pop(bx);
    at(0x42040c07);
    leave();
    at(0x42040c08);
    ret(call);
    return;
wraps:
    at(0x42040c09);
    compare_registers(*this, cx, ax);
    at(0x42040c0b);
    if (signed_less(*this))
        goto summer;
    at(0x42040c0d);
    compare_registers(*this, cx, dx);
    at(0x42040c0f);
    if (!signed_le())
        goto summer;
    at(0x42040c11);
    compare_registers(*this, cx, ax);
    at(0x42040c13);
    if (signed_le())
        goto boundary;
    at(0x42040c15);
    compare_registers(*this, cx, dx);
    at(0x42040c17);
    if (signed_less(*this))
        goto standard;
boundary:
    // When the two transition days coincide the start comparison wins.
    at(0x42040c19);
    scale_time(*this, ax, load(reg(bx) + 8), 0x3c);
    at(0x42040c1d);
    add_time(*this, 4);
    at(0x42040c20);
    scale_time(*this, ax, reg(ax), 0x3c);
    at(0x42040c23);
    add_time(*this, 0);
    at(0x42040c25);
    scale_time(*this, si, reg(ax), 0x3e8);
    at(0x42040c2b);
    clear(ax);
    at(0x42040c2d);
    compare_registers(*this, cx, dx);
    at(0x42040c2f);
    if (!zero())
        goto check_end;
    at(0x42040c31);
    compare_absolute(*this, si, 0x424ae338);
    at(0x42040c37);
    part(ax, U(!signed_less(*this)), 8);
    at(0x42040c3a);
    goto done;
check_end:
    at(0x42040c3c);
    compare_absolute(*this, si, 0x424ae344);
    at(0x42040c42);
    part(ax, U(signed_less(*this)), 8);
    at(0x42040c45);
    goto done;
standard:
    at(0x42040c47);
    clear(ax);
    at(0x42040c49);
    goto done;
report_error:
    at(0x42040c4b);
    push(si);
    at(0x42040c4c);
    push(si);
    at(0x42040c4d);
    push(si);
    at(0x42040c4e);
    push(si);
    at(0x42040c4f);
    push(si);
    terminal(0x42040c50, 0x42040c55);
}
} // namespace fc::text_detail
