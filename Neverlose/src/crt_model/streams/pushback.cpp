#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
struct PushbackOps : MoveOps {
    explicit PushbackOps(const NameEngine& engine) : MoveOps{engine} {}

    void mark_result() const {
        const U address = m.reg(bp) - 0x1c;
        (void)m.load(address, 4, true);
        m.store(address, full, 4, true);
        m.logical(full);
    }

    void descriptor_page() const {
        const U old = m.reg(cx), value = (old >> 6) | ((0u - (old >> 31)) << 26);
        m.set(cx, value);
        m.flags.apply(
            {cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | ((old >> 5) & 1), af | of});
    }

    void descriptor_offset(R dst) const {
        const auto product = std::int64_t(std::bit_cast<std::int32_t>(m.reg(dx))) * 0x38;
        const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
        m.set(dst, U(product));
        m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | zf | sf});
    }

    void descriptor_record(R dst) const {
        const auto offset = m.cpu.reg(dst), page = m.cpu.reg(cx);
        const U a = offset.read(), address = 0x425288d0 + 4 * page.read(), b = m.load(address);
        m.set(dst, a + b);
        m.arithmetic(a, b, a + b, true);
    }

    void compare_mode() const {
        const U byte = m.low(cx);
        m.arithmetic(byte, 6, (byte - 6) & 255u, false, false, 0x80);
    }

    void compare_byte() const {
        const auto cursor = m.cpu.reg(cx), character = m.cpu.reg(bx);
        const U address = cursor.read(), byte = character.read_masked(255);
        const U saved = m.load(address, 1);
        m.arithmetic(saved, byte, (saved - byte) & 255u, false, false, 0x80);
    }

    // One checked read and write per LOCK instruction. Publish flags after
    // the store succeeds. The virtual backing models a single thread.
    void locked_bits(R base, R source, bool merge) const {
        const auto pointer = m.cpu.reg(base), operand = m.cpu.reg(source);
        const U address = pointer.read(), bits = operand.read(), old = m.load(address);
        const U value = merge ? (old | bits) : (old & bits);
        m.store(address, value);
        m.logical(value);
    }
};
} // namespace

void NameEngine::stream_lock(const Call& call) const {
    prologue(0x4200fbc5);
    at(0x4200fbca);
    set(ax, slot(8));
    at(0x4200fbcd);
    add(ax, 0x20);
    at(0x4200fbd0);
    push(ax);
    indirect(0x4200fbd1, 0x421b8d4c);
    at(0x4200fbd7);
    pop(bp);
    at(0x4200fbd8);
    ret(call);
}

void NameEngine::stream_unlock(const Call& call) const {
    prologue(0x4200fbd9);
    at(0x4200fbde);
    set(ax, slot(8));
    at(0x4200fbe1);
    add(ax, 0x20);
    at(0x4200fbe4);
    push(ax);
    indirect(0x4200fbe5, 0x421b8ec4);
    at(0x4200fbeb);
    pop(bp);
    at(0x4200fbec);
    ret(call);
}

void NameEngine::stream_descriptor(const Call& call) const {
    prologue(0x420278ba);
    at(0x420278bf);
    set(ax, slot(8));
    at(0x420278c2);
    test(ax);
    at(0x420278c4);
    if (!zero())
        goto present;
    runtime(0x420278c6, 0x42026fb4);
    at(0x420278cb);
    store(reg(ax), 0x16);
    child(0x420278d1, 0x42028cdf);
    at(0x420278d6);
    set(ax, full);
    logical(full);
    at(0x420278d9);
    pop(bp);
    at(0x420278da);
    ret(call);
    return;
present:
    at(0x420278db);
    set(ax, load(reg(ax) + 0x10));
    at(0x420278de);
    at(0x420278df);
    pop(bp);
    at(0x420278e0);
    ret(call);
}

void NameEngine::pushback(const Call& call) const {
    const PushbackOps s{*this};
    at(0x42034ce3);
    immediate(0xc);
    at(0x42034ce5);
    immediate(0x42238030);
    LocaleEngine::runtime(0x42034cea, 0x41e02a10);
    at(0x42034cef);
    set(si, slot(0xc));
    at(0x42034cf2);
    test(si);
    at(0x42034cf4);
    if (!zero())
        goto acquire;
    runtime(0x42034cf6, 0x42026fb4);
    at(0x42034cfb);
    store(reg(ax), 0x16);
    child(0x42034d01, 0x42028cdf);
    at(0x42034d06);
    set(ax, full);
    logical(full);
    at(0x42034d09);
    goto restore;
acquire:
    at(0x42034d0b);
    s.mark_result();
    at(0x42034d0f);
    push(si);
    child(0x42034d10, 0x4200fbc5);
    at(0x42034d15);
    pop(cx);
    at(0x42034d16);
    clear_local(0u - 4);
    at(0x42034d1a);
    push(si);
    at(0x42034d1b);
    push_slot(8);
    child(0x42034d1e, 0x42034d56);
    at(0x42034d23);
    pop(cx);
    at(0x42034d24);
    pop(cx);
    at(0x42034d25);
    copy(di, ax);
    at(0x42034d27);
    save(0u - 0x1c, di);
    at(0x42034d2a);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x42034d31, 0x42034d4e);
    at(0x42034d36);
    copy(ax, di);
