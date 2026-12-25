#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
constexpr U below(U distance) {
    return 0u - distance;
}

struct ByteCaseOps : MoveOps {
    explicit ByteCaseOps(const NameEngine& engine) : MoveOps{engine} {}

    void lookup() const {
        const auto base = m.cpu.reg(ax), index = m.cpu.reg(cx);
        const U address = base.read(), offset = index.read();
        m.set(dx, m.load(address + offset, 1));
    }

    void high_byte() const {
        const U old = m.reg(ax), value = (old >> 8) | ((0u - (old >> 31)) << 24);
        m.set(ax, value);
        m.flags.apply(
            {cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | ((old >> 7) & 1), af | of});
    }

    void compare_lead() const {
        const auto base = m.cpu.reg(ax), index = m.cpu.reg(cx), source = m.cpu.reg(di);
        const U address = base.read(), offset = index.read(), value = source.read_masked(0xffff);
        m.cmp16(m.load(address + 2 * offset, 2), value);
    }

    void shift_byte() const {
        const U old = m.reg(dx), value = old << 8;
        m.set(dx, value);
        m.flags.apply(
            {cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | ((old >> 24) & 1), af | of});
    }

    void merge_bytes() const {
        const auto first = m.cpu.reg(dx), second = m.cpu.reg(ax);
        const U a = first.read(), b = second.read(), value = a | b;
        m.set(dx, value);
        m.logical(value);
    }
};

bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}
} // namespace

void NameEngine::byte_upper_default(const Call& call) const {
    prologue(0x420348b2);
    at(0x420348b7);
    compare(load(0x42528708), 0);
    at(0x420348be);
    if (zero())
        goto ascii;
    at(0x420348c0);
    immediate(0);
    at(0x420348c2);
    push_slot(8);
    child(0x420348c5, 0x42034a10);
    at(0x420348ca);
    pop(cx);
    at(0x420348cb);
    pop(cx);
    at(0x420348cc);
    copy(cx, ax);
    at(0x420348ce);
    goto done;
ascii:
    at(0x420348d0);
    set(cx, slot(8));
    at(0x420348d3);
    set(ax, reg(cx) - 0x61);
    at(0x420348d6);
    compare(reg(ax), 0x19);
    at(0x420348d9);
    if (above())
        goto done;
    at(0x420348db);
    add(cx, 0u - 0x20);
done:
    at(0x420348de);
    copy(ax, cx);
    at(0x420348e0);
    pop(bp);
    at(0x420348e1);
    ret(call);
}

void NameEngine::byte_lower_default(const Call& call) const {
    prologue(0x420348e2);
    at(0x420348e7);
    compare(load(0x42528708), 0);
    at(0x420348ee);
    if (zero())
        goto ascii;
    at(0x420348f0);
    immediate(0);
    at(0x420348f2);
    push_slot(8);
    child(0x420348f5, 0x42034912);
    at(0x420348fa);
    pop(cx);
    at(0x420348fb);
    pop(cx);
    at(0x420348fc);
    copy(cx, ax);
    at(0x420348fe);
    goto done;
ascii:
    at(0x42034900);
    set(cx, slot(8));
    at(0x42034903);
    set(ax, reg(cx) - 0x41);
    at(0x42034906);
    compare(reg(ax), 0x19);
    at(0x42034909);
    if (above())
        goto done;
    at(0x4203490b);
    add(cx, 0x20);
done:
    at(0x4203490e);
    copy(ax, cx);
    at(0x42034910);
    pop(bp);
    at(0x42034911);
    ret(call);
}

