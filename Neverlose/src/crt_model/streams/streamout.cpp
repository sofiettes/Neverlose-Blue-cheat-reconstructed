#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

struct OutputOps : MoveOps {
    explicit OutputOps(const NameEngine& engine) : MoveOps{engine} {}

    // Publish the count before the sign test. The byte and wide forms use
    // different arithmetic instructions, including different carry rules.
    void subtract_byte(U address) const {
        const U old = m.load(address), value = old - 1;
        m.store(address, value);
        m.arithmetic(old, 1, value, false);
    }

    void add_data(U address, U delta) const {
        const U old = m.load(address), value = old + delta;
        m.store(address, value);
        m.arithmetic(old, delta, value, true);
    }

    void descriptor_page(R dst) const {
        const U old = m.reg(dst), value = (old >> 6) | ((0u - (old >> 31)) << 26);
        m.set(dst, value);
        m.flags.apply(
            {cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | ((old >> 5) & 1), af | of});
    }

    void descriptor_offset(R src) const {
        const auto product = std::int64_t(std::bit_cast<std::int32_t>(m.reg(src))) * 0x38;
        const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
        m.set(cx, U(product));
        m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | zf | sf});
    }

    void descriptor_record() const {
        const auto offset = m.cpu.reg(cx), page = m.cpu.reg(dx);
        const U a = offset.read(), address = 0x425288d0 + 4 * page.read(), b = m.load(address);
        m.set(cx, a + b);
        m.arithmetic(a, b, a + b, true);
    }

    void xor_frame(R dst) const {
        const auto left = m.cpu.reg(dst), frame = m.cpu.reg(bp);
        const U a = left.read(), b = frame.read(), result = a ^ b;
        m.set(dst, result);
        m.logical(result);
    }

    void compare_mode(U expected) const {
        const U byte = m.low(ax);
        m.arithmetic(byte, expected, (byte - expected) & 255u, false, false, 0x80);
    }

    void compare_count() const {
        const auto frame = m.cpu.reg(bp), index = m.cpu.reg(si);
        const U address = frame.read() - 0x10, i = index.read();
        m.compare(m.load(address, 4, true), i);
    }

    void compare_index() const {
        const auto index = m.cpu.reg(si), frame = m.cpu.reg(bp);
        const U i = index.read(), address = frame.read() - 0x10;
        m.compare(i, m.load(address, 4, true));
    }

    void signed_byte() const {
        const auto frame = m.cpu.reg(bp), index = m.cpu.reg(si);
        const U base = frame.read(), i = index.read(), byte = m.load(base + i - 0xc, 1, true);
        m.set(ax, (byte ^ 0x80u) - 0x80u);
    }
};
} // namespace

void NameEngine::stream_byte(const Call& call) const {
    const OutputOps s{*this};
    prologue(0x420310a3);
    at(0x420310a8);
    set(dx, slot(0xc));
    at(0x420310ab);
    s.subtract_byte(reg(dx) + 8);
    at(0x420310af);
    if (!(flags.read(sf) & sf))
        goto buffered;
    at(0x420310b1);
    push_slot(0x10);
    at(0x420310b4);
    push(dx);
    at(0x420310b5);
    push_slot(8);
    runtime(0x420310b8, 0x420498de);
    at(0x420310bd);
    add(sp, 0xc);
    at(0x420310c0);
    pop(bp);
    at(0x420310c1);
    ret(call);
    return;
buffered:
    at(0x420310c2);
    set(ax, load(reg(dx)));
    at(0x420310c4);
    part(cx, slot(8, 1), 8);
    at(0x420310c7);
    write_from(ax, 0, cx, 1);
    at(0x420310c9);
    locked_increment(reg(dx), true);
    at(0x420310cb);
    set(ax, low(cx));
    at(0x420310ce);
    pop(bp);
    at(0x420310cf);
    ret(call);
}

