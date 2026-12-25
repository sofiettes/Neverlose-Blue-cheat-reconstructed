#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U below(U offset) {
    return 0u - offset;
}

void mix_frame(const Integer& m, R dst) {
    const auto value = m.cpu.reg(dst), frame = m.cpu.reg(bp);
    const U result = value.read() ^ frame.read();
    m.set(dst, result);
    m.logical(result);
}
}

// A zero-initialized temporary is present even on the short release path.
void NameEngine::release_buffer(const Call& call) const {
    prologue(0x4203168a);
    at(0x4203168f);
    push(cx);
    at(0x42031690);
    push_slot(8);
    at(0x42031693);
    store(reg(bp) - 4, 0, 4, true);
    at(0x4203169a);
    set(ax, slot(below(4)));
    runtime(0x4203169d, 0x4203d838);
    at(0x420316a2);
    pop(cx);
    at(0x420316a3);
    leave();
    at(0x420316a4);
    ret(call);
}

void NameEngine::discard_buffer(const Call& call) const {
    at(0x41e02c3c);
    push(bp);
    at(0x41e02c3d);
    copy(bp, sp);
    at(0x41e02c3f);
    set(ax, slot(8));
    at(0x41e02c42);
    test(ax);
    at(0x41e02c44);
    if (!zero()) {
        at(0x41e02c46);
        sub(ax, 8);
        at(0x41e02c49);
        compare(load(reg(ax)), 0xdddd);
        at(0x41e02c4f);
        if (zero()) {
            at(0x41e02c51);
            push(ax);
            child(0x41e02c52, 0x4203168a);
            at(0x41e02c57);
            pop(cx);
        }
    }
    at(0x41e02c58);
    pop(bp);
    at(0x41e02c59);
    ret(call);
}

void NameEngine::find_delimiter(const Call& call) const {
    prologue(0x42035284);
    at(0x42035289);
    set(cx, slot(8));
    at(0x4203528c);
    clear(ax);
    at(0x4203528e);
    push(bx);
    at(0x4203528f);
    push(si);
    at(0x42035290);
    push(di);
    at(0x42035291);
    compare_unit(cx, 0, ax, true);
    at(0x42035294);
    if (zero())
        goto absent;
    at(0x42035296);
    set(dx, slot(12));
    at(0x42035299);
    set(di, load(reg(dx), 2));
    do {
        at(0x4203529c);
        copy(si, dx);
        at(0x4203529e);
        logical(word(di), 16);
        at(0x420352a1);
        if (!zero()) {
            at(0x420352a3);
            set(ax, load(reg(cx), 2));
            at(0x420352a6);
            copy(bx, di);
            do {
                at(0x420352a8);
                const auto sep = cpu.reg(bx), unit = cpu.reg(ax);
                const U left = sep.read_masked(0xffff), right = unit.read_masked(0xffff);
                cmp16(left, right);
                at(0x420352ab);
                if (zero())
                    goto found;
                at(0x420352ad);
                add(si, 2);
                at(0x420352b0);
                set(ax, load(reg(si), 2));
                at(0x420352b3);
                copy(bx, ax);
                at(0x420352b5);
                logical(word(ax), 16);
                // The input is reloaded even when the separator was zero.
                at(0x420352b8);
                set(ax, load(reg(cx), 2));
                at(0x420352bb);
            } while (!zero());
            at(0x420352bd);
            clear(ax);
        }
        at(0x420352bf);
        add(cx, 2);
        at(0x420352c2);
        compare_unit(cx, 0, ax, true);
        at(0x420352c5);
    } while (!zero());
absent:
    at(0x420352c7);
    clear(ax);
    goto finish;
found:
    at(0x420352ce);
    copy(ax, cx);
    at(0x420352d0);
finish:
    at(0x420352c9);
    pop(di);
    at(0x420352ca);
    pop(si);
    at(0x420352cb);
    pop(bx);
    at(0x420352cc);
    pop(bp);
    at(0x420352cd);
    ret(call);
}

