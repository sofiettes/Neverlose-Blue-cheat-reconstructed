#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
constexpr U below(U distance) {
    return 0u - distance;
}

struct CaseOps : MoveOps {
    explicit CaseOps(const NameEngine& engine) : MoveOps{engine} {}

    void xor_frame(R dst) const {
        const auto value = m.cpu.reg(dst), frame = m.cpu.reg(bp);
        const U a = value.read(), b = frame.read(), result = a ^ b;
        m.set(dst, result);
        m.logical(result);
    }

    void mark(R base, U bits) const {
        const U address = m.reg(base), value = m.load(address, 1) | bits;
        m.store(address, value, 1);
        m.logical(value, 8);
    }

    void put_input(bool blank) const {
        const auto frame = m.cpu.reg(bp), index = m.cpu.reg(ax);
        const U base = frame.read() - 0x104, offset = index.read();
        m.store(base + offset, blank ? 0x20u : offset & 255u, 1, true);
    }

    U local_element(U distance, U width) const {
        const auto frame = m.cpu.reg(bp), index = m.cpu.reg(cx);
        const U base = frame.read() - distance, offset = index.read() * width;
        return m.load(base + offset, width, true);
    }

    void address(R lhs, R rhs) const {
        const auto left = m.cpu.reg(lhs), right = m.cpu.reg(rhs);
        const U a = left.read(), b = right.read();
        m.set(ax, a + b);
    }

    void add_low() const {
        const auto left = m.cpu.reg(ax), right = m.cpu.reg(dx);
        const U a = left.read_masked(255), b = right.read_masked(255), value = (a + b) & 255;
        m.part(ax, value, 8);
        m.arithmetic(a, b, value, true, false, 0x80);
    }
};
} // namespace

void NameEngine::mb_token(const Call& call) const {
    prologue(0x42041a4d);
    at(0x42041a52);
    set(ax, slot(8));
    at(0x42041a55);
    sub(ax, 0x3a4);
    at(0x42041a5a);
    if (zero())
        goto page_932;
    at(0x42041a5c);
    sub(ax, 4);
    at(0x42041a5f);
    if (zero())
        goto page_936;
    at(0x42041a61);
    sub(ax, 0xd);
    at(0x42041a64);
    if (zero())
        goto page_949;
    at(0x42041a66);
    sub(ax, 1);
    at(0x42041a69);
    if (zero())
        goto page_950;
    at(0x42041a6b);
    clear(ax);
    at(0x42041a6d);
    pop(bp);
    at(0x42041a6e);
    ret(call);
    return;
page_950:
    at(0x42041a6f);
    set(ax, load(0x42165ff0));
    at(0x42041a74);
    pop(bp);
    at(0x42041a75);
    ret(call);
    return;
page_949:
    at(0x42041a76);
    set(ax, load(0x42165fec));
    at(0x42041a7b);
    pop(bp);
    at(0x42041a7c);
    ret(call);
    return;
page_936:
    at(0x42041a7d);
    set(ax, load(0x42165fe8));
    at(0x42041a82);
    pop(bp);
    at(0x42041a83);
    ret(call);
    return;
page_932:
    at(0x42041a84);
    set(ax, load(0x42165fe4));
    at(0x42041a89);
    pop(bp);
    at(0x42041a8a);
    ret(call);
}