void NameEngine::stream_put(const Call& call) const {
    const OutputOps s{*this};
    at(0x420310d0);
    immediate(0x10);
    at(0x420310d2);
    immediate(0x42237e10);
    LocaleEngine::runtime(0x420310d7, 0x41e02a10);
    at(0x420310dc);
    set(di, slot(0xc));
    at(0x420310df);
    clear(si);
    at(0x420310e1);
    test(di);
    at(0x420310e3);
    if (!zero())
        goto acquire;
    at(0x420310e5);
    set(ax, slot(0x10));
    at(0x420310e8);
    store(reg(ax) + 0x1c, 1, 1);
    at(0x420310ec);
    store(reg(ax) + 0x18, 0x16);
    at(0x420310f3);
    push(ax);
    at(0x420310f4);
    push(si);
    at(0x420310f5);
    push(si);
    at(0x420310f6);
    push(si);
    at(0x420310f7);
    push(si);
    at(0x420310f8);
    push(si);
    child(0x420310f9, 0x42028e88);
    at(0x420310fe);
    add(sp, 0x18);
failure:
    at(0x42031101);
    set(ax, full);
    logical(full);
    at(0x42031104);
    goto restore;
acquire:
    at(0x42031109);
    save(0u - 0x20, si);
    at(0x4203110c);
    push(di);
    child(0x4203110d, 0x4200fbc5);
    at(0x42031112);
    pop(cx);
    at(0x42031113);
    save(0u - 4, si);
    at(0x42031116);
    set(ax, load(reg(di) + 0xc));
    at(0x42031119);
    at(0x4203111a);
    s.shift(ax, 0xc);
    at(0x4203111d);
    logical(low(ax) & 1, 8);
    at(0x4203111f);
    if (!zero())
        goto valid;
    at(0x42031121);
    push(di);
    child(0x42031122, 0x420278ba);
    at(0x42031127);
    pop(cx);
    at(0x42031128);
    compare(reg(ax), full);
    at(0x4203112b);
    if (zero())
        goto special;
    at(0x4203112d);
    compare(reg(ax), 0xfffffffeu);
    at(0x42031130);
    if (zero())
        goto special;
    at(0x42031132);
    copy(dx, ax);
    at(0x42031134);
    s.descriptor_page(dx);
    at(0x42031137);
    copy(bx, ax);
    at(0x42031139);
    s.mask(bx, 0x3f);
    at(0x4203113c);
    s.descriptor_offset(bx);
    at(0x4203113f);
    s.descriptor_record();
    at(0x42031146);
    save(0u - 0x1c, cx);
    at(0x42031149);
    set(cx, 0x424ae348);
    at(0x4203114e);
    goto check_mode;
special:
    at(0x42031150);
    set(cx, 0x424ae348);
    at(0x42031155);
    save(0u - 0x1c, cx);
    at(0x42031158);
    copy(dx, ax);
    at(0x4203115a);
    s.descriptor_page(dx);
    at(0x4203115d);
    copy(bx, ax);
    at(0x4203115f);
    s.mask(bx, 0x3f);
check_mode:
    at(0x42031162);
    set(di, slot(0u - 0x1c));
    at(0x42031165);
    cmp_byte(load(reg(di) + 0x29, 1));
    at(0x42031169);
    set(di, slot(0xc));
    at(0x4203116c);
    if (!zero())
        goto invalid;
    at(0x4203116e);
    compare(reg(ax), full);
    at(0x42031171);
    if (zero())
        goto descriptor_flags;
    at(0x42031173);
    compare(reg(ax), 0xfffffffeu);
    at(0x42031176);
    if (zero())
        goto descriptor_flags;
    at(0x42031178);
    s.descriptor_offset(bx);
    at(0x4203117b);
    s.descriptor_record();
descriptor_flags:
    at(0x42031182);
    logical(load(reg(cx) + 0x2d, 1) & 1, 8);
    at(0x42031186);
    if (zero())
        goto valid;
invalid:
    at(0x42031188);
    copy(ax, si);
    at(0x4203118a);
    goto validated;
valid:
    at(0x4203118c);
    clear(ax);
    at(0x4203118e);
    add(ax, 1, true);
validated:
    at(0x4203118f);
    test(ax);
    at(0x42031191);
    if (!zero())
        goto output;
    at(0x42031193);
    set(ax, slot(0x10));
    at(0x42031196);
    store(reg(ax) + 0x1c, 1, 1);
    at(0x4203119a);
    store(reg(ax) + 0x18, 0x16);
    at(0x420311a1);
    push(ax);
    at(0x420311a2);
    push(si);
    at(0x420311a3);
    push(si);
    at(0x420311a4);
    push(si);
    at(0x420311a5);
    push(si);
    at(0x420311a6);
    push(si);
    child(0x420311a7, 0x42028e88);
    // The supplied service receives three arguments above the six handler arguments.
    at(0x420311ac);
    immediate(0xfffffffeu);
    at(0x420311ae);
    set(ax, reg(bp) - 0x10);
    at(0x420311b1);
    push(ax);
    at(0x420311b2);
    immediate(0x42262700);
    runtime(0x420311b7, 0x4203d600);
    at(0x420311bc);
    add(sp, 0x24);
    at(0x420311bf);
    goto failure;
output:
    at(0x420311c4);
    push_slot(0x10);
    at(0x420311c7);
    push(di);
    at(0x420311c8);
    push_slot(8);
    child(0x420311cb, 0x420310a3);
    at(0x420311d0);
    add(sp, 0xc);
    at(0x420311d3);
    copy(si, ax);
    at(0x420311d5);
    save(0u - 0x20, si);
    at(0x420311d8);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x420311df, 0x420311fc);
    at(0x420311e4);
    copy(ax, si);
