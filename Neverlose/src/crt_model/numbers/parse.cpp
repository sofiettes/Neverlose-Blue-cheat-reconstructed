#include "names.hpp"

namespace fc::text_detail {
void NameEngine::parse_entry(const Call& call) const {
    prologue(0x4202ffbe);
    at(0x4202ffc3);
    sub(sp, 0x2c);
    at(0x4202ffc6);
    set(cx, reg(bp) - 0x2c);
    at(0x4202ffc9);
    push(si);
    at(0x4202ffca);
    immediate(0);
    child(0x4202ffcc, 0x420103d0);
    at(0x4202ffd1);
    set(ax, slot(8));
    at(0x4202ffd4);
    immediate(1);
    at(0x4202ffd6);
    immediate(10);
    at(0x4202ffd8);
    push(cx);
    at(0x4202ffd9);
    push(cx);
    at(0x4202ffda);
    copy(cx, sp);
    at(0x4202ffdc);
    const U address = reg(cx) + 4;
    (void)load(address, 4, true);
    store(address, 0, 4, true);
    logical(0);
    at(0x4202ffe0);
    write_from(cx, 0, ax, 4, true);
    at(0x4202ffe2);
    set(ax, reg(bp) - 0x2c);
    at(0x4202ffe5);
    push(ax);
    child(0x4202ffe6, 0x4202cf65);
    at(0x4202ffeb);
    add(sp, 20);
    at(0x4202ffee);
    set(cx, reg(bp) - 0x2c);
    at(0x4202fff1);
    copy(si, ax);
    child(0x4202fff3, 0x42010430);
    at(0x4202fff8);
    copy(ax, si);
    at(0x4202fffa);
    pop(si);
    at(0x4202fffb);
    leave();
    at(0x4202fffc);
    ret(call);
}

namespace {
// The prefix probe and digit loop have separate unrolled range ladders.
// Keep their real branch sites, including the short/near jump transitions.
constexpr std::array<U, 16> zeros{0x660, 0x6f0, 0x966, 0x9e6, 0xa66, 0xae6,  0xb66,  0xc66,
                                  0xce6, 0xd66, 0xe50, 0xed0, 0xf20, 0x1040, 0x17e0, 0x1810};
constexpr std::array<U, 16> probe{0xd15a, 0xd16c, 0xd17e, 0xd190, 0xd1a2, 0xd1b4, 0xd1c6, 0xd1dc,
                                  0xd1f2, 0xd208, 0xd21e, 0xd230, 0xd242, 0xd254, 0xd266, 0xd278};
constexpr std::array<U, 16> scan{0xd34a, 0xd360, 0xd376, 0xd38c, 0xd3a2, 0xd3b8, 0xd3ce, 0xd3e4,
                                 0xd3f6, 0xd404, 0xd412, 0xd420, 0xd42e, 0xd43c, 0xd44a, 0xd458};

struct Scanner final : NameEngine {
    bool below() const {
        return (flags.read(cf) & cf) != 0;
    }

    void merge(R r, U v) const {
        set(r, reg(r) | v);
        logical(reg(r));
    }

    void limits() const {
        at(0x4202d029);
        store(reg(bp) - 0x8c, 0x3a, 4, true);
        at(0x4202d033);
        set(ax, 0xff10);
        for (U i = 0; i < zeros.size(); ++i) {
            const U pc = 0x4202d038 + 14 * i;
            at(pc);
            store(reg(bp) - 8 - 8 * i, zeros[i], 4, true);
            at(pc + 7);
            store(reg(bp) - 12 - 8 * i, zeros[i] + 10, 4, true);
        }
        at(0x4202d11b);
        store(reg(bp) - 0x88, 0xff1a, 4, true);
        at(0x4202d125);
        immediate(0x30);
        at(0x4202d127);
        pop(cx);
    }

    bool in_range(bool leading) const {
        const R bound = leading ? cx : ax;
        for (U i = 0; i < zeros.size(); ++i) {
            const U pc = 0x42020000 + (leading ? probe : scan)[i];
            const U end = pc + (i < (leading ? 10u : 8u) ? 12 : 8);
            at(pc);
            set(bound, slot(0u - 8 - 8 * i));
            at(pc + 3);
            cmp16(word(si), word(bound));
            at(pc + 6);
            if (below())
                return false;
            at(end);
            cmp16(word(si), slot(0u - 12 - 8 * i, 2));
            if (i == 15) {
                at(end + 7);
                if (leading) {
                    if (!below())
                        return false;
                    at(0x4202d289);
                } else {
                    at(0x4202d470);
                    if (!below())
                        return false;
                }
                return true;
            }
            at(end + 4);
            if (below())
                return true;
        }
        throw Reject("incomplete range ladder");
    }

