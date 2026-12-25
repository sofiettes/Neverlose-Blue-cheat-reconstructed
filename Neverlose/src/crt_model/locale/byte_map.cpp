#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
constexpr U below(U distance) {
    return 0u - distance;
}

struct ByteMapOps : MoveOps {
    explicit ByteMapOps(const NameEngine& engine) : MoveOps{engine} {}

    void xor_frame(R dst) const {
        const auto value = m.cpu.reg(dst), frame = m.cpu.reg(bp);
        const U a = value.read(), b = frame.read(), result = a ^ b;
        m.set(dst, result);
        m.logical(result);
    }

    void compare_slot(U offset, R rhs) const {
        const auto frame = m.cpu.reg(bp), source = m.cpu.reg(rhs);
        const U address = frame.read() + offset, value = source.read();
        m.compare(m.load(address, 4, true), value);
    }

    void test_slot(U offset, R rhs) const {
        const auto frame = m.cpu.reg(bp), source = m.cpu.reg(rhs);
        const U address = frame.read() + offset, value = source.read();
        m.logical(m.load(address, 4, true) & value);
    }

    void and_register(R dst, R src) const {
        const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
        const U a = left.read(), b = right.read(), value = a & b;
        m.set(dst, value);
        m.logical(value);
    }
};

bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}
} // namespace

void NameEngine::byte_map_entry(const Call& call) const {
    prologue(0x42041043);
    at(0x42041048);
    sub(sp, 0x10);
    at(0x4204104b);
    push_slot(8);
    at(0x4204104e);
    set(cx, reg(bp) - 0x10);
    runtime(0x42041051, 0x4200d7bb);
    at(0x42041056);
    push_slot(0x28);
    at(0x42041059);
    set(ax, reg(bp) - 0xc);
    at(0x4204105c);
    push_slot(0x24);
    at(0x4204105f);
    push_slot(0x20);
    at(0x42041062);
    push_slot(0x1c);
    at(0x42041065);
    push_slot(0x18);
    at(0x42041068);
    push_slot(0x14);
    at(0x4204106b);
    push_slot(0x10);
    at(0x4204106e);
    push_slot(0xc);
    at(0x42041071);
    push(ax);
    child(0x42041072, 0x4204108c);
    at(0x42041077);
    add(sp, 0x24);
    at(0x4204107a);
    cmp_byte(slot(below(4), 1));
    at(0x4204107e);
    if (zero())
        goto done;
    at(0x42041080);
    set(cx, slot(below(0x10)));
    at(0x42041083);
    and_data(reg(cx) + 0x350, 0xfffffffdu);
done:
    at(0x4204108a);
    leave();
    at(0x4204108b);
    ret(call);
}

