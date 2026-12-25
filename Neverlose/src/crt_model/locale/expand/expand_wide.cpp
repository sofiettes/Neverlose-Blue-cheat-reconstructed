#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U local_count = 0u - 4;

// The source is addressed relative to the moving output cursor. Read each
// pair of register operands before requesting either value from the provider.
void displace_source(const Integer& m, R cursor) {
    const auto base = m.cpu.reg(bx), out = m.cpu.reg(cursor);
    const U a = base.read(), b = out.read();
    m.set(bx, a - b);
    m.arithmetic(a, b, a - b, false);
}

void read_relative(const Integer& m, R cursor) {
    const auto offset = m.cpu.reg(bx), out = m.cpu.reg(cursor);
    const U address = offset.read() + out.read();
    m.set(ax, m.load(address, 2));
}
}

void NameEngine::ctype_table(const Call& call) const {
    prologue(0x4200fd1d);
    at(0x4200fd22);
    push(cx);
    runtime(0x4200fd23, 0x4203dac4);
    at(0x4200fd28);
    set(cx, load(reg(ax) + 0x4c));
    at(0x4200fd2b);
    save(local_count, cx);
    at(0x4200fd2e);
    set(cx, reg(bp) - 4);
    at(0x4200fd31);
    push(cx);
    at(0x4200fd32);
    push(ax);
    runtime(0x4200fd33, 0x4203e0d3);
    at(0x4200fd38);
    set(ax, slot(local_count));
    at(0x4200fd3b);
    pop(cx);
    at(0x4200fd3c);
    pop(cx);
    at(0x4200fd3d);
    set(ax, load(reg(ax)));
    at(0x4200fd3f);
    leave();
    at(0x4200fd40);
    ret(call);
}

void NameEngine::ctype_mask(const Call& call) const {
    prologue(0x4200fd41);
    at(0x4200fd46);
    set(cx, slot(12));
    at(0x4200fd49);
    set(ax, reg(cx) + 1);
    at(0x4200fd4c);
    compare(reg(ax), 256);
    at(0x4200fd51);
    if (above()) {
        at(0x4200fd5f);
        clear(ax);
        at(0x4200fd61);
        pop(bp);
        at(0x4200fd62);
        ret(call);
        return;
    }
    // A wrapped index of -1 addresses the word just before the table.
    at(0x4200fd53);
    set(ax, slot(8));
    at(0x4200fd56);
    const auto table = cpu.reg(ax), index = cpu.reg(cx);
    const U address = table.read() + index.read() * 2;
    set(ax, load(address, 2));
    at(0x4200fd5a);
    const auto field = cpu.reg(ax), frame = cpu.reg(bp);
    const U bits = field.read(), mask = load(frame.read() + 16, 4, true);
    set(ax, bits & mask);
    logical(bits & mask);
    at(0x4200fd5d);
    pop(bp);
    at(0x4200fd5e);
    ret(call);
}

void NameEngine::append_text(const Call& call) const {
    prologue(0x4204636e);
    at(0x42046373);
    set(dx, slot(8));
    at(0x42046376);
    push(bx);
    at(0x42046377);
    push(si);
    at(0x42046378);
    push(di);
    at(0x42046379);
    test(dx);
    at(0x4204637b);
    if (zero())
        goto invalid;
    at(0x4204637d);
    set(di, slot(12));
    at(0x42046380);
    test(di);
    at(0x42046382);
    if (zero())
        goto invalid;
    at(0x42046384);
    set(bx, slot(16));
    at(0x42046387);
    test(bx);
    at(0x42046389);
    if (zero())
        goto reset;

    at(0x420463a6);
    copy(cx, dx);
    at(0x420463a8);
    clear(si);
    do {
        at(0x420463aa);
        compare_unit(cx, 0, si, true);
        at(0x420463ad);
        if (zero())
            goto append;
        at(0x420463af);
        add(cx, 2);
        at(0x420463b2);
        sub(di, 1);
        at(0x420463b5);
    } while (!zero());
    at(0x420463b7);
    goto reset;
append:
    at(0x420463b9);
    displace_source(*this, cx);
    do {
        at(0x420463bb);
        read_relative(*this, cx);
        at(0x420463bf);
        write_from(cx, 0, ax, 2);
        at(0x420463c2);
        set(cx, reg(cx) + 2);
        at(0x420463c5);
        logical(word(ax), 16);
        at(0x420463c8);
        if (zero())
            goto done;
        at(0x420463ca);
        sub(di, 1);
        at(0x420463cd);
    } while (!zero());
    at(0x420463cf);
    clear(ax);
    at(0x420463d1);
    write_from(dx, 0, ax, 2);
    runtime(0x420463d4, 0x42026fb4);
    at(0x420463d9);
    immediate(34);
    at(0x420463db);
    goto report;
reset:
    at(0x4204638b);
    clear(ax);
    at(0x4204638d);
    write_from(dx, 0, ax, 2);
invalid:
    runtime(0x42046390, 0x42026fb4);
    at(0x42046395);
    immediate(22);
report:
    at(0x42046397);
    pop(si);
    at(0x42046398);
    write_from(ax, 0, si);
    child(0x4204639a, 0x42028cdf);
done:
    at(0x4204639f);
    pop(di);
    at(0x420463a0);
    copy(ax, si);
    at(0x420463a2);
    pop(si);
    at(0x420463a3);
    pop(bx);
    at(0x420463a4);
    pop(bp);
    at(0x420463a5);
    ret(call);
}