    void prefix() const {
        at(0x4202d128);
        test(di);
        at(0x4202d12a);
        if (zero())
            goto probe_zero;
        at(0x4202d12c);
        compare(reg(di), 16);
        at(0x4202d12f);
        if (!zero())
            return;
    probe_zero:
        at(0x4202d135);
        cmp16(word(si), word(cx));
        at(0x4202d138);
        if (below())
            goto letter;
        at(0x4202d13e);
        cmp16(word(si), slot(0u - 0x8c, 2));
        at(0x4202d145);
        if (!below())
            goto non_ascii;
    small:
        at(0x4202d147);
        set(ax, word(si));
        at(0x4202d14a);
        sub(ax, reg(cx));
        at(0x4202d14c);
        goto numeric;
    non_ascii:
        at(0x4202d151);
        cmp16(word(si), word(ax));
        at(0x4202d154);
        if (below()) {
            if (in_range(true))
                goto small;
            goto letter;
        }
        at(0x4202d28e);
        cmp16(word(si), slot(0u - 0x88, 2));
        at(0x4202d295);
        if (!below())
            goto letter;
        at(0x4202d297);
        set(ax, word(si));
        at(0x4202d29a);
        sub(ax, 0xff10);
    numeric:
        at(0x4202d29f);
        compare(reg(ax), full);
        at(0x4202d2a2);
        if (!zero())
            goto check_zero;
    letter:
        at(0x4202d2a4);
        set(ax, word(si));
        at(0x4202d2a7);
        compare(reg(ax), 0x41);
        at(0x4202d2aa);
        if (below())
            goto lower;
        at(0x4202d2ac);
        compare(reg(ax), 0x5a);
        at(0x4202d2af);
        if (above())
            goto lower;
        at(0x4202d2b1);
        set(cx, reg(ax) - 0x61);
        at(0x4202d2b4);
        goto fold_letter;
    lower:
        at(0x4202d2b6);
        set(cx, reg(ax) - 0x61);
        at(0x4202d2b9);
        compare(reg(cx), 25);
        at(0x4202d2bc);
        if (above())
            goto decimal;
    fold_letter:
        at(0x4202d2be);
        compare(reg(cx), 25);
        at(0x4202d2c1);
        if (!above()) {
            at(0x4202d2c3);
            add(ax, 0u - 0x20);
        }
        at(0x4202d2c6);
        add(ax, 0u - 0x37);
    check_zero:
        at(0x4202d2c9);
        test(ax);
        at(0x4202d2cb);
        if (!zero())
            goto decimal;
        at(0x4202d2cd);
        set(ax, load(reg(dx), 2));
        at(0x4202d2d0);
        set(cx, reg(dx) + 2);
        at(0x4202d2d3);
        save(12, cx);
        at(0x4202d2d6);
        compare(reg(ax), 'x');
        at(0x4202d2d9);
        if (zero())
            goto hex;
        at(0x4202d2db);
        compare(reg(ax), 'X');
        at(0x4202d2de);
        if (zero())
            goto hex;
        at(0x4202d2e0);
        test(di);
        at(0x4202d2e2);
        if (zero()) {
            at(0x4202d2e4);
            immediate(8);
            at(0x4202d2e6);
            pop(di);
            at(0x4202d2e7);
            save(20, di);
        }
        at(0x4202d2ea);
        push(ax);
        at(0x4202d2eb);
        set(cx, reg(bp) + 12);
        child(0x4202d2ee, 0x42019a45);
        at(0x4202d2f3);
        goto ready;
    hex:
        at(0x4202d2f5);
        test(di);
        at(0x4202d2f7);
        if (zero()) {
            at(0x4202d2f9);
            immediate(16);
            at(0x4202d2fb);
            pop(di);
            at(0x4202d2fc);
            save(20, di);
        }
        at(0x4202d2ff);
        set(si, load(reg(cx), 2));
        at(0x4202d302);
        set(dx, reg(cx) + 2);
        at(0x4202d305);
        save(12, dx);
        at(0x4202d308);
        goto ready;
    decimal:
        at(0x4202d30a);
        test(di);
        at(0x4202d30c);
        if (zero()) {
            at(0x4202d30e);
            immediate(10);
            at(0x4202d310);
            pop(di);
            at(0x4202d311);
            save(20, di);
        }
    ready:
        at(0x4202d314);
        immediate(0x30);
        at(0x4202d316);
        pop(cx);
    }

