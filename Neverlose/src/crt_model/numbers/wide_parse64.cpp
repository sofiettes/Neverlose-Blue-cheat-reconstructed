#include "names.hpp"

namespace fc::text_detail {
namespace byte_parser {
bool signed_less(const Integer&);
void compare_registers(const Integer&, R, R);
void merge_registers(const Integer&, R, R);
void shift_overflow(const Integer&, R);
void merge_slot(const Integer&, U, R);
} // namespace byte_parser

namespace {
struct WideInteger final : NameEngine {
    bool below() const {
        return (flags.read(cf) & cf) != 0;
    }

    void merge(R dst, U bits) const {
        set(dst, reg(dst) | bits);
        logical(reg(dst));
    }

    void compare_state() const {
        const auto address = cpu.reg(cx), source = cpu.reg(bx);
        const U base = address.read(), value = source.read_masked(255);
        const U ready = load(base + 20, 1);
        arithmetic(ready, value, (ready - value) & 255u, false, false, 0x80);
    }

    void compare_local(R source, U offset, bool memory_first = false) const {
        const auto frame = cpu.reg(bp), operand = cpu.reg(source);
        const U address = frame.read() + offset, value = operand.read();
        const U saved = load(address, 4, true);
        if (memory_first)
            compare(saved, value);
        else
            compare(value, saved);
    }

    void adc(R dst, U rhs) const {
        const U carry = flags.read(cf) & cf, lhs = reg(dst), sum = lhs + rhs + carry;
        U bits = value_flags(sum, 0x80000000u) | ((lhs ^ rhs ^ sum) & af);
        if (sum < lhs || (sum == lhs && carry))
            bits |= cf;
        if (~(lhs ^ rhs) & (lhs ^ sum) & 0x80000000u)
            bits |= of;
        set(dst, sum);
        flags.apply({all, bits, 0});
    }

    void convert() const {
        using namespace byte_parser;
        child(0x4202d584, 0x42019a2a);
        at(0x4202d589);
        logical(low(ax), 8);
        at(0x4202d58b);
        if (zero())
            goto invalid_input;
        at(0x4202d58d);
        set(di, slot(20));
        at(0x4202d590);
        test(di);
        at(0x4202d592);
        if (zero())
            goto begin;
        at(0x4202d594);
        compare(reg(di), 2);
        at(0x4202d597);
        if (signed_less(*this))
            goto invalid_base;
        at(0x4202d599);
        compare(reg(di), 36);
        at(0x4202d59c);
        if (signed_le())
            goto begin;
    invalid_base:
        at(0x4202d59e);
        set(ax, slot(8));
        at(0x4202d5a1);
        push(ax);
        at(0x4202d5a2);
        store(reg(ax) + 28, 1, 1);
        at(0x4202d5a6);
        store(reg(ax) + 24, 22);
        at(0x4202d5ad);
        clear(ax);
        at(0x4202d5af);
        push(ax);
        at(0x4202d5b0);
        push(ax);
        at(0x4202d5b1);
        push(ax);
        at(0x4202d5b2);
        push(ax);
        at(0x4202d5b3);
        push(ax);
        child(0x4202d5b4, 0x42028e88);
        at(0x4202d5b9);
        add(sp, 24);
    invalid_input:
        at(0x4202d5bc);
        set(cx, slot(16));
        at(0x4202d5bf);
        test(cx);
        at(0x4202d5c1);
        if (zero())
            goto no_value;
        at(0x4202d5c7);
        set(ax, slot(12));
        at(0x4202d5ca);
        write_from(cx, 0, ax);
        at(0x4202d5cc);
        goto no_value;
    begin:
        leading();
        bounds();
        prefix();
        accumulate();

        // The rejected unit belongs to the caller. If the digit loop never
        // accepted anything, the stop position goes back to the original input.
        at(0x4202db57);
        push(si);
        at(0x4202db58);
        set(cx, reg(bp) + 12);
        child(0x4202db5b, 0x42019a45);
        at(0x4202db60);
        set(ax, slot(0u - 4));
        at(0x4202db63);
        logical(low(ax) & 8, 8);
        at(0x4202db65);
        if (!zero())
            return finish_value();
        at(0x4202db67);
        set(ax, slot(16));
        at(0x4202db6a);
        test(ax);
        at(0x4202db6c);
        if (zero())
            goto no_value;
        at(0x4202db6e);
        set(cx, slot(0u - 0xa0));
        at(0x4202db74);
        write_from(ax, 0, cx);
    no_value:
        at(0x4202db76);
        clear(ax);
        at(0x4202db78);
        clear(dx);
        at(0x4202db7a);
    }