restore:
    at(0x420311e6);
    set(cx, slot(0u - 0x10));
    at(0x420311e9);
    cpu.define_exception_chain_head(reg(cx));
    at(0x420311f0);
    pop(cx);
    at(0x420311f1);
    pop(di);
    at(0x420311f2);
    pop(si);
    at(0x420311f3);
    pop(bx);
    at(0x420311f4);
    leave();
    at(0x420311f5);
    ret(call);
}

// The ordinary cleanup enters with the stream in EDI. Exception-only reloads are outside this entry.
void NameEngine::stream_cleanup(const Call& call) const {
    at(0x420311fc);
    push(di);
    child(0x420311fd, 0x4200fbd9);
    at(0x42031202);
    pop(cx);
    at(0x42031203);
    ret(call);
}

void NameEngine::stream_wide(const Call& call) const {
    const OutputOps s{*this};
    prologue(0x42042e3e);
    at(0x42042e43);
    sub(sp, 0x10);
    at(0x42042e46);
    set(ax, load(0x42262700));
    at(0x42042e4b);
    s.xor_frame(ax);
    at(0x42042e4d);
    save(0u - 4, ax);
    at(0x42042e50);
    push(bx);
    at(0x42042e51);
    set(bx, slot(0x10));
    at(0x42042e54);
    push(di);
    at(0x42042e55);
    set(di, slot(0xc));
    at(0x42042e58);
    set(ax, load(reg(di) + 0xc));
    at(0x42042e5b);
    at(0x42042e5c);
    s.shift(ax, 0xc);
    at(0x42042e5f);
    logical(low(ax) & 1, 8);
    at(0x42042e61);
    if (zero())
        goto descriptor;
    at(0x42042e63);
    push(bx);
    at(0x42042e64);
    push(di);
    at(0x42042e65);
    push_slot(8);
    child(0x42042e68, 0x42042f76);
    at(0x42042e6d);
    add(sp, 0xc);
    at(0x42042e70);
    goto finish;
descriptor:
    at(0x42042e75);
    push(si);
    at(0x42042e76);
    push(di);
    child(0x42042e77, 0x420278ba);
    at(0x42042e7c);
    set(si, 0x424ae348);
    at(0x42042e81);
    pop(cx);
    at(0x42042e82);
    compare(reg(ax), full);
    at(0x42042e85);
    if (zero())
        goto special;
    at(0x42042e87);
    push(di);
    child(0x42042e88, 0x420278ba);
    at(0x42042e8d);
    pop(cx);
    at(0x42042e8e);
    compare(reg(ax), 0xfffffffeu);
    at(0x42042e91);
    if (zero())
        goto special;
    // Page and index come from separate descriptor reads.
    at(0x42042e93);
    push(di);
    child(0x42042e94, 0x420278ba);
    at(0x42042e99);
    copy(si, ax);
    at(0x42042e9b);
    push(di);
    at(0x42042e9c);
    s.descriptor_page(si);
    child(0x42042e9f, 0x420278ba);
    at(0x42042ea4);
    pop(cx);
    at(0x42042ea5);
    s.mask(ax, 0x3f);
    at(0x42042ea8);
    pop(cx);
    at(0x42042ea9);
    s.descriptor_offset(ax);
    at(0x42042eac);
    set(ax, load(0x425288d0 + 4 * reg(si)));
    at(0x42042eb3);
    set(si, 0x424ae348);
    at(0x42042eb8);
    s.combine(ax, cx, true);
    at(0x42042eba);
    goto mode;
special:
    at(0x42042ebc);
    copy(ax, si);
mode:
    at(0x42042ebe);
    part(ax, load(reg(ax) + 0x29, 1), 8);
    at(0x42042ec1);
    s.compare_mode(2);
    at(0x42042ec3);
    if (zero())
        goto wide;
    at(0x42042ec9);
    s.compare_mode(1);
    at(0x42042ecb);
    if (zero())
        goto wide;
    at(0x42042ed1);
    push(di);
    child(0x42042ed2, 0x420278ba);
    at(0x42042ed7);
    pop(cx);
    at(0x42042ed8);
    compare(reg(ax), full);
    at(0x42042edb);
    if (zero())
        goto translation;
    at(0x42042edd);
    push(di);
    child(0x42042ede, 0x420278ba);
    at(0x42042ee3);
    pop(cx);
    at(0x42042ee4);
    compare(reg(ax), 0xfffffffeu);
    at(0x42042ee7);
    if (zero())
        goto translation;
    at(0x42042ee9);
    push(di);
    child(0x42042eea, 0x420278ba);
    at(0x42042eef);
    copy(si, ax);
    at(0x42042ef1);
    push(di);
    at(0x42042ef2);
    s.descriptor_page(si);
    child(0x42042ef5, 0x420278ba);
    at(0x42042efa);
    set(si, load(0x425288d0 + 4 * reg(si)));
    at(0x42042f01);
    s.mask(ax, 0x3f);
    at(0x42042f04);
    pop(cx);
    at(0x42042f05);
    pop(cx);
    at(0x42042f06);
    s.descriptor_offset(ax);
    at(0x42042f09);
    s.combine(si, cx, true);
translation:
    at(0x42042f0b);
    cmp_byte(load(reg(si) + 0x28, 1));
    at(0x42042f0f);
    push(bx);
    at(0x42042f10);
    if (!signed_less(*this))
        goto unit;
    at(0x42042f12);
    push_slot(8);
    at(0x42042f15);
    set(ax, reg(bp) - 0xc);
    at(0x42042f18);
    immediate(5);
    at(0x42042f1a);
    push(ax);
    at(0x42042f1b);
    set(ax, reg(bp) - 0x10);
    at(0x42042f1e);
    push(ax);
    child(0x42042f1f, 0x42042b1d);
    at(0x42042f24);
    add(sp, 0x14);
    at(0x42042f27);
    test(ax);
    at(0x42042f29);
    if (!zero())
        goto failure;
    at(0x42042f2b);
    clear(si);
    at(0x42042f2d);
    s.compare_count();
    at(0x42042f30);
    if (signed_le())
        goto success;
emit:
    at(0x42042f32);
    s.signed_byte();
    at(0x42042f37);
    push(bx);
    at(0x42042f38);
    push(di);
    at(0x42042f39);
    push(ax);
    child(0x42042f3a, 0x420310a3);
    at(0x42042f3f);
    add(sp, 0xc);
    at(0x42042f42);
    compare(reg(ax), full);
    at(0x42042f45);
    if (zero())
        goto failure;
    at(0x42042f47);
    add(si, 1, true);
    at(0x42042f48);
    s.compare_index();
    at(0x42042f4b);
    if (signed_less(*this))
        goto emit;
success:
    // Only AX is replaced. EAX retains the high half of the previous result.
    at(0x42042f4d);
    part(ax, slot(8, 2), 16);
    at(0x42042f51);
    goto restore;
failure:
    at(0x42042f53);
    set(ax, 0xffff);
    at(0x42042f58);
    goto restore;
wide:
    at(0x42042f5a);
    push(bx);
unit:
    at(0x42042f5b);
    push(di);
    at(0x42042f5c);
    push_slot(8);
    child(0x42042f5f, 0x42042f76);
    at(0x42042f64);
    add(sp, 0xc);
restore:
    at(0x42042f67);
    pop(si);
finish:
    at(0x42042f68);
    set(cx, slot(0u - 4));
    at(0x42042f6b);
    pop(di);
    at(0x42042f6c);
    s.xor_frame(cx);
    at(0x42042f6e);
    pop(bx);
    runtime(0x42042f6f, 0x41da7c5c);
    at(0x42042f74);
    leave();
    at(0x42042f75);
    ret(call);
}