    void digit() const {
        at(0x4202d320);
        cmp16(word(si), word(cx));
        at(0x4202d323);
        if (below())
            goto letter;
        at(0x4202d329);
        immediate(0x3a);
        at(0x4202d32b);
        pop(ax);
        at(0x4202d32c);
        cmp16(word(si), word(ax));
        at(0x4202d32f);
        if (!below())
            goto non_ascii;
        at(0x4202d331);
        set(cx, word(si));
        at(0x4202d334);
        sub(cx, 0x30);
        at(0x4202d337);
        goto numeric;
    non_ascii:
        at(0x4202d33c);
        set(ax, 0xff10);
        at(0x4202d341);
        cmp16(word(si), word(ax));
        at(0x4202d344);
        if (below()) {
            if (!in_range(false))
                goto letter;
        } else {
            at(0x4202d469);
            cmp16(word(si), slot(0u - 0x88, 2));
            at(0x4202d470);
            if (!below())
                goto letter;
        }
        at(0x4202d472);
        set(cx, word(si));
        at(0x4202d475);
        sub(cx, reg(ax));
    numeric:
        at(0x4202d477);
        compare(reg(cx), full);
        at(0x4202d47a);
        if (!zero())
            return;
    letter:
        at(0x4202d47c);
        set(cx, word(si));
        at(0x4202d47f);
        compare(reg(cx), 0x41);
        at(0x4202d482);
        if (below())
            goto lower;
        at(0x4202d484);
        compare(reg(cx), 0x5a);
        at(0x4202d487);
        if (!above())
            goto convert;
    lower:
        at(0x4202d489);
        compare(reg(cx), 0x61);
        at(0x4202d48c);
        if (below())
            goto invalid;
        at(0x4202d48e);
        cmp16(word(si), 0x7a);
        at(0x4202d492);
        if (above())
            goto invalid;
    convert:
        at(0x4202d494);
        immediate(25);
        at(0x4202d496);
        set(ax, reg(si) - 0x61);
        at(0x4202d499);
        pop(dx);
        at(0x4202d49a);
        cmp16(word(ax), word(dx));
        at(0x4202d49d);
        if (!above()) {
            at(0x4202d49f);
            add(cx, 0u - 0x20);
        }
        at(0x4202d4a2);
        add(cx, 0u - 0x37);
        at(0x4202d4a5);
        return;
    invalid:
        at(0x4202d4a7);
        merge(cx, full);
    }

    void accumulate() const {
        at(0x4202d317);
        merge(ax, full);
        at(0x4202d31a);
        clear(dx);
        at(0x4202d31c);
        const U base = reg(di);
        if (!base)
            throw Reject("invalid integer conversion divisor");
        set(ax, full / base);
        set(dx, full % base);
        flags.apply({0, 0, all});
        at(0x4202d31e);
        copy(di, ax);
        for (;;) {
            digit();
            at(0x4202d4aa);
            set(dx, slot(20));
            at(0x4202d4ad);
            compare(reg(cx), reg(dx));
            at(0x4202d4af);
            if (!below())
                return;
            at(0x4202d4b1);
            set(ax, slot(0u - 4));
            at(0x4202d4b4);
            const auto left = std::bit_cast<std::int32_t>(reg(ax));
            const auto right = std::bit_cast<std::int32_t>(reg(dx));
            const auto product = std::int64_t(left) * right;
            set(ax, U(product));
            flags.apply({cf | of, product != std::bit_cast<std::int32_t>(U(product)) ? cf | of : 0u,
                         pf | af | sf | zf});
            at(0x4202d4b7);
            immediate(0x30);
            at(0x4202d4b9);
            set(dx, reg(ax) + reg(cx));
            at(0x4202d4bc);
            compare(reg(dx), reg(ax));
            at(0x4202d4be);
            borrow_mask(cx);
            at(0x4202d4c0);
            negate(cx);
            at(0x4202d4c2);
            compare(reg(di), slot(0u - 4));
            at(0x4202d4c5);
            save(0u - 4, dx);
            at(0x4202d4c8);
            borrow_mask(ax);
            at(0x4202d4ca);
            negate(ax);
            at(0x4202d4cc);
            merge(cx, reg(ax));
            at(0x4202d4ce);
            const U before = reg(cx);
            set(cx, before << 2);
            flags.apply({cf | pf | zf | sf, value_flags(before << 2, 0x80000000u) | ((before >> 30) & 1),
                         af | of});
            at(0x4202d4d1);
            merge(cx, 8);
            at(0x4202d4d4);
            merge(bx, reg(cx));
            at(0x4202d4d6);
            set(cx, slot(12));
            at(0x4202d4d9);
            set(si, load(reg(cx), 2));
            at(0x4202d4dc);
            add(cx, 2);
            at(0x4202d4df);
            save(12, cx);
            at(0x4202d4e2);
            pop(cx);
            at(0x4202d4e3);
        }
    }