    void leading() const {
        at(0x4202d5d1);
        set(ax, slot(12));
        at(0x4202d5d4);
        clear(bx);
        at(0x4202d5d6);
        set(cx, slot(8));
        at(0x4202d5d9);
        clear_local(0u - 8);
        at(0x4202d5dd);
        save(0u - 0xa0, ax);
        at(0x4202d5e3);
        set(si, load(reg(ax), 2));
        at(0x4202d5e6);
        add(ax, 2);
        at(0x4202d5e9);
        save(12, ax);
        at(0x4202d5ec);
        compare_state();
        at(0x4202d5ef);
        if (!zero())
            goto classify;
        child(0x4202d5f1, 0x420104d0);
        at(0x4202d5f6);
        goto classify;
    next_space:
        at(0x4202d5f8);
        set(ax, slot(12));
        at(0x4202d5fb);
        set(si, load(reg(ax), 2));
        at(0x4202d5fe);
        add(ax, 2);
        at(0x4202d601);
        save(12, ax);
    classify:
        at(0x4202d604);
        immediate(8);
        at(0x4202d606);
        push(si);
        child(0x4202d607, 0x42042faa);
        at(0x4202d60c);
        pop(cx);
        at(0x4202d60d);
        pop(cx);
        at(0x4202d60e);
        test(ax);
        at(0x4202d610);
        if (!zero())
            goto next_space;
        at(0x4202d612);
        set(ax, slot(24, 1));
        at(0x4202d616);
        save(0u - 4, ax);
        at(0x4202d619);
        cmp16(word(si), '-');
        at(0x4202d61d);
        if (!zero())
            goto positive;
        at(0x4202d61f);
        merge(ax, 2);
        at(0x4202d622);
        save(0u - 4, ax);
        at(0x4202d625);
        goto consume_sign;
    positive:
        at(0x4202d627);
        cmp16(word(si), '+');
        at(0x4202d62b);
        if (!zero())
            goto unsigned_text;
    consume_sign:
        at(0x4202d62d);
        set(dx, slot(12));
        at(0x4202d630);
        set(si, load(reg(dx), 2));
        at(0x4202d633);
        add(dx, 2);
        at(0x4202d636);
        save(12, dx);
        at(0x4202d639);
        return;
    unsigned_text:
        at(0x4202d63b);
        set(dx, slot(12));
    }

    // Keep the frame limits separate. Both scans reload them from the stack,
    // and the cutoff calculation reuses the first ASCII upper-bound slot.
    void bounds() const {
        at(0x4202d63e);
        store(reg(bp) - 0xc, 0x3a, 4, true);
        at(0x4202d645);
        set(ax, 0xff10);
        at(0x4202d64a);
        store(reg(bp) - 0x90, 0x660, 4, true);
        at(0x4202d654);
        store(reg(bp) - 0x10, 0x66a, 4, true);
        at(0x4202d65b);
        store(reg(bp) - 0x14, 0x6f0, 4, true);
        at(0x4202d662);
        store(reg(bp) - 0x18, 0x6fa, 4, true);
        at(0x4202d669);
        store(reg(bp) - 0x1c, 0x966, 4, true);
        at(0x4202d670);
        store(reg(bp) - 0x20, 0x970, 4, true);
        at(0x4202d677);
        store(reg(bp) - 0x24, 0x9e6, 4, true);
        at(0x4202d67e);
        store(reg(bp) - 0x28, 0x9f0, 4, true);
        at(0x4202d685);
        store(reg(bp) - 0x2c, 0xa66, 4, true);
        at(0x4202d68c);
        store(reg(bp) - 0x30, 0xa70, 4, true);
        at(0x4202d693);
        store(reg(bp) - 0x34, 0xae6, 4, true);
        at(0x4202d69a);
        store(reg(bp) - 0x38, 0xaf0, 4, true);
        at(0x4202d6a1);
        store(reg(bp) - 0x3c, 0xb66, 4, true);
        at(0x4202d6a8);
        store(reg(bp) - 0x40, 0xb70, 4, true);
        at(0x4202d6af);
        store(reg(bp) - 0x44, 0xc66, 4, true);
        at(0x4202d6b6);
        store(reg(bp) - 0x48, 0xc70, 4, true);
        at(0x4202d6bd);
        store(reg(bp) - 0x4c, 0xce6, 4, true);
        at(0x4202d6c4);
        store(reg(bp) - 0x50, 0xcf0, 4, true);
        at(0x4202d6cb);
        store(reg(bp) - 0x54, 0xd66, 4, true);
        at(0x4202d6d2);
        store(reg(bp) - 0x58, 0xd70, 4, true);
        at(0x4202d6d9);
        store(reg(bp) - 0x5c, 0xe50, 4, true);
        at(0x4202d6e0);
        store(reg(bp) - 0x60, 0xe5a, 4, true);
        at(0x4202d6e7);
        store(reg(bp) - 0x64, 0xed0, 4, true);
        at(0x4202d6ee);
        store(reg(bp) - 0x68, 0xeda, 4, true);
        at(0x4202d6f5);
        store(reg(bp) - 0x6c, 0xf20, 4, true);
        at(0x4202d6fc);
        store(reg(bp) - 0x70, 0xf2a, 4, true);
        at(0x4202d703);
        store(reg(bp) - 0x74, 0x1040, 4, true);
        at(0x4202d70a);
        store(reg(bp) - 0x78, 0x104a, 4, true);
        at(0x4202d711);
        store(reg(bp) - 0x7c, 0x17e0, 4, true);
        at(0x4202d718);
        store(reg(bp) - 0x80, 0x17ea, 4, true);
        at(0x4202d71f);
        store(reg(bp) - 0x84, 0x1810, 4, true);
        at(0x4202d729);
        store(reg(bp) - 0x88, 0x181a, 4, true);
        at(0x4202d733);
        store(reg(bp) - 0x8c, 0xff1a, 4, true);
        at(0x4202d73d);
        immediate(0x30);
        at(0x4202d73f);
        pop(cx);
    }