void NameEngine::byte_lower_locale(const Call& call) const {
    const ByteCaseOps t{*this};
    prologue(0x42034912);
    at(0x42034917);
    sub(sp, 0x18);
    // EOF returns before the locale is acquired. The one-byte path uses
    // the locale lookup table and preserves the earlier cleanup test.
    at(0x4203491a);
    set(dx, full);
    logical(full);
    at(0x4203491d);
    push(bx);
    at(0x4203491e);
    set(bx, slot(8));
    at(0x42034921);
    t.compare(bx, dx);
    at(0x42034923);
    if (zero())
        goto done;
    at(0x42034929);
    push_slot(0xc);
    at(0x4203492c);
    set(cx, reg(bp) - 0x18);
    runtime(0x4203492f, 0x4200d7bb);
    at(0x42034934);
    compare(reg(bx), 0x100);
    at(0x4203493a);
    if (!(flags.read(cf) & cf))
        goto packed;
    at(0x4203493c);
    cmp_byte(slot(below(0xc), 1));
    at(0x42034940);
    set(ax, slot(below(0x14)));
    at(0x42034943);
    set(cx, low(bx));
    at(0x42034946);
    set(ax, load(reg(ax) + 0x94));
    at(0x4203494c);
    t.lookup();
    at(0x42034950);
    if (zero())
        goto done;
    at(0x42034956);
    set(ax, slot(below(0x18)));
    at(0x42034959);
    and_data(reg(ax) + 0x350, 0xfffffffdu);
    at(0x42034960);
    goto done;
packed:
    // Only a negative classification word marks a valid lead byte.
    at(0x42034965);
    set(dx, slot(below(0x14)));
    at(0x42034968);
    clear(ax);
    at(0x4203496a);
    save(below(2), ax, 1);
    at(0x4203496d);
    compare(load(reg(dx) + 4), 1);
    at(0x42034971);
    if (signed_le())
        goto invalid;
    at(0x42034973);
    copy(ax, bx);
    at(0x42034975);
    t.high_byte();
    at(0x42034978);
    save(below(8), ax);
    at(0x4203497b);
    set(cx, low(ax));
    at(0x4203497e);
    set(ax, load(reg(dx)));
    at(0x42034980);
    push(di);
    at(0x42034981);
    clear(di);
    at(0x42034983);
    t.compare_lead();
    at(0x42034987);
    pop(di);
    at(0x42034988);
    if (!signed_less(*this))
        goto invalid;
    at(0x4203498a);
    set(ax, slot(below(8)));
    at(0x4203498d);
    clear(cx);
    at(0x4203498f);
    immediate(2);
    at(0x42034991);
    save(below(4), ax, 1);
    at(0x42034994);
    save(below(3), bx, 1);
    at(0x42034997);
    pop(ax);
    at(0x42034998);
    goto invoke_map;
invalid:
    // An invalid pair records an error and still maps the low byte.
    runtime(0x4203499a, 0x42026fb4);
    at(0x4203499f);
    clear(cx);
    at(0x420349a1);
    store(reg(ax), 0x2a);
    at(0x420349a7);
    clear(ax);
    at(0x420349a9);
    set(dx, slot(below(0x14)));
    at(0x420349ac);
    add(ax, 1, true);
    at(0x420349ad);
    save(below(4), bx, 1);
    at(0x420349b0);
    save(below(3), cx, 1);
invoke_map:
    at(0x420349b3);
    immediate(1);
    at(0x420349b5);
    save(below(8), cx, 2);
    at(0x420349b9);
    save(below(6), cx, 1);
    at(0x420349bc);
    set(cx, reg(bp) - 8);
    at(0x420349bf);
    push_data(dx, 8);
    at(0x420349c2);
    immediate(3);
    at(0x420349c4);
    push(cx);
    at(0x420349c5);
    push(ax);
    at(0x420349c6);
    set(ax, reg(bp) - 4);
    at(0x420349c9);
    push(ax);
    at(0x420349ca);
    immediate(0x100);
    at(0x420349cf);
    push_data(dx, 0xa8);
    at(0x420349d5);
    set(ax, reg(bp) - 0x14);
    at(0x420349d8);
    push(ax);
    child(0x420349d9, 0x42041043);
    at(0x420349de);
    add(sp, 0x24);
    at(0x420349e1);
    test(ax);
    at(0x420349e3);
    if (!zero())
        goto mapped;
    at(0x420349e5);
    copy(dx, bx);
    at(0x420349e7);
    goto cleanup;
mapped:
    // The first two output bytes form a big-endian value whenever
    // the nonzero result differs from one.
    at(0x420349e9);
    set(dx, slot(below(8), 1));
    at(0x420349ed);
    compare(reg(ax), 1);
    at(0x420349f0);
    if (zero())
        goto cleanup;
    at(0x420349f2);
    set(ax, slot(below(7), 1));
    at(0x420349f6);
    t.shift_byte();
    at(0x420349f9);
    t.merge_bytes();
cleanup:
    at(0x420349fb);
    cmp_byte(slot(below(0xc), 1));
    at(0x420349ff);
    if (zero())
        goto done;
    at(0x42034a01);
    set(cx, slot(below(0x18)));
    at(0x42034a04);
    and_data(reg(cx) + 0x350, 0xfffffffdu);
done:
    at(0x42034a0b);
    copy(ax, dx);
    at(0x42034a0d);
    pop(bx);
    at(0x42034a0e);
    leave();
    at(0x42034a0f);
    ret(call);
}