    void convert() const {
        at(0x4202cfc3);
        set(ax, slot(12));
        at(0x4202cfc6);
        set(cx, slot(8));
        at(0x4202cfc9);
        clear_local(0u - 4);
        at(0x4202cfcd);
        save(0u - 0x90, ax);
        at(0x4202cfd3);
        set(si, load(reg(ax), 2));
        at(0x4202cfd6);
        add(ax, 2);
        at(0x4202cfd9);
        cmp_byte(load(reg(cx) + 0x14, 1));
        at(0x4202cfdd);
        save(12, ax);
        at(0x4202cfe0);
        if (zero()) {
            child(0x4202cfe2, 0x420104d0);
            at(0x4202cfe7);
        }
        for (;;) {
            at(0x4202cff5);
            immediate(8);
            at(0x4202cff7);
            push(si);
            child(0x4202cff8, 0x42042faa);
            at(0x4202cffd);
            pop(cx);
            at(0x4202cffe);
            pop(cx);
            at(0x4202cfff);
            test(ax);
            at(0x4202d001);
            if (zero())
                break;
            at(0x4202cfe9);
            set(ax, slot(12));
            at(0x4202cfec);
            set(si, load(reg(ax), 2));
            at(0x4202cfef);
            add(ax, 2);
            at(0x4202cff2);
            save(12, ax);
        }
        at(0x4202d003);
        set(bx, slot(24, 1));
        at(0x4202d007);
        cmp16(word(si), '-');
        at(0x4202d00b);
        if (zero()) {
            at(0x4202d00d);
            merge(bx, 2);
            at(0x4202d010);
        } else {
            at(0x4202d012);
            cmp16(word(si), '+');
            at(0x4202d016);
            if (!zero())
                goto no_sign;
        }
        at(0x4202d018);
        set(dx, slot(12));
        at(0x4202d01b);
        set(si, load(reg(dx), 2));
        at(0x4202d01e);
        add(dx, 2);
        at(0x4202d021);
        save(12, dx);
        at(0x4202d024);
        goto ready;
    no_sign:
        at(0x4202d026);
        set(dx, slot(12));
    ready:
        limits();
        prefix();
        accumulate();
        at(0x4202d4e8);
        push(si);
        at(0x4202d4e9);
        set(cx, reg(bp) + 12);
        child(0x4202d4ec, 0x42019a45);
        at(0x4202d4f1);
        logical(low(bx) & 8, 8);
        at(0x4202d4f4);
        if (!zero())
            goto check_range;
        at(0x4202d4f6);
        set(ax, slot(16));
        at(0x4202d4f9);
        test(ax);
        at(0x4202d4fb);
        if (!zero()) {
            at(0x4202d4fd);
            set(cx, slot(0u - 0x90));
            at(0x4202d503);
            write_from(ax, 0, cx);
        }
        no_value();
        return;
    check_range:
        at(0x4202d509);
        set(si, slot(0u - 4));
        at(0x4202d50c);
        push(si);
        at(0x4202d50d);
        push(bx);
        child(0x4202d50e, 0x4201b174);
        at(0x4202d513);
        pop(cx);
        at(0x4202d514);
        pop(cx);
        at(0x4202d515);
        logical(low(ax), 8);
        at(0x4202d517);
        if (zero())
            goto normal;
        at(0x4202d519);
        set(ax, slot(8));
        at(0x4202d51c);
        store(reg(ax) + 0x1c, 1, 1);
        at(0x4202d520);
        store(reg(ax) + 0x18, 34);
        at(0x4202d527);
        logical(low(bx) & 1, 8);
        at(0x4202d52a);
        if (zero()) {
            at(0x4202d52c);
            merge(si, full);
            at(0x4202d52f);
            goto finish;
        }
        at(0x4202d531);
        set(cx, slot(16));
        at(0x4202d534);
        logical(low(bx) & 2, 8);
        at(0x4202d537);
        if (!zero()) {
            at(0x4202d539);
            test(cx);
            at(0x4202d53b);
            if (!zero()) {
                at(0x4202d53d);
                set(ax, slot(12));
                at(0x4202d540);
                write_from(cx, 0, ax);
            }
            at(0x4202d542);
            set(ax, 0x80000000);
            at(0x4202d547);
            return;
        }
        at(0x4202d549);
        test(cx);
        at(0x4202d54b);
        if (!zero()) {
            at(0x4202d54d);
            set(ax, slot(12));
            at(0x4202d550);
            write_from(cx, 0, ax);
        }
        at(0x4202d552);
        set(ax, 0x7fffffff);
        at(0x4202d557);
        return;
    normal:
        at(0x4202d559);
        logical(low(bx) & 2, 8);
        at(0x4202d55c);
        if (!zero()) {
            at(0x4202d55e);
            negate(si);
        }
    finish:
        at(0x4202d560);
        set(dx, slot(16));
        at(0x4202d563);
        test(dx);
        at(0x4202d565);
        if (!zero()) {
            at(0x4202d567);
            set(cx, slot(12));
            at(0x4202d56a);
            write_from(dx, 0, cx);
        }
        at(0x4202d56c);
        copy(ax, si);
    }