    void prefix() const {
        at(0x4202d740);
        test(di);
        at(0x4202d742);
        if (zero())
            goto probe;
        at(0x4202d744);
        compare(reg(di), 0x10);
        at(0x4202d747);
        if (!zero())
            goto ready;
    probe:
        at(0x4202d74d);
        cmp16(word(si), word(cx));
        at(0x4202d750);
        if (below())
            goto letter;
        at(0x4202d756);
        cmp16(word(si), slot(0u - 0xc, 2));
        at(0x4202d75a);
        if (!below())
            goto other_scripts;
    digit:
        at(0x4202d75c);
        set(ax, word(si));
        at(0x4202d75f);
        sub(ax, reg(cx));
        at(0x4202d761);
        goto numeric;
    other_scripts:
        at(0x4202d766);
        cmp16(word(si), word(ax));
        at(0x4202d769);
        if (!below())
            goto full_width;
        at(0x4202d76f);
        set(cx, slot(0u - 0x90));
        at(0x4202d775);
        cmp16(word(si), word(cx));
        at(0x4202d778);
        if (below())
            goto letter;
        at(0x4202d77e);
        cmp16(word(si), slot(0u - 0x10, 2));
        at(0x4202d782);
        if (below())
            goto digit;
        at(0x4202d784);
        set(cx, slot(0u - 0x14));
        at(0x4202d787);
        cmp16(word(si), word(cx));
        at(0x4202d78a);
        if (below())
            goto letter;
        at(0x4202d790);
        cmp16(word(si), slot(0u - 0x18, 2));
        at(0x4202d794);
        if (below())
            goto digit;
        at(0x4202d796);
        set(cx, slot(0u - 0x1c));
        at(0x4202d799);
        cmp16(word(si), word(cx));
        at(0x4202d79c);
        if (below())
            goto letter;
        at(0x4202d7a2);
        cmp16(word(si), slot(0u - 0x20, 2));
        at(0x4202d7a6);
        if (below())
            goto digit;
        at(0x4202d7a8);
        set(cx, slot(0u - 0x24));
        at(0x4202d7ab);
        cmp16(word(si), word(cx));
        at(0x4202d7ae);
        if (below())
            goto letter;
        at(0x4202d7b4);
        cmp16(word(si), slot(0u - 0x28, 2));
        at(0x4202d7b8);
        if (below())
            goto digit;
        at(0x4202d7ba);
        set(cx, slot(0u - 0x2c));
        at(0x4202d7bd);
        cmp16(word(si), word(cx));
        at(0x4202d7c0);
        if (below())
            goto letter;
        at(0x4202d7c6);
        cmp16(word(si), slot(0u - 0x30, 2));
        at(0x4202d7ca);
        if (below())
            goto digit;
        at(0x4202d7cc);
        set(cx, slot(0u - 0x34));
        at(0x4202d7cf);
        cmp16(word(si), word(cx));
        at(0x4202d7d2);
        if (below())
            goto letter;
        at(0x4202d7d8);
        cmp16(word(si), slot(0u - 0x38, 2));
        at(0x4202d7dc);
        if (below())
            goto digit;
        at(0x4202d7e2);
        set(cx, slot(0u - 0x3c));
        at(0x4202d7e5);
        cmp16(word(si), word(cx));
        at(0x4202d7e8);
        if (below())
            goto letter;
        at(0x4202d7ee);
        cmp16(word(si), slot(0u - 0x40, 2));
        at(0x4202d7f2);
        if (below())
            goto digit;
        at(0x4202d7f8);
        set(cx, slot(0u - 0x44));
        at(0x4202d7fb);
        cmp16(word(si), word(cx));
        at(0x4202d7fe);
        if (below())
            goto letter;
        at(0x4202d804);
        cmp16(word(si), slot(0u - 0x48, 2));
        at(0x4202d808);
        if (below())
            goto digit;
        at(0x4202d80e);
        set(cx, slot(0u - 0x4c));
        at(0x4202d811);
        cmp16(word(si), word(cx));
        at(0x4202d814);
        if (below())
            goto letter;
        at(0x4202d81a);
        cmp16(word(si), slot(0u - 0x50, 2));
        at(0x4202d81e);
        if (below())
            goto digit;
        at(0x4202d824);
        set(cx, slot(0u - 0x54));
        at(0x4202d827);
        cmp16(word(si), word(cx));
        at(0x4202d82a);
        if (below())
            goto letter;
        at(0x4202d830);
        cmp16(word(si), slot(0u - 0x58, 2));
        at(0x4202d834);
        if (below())
            goto digit;
        at(0x4202d83a);
        set(cx, slot(0u - 0x5c));
        at(0x4202d83d);
        cmp16(word(si), word(cx));
        at(0x4202d840);
        if (below())
            goto letter;
        at(0x4202d846);
        cmp16(word(si), slot(0u - 0x60, 2));
        at(0x4202d84a);
        if (below())
            goto digit;
        at(0x4202d850);
        set(cx, slot(0u - 0x64));
        at(0x4202d853);
        cmp16(word(si), word(cx));
        at(0x4202d856);
        if (below())
            goto letter;
        at(0x4202d858);
        cmp16(word(si), slot(0u - 0x68, 2));
        at(0x4202d85c);
        if (below())
            goto digit;
        at(0x4202d862);
        set(cx, slot(0u - 0x6c));
        at(0x4202d865);
        cmp16(word(si), word(cx));
        at(0x4202d868);
        if (below())
            goto letter;
        at(0x4202d86a);
        cmp16(word(si), slot(0u - 0x70, 2));
        at(0x4202d86e);
        if (below())
            goto digit;
        at(0x4202d874);
        set(cx, slot(0u - 0x74));
        at(0x4202d877);
        cmp16(word(si), word(cx));
        at(0x4202d87a);
        if (below())
            goto letter;
        at(0x4202d87c);
        cmp16(word(si), slot(0u - 0x78, 2));
        at(0x4202d880);
        if (below())
            goto digit;
        at(0x4202d886);
        set(cx, slot(0u - 0x7c));
        at(0x4202d889);
        cmp16(word(si), word(cx));
        at(0x4202d88c);
        if (below())
            goto letter;
        at(0x4202d88e);
        cmp16(word(si), slot(0u - 0x80, 2));
        at(0x4202d892);
        if (below())
            goto digit;
        at(0x4202d898);
        set(cx, slot(0u - 0x84));
        at(0x4202d89e);
        cmp16(word(si), word(cx));
        at(0x4202d8a1);
        if (below())
            goto letter;
        at(0x4202d8a3);
        cmp16(word(si), slot(0u - 0x88, 2));
        at(0x4202d8aa);
        if (!below())
            goto letter;
        at(0x4202d8ac);
        goto digit;
    full_width:
        at(0x4202d8b1);
        cmp16(word(si), slot(0u - 0x8c, 2));
        at(0x4202d8b8);
        if (!below())
            goto letter;
        at(0x4202d8ba);
        set(ax, word(si));
        at(0x4202d8bd);
        sub(ax, 0xff10);
    numeric:
        at(0x4202d8c2);
        compare(reg(ax), full);
        at(0x4202d8c5);
        if (!zero())
            goto check_zero;
    letter:
        at(0x4202d8c7);
        set(ax, word(si));
        at(0x4202d8ca);
        compare(reg(ax), 0x41);
        at(0x4202d8cd);
        if (below())
            goto lower;
        at(0x4202d8cf);
        compare(reg(ax), 0x5a);
        at(0x4202d8d2);
        if (above())
            goto lower;
        at(0x4202d8d4);
        set(cx, reg(ax) - 0x61);
        at(0x4202d8d7);
        goto fold;
    lower:
        at(0x4202d8d9);
        set(cx, reg(ax) - 0x61);
        at(0x4202d8dc);
        compare(reg(cx), 0x19);
        at(0x4202d8df);
        if (above())
            goto decimal;
    fold:
        at(0x4202d8e1);
        compare(reg(cx), 0x19);
        at(0x4202d8e4);
        if (above())
            goto letter_value;
        at(0x4202d8e6);
        add(ax, 0u - 0x20);
    letter_value:
        at(0x4202d8e9);
        add(ax, 0u - 0x37);
    check_zero:
        at(0x4202d8ec);
        test(ax);
        at(0x4202d8ee);
        if (!zero())
            goto decimal;
        // Peek past a leading zero and restore the cursor unless x or X follows.
        at(0x4202d8f0);
        set(ax, load(reg(dx), 2));
        at(0x4202d8f3);
        set(cx, reg(dx) + 2);
        at(0x4202d8f6);
        save(0xc, cx);
        at(0x4202d8f9);
        compare(reg(ax), 0x78);
        at(0x4202d8fc);
        if (zero())
            goto hex;
        at(0x4202d8fe);
        compare(reg(ax), 0x58);
        at(0x4202d901);
        if (zero())
            goto hex;
        at(0x4202d903);
        test(di);
        at(0x4202d905);
        if (!zero())
            goto restore;
        at(0x4202d907);
        immediate(8);
        at(0x4202d909);
        pop(di);
        at(0x4202d90a);
        save(0x14, di);
    restore:
        at(0x4202d90d);
        push(ax);
        at(0x4202d90e);
        set(cx, reg(bp) + 0xc);
        child(0x4202d911, 0x42019a45);
        at(0x4202d916);
        goto ready;
    hex:
        at(0x4202d918);
        test(di);
        at(0x4202d91a);
        if (!zero())
            goto after_prefix;
        at(0x4202d91c);
        immediate(0x10);
        at(0x4202d91e);
        pop(di);
        at(0x4202d91f);
        save(0x14, di);
    after_prefix:
        at(0x4202d922);
        set(si, load(reg(cx), 2));
        at(0x4202d925);
        add(cx, 2);
        at(0x4202d928);
        save(0xc, cx);
        at(0x4202d92b);
        goto ready;
    decimal:
        at(0x4202d92d);
        test(di);
        at(0x4202d92f);
        if (!zero())
            goto ready;
        at(0x4202d931);
        immediate(0xa);
        at(0x4202d933);
        pop(di);
        at(0x4202d934);
        save(0x14, di);
    ready:
        return;
    }