void NameEngine::stream_unit(const Call& call) const {
    const OutputOps s{*this};
    prologue(0x42042f76);
    at(0x42042f7b);
    set(ax, slot(0xc));
    at(0x42042f7e);
    s.add_data(reg(ax) + 8, 0xfffffffeu);
    at(0x42042f82);
    if (!(flags.read(sf) & sf))
        goto buffered;
    at(0x42042f84);
    push_slot(0x10);
    at(0x42042f87);
    set(ax, slot(8, 2));
    at(0x42042f8b);
    push_slot(0xc);
    at(0x42042f8e);
    push(ax);
    runtime(0x42042f8f, 0x420498e9);
    at(0x42042f94);
    add(sp, 0xc);
    at(0x42042f97);
    pop(bp);
    at(0x42042f98);
    ret(call);
    return;
buffered:
    // The direct store retains the high half of the stream pointer in EAX.
    at(0x42042f99);
    set(dx, slot(0xc));
    at(0x42042f9c);
    part(ax, slot(8, 2), 16);
    at(0x42042fa0);
    set(cx, load(reg(dx)));
    at(0x42042fa2);
    write_from(cx, 0, ax, 2);
    at(0x42042fa5);
    s.add_data(reg(dx), 2);
    at(0x42042fa8);
    pop(bp);
    at(0x42042fa9);
    ret(call);
}
} // namespace fc::text_detail