void NameEngine::mb_case(const Call& call) const {
    const CaseOps t{*this};
    prologue(0x42041a8b);
    at(0x42041a90);
    sub(sp, 0x720);
    at(0x42041a96);
    set(ax, load(0x42262700));
    at(0x42041a9b);
    t.xor_frame(ax);
    at(0x42041a9d);
    save(below(4), ax);
    at(0x42041aa0);
    push(bx);
    at(0x42041aa1);
    push(si);
    at(0x42041aa2);
    push(di);
    at(0x42041aa3);
    set(di, slot(8));
    at(0x42041aa6);
    compare(load(reg(di) + 4), 0xfde9);
    at(0x42041aad);
    if (zero())
        goto ascii;
    at(0x42041ab3);
    set(ax, reg(bp) - 0x718);
    at(0x42041ab9);
    push(ax);
    at(0x42041aba);
    push_data(di, 4);
    indirect(0x42041abd, 0x421b8d8c);
    at(0x42041ac3);
    test(ax);
    at(0x42041ac5);
    if (zero())
        goto ascii;
    at(0x42041acb);
    clear(bx);
    at(0x42041acd);
    set(si, 0x100);
    at(0x42041ad2);
    copy(ax, bx);
populate:
    // Form the identity row, then replace NUL and lead bytes with spaces.
    at(0x42041ad4);
    t.put_input(false);
    at(0x42041adb);
    add(ax, 1, true);
    at(0x42041adc);
    t.compare(ax, si);
    at(0x42041ade);
    if (flags.read(cf) & cf)
        goto populate;
    at(0x42041ae0);
    part(ax, slot(below(0x712), 1), 8);
    at(0x42041ae6);
    set(cx, reg(bp) - 0x712);
    at(0x42041aec);
    store(reg(bp) - 0x104, 0x20, 1, true);
    at(0x42041af3);
    goto test_range;
read_range:
    at(0x42041af5);
    set(dx, load(reg(cx) + 1, 1));
    at(0x42041af9);
    set(ax, low(ax));
    at(0x42041afc);
    goto bound;
blank:
    at(0x42041afe);
    t.compare(ax, si);
    at(0x42041b00);
    if (!(flags.read(cf) & cf))
        goto next_range;
    at(0x42041b02);
    t.put_input(true);
    at(0x42041b0a);
    add(ax, 1, true);
bound:
    at(0x42041b0b);
    t.compare(ax, dx);
    at(0x42041b0d);
    if (!above())
        goto blank;
next_range:
    at(0x42041b0f);
    add(cx, 2);
    at(0x42041b12);
    part(ax, load(reg(cx), 1), 8);
test_range:
    at(0x42041b14);
    logical(low(ax), 8);
    at(0x42041b16);
    if (!zero())
        goto read_range;
    // Classification and the first mapping share a single stack cleanup.
    // The two mapping replies fill separate byte rows in the virtual frame.
    at(0x42041b18);
    push(bx);
    at(0x42041b19);
    push_data(di, 4);
    at(0x42041b1c);
    set(ax, reg(bp) - 0x704);
    at(0x42041b22);
    push(ax);
    at(0x42041b23);
    push(si);
    at(0x42041b24);
    set(ax, reg(bp) - 0x104);
    at(0x42041b2a);
    push(ax);
    at(0x42041b2b);
    immediate(1);
    at(0x42041b2d);
    push(bx);
    child(0x42041b2e, 0x42040f42);
    at(0x42041b33);
    push(bx);
    at(0x42041b34);
    push_data(di, 4);
    at(0x42041b37);
    set(ax, reg(bp) - 0x204);
    at(0x42041b3d);
    push(si);
    at(0x42041b3e);
    push(ax);
    at(0x42041b3f);
    push(si);
    at(0x42041b40);
    set(ax, reg(bp) - 0x104);
    at(0x42041b46);
    push(ax);
    at(0x42041b47);
    push(si);
    at(0x42041b48);
    push_data(di, 0x21c);
    at(0x42041b4e);
    push(bx);
    bytemap_step(0x42041b4f, 0x42041043);
    at(0x42041b54);
    add(sp, 0x40);
    at(0x42041b57);
    set(ax, reg(bp) - 0x304);
    at(0x42041b5d);
    push(bx);
    at(0x42041b5e);
    push_data(di, 4);
    at(0x42041b61);
    push(si);
    at(0x42041b62);
    push(ax);
    at(0x42041b63);
    push(si);
    at(0x42041b64);
    set(ax, reg(bp) - 0x104);
    at(0x42041b6a);
    push(ax);
    at(0x42041b6b);
    immediate(0x200);
    at(0x42041b70);
    push_data(di, 0x21c);
    at(0x42041b76);
    push(bx);
    bytemap_step(0x42041b77, 0x42041043);
    at(0x42041b7c);
    add(sp, 0x24);
    at(0x42041b7f);
    set(ax, reg(di) + 0x19);
    at(0x42041b82);
    copy(cx, bx);
classify:
    // The first type bit takes precedence if both type bits are present.
    at(0x42041b84);
    set(dx, t.local_element(0x704, 2));
    at(0x42041b8c);
    logical(low(dx) & 1, 8);
    at(0x42041b8f);
    if (zero())
        goto test_lower;
    at(0x42041b91);
    t.mark(ax, 0x10);
    at(0x42041b94);
    part(dx, t.local_element(0x204, 1), 8);
    at(0x42041b9b);
    goto publish;
test_lower:
    at(0x42041b9d);
    logical(low(dx) & 2, 8);
    at(0x42041ba0);
    if (zero())
        goto unmapped;
    at(0x42041ba2);
    t.mark(ax, 0x20);
    at(0x42041ba5);
    part(dx, t.local_element(0x304, 1), 8);
    at(0x42041bac);
    goto publish;
unmapped:
    at(0x42041bae);
    part(dx, low(bx), 8);
publish:
    at(0x42041bb0);
    add(cx, 1, true);
    at(0x42041bb1);
    write_from(ax, 0x100, dx, 1);
    at(0x42041bb7);
    add(ax, 1, true);
    at(0x42041bb8);
    sub(si, 1);
    at(0x42041bbb);
    if (!zero())
        goto classify;
    at(0x42041bbd);
    goto done;
ascii:
    // The fallback tests ASCII ranges by wrapping the virtual address.
    // The low-byte adjustment removes the table base from the mapped byte.
    at(0x42041bbf);
    immediate(0u - 0x5a);
    at(0x42041bc1);
    pop(ax);
    at(0x42041bc2);
    immediate(0u - 0x7a);
    at(0x42041bc4);
    pop(dx);
    at(0x42041bc5);
    t.combine(dx, di, false);
    at(0x42041bc7);
    set(cx, reg(di) + 0x19);
    at(0x42041bca);
    save(below(0x71c), dx);
    at(0x42041bd0);
    t.combine(ax, di, false);
    at(0x42041bd2);
    immediate(0u - 0x19);
    at(0x42041bd4);
    pop(dx);
    at(0x42041bd5);
    t.combine(dx, di, false);
    at(0x42041bd7);
    save(below(0x720), ax);
    at(0x42041bdd);
    set(di, slot(below(0x71c)));
    at(0x42041be3);
    clear(bx);
    at(0x42041be5);
    set(si, 0x100);
ascii_loop:
    at(0x42041bea);
    t.combine(ax, cx, true);
    at(0x42041bec);
    compare(reg(ax), 0x19);
    at(0x42041bef);
    if (above())
        goto ascii_lower;
    at(0x42041bf1);
    t.mark(cx, 0x10);
    at(0x42041bf4);
    set(ax, reg(cx) + 0x20);
    at(0x42041bf7);
    goto fold_offset;
ascii_lower:
    at(0x42041bf9);
    t.address(di, cx);
    at(0x42041bfc);
    compare(reg(ax), 0x19);
    at(0x42041bff);
    if (above())
        goto ascii_unmapped;
    at(0x42041c01);
    t.mark(cx, 0x20);
    at(0x42041c04);
    set(ax, reg(cx) - 0x20);
fold_offset:
    at(0x42041c07);
    t.add_low();
    at(0x42041c09);
    goto ascii_publish;
ascii_unmapped:
    at(0x42041c0b);
    part(ax, low(bx), 8);
ascii_publish:
    at(0x42041c0d);
    write_from(cx, 0x100, ax, 1);
    at(0x42041c13);
    add(cx, 1, true);
    at(0x42041c14);
    t.address(cx, dx);
    at(0x42041c17);
    t.compare(ax, si);
    at(0x42041c19);
    set(ax, slot(below(0x720)));
    at(0x42041c1f);
    if (flags.read(cf) & cf)
        goto ascii_loop;
done:
    at(0x42041c21);
    set(cx, slot(below(4)));
    at(0x42041c24);
    pop(di);
    at(0x42041c25);
    pop(si);
    at(0x42041c26);
    t.xor_frame(cx);
    at(0x42041c28);
    pop(bx);
    runtime(0x42041c29, 0x41da7c5c);
    at(0x42041c2e);
    leave();
    at(0x42041c2f);
    ret(call);
}
} // namespace fc::text_detail