    // Decode one UTF-16 unit. DI receives the digit or UINT32_MAX.
    void digit() const {
        at(0x4202d95c);
        immediate(0x30);
        at(0x4202d95e);
        pop(ax);
        at(0x4202d95f);
        cmp16(word(si), word(ax));
        at(0x4202d962);
        if (below())
            goto letter;
        at(0x4202d968);
        immediate(0x3a);
        at(0x4202d96a);
        pop(cx);
        at(0x4202d96b);
        cmp16(word(si), word(cx));
        at(0x4202d96e);
        if (below())
            goto decimal;
        at(0x4202d974);
        set(ax, 0xff10);
        at(0x4202d979);
        cmp16(word(si), word(ax));
        at(0x4202d97c);
        if (!below())
            goto full_width;
        at(0x4202d982);
        set(ax, slot(0u - 0x90));
        at(0x4202d988);
        cmp16(word(si), word(ax));
        at(0x4202d98b);
        if (below())
            goto letter;
        at(0x4202d991);
        cmp16(word(si), slot(0u - 0x10, 2));
        at(0x4202d995);
        if (below())
            goto decimal;
        at(0x4202d99b);
        set(ax, slot(0u - 0x14));
        at(0x4202d99e);
        cmp16(word(si), word(ax));
        at(0x4202d9a1);
        if (below())
            goto letter;
        at(0x4202d9a7);
        cmp16(word(si), slot(0u - 0x18, 2));
        at(0x4202d9ab);
        if (below())
            goto decimal;
        at(0x4202d9b1);
        set(ax, slot(0u - 0x1c));
        at(0x4202d9b4);
        cmp16(word(si), word(ax));
        at(0x4202d9b7);
        if (below())
            goto letter;
        at(0x4202d9bd);
        cmp16(word(si), slot(0u - 0x20, 2));
        at(0x4202d9c1);
        if (below())
            goto decimal;
        at(0x4202d9c7);
        set(ax, slot(0u - 0x24));
        at(0x4202d9ca);
        cmp16(word(si), word(ax));
        at(0x4202d9cd);
        if (below())
            goto letter;
        at(0x4202d9d3);
        cmp16(word(si), slot(0u - 0x28, 2));
        at(0x4202d9d7);
        if (below())
            goto decimal;
        at(0x4202d9dd);
        set(ax, slot(0u - 0x2c));
        at(0x4202d9e0);
        cmp16(word(si), word(ax));
        at(0x4202d9e3);
        if (below())
            goto letter;
        at(0x4202d9e9);
        cmp16(word(si), slot(0u - 0x30, 2));
        at(0x4202d9ed);
        if (below())
            goto decimal;
        at(0x4202d9f3);
        set(ax, slot(0u - 0x34));
        at(0x4202d9f6);
        cmp16(word(si), word(ax));
        at(0x4202d9f9);
        if (below())
            goto letter;
        at(0x4202d9ff);
        cmp16(word(si), slot(0u - 0x38, 2));
        at(0x4202da03);
        if (below())
            goto decimal;
        at(0x4202da09);
        set(ax, slot(0u - 0x3c));
        at(0x4202da0c);
        cmp16(word(si), word(ax));
        at(0x4202da0f);
        if (below())
            goto letter;
        at(0x4202da15);
        cmp16(word(si), slot(0u - 0x40, 2));
        at(0x4202da19);
        if (below())
            goto decimal;
        at(0x4202da1f);
        set(ax, slot(0u - 0x44));
        at(0x4202da22);
        cmp16(word(si), word(ax));
        at(0x4202da25);
        if (below())
            goto letter;
        at(0x4202da2b);
        cmp16(word(si), slot(0u - 0x48, 2));
        at(0x4202da2f);
        if (below())
            goto decimal;
        at(0x4202da35);
        set(ax, slot(0u - 0x4c));
        at(0x4202da38);
        cmp16(word(si), word(ax));
        at(0x4202da3b);
        if (below())
            goto letter;
        at(0x4202da41);
        cmp16(word(si), slot(0u - 0x50, 2));
        at(0x4202da45);
        if (below())
            goto decimal;
        at(0x4202da47);
        set(ax, slot(0u - 0x54));
        at(0x4202da4a);
        cmp16(word(si), word(ax));
        at(0x4202da4d);
        if (below())
            goto letter;
        at(0x4202da4f);
        cmp16(word(si), slot(0u - 0x58, 2));
        at(0x4202da53);
        if (below())
            goto decimal;
        at(0x4202da55);
        set(ax, slot(0u - 0x5c));
        at(0x4202da58);
        cmp16(word(si), word(ax));
        at(0x4202da5b);
        if (below())
            goto letter;
        at(0x4202da5d);
        cmp16(word(si), slot(0u - 0x60, 2));
        at(0x4202da61);
        if (below())
            goto decimal;
        at(0x4202da63);
        set(ax, slot(0u - 0x64));
        at(0x4202da66);
        cmp16(word(si), word(ax));
        at(0x4202da69);
        if (below())
            goto letter;
        at(0x4202da6b);
        cmp16(word(si), slot(0u - 0x68, 2));
        at(0x4202da6f);
        if (below())
            goto decimal;
        at(0x4202da71);
        set(ax, slot(0u - 0x6c));
        at(0x4202da74);
        cmp16(word(si), word(ax));
        at(0x4202da77);
        if (below())
            goto letter;
        at(0x4202da79);
        cmp16(word(si), slot(0u - 0x70, 2));
        at(0x4202da7d);
        if (below())
            goto decimal;
        at(0x4202da7f);
        set(ax, slot(0u - 0x74));
        at(0x4202da82);
        cmp16(word(si), word(ax));
        at(0x4202da85);
        if (below())
            goto letter;
        at(0x4202da87);
        cmp16(word(si), slot(0u - 0x78, 2));
        at(0x4202da8b);
        if (below())
            goto decimal;
        at(0x4202da8d);
        set(ax, slot(0u - 0x7c));
        at(0x4202da90);
        cmp16(word(si), word(ax));
        at(0x4202da93);
        if (below())
            goto letter;
        at(0x4202da95);
        cmp16(word(si), slot(0u - 0x80, 2));
        at(0x4202da99);
        if (below())
            goto decimal;
        at(0x4202da9b);
        set(ax, slot(0u - 0x84));
        at(0x4202daa1);
        cmp16(word(si), word(ax));
        at(0x4202daa4);
        if (below())
            goto letter;
        at(0x4202daa6);
        cmp16(word(si), slot(0u - 0x88, 2));
        at(0x4202daad);
        goto upper_bound;
    full_width:
        at(0x4202daaf);
        cmp16(word(si), slot(0u - 0x8c, 2));
    upper_bound:
        at(0x4202dab6);
        if (!below())
            goto letter;
    decimal:
        at(0x4202dab8);
        set(di, word(si));
        at(0x4202dabb);
        sub(di, reg(ax));
        at(0x4202dabd);
        compare(reg(di), full);
        at(0x4202dac0);
        if (!zero())
            goto ready;
    letter:
        at(0x4202dac2);
        set(di, word(si));
        at(0x4202dac5);
        compare(reg(di), 0x41);
        at(0x4202dac8);
        if (below())
            goto lower;
        at(0x4202daca);
        compare(reg(di), 0x5a);
        at(0x4202dacd);
        if (above())
            goto lower;
        at(0x4202dacf);
        set(ax, reg(di) - 0x61);
        at(0x4202dad2);
        goto fold;
    lower:
        at(0x4202dad4);
        set(ax, reg(di) - 0x61);
        at(0x4202dad7);
        compare(reg(ax), 0x19);
        at(0x4202dada);
        if (above())
            goto invalid;
    fold:
        at(0x4202dadc);
        compare(reg(ax), 0x19);
        at(0x4202dadf);
        if (above())
            goto letter_value;
        at(0x4202dae1);
        add(di, 0u - 0x20);
    letter_value:
        at(0x4202dae4);
        add(di, 0u - 0x37);
        at(0x4202dae7);
        goto ready;
    invalid:
        at(0x4202dae9);
        set(di, full);
        logical(full);
    ready:
        return;
    }