void NameEngine::append_counted(const Call& call) const {
    prologue(0x4204d79a);
    at(0x4204d79f);
    pop(bp);
    at(0x4204d7a0);
    prologue(0x4204d7a5);
    at(0x4204d7aa);
    push(cx);
    at(0x4204d7ab);
    set(cx, slot(8));
    at(0x4204d7ae);
    push(bx);
    at(0x4204d7af);
    push(si);
    at(0x4204d7b0);
    push(di);
    at(0x4204d7b1);
    set(di, slot(20));
    at(0x4204d7b4);
    test(di);
    at(0x4204d7b6);
    if (zero()) {
        at(0x4204d7b8);
        test(cx);
        at(0x4204d7ba);
        if (zero()) {
            at(0x4204d7bc);
            const auto frame = cpu.reg(bp), count = cpu.reg(cx);
            const U address = frame.read() + 12, right = count.read();
            compare(load(address, 4, true), right);
            at(0x4204d7bf);
            if (zero())
                goto success;
            goto invalid;
        }
    } else {
        at(0x4204d7db);
        test(cx);
        at(0x4204d7dd);
        if (zero())
            goto invalid;
    }
    at(0x4204d7df);
    set(ax, slot(12));
    at(0x4204d7e2);
    test(ax);
    at(0x4204d7e4);
    if (zero())
        goto invalid;
    at(0x4204d7e6);
    set(bx, slot(16));
    at(0x4204d7e9);
    test(di);
    at(0x4204d7eb);
    if (!zero()) {
        at(0x4204d7ed);
        test(bx);
        at(0x4204d7ef);
        if (zero())
            goto reset;
    }
    at(0x4204d7f8);
    copy(si, ax);
    at(0x4204d7fa);
    save(local_count, di);
    at(0x4204d7fd);
    copy(dx, cx);
    at(0x4204d7ff);
    copy(ax, di);
    do {
        at(0x4204d801);
        cmp16(load(reg(dx), 2), 0);
        at(0x4204d805);
        if (zero())
            goto append;
        at(0x4204d807);
        add(dx, 2);
        at(0x4204d80a);
        sub(si, 1);
        at(0x4204d80d);
    } while (!zero());
    at(0x4204d80f);
    goto reset;
append:
    at(0x4204d811);
    compare(reg(di), full);
    at(0x4204d814);
    if (zero()) {
        at(0x4204d816);
        displace_source(*this, dx);
        do {
            at(0x4204d818);
            read_relative(*this, dx);
            at(0x4204d81c);
            write_from(dx, 0, ax, 2);
            at(0x4204d81f);
            set(dx, reg(dx) + 2);
            at(0x4204d822);
            logical(word(ax), 16);
            at(0x4204d825);
            if (zero())
                goto room;
            at(0x4204d827);
            sub(si, 1);
            at(0x4204d82a);
        } while (!zero());
        at(0x4204d82c);
    } else {
        at(0x4204d82e);
        test(di);
        at(0x4204d830);
        if (!zero()) {
            do {
                at(0x4204d832);
                set(ax, load(reg(bx), 2));
                at(0x4204d835);
                set(bx, reg(bx) + 2);
                at(0x4204d838);
                write_from(dx, 0, ax, 2);
                at(0x4204d83b);
                add(dx, 2);
                at(0x4204d83e);
                logical(word(ax), 16);
                at(0x4204d841);
                if (zero())
                    goto success;
                at(0x4204d843);
                set(ax, slot(local_count));
                at(0x4204d846);
                sub(si, 1);
                at(0x4204d849);
                if (zero())
                    break;
                at(0x4204d84b);
                sub(ax, 1);
                at(0x4204d84e);
                save(local_count, ax);
                at(0x4204d851);
            } while (!zero());
        }
        at(0x4204d853);
        test(ax);
        at(0x4204d855);
        if (zero()) {
            at(0x4204d857);
            write_from(dx, 0, ax, 2);
        }
    }
room:
    at(0x4204d85a);
    test(si);
    at(0x4204d85c);
    if (!zero())
        goto success;
    at(0x4204d85e);
    compare(reg(di), full);
    at(0x4204d861);
    if (zero()) {
        at(0x4204d863);
        set(ax, slot(12));
        at(0x4204d866);
        clear(dx);
        at(0x4204d868);
        immediate(80);
        at(0x4204d86a);
        const auto start = cpu.reg(cx), size = cpu.reg(ax), source = cpu.reg(dx);
        const U address = start.read() + size.read() * 2 - 2;
        store(address, source.read_masked(0xffff), 2);
        at(0x4204d86f);
        pop(ax);
        at(0x4204d870);
        goto done;
    }
    at(0x4204d875);
    clear(ax);
    at(0x4204d877);
    write_from(cx, 0, ax, 2);
    runtime(0x4204d87a, 0x42026fb4);
    at(0x4204d87f);
    immediate(34);
    at(0x4204d881);
    goto report;
reset:
    at(0x4204d7f1);
    clear(ax);
    at(0x4204d7f3);
    write_from(cx, 0, ax, 2);
    at(0x4204d7f6);
invalid:
    runtime(0x4204d7c5, 0x42026fb4);
    at(0x4204d7ca);
    immediate(22);
report:
    at(0x4204d7cc);
    pop(si);
    at(0x4204d7cd);
    write_from(ax, 0, si);
    child(0x4204d7cf, 0x42028cdf);
    at(0x4204d7d4);
    copy(ax, si);
    goto done;
success:
    at(0x4204d886);
    clear(ax);
    at(0x4204d888);
done:
    at(0x4204d7d6);
    pop(di);
    at(0x4204d7d7);
    pop(si);
    at(0x4204d7d8);
    pop(bx);
    at(0x4204d7d9);
    leave();
    at(0x4204d7da);
    ret(call);
}
} // namespace fc::text_detail