restore:
    at(0x42034d38);
    set(cx, slot(0u - 0x10));
    at(0x42034d3b);
    cpu.define_exception_chain_head(reg(cx));
    at(0x42034d42);
    pop(cx);
    at(0x42034d43);
    pop(di);
    at(0x42034d44);
    pop(si);
    at(0x42034d45);
    pop(bx);
    at(0x42034d46);
    leave();
    at(0x42034d47);
    ret(call);
}

// The exceptional entry would reload ESI and EDI from the stream and
// saved result slots. The ordinary call enters with both registers live.
void NameEngine::pushback_cleanup(const Call& call) const {
    at(0x42034d4e);
    push(si);
    child(0x42034d4f, 0x4200fbd9);
    at(0x42034d54);
    pop(cx);
    at(0x42034d55);
    ret(call);
}

void NameEngine::pushback_worker(const Call& call) const {
    const PushbackOps s{*this};
    prologue(0x42034d56);
    at(0x42034d5b);
    push(bx);
    at(0x42034d5c);
    push(si);
    at(0x42034d5d);
    set(si, slot(0xc));
    at(0x42034d60);
    push(di);
    at(0x42034d61);
    set(dx, reg(si) + 0xc);
    at(0x42034d64);
    set(ax, load(reg(dx)));
    at(0x42034d66);
    at(0x42034d67);
    s.shift(ax, 0xc);
    at(0x42034d6a);
    logical(low(ax) & 1, 8);
    at(0x42034d6c);
    if (!zero())
        goto check_byte;
    at(0x42034d6e);
    push(si);
    child(0x42034d6f, 0x420278ba);
    at(0x42034d74);
    set(di, 0x424ae348);
    at(0x42034d79);
    pop(cx);
    at(0x42034d7a);
    compare(reg(ax), full);
    at(0x42034d7d);
    if (zero())
        goto special;
    at(0x42034d7f);
    compare(reg(ax), 0xfffffffeu);
    at(0x42034d82);
    if (zero())
        goto special;
    at(0x42034d84);
    copy(dx, ax);
    at(0x42034d86);
    copy(cx, ax);
    at(0x42034d88);
    s.mask(dx, 0x3f);
    at(0x42034d8b);
    s.descriptor_page();
    at(0x42034d8e);
    s.descriptor_offset(bx);
    at(0x42034d91);
    s.descriptor_record(bx);
    at(0x42034d98);
    goto mode;
special:
    at(0x42034d9a);
    copy(cx, ax);
    at(0x42034d9c);
    copy(dx, ax);
    at(0x42034d9e);
    s.descriptor_page();
    at(0x42034da1);
    copy(bx, di);
    at(0x42034da3);
    s.mask(dx, 0x3f);
mode:
    at(0x42034da6);
    cmp_byte(load(reg(bx) + 0x29, 1));
    at(0x42034daa);
    if (!zero())
        goto invalid;
    at(0x42034dac);
    compare(reg(ax), full);
    at(0x42034daf);
    if (zero())
        goto descriptor_flags;
    at(0x42034db1);
    compare(reg(ax), 0xfffffffeu);
    at(0x42034db4);
    if (zero())
        goto descriptor_flags;
    // The second lookup reads the table again before testing flag 1.
    at(0x42034db6);
    s.descriptor_offset(di);
    at(0x42034db9);
    s.descriptor_record(di);
descriptor_flags:
    at(0x42034dc0);
    logical(load(reg(di) + 0x2d, 1) & 1, 8);
    at(0x42034dc4);
    if (zero())
        goto stream_mode;
invalid:
    runtime(0x42034dc6, 0x42026fb4);
    at(0x42034dcb);
    store(reg(ax), 0x16);
    child(0x42034dd1, 0x42028cdf);
failure:
    at(0x42034dd6);
    set(ax, full);
    logical(full);
restore:
    at(0x42034dd9);
    pop(di);
    at(0x42034dda);
    pop(si);
    at(0x42034ddb);
    pop(bx);
    at(0x42034ddc);
    pop(bp);
    at(0x42034ddd);
    ret(call);
    return;
stream_mode:
    at(0x42034dde);
    set(dx, reg(si) + 0xc);
check_byte:
    at(0x42034de1);
    set(bx, slot(8));
    at(0x42034de4);
    compare(reg(bx), full);
    at(0x42034de7);
    if (zero())
        goto failure;
    at(0x42034de9);
    set(ax, load(reg(dx)));
    at(0x42034deb);
    at(0x42034dec);
    set(cx, load(reg(dx)));
    at(0x42034dee);
    at(0x42034def);
    logical(low(ax) & 1, 8);
    at(0x42034df1);
    if (!zero())
        goto ensure_buffer;
    at(0x42034df3);
    s.mask(cx, 6);
    at(0x42034df6);
    s.compare_mode();
    at(0x42034df9);
    if (!zero())
        goto failure;
ensure_buffer:
    at(0x42034dfb);
    compare(load(reg(si) + 4), 0);
    at(0x42034dff);
    if (!zero())
        goto position;
    at(0x42034e01);
    push(si);
    child(0x42034e02, 0x4204c4f2);
    at(0x42034e07);
    pop(cx);
    at(0x42034e08);
    set(dx, reg(si) + 0xc);
position:
    at(0x42034e0b);
    set(ax, load(reg(si)));
    at(0x42034e0d);
    compare_register_data(ax, si, 4);
    at(0x42034e10);
    if (!zero())
        goto retreat;
    at(0x42034e12);
    compare(load(reg(si) + 8), 0);
    at(0x42034e16);
    if (!zero())
        goto failure;
    at(0x42034e18);
    add(ax, 1, true);
    at(0x42034e19);
    write_from(si, 0, ax);
retreat:
    at(0x42034e1b);
    set(ax, load(reg(dx)));
    at(0x42034e1d);
    at(0x42034e1e);
    set(di, load(reg(si)));
    at(0x42034e20);
    s.shift(ax, 0xc);
    at(0x42034e23);
    set(cx, reg(di) - 1);
    at(0x42034e26);
    write_from(si, 0, cx);
    at(0x42034e28);
    logical(low(ax) & 1, 8);
    at(0x42034e2a);
    if (zero())
        goto replace;
    at(0x42034e2c);
    s.compare_byte();
    at(0x42034e2e);
    if (zero())
        goto accept;
    at(0x42034e30);
    write_from(si, 0, di);
    at(0x42034e32);
    goto failure;
replace:
    at(0x42034e34);
    write_from(cx, 0, bx, 1);
accept:
    at(0x42034e36);
    locked_increment(reg(si) + 8, true);
    at(0x42034e39);
    immediate(0xfffffff7u);
    at(0x42034e3b);
    pop(ax);
    at(0x42034e3c);
    s.locked_bits(dx, ax, false);
    at(0x42034e3f);
    clear(ax);
    at(0x42034e41);
    add(ax, 1, true);
    at(0x42034e42);
    s.locked_bits(dx, ax, true);
    at(0x42034e45);
    set(ax, low(bx));
    at(0x42034e48);
    goto restore;
}