void NameEngine::classify_bytes(const Call& call) const {
    prologue(0x42040f42);
    at(0x42040f47);
    sub(sp, 0x1c);
    at(0x42040f4a);
    set(ax, load(0x42262700));
    at(0x42040f4f);
    mix_frame(*this, ax);
    at(0x42040f51);
    save(below(4), ax);
    at(0x42040f54);
    push(bx);
    at(0x42040f55);
    push(si);
    at(0x42040f56);
    push(di);
    at(0x42040f57);
    push_slot(8);
    at(0x42040f5a);
    set(cx, reg(bp) - 0x1c);
    runtime(0x42040f5d, 0x4200d7bb);
    at(0x42040f62);
    set(bx, slot(0x1c));
    at(0x42040f65);
    test(bx);
    at(0x42040f67);
    if (zero()) {
        at(0x42040f69);
        set(ax, slot(below(0x18)));
        at(0x42040f6c);
        set(bx, load(reg(ax) + 8));
    }
    at(0x42040f6f);
    clear(ax);
    at(0x42040f71);
    clear(di);
    at(0x42040f73);
    {
        const auto frame = cpu.reg(bp), zero_value = cpu.reg(ax);
        const U address = frame.read() + 0x20, value = zero_value.read();
        compare(load(address, 4, true), value);
    }
    at(0x42040f76);
    push(di);
    at(0x42040f77);
    push(di);
    at(0x42040f78);
    push_slot(0x14);
    at(0x42040f7b);
    part(ax, U(!zero()), 8);
    at(0x42040f7e);
    push_slot(0x10);
    at(0x42040f81);
    set(ax, reg(ax) * 8 + 1);
    at(0x42040f88);
    push(ax);
    at(0x42040f89);
    push(bx);
    runtime(0x42040f8a, 0x4203d8c0);
    at(0x42040f8f);
    add(sp, 0x18);
    at(0x42040f92);
    save(below(12), ax);
    at(0x42040f95);
    test(ax);
    at(0x42040f97);
    if (zero())
        goto finish;

    // Use the wrapped byte size from ADD, then reject overflow of the
    // separate eight-byte header. The two additions have different guards.
    at(0x42040f9d);
    add(ax, reg(ax));
    at(0x42040f9f);
    save(below(8), ax);
    at(0x42040fa2);
    set(cx, reg(ax) + 8);
    at(0x42040fa5);
    {
        const auto bytes = cpu.reg(ax), size = cpu.reg(cx);
        const U a = bytes.read(), b = size.read();
        compare(a, b);
    }
    at(0x42040fa7);
    borrow_mask(ax);
    at(0x42040fa9);
    {
        const auto mask = cpu.reg(ax), size = cpu.reg(cx);
        const U result = mask.read() & size.read();
        set(ax, result);
        logical(result);
    }
    at(0x42040fab);
    if (zero())
        goto no_buffer;
    at(0x42040fad);
    compare(reg(ax), 0x400);
    at(0x42040fb2);
    if (above()) {
        at(0x42040fc7);
        push(ax);
        runtime(0x42040fc8, 0x4203d872);
        at(0x42040fcd);
        copy(si, ax);
        at(0x42040fcf);
        pop(cx);
        at(0x42040fd0);
        test(si);
        at(0x42040fd2);
        if (zero())
            goto release;
        at(0x42040fd4);
        store(reg(si), 0xdddd);
    } else {
        runtime(0x42040fb4, 0x41e02c10);
        at(0x42040fb9);
        copy(si, sp);
        at(0x42040fbb);
        test(si);
        at(0x42040fbd);
        if (zero())
            goto release;
        at(0x42040fbf);
        store(reg(si), 0xcccc);
        at(0x42040fc5);
    }
    at(0x42040fda);
    add(si, 8);
    at(0x42040fdd);
    test(si);
    at(0x42040fdf);
    if (zero())
        goto release;

    at(0x42040fe1);
    push_slot(below(8));
    at(0x42040fe4);
    push(di);
    at(0x42040fe5);
    push(si);
    runtime(0x42040fe6, 0x4200cf20);
    at(0x42040feb);
    push_slot(below(12));
    at(0x42040fee);
    push(si);
    at(0x42040fef);
    push_slot(0x14);
    at(0x42040ff2);
    push_slot(0x10);
    at(0x42040ff5);
    immediate(1);
    at(0x42040ff7);
    push(bx);
    runtime(0x42040ff8, 0x4203d8c0);
    at(0x42040ffd);
    add(sp, 0x24);
    at(0x42041000);
    test(ax);
    at(0x42041002);
    if (zero())
        goto release;
    at(0x42041004);
    push_slot(0x18);
    at(0x42041007);
    push(ax);
    at(0x42041008);
    push(si);
    at(0x42041009);
    push_slot(0xc);
    indirect(0x4204100c, 0x421b8e28);
    at(0x42041012);
    copy(di, ax);
    at(0x42041014);
    goto release;
no_buffer:
    at(0x42041016);
    copy(si, di);
release:
    at(0x42041018);
    push(si);
    child(0x42041019, 0x41e02c3c);
    at(0x4204101e);
    pop(cx);
finish:
    at(0x4204101f);
    cmp_byte(load(reg(bp) - 0x10, 1, true));
    at(0x42041023);
    if (!zero()) {
        at(0x42041025);
        set(ax, slot(below(0x1c)));
        at(0x42041028);
        and_data(reg(ax) + 0x350, 0xfffffffdu);
    }
    at(0x4204102f);
    copy(ax, di);
    at(0x42041031);
    set(sp, reg(bp) - 0x28);
    at(0x42041034);
    pop(di);
    at(0x42041035);
    pop(si);
    at(0x42041036);
    pop(bx);
    at(0x42041037);
    set(cx, slot(below(4)));
    at(0x4204103a);
    mix_frame(*this, cx);
    runtime(0x4204103c, 0x41da7c5c);
    at(0x42041041);
    leave();
    at(0x42041042);
    ret(call);
}
} // namespace fc::text_detail