    void accumulate() const {
        using namespace byte_parser;
        // The radix and the multiplication cutoff each occupy two words.
        at(0x4202d937);
        copy(ax, di);
        at(0x4202d939);
        set(dx, 0u - (reg(ax) >> 31));
        at(0x4202d93a);
        copy(cx, dx);
        at(0x4202d93c);
        save(0u - 0x94, ax);
        at(0x4202d942);
        push(cx);
        at(0x4202d943);
        push(ax);
        at(0x4202d944);
        immediate(full);
        at(0x4202d946);
        immediate(full);
        at(0x4202d948);
        save(0u - 12, cx);
        child(0x4202d94b, 0x41da7e00);
        at(0x4202d950);
        save(0u - 0x9c, ax);
        at(0x4202d956);
        save(0u - 0x98, dx);
    next:
        digit();
        at(0x4202daec);
        compare_local(di, 20);
        at(0x4202daef);
        if (!below())
            return;
        at(0x4202daf1);
        push(bx);
        at(0x4202daf2);
        push_slot(0u - 8);
        at(0x4202daf5);
        push_slot(0u - 12);
        at(0x4202daf8);
        push_slot(0u - 0x94);
        child(0x4202dafe, 0x41e3c440);
        at(0x4202db03);
        clear(si);
        at(0x4202db05);
        add(di, reg(ax));
        at(0x4202db07);
        adc(si, reg(dx));

        // Compare the old magnitude with the cutoff before saving the sum.
        at(0x4202db09);
        compare_local(bx, 0u - 0x98);
        at(0x4202db0f);
        if (below())
            goto product_fits;
        at(0x4202db11);
        if (above())
            goto product_overflow;
        at(0x4202db13);
        set(cx, slot(0u - 0x9c));
        at(0x4202db19);
        compare_local(cx, 0u - 8, true);
        at(0x4202db1c);
        if (!above())
            goto product_fits;
    product_overflow:
        at(0x4202db1e);
        clear(cx);
        at(0x4202db20);
        add(cx, 1, true);
        at(0x4202db21);
        goto check_sum;
    product_fits:
        at(0x4202db23);
        clear(cx);
    check_sum:
        // EDX:EAX still holds the product. ESI:EDI includes the new digit.
        at(0x4202db25);
        compare_registers(*this, si, dx);
        at(0x4202db27);
        if (above())
            goto sum_fits;
        at(0x4202db29);
        if (below())
            goto sum_overflow;
        at(0x4202db2b);
        compare_registers(*this, di, ax);
        at(0x4202db2d);
        if (!below())
            goto sum_fits;
    sum_overflow:
        at(0x4202db2f);
        clear(ax);
        at(0x4202db31);
        add(ax, 1, true);
        at(0x4202db32);
        goto accept;
    sum_fits:
        at(0x4202db34);
        clear(ax);
    accept:
        at(0x4202db36);
        merge_registers(*this, ax, cx);
        at(0x4202db38);
        save(0u - 8, di);
        at(0x4202db3b);
        set(di, slot(12));
        at(0x4202db3e);
        copy(bx, si);
        at(0x4202db40);
        shift_overflow(*this, ax);
        at(0x4202db43);
        merge(ax, 8);
        at(0x4202db46);
        merge_slot(*this, 0u - 4, ax);
        at(0x4202db49);
        set(si, load(reg(di), 2));
        at(0x4202db4c);
        add(di, 2);
        at(0x4202db4f);
        save(12, di);
        at(0x4202db52);
        goto next;
    }