void NameEngine::byte_map(const Call& call) const {
    const ByteMapOps t{*this};
    prologue(0x4204108c);
    at(0x42041091);
    push(cx);
    at(0x42041092);
    push(cx);
    at(0x42041093);
    set(ax, load(0x42262700));
    at(0x42041098);
    t.xor_frame(ax);
    at(0x4204109a);
    save(below(4), ax);
    at(0x4204109d);
    push(bx);
    at(0x4204109e);
    push(si);
    at(0x4204109f);
    push(di);
    at(0x420410a0);
    set(di, slot(0x18));
    // A positive bound includes the terminating zero only when it is found
    // before the supplied limit. Nonpositive counts pass through unchanged.
    at(0x420410a3);
    test(di);
    at(0x420410a5);
    if (signed_le())
        goto page;
    at(0x420410a7);
    push(di);
    at(0x420410a8);
    push_slot(0x14);
    child(0x420410ab, 0x42025cd3);
    at(0x420410b0);
    pop(cx);
    at(0x420410b1);
    t.compare(ax, di);
    at(0x420410b3);
    pop(cx);
    at(0x420410b4);
    set(di, reg(ax) + 1);
    at(0x420410b7);
    if (signed_less(*this))
        goto page;
    at(0x420410b9);
    copy(di, ax);
page:
    at(0x420410bb);
    set(bx, slot(0x24));
    at(0x420410be);
    test(bx);
    at(0x420410c0);
    if (!zero())
        goto measure;
    at(0x420410c2);
    set(ax, slot(8));
    at(0x420410c5);
    set(ax, load(reg(ax)));
    at(0x420410c7);
    set(bx, load(reg(ax) + 8));
    at(0x420410ca);
    save(0x24, bx);
measure:
    // Only the size query uses the optional strict conversion flag.
    at(0x420410cd);
    clear(ax);
    at(0x420410cf);
    t.compare_slot(0x28, ax);
    at(0x420410d2);
    immediate(0);
    at(0x420410d4);
    immediate(0);
    at(0x420410d6);
    part(ax, U(!zero()), 8);
    at(0x420410d9);
    push(di);
    at(0x420410da);
    push_slot(0x14);
    at(0x420410dd);
    set(ax, reg(ax) * 8 + 1);
    at(0x420410e4);
    push(ax);
    at(0x420410e5);
    push(bx);
    runtime(0x420410e6, 0x4203d8c0);
    at(0x420410eb);
    add(sp, 0x18);
    at(0x420410ee);
    save(below(8), ax);
    at(0x420410f1);
    test(ax);
    at(0x420410f3);
    if (zero())
        goto finish;
    // The doubled word count wraps before the separate header check.
    // The eight-byte header distinguishes the two allocation paths.
    at(0x420410f9);
    t.combine(ax, ax, true);
    at(0x420410fb);
    set(cx, reg(ax) + 8);
    at(0x420410fe);
    t.compare(ax, cx);
    at(0x42041100);
    borrow_mask(ax);
    at(0x42041102);
    t.and_register(ax, cx);
    at(0x42041104);
    if (zero())
        goto no_input;
    at(0x4204110a);
    compare(reg(ax), 0x400);
    at(0x4204110f);
    if (above())
        goto input_heap;
    runtime(0x42041111, 0x41e02c10);
    at(0x42041116);
    copy(si, sp);
    at(0x42041118);
    test(si);
    at(0x4204111a);
    if (zero())
        goto failed;
    at(0x42041120);
    store(reg(si), 0xcccc);
    at(0x42041126);
    goto input_buffer;
input_heap:
    at(0x42041128);
    push(ax);
    runtime(0x42041129, 0x4203d872);
    at(0x4204112e);
    copy(si, ax);
    at(0x42041130);
    pop(cx);
    at(0x42041131);
    test(si);
    at(0x42041133);
    if (zero())
        goto failed;
    at(0x42041139);
    store(reg(si), 0xdddd);
input_buffer:
    at(0x4204113f);
    add(si, 8);
    at(0x42041142);
    test(si);
    at(0x42041144);
    if (zero())
        goto failed;
    at(0x4204114a);
    push_slot(below(8));
    at(0x4204114d);
    push(si);
    at(0x4204114e);
    push(di);
    at(0x4204114f);
    push_slot(0x14);
    at(0x42041152);
    immediate(1);
    at(0x42041154);
    push(bx);
    runtime(0x42041155, 0x4203d8c0);
    at(0x4204115a);
    add(sp, 0x18);
    at(0x4204115d);
    test(ax);
    at(0x4204115f);
    if (zero())
        goto failed;
    at(0x42041165);
    set(di, slot(below(8)));
    at(0x42041168);
    clear(ax);
    at(0x4204116a);
    push(ax);
    at(0x4204116b);
    push(ax);
    at(0x4204116c);
    push(ax);
    at(0x4204116d);
    push(ax);
    at(0x4204116e);
    push(ax);
    at(0x4204116f);
    push(di);
    at(0x42041170);
    push(si);
    at(0x42041171);
    push_slot(0x10);
    at(0x42041174);
    push_slot(0xc);
    child(0x42041177, 0x4203fcad);
    at(0x4204117c);
    copy(bx, ax);
    at(0x4204117e);
    test(bx);
    at(0x42041180);
    if (zero())
        goto failed;
    // Sort keys are already byte sequences. The query result is the
    // required capacity, and a second mapping writes directly to the caller.
    at(0x42041186);
    set(dx, 0x400);
    at(0x4204118b);
    t.test_slot(0x10, dx);
    at(0x4204118e);
    if (zero())
        goto mapped_size;
    at(0x42041190);
    set(ax, slot(0x20));
    at(0x42041193);
    test(ax);
    at(0x42041195);
    if (zero())
        goto release_input;
    at(0x4204119b);
    t.compare(bx, ax);
    at(0x4204119d);
    if (!signed_le())
        goto failed;
    at(0x420411a3);
    clear(cx);
    at(0x420411a5);
    push(cx);
    at(0x420411a6);
    push(cx);
    at(0x420411a7);
    push(cx);
    at(0x420411a8);
    push(ax);
    at(0x420411a9);
    push_slot(0x1c);
    at(0x420411ac);
    push(di);
    at(0x420411ad);
    push(si);
    at(0x420411ae);
    push_slot(0x10);
    at(0x420411b1);
    push_slot(0xc);
    child(0x420411b4, 0x4203fcad);
    at(0x420411b9);
    copy(bx, ax);
    at(0x420411bb);
    test(bx);
    at(0x420411bd);
    if (!zero())
        goto release_input;
    at(0x420411c3);
    goto failed;
mapped_size:
    // Other modes need a second UTF-16 buffer before byte encoding.
    at(0x420411c8);
    set(ax, reg(bx) * 2);
    at(0x420411cb);
    set(cx, reg(ax) + 8);
    at(0x420411ce);
    t.compare(ax, cx);
    at(0x420411d0);
    borrow_mask(ax);
    at(0x420411d2);
    t.and_register(ax, cx);
    at(0x420411d4);
    if (zero())
        goto no_mapping;
    at(0x420411d6);
    t.compare(ax, dx);
    at(0x420411d8);
    if (above())
        goto mapped_heap;
    runtime(0x420411da, 0x41e02c10);
    at(0x420411df);
    copy(di, sp);
    at(0x420411e1);
    test(di);
    at(0x420411e3);
    if (zero())
        goto discard_mapping;
    at(0x420411e5);
    store(reg(di), 0xcccc);
    at(0x420411eb);
    goto mapped_buffer;
mapped_heap:
    at(0x420411ed);
    push(ax);
    runtime(0x420411ee, 0x4203d872);
    at(0x420411f3);
    copy(di, ax);
    at(0x420411f5);
    pop(cx);
    at(0x420411f6);
    test(di);
    at(0x420411f8);
    if (zero())
        goto discard_mapping;
    at(0x420411fa);
    store(reg(di), 0xdddd);
mapped_buffer:
    at(0x42041200);
    add(di, 8);
    at(0x42041203);
    test(di);
    at(0x42041205);
    if (zero())
        goto discard_mapping;
    at(0x42041207);
    clear(ax);
    at(0x42041209);
    push(ax);
    at(0x4204120a);
    push(ax);
    at(0x4204120b);
    push(ax);
    at(0x4204120c);
    push(bx);
    at(0x4204120d);
    push(di);
    at(0x4204120e);
    push_slot(below(8));
    at(0x42041211);
    push(si);
    at(0x42041212);
    push_slot(0x10);
    at(0x42041215);
    push_slot(0xc);
    child(0x42041218, 0x4203fcad);
    at(0x4204121d);
    test(ax);
    at(0x4204121f);
    if (zero())
        goto discard_mapping;
    // Both query and output paths pass the earlier measured count.
    at(0x42041221);
    clear(ax);
    at(0x42041223);
    push(ax);
    at(0x42041224);
    push(ax);
    at(0x42041225);
    t.compare_slot(0x20, ax);
    at(0x42041228);
    if (!zero())
        goto output;
    at(0x4204122a);
    push(ax);
    at(0x4204122b);
    push(ax);
encode:
    at(0x4204122c);
    push(bx);
    at(0x4204122d);
    push(di);
    at(0x4204122e);
    push(ax);
    at(0x4204122f);
    push_slot(0x24);
    child(0x42041232, 0x4203d982);
    at(0x42041237);
    copy(bx, ax);
    at(0x42041239);
    add(sp, 0x20);
    at(0x4204123c);
    test(bx);
    at(0x4204123e);
    if (zero())
        goto discard_mapping;
    at(0x42041240);
    push(di);
    child(0x42041241, 0x41e02c3c);
    at(0x42041246);
    pop(cx);
    at(0x42041247);
    goto release_input;
output:
    at(0x42041249);
    push_slot(0x20);
    at(0x4204124c);
    push_slot(0x1c);
    at(0x4204124f);
    goto encode;
no_mapping:
    at(0x42041251);
    clear(di);
discard_mapping:
    // On failure the mapped buffer is discarded before the input buffer.
    at(0x42041253);
    push(di);
    child(0x42041254, 0x41e02c3c);
    at(0x42041259);
    pop(cx);
    at(0x4204125a);
    goto failed;
no_input:
    at(0x4204125c);
    clear(si);
failed:
    at(0x4204125e);
    clear(bx);
release_input:
    at(0x42041260);
    push(si);
    child(0x42041261, 0x41e02c3c);
    at(0x42041266);
    pop(cx);
    at(0x42041267);
    copy(ax, bx);
finish:
    at(0x42041269);
    set(sp, reg(bp) - 0x14);
    at(0x4204126c);
    pop(di);
    at(0x4204126d);
    pop(si);
    at(0x4204126e);
    pop(bx);
    at(0x4204126f);
    set(cx, slot(below(4)));
    at(0x42041272);
    t.xor_frame(cx);
    runtime(0x42041274, 0x41da7c5c);
    at(0x42041279);
    leave();
    at(0x4204127a);
    ret(call);
}
} // namespace fc::text_detail