void NameEngine::stream_buffer(const Call& call) const {
    const PushbackOps s{*this};
    prologue(0x4204c4f2);
    at(0x4204c4f7);
    locked_increment(0x425282fc, true);
    at(0x4204c4fd);
    push(si);
    at(0x4204c4fe);
    set(si, slot(8));
    at(0x4204c501);
    push(di);
    at(0x4204c502);
    immediate(1);
    at(0x4204c504);
    set(di, 0x1000);
    at(0x4204c509);
    push(di);
    LocaleEngine::runtime(0x4204c50a, 0x42040c56);
    at(0x4204c50f);
    immediate(0);
    at(0x4204c511);
    write_from(si, 4, ax);
    runtime(0x4204c514, 0x4203d838);
    at(0x4204c519);
    add(sp, 0xc);
    at(0x4204c51c);
    set(ax, reg(si) + 0xc);
    at(0x4204c51f);
    compare(load(reg(si) + 4), 0);
    at(0x4204c523);
    if (zero())
        goto fallback;
    at(0x4204c525);
    immediate(0x40);
    at(0x4204c527);
    pop(cx);
    at(0x4204c528);
    s.locked_bits(ax, cx, true);
    at(0x4204c52b);
    goto publish;
fallback:
    at(0x4204c52d);
    set(cx, 0x400);
    at(0x4204c532);
    s.locked_bits(ax, cx, true);
    at(0x4204c535);
    set(ax, reg(si) + 0x14);
    at(0x4204c538);
    immediate(2);
    at(0x4204c53a);
    write_from(si, 4, ax);
    at(0x4204c53d);
    pop(di);
publish:
    at(0x4204c53e);
    write_from(si, 0x18, di);
    at(0x4204c541);
    set(ax, load(reg(si) + 4));
    at(0x4204c544);
    and_data(reg(si) + 8, 0);
    at(0x4204c548);
    pop(di);
    at(0x4204c549);
    write_from(si, 0, ax);
    at(0x4204c54b);
    pop(si);
    at(0x4204c54c);
    pop(bp);
    at(0x4204c54d);
    ret(call);
}
} // namespace fc::text_detail