    void finish_value() const {
        at(0x4202db7c);
        set(di, slot(0u - 8));
        at(0x4202db7f);
        push(bx);
        at(0x4202db80);
        push(di);
        at(0x4202db81);
        push(ax);
        child(0x4202db82, 0x42023dab);
        at(0x4202db87);
        add(sp, 12);
        at(0x4202db8a);
        logical(low(ax), 8);
        at(0x4202db8c);
        if (zero())
            goto apply_sign;

        // The parser also has a signed mode, even though the wide 64-bit
        // wrapper above it always requests the unsigned result.
        at(0x4202db8e);
        set(ax, slot(8));
        at(0x4202db91);
        store(reg(ax) + 28, 1, 1);
        at(0x4202db95);
        store(reg(ax) + 24, 34);
        at(0x4202db9c);
        set(ax, slot(0u - 4));
        at(0x4202db9f);
        logical(low(ax) & 1, 8);
        at(0x4202dba1);
        if (!zero())
            goto signed_limit;
        at(0x4202dba3);
        set(di, full);
        logical(full);
        at(0x4202dba6);
        set(bx, full);
        logical(full);
        at(0x4202dba9);
        goto publish;
    signed_limit:
        at(0x4202dbab);
        set(cx, slot(16));
        at(0x4202dbae);
        logical(low(ax) & 2, 8);
        at(0x4202dbb0);
        if (zero())
            goto positive_limit;
        at(0x4202dbb2);
        test(cx);
        at(0x4202dbb4);
        if (zero())
            goto minimum;
        at(0x4202dbb6);
        set(ax, slot(12));
        at(0x4202dbb9);
        write_from(cx, 0, ax);
    minimum:
        at(0x4202dbbb);
        clear(ax);
        at(0x4202dbbd);
        set(dx, 0x80000000);
        at(0x4202dbc2);
        return;
    positive_limit:
        at(0x4202dbc4);
        test(cx);
        at(0x4202dbc6);
        if (zero())
            goto maximum;
        at(0x4202dbc8);
        set(ax, slot(12));
        at(0x4202dbcb);
        write_from(cx, 0, ax);
    maximum:
        at(0x4202dbcd);
        set(ax, full);
        logical(full);
        at(0x4202dbd0);
        set(dx, 0x7fffffff);
        at(0x4202dbd5);
        return;
    apply_sign:
        at(0x4202dbd7);
        logical(slot(0u - 4, 1) & 2, 8);
        at(0x4202dbdb);
        if (zero())
            goto publish;
        at(0x4202dbdd);
        negate(di);
        at(0x4202dbdf);
        adc(bx, 0);
        at(0x4202dbe2);
        negate(bx);
    publish:
        at(0x4202dbe4);
        set(si, slot(16));
        at(0x4202dbe7);
        test(si);
        at(0x4202dbe9);
        if (zero())
            goto result;
        at(0x4202dbeb);
        set(cx, slot(12));
        at(0x4202dbee);
        write_from(si, 0, cx);
    result:
        at(0x4202dbf0);
        copy(ax, di);
        at(0x4202dbf2);
        copy(dx, bx);
    }
};
} // namespace

void NameEngine::parse_wide64(const Call& call) const {
    prologue(0x4202d573);
    at(0x4202d578);
    sub(sp, 0xa0);
    at(0x4202d57e);
    set(cx, reg(bp) + 12);
    at(0x4202d581);
    push(bx);
    at(0x4202d582);
    push(si);
    at(0x4202d583);
    push(di);
    WideInteger{*this}.convert();
    at(0x4202dbf4);
    pop(di);
    at(0x4202dbf5);
    pop(si);
    at(0x4202dbf6);
    pop(bx);
    at(0x4202dbf7);
    leave();
    at(0x4202dbf8);
    ret(call);
}
} // namespace fc::text_detail