void NameEngine::byte_upper_locale(const Call& call) const {
    const ByteCaseOps t{*this};
    prologue(0x42034a10);
    at(0x42034a15);
    sub(sp, 0x18);
    at(0x42034a18);
    set(dx, full);
    logical(full);
    at(0x42034a1b);
    push(bx);
    at(0x42034a1c);
    set(bx, slot(8));
    at(0x42034a1f);
    t.compare(bx, dx);
    at(0x42034a21);
    if (zero())
        goto done;
    at(0x42034a27);
    push_slot(0xc);
    at(0x42034a2a);
    set(cx, reg(bp) - 0x18);
    runtime(0x42034a2d, 0x4200d7bb);
    at(0x42034a32);
    compare(reg(bx), 0x100);
    at(0x42034a38);
    if (!(flags.read(cf) & cf))
        goto packed;
    // Uppercase uses the adjacent lookup table at offset 0x98.
    at(0x42034a3a);
    cmp_byte(slot(below(0xc), 1));
    at(0x42034a3e);
    set(ax, slot(below(0x14)));
    at(0x42034a41);
    set(cx, low(bx));
    at(0x42034a44);
    set(ax, load(reg(ax) + 0x98));
    at(0x42034a4a);
    t.lookup();
    at(0x42034a4e);
    if (zero())
        goto done;
    at(0x42034a54);
    set(ax, slot(below(0x18)));
    at(0x42034a57);
    and_data(reg(ax) + 0x350, 0xfffffffdu);
    at(0x42034a5e);
    goto done;
packed:
    // The packed path shares the same lead-byte check as lowercase.
    at(0x42034a63);
    set(dx, slot(below(0x14)));
    at(0x42034a66);
    clear(ax);
    at(0x42034a68);
    save(below(2), ax, 1);
    at(0x42034a6b);
    compare(load(reg(dx) + 4), 1);
    at(0x42034a6f);
    if (signed_le())
        goto invalid;
    at(0x42034a71);
    copy(ax, bx);
    at(0x42034a73);
    t.high_byte();
    at(0x42034a76);
    save(below(8), ax);
    at(0x42034a79);
    set(cx, low(ax));
    at(0x42034a7c);
    set(ax, load(reg(dx)));
    at(0x42034a7e);
    push(di);
    at(0x42034a7f);
    clear(di);
    at(0x42034a81);
    t.compare_lead();
    at(0x42034a85);
    pop(di);
    at(0x42034a86);
    if (!signed_less(*this))
        goto invalid;
    at(0x42034a88);
    set(ax, slot(below(8)));
    at(0x42034a8b);
    clear(cx);
    at(0x42034a8d);
    immediate(2);
    at(0x42034a8f);
    save(below(4), ax, 1);
    at(0x42034a92);
    save(below(3), bx, 1);
    at(0x42034a95);
    pop(ax);
    at(0x42034a96);
    goto invoke_map;
invalid:
    runtime(0x42034a98, 0x42026fb4);
    at(0x42034a9d);
    clear(cx);
    at(0x42034a9f);
    store(reg(ax), 0x2a);
    at(0x42034aa5);
    clear(ax);
    at(0x42034aa7);
    set(dx, slot(below(0x14)));
    at(0x42034aaa);
    add(ax, 1, true);
    at(0x42034aab);
    save(below(4), bx, 1);
    at(0x42034aae);
    save(below(3), cx, 1);
invoke_map:
    // Reserve three output bytes and pass the uppercasing mode to the mapper.
    at(0x42034ab1);
    immediate(1);
    at(0x42034ab3);
    save(below(8), cx, 2);
    at(0x42034ab7);
    save(below(6), cx, 1);
    at(0x42034aba);
    set(cx, reg(bp) - 8);
    at(0x42034abd);
    push_data(dx, 8);
    at(0x42034ac0);
    immediate(3);
    at(0x42034ac2);
    push(cx);
    at(0x42034ac3);
    push(ax);
    at(0x42034ac4);
    set(ax, reg(bp) - 4);
    at(0x42034ac7);
    push(ax);
    at(0x42034ac8);
    immediate(0x200);
    at(0x42034acd);
    push_data(dx, 0xa8);
    at(0x42034ad3);
    set(ax, reg(bp) - 0x14);
    at(0x42034ad6);
    push(ax);
    child(0x42034ad7, 0x42041043);
    at(0x42034adc);
    add(sp, 0x24);
    at(0x42034adf);
    test(ax);
    at(0x42034ae1);
    if (!zero())
        goto mapped;
    at(0x42034ae3);
    copy(dx, bx);
    at(0x42034ae5);
    goto cleanup;
mapped:
    at(0x42034ae7);
    set(dx, slot(below(8), 1));
    at(0x42034aeb);
    compare(reg(ax), 1);
    at(0x42034aee);
    if (zero())
        goto cleanup;
    at(0x42034af0);
    set(ax, slot(below(7), 1));
    at(0x42034af4);
    t.shift_byte();
    at(0x42034af7);
    t.merge_bytes();
cleanup:
    at(0x42034af9);
    cmp_byte(slot(below(0xc), 1));
    at(0x42034afd);
    if (zero())
        goto done;
    at(0x42034aff);
    set(cx, slot(below(0x18)));
    at(0x42034b02);
    and_data(reg(cx) + 0x350, 0xfffffffdu);
done:
    at(0x42034b09);
    copy(ax, dx);
    at(0x42034b0b);
    pop(bx);
    at(0x42034b0c);
    leave();
    at(0x42034b0d);
    ret(call);
}
} // namespace fc::text_detail