    void no_value() const {
        at(0x4202d505);
        clear(ax);
        at(0x4202d507);
    }

    void validate() const {
        child(0x4202cf76, 0x42019a2a);
        at(0x4202cf7b);
        logical(low(ax), 8);
        at(0x4202cf7d);
        if (zero())
            goto invalid;
        at(0x4202cf7f);
        set(di, slot(20));
        at(0x4202cf82);
        test(di);
        at(0x4202cf84);
        if (zero())
            return convert();
        at(0x4202cf86);
        compare(reg(di), 2);
        at(0x4202cf89);
        if (bool(flags.read(sf) & sf) == bool(flags.read(of) & of)) {
            at(0x4202cf8b);
            compare(reg(di), 36);
            at(0x4202cf8e);
            if (signed_le())
                return convert();
        }
        at(0x4202cf90);
        set(ax, slot(8));
        at(0x4202cf93);
        push(ax);
        at(0x4202cf94);
        store(reg(ax) + 0x1c, 1, 1);
        at(0x4202cf98);
        store(reg(ax) + 0x18, 22);
        at(0x4202cf9f);
        clear(ax);
        for (U i = 0; i < 5; ++i) {
            at(0x4202cfa1 + i);
            push(ax);
        }
        child(0x4202cfa6, 0x42028e88);
        at(0x4202cfab);
        add(sp, 24);
    invalid:
        at(0x4202cfae);
        set(cx, slot(16));
        at(0x4202cfb1);
        test(cx);
        at(0x4202cfb3);
        if (!zero()) {
            at(0x4202cfb9);
            set(ax, slot(12));
            at(0x4202cfbc);
            write_from(cx, 0, ax);
            at(0x4202cfbe);
        }
        no_value();
    }
};
} // namespace

void NameEngine::parse_integer(const Call& call) const {
    prologue(0x4202cf65);
    at(0x4202cf6a);
    sub(sp, 0x90);
    at(0x4202cf70);
    set(cx, reg(bp) + 12);
    at(0x4202cf73);
    push(bx);
    at(0x4202cf74);
    push(si);
    at(0x4202cf75);
    push(di);
    Scanner{*this}.validate();
    at(0x4202d56e);
    pop(di);
    at(0x4202d56f);
    pop(si);
    at(0x4202d570);
    pop(bx);
    at(0x4202d571);
    leave();
    at(0x4202d572);
    ret(call);
}
} // namespace fc::text_detail
