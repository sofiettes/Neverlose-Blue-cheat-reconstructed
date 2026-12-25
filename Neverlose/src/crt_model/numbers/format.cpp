#include "names.hpp"

namespace fc::text_detail {
namespace {
void divide_by_radix(const NameEngine& m) {
    const auto high = m.cpu.reg(dx), low_word = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U hi = high.read(), lo = low_word.read(), address = frame.read() + 0x14;
    const U divisor = m.load(address, 4, true);
    // DIV faults before either destination changes if the quotient would
    // require more than 32 bits. All six modeled flags are undefined on success.
    if (divisor == 0 || hi >= divisor)
        throw Reject("format DIV outside the ordinary path through #DE");
    const auto dividend = (std::uint64_t(hi) << 32) | lo;
    m.set(ax, static_cast<U>(dividend / divisor));
    m.set(dx, static_cast<U>(dividend % divisor));
    m.flags.apply({0, 0, all});
}

void add_digit(const NameEngine& m) {
    const auto left = m.cpu.reg(ax), right = m.cpu.reg(cx);
    const U a = left.read_masked(0xffff), b = right.read_masked(0xffff);
    const U result = (a + b) & 0xffffu;
    m.part(ax, result, 16);
    m.arithmetic(a, b, result, true, false, 0x8000);
}

void compare_sign_byte(const NameEngine& m) {
    const auto frame = m.cpu.reg(bp), source = m.cpu.reg(cx);
    const U address = frame.read() + 0x18, right = source.read_masked(0xff);
    const U left = m.load(address, 1, true);
    m.arithmetic(left, right, (left - right) & 0xffu, false, false, 0x80);
}
} // namespace

void NameEngine::format_entry(const Call& call) const {
    prologue(0x4204c0b0);
    at(0x4204c0b5);
    push(cx);
    at(0x4204c0b6);
    compare(slot(0x14), 10);
    at(0x4204c0ba);
    if (zero()) {
        at(0x4204c0bc);
        compare(slot(8), 0);
        at(0x4204c0c0);
        store(reg(bp) - 4, 1, 1, true);
        at(0x4204c0c4);
        const U f = flags.read(sf | of);
        if (bool(f & sf) != bool(f & of))
            goto arguments;
    }
    at(0x4204c0c6);
    store(reg(bp) - 4, 0, 1, true);
arguments:
    // The local is passed as a whole DWORD with its three old high bytes.
    at(0x4204c0ca);
    push_slot(0u - 4);
    at(0x4204c0cd);
    push_slot(0x14);
    at(0x4204c0d0);
    push_slot(0x10);
    at(0x4204c0d3);
    push_slot(0xc);
    at(0x4204c0d6);
    push_slot(8);
    child(0x4204c0d9, 0x4204c258);
    at(0x4204c0de);
    add(sp, 0x14);
    at(0x4204c0e1);
    leave();
    at(0x4204c0e2);
    ret(call);
}

void NameEngine::format_checked(const Call& call) const {
    prologue(0x4204c258);
    at(0x4204c25d);
    set(cx, slot(0xc));
    at(0x4204c260);
    push(si);
    at(0x4204c261);
    test(cx);
    at(0x4204c263);
    if (zero()) {
        runtime(0x4204c265, 0x42026fb4);
        at(0x4204c26a);
        immediate(0x16);
        at(0x4204c26c);
        pop(si);
        at(0x4204c26d);
        write_from(ax, 0, si);
        child(0x4204c26f, 0x42028cdf);
        at(0x4204c274);
        copy(ax, si);
        at(0x4204c276);
        goto finish;
    }
    at(0x4204c278);
    set(dx, slot(0x10));
    at(0x4204c27b);
    push(bx);
    at(0x4204c27c);
    test(dx);
    at(0x4204c27e);
    if (zero())
        goto invalid;
    at(0x4204c280);
    set(bx, slot(0x18));
    at(0x4204c283);
    clear(ax);
    at(0x4204c285);
    write_from(cx, 0, ax, 2);
    at(0x4204c288);
    set(ax, low(bx));
    at(0x4204c28b);
    add(ax, 1, true);
    at(0x4204c28c);
    compare(reg(dx), reg(ax));
    at(0x4204c28e);
    if (!above()) {
        runtime(0x4204c290, 0x42026fb4);
        at(0x4204c295);
        immediate(0x22);
        at(0x4204c297);
        goto report;
    }
    at(0x4204c299);
    set(si, slot(0x14));
    at(0x4204c29c);
    set(ax, reg(si) - 2);
    at(0x4204c29f);
    compare(reg(ax), 0x22);
    at(0x4204c2a2);
    if (!above())
        goto digits;
invalid:
    runtime(0x4204c2a4, 0x42026fb4);
    at(0x4204c2a9);
    immediate(0x16);
report:
    at(0x4204c2ab);
    pop(si);
    at(0x4204c2ac);
    write_from(ax, 0, si);
    child(0x4204c2ae, 0x42028cdf);
    at(0x4204c2b3);
    copy(ax, si);
    at(0x4204c2b5);
    goto restore;
digits:
    at(0x4204c2b7);
    push(bx);
    at(0x4204c2b8);
    push(si);
    at(0x4204c2b9);
    push(dx);
    at(0x4204c2ba);
    push(cx);
    at(0x4204c2bb);
    push_slot(8);
    child(0x4204c2be, 0x4204c2ca);
    at(0x4204c2c3);
    add(sp, 0x14);
restore:
    at(0x4204c2c6);
    pop(bx);
finish:
    at(0x4204c2c7);
    pop(si);
    at(0x4204c2c8);
    pop(bp);
    at(0x4204c2c9);
    ret(call);
}

void NameEngine::format_digits(const Call& call) const {
    prologue(0x4204c2ca);
    at(0x4204c2cf);
    sub(sp, 0xc);
    at(0x4204c2d2);
    set(ax, slot(0xc));
    at(0x4204c2d5);
    clear(cx);
    at(0x4204c2d7);
    push(bx);
    at(0x4204c2d8);
    set(bx, slot(8));
    at(0x4204c2db);
    push(si);
    at(0x4204c2dc);
    copy(si, ax);
    at(0x4204c2de);
    save(0u - 8, ax);
    at(0x4204c2e1);
    push(di);
    at(0x4204c2e2);
    save(0u - 4, cx);
    at(0x4204c2e5);
    compare_sign_byte(*this);
    at(0x4204c2e8);
    if (!zero()) {
        at(0x4204c2ea);
        immediate(0x2d);
        at(0x4204c2ec);
        pop(cx);
        at(0x4204c2ed);
        write_from(ax, 0, cx, 2);
        at(0x4204c2f0);
        set(si, reg(ax) + 2);
        at(0x4204c2f3);
        clear(cx);
        at(0x4204c2f5);
        save(0u - 8, si);
        at(0x4204c2f8);
        add(cx, 1, true);
        at(0x4204c2f9);
        negate(bx);
        at(0x4204c2fb);
        save(0u - 4, cx);
    }
    at(0x4204c2fe);
    save(0u - 0xc, si);
    at(0x4204c301);
    set(si, slot(0u - 8));
    do {
        // The remainder and quotient come from separate reads of the radix.
        at(0x4204c304);
        clear(dx);
        at(0x4204c306);
        copy(ax, bx);
        at(0x4204c308);
        divide_by_radix(*this);
        at(0x4204c30b);
        copy(ax, bx);
        at(0x4204c30d);
        copy(di, si);
        at(0x4204c30f);
        copy(cx, dx);
        at(0x4204c311);
        clear(dx);
        at(0x4204c313);
        divide_by_radix(*this);
        at(0x4204c316);
        immediate(9);
        at(0x4204c318);
        copy(bx, ax);
        at(0x4204c31a);
        set(dx, reg(si) + 2);
        at(0x4204c31d);
        pop(ax);
        at(0x4204c31e);
        compare(reg(ax), reg(cx));
        at(0x4204c320);
        borrow_mask(ax);
        at(0x4204c322);
        const U offset = cpu.reg(ax).read_masked(0x27u) & 0x27u;
        set(ax, offset);
        logical(offset);
        at(0x4204c325);
        add(ax, 0x30);
        at(0x4204c328);
        add_digit(*this);
        at(0x4204c32b);
        set(cx, slot(0x10));
        at(0x4204c32e);
        write_from(si, 0, ax, 2);
        at(0x4204c331);
        set(ax, slot(0u - 4));
        at(0x4204c334);
        add(ax, 1, true);
        at(0x4204c335);
        save(0u - 4, ax);
        at(0x4204c338);
        test(bx);
        at(0x4204c33a);
        if (zero())
            break;
        at(0x4204c33c);
        copy(si, dx);
        at(0x4204c33e);
        compare(reg(ax), reg(cx));
        at(0x4204c340);
    } while (flags.read(cf) & cf);
    at(0x4204c342);
    set(si, slot(0u - 0xc));
    at(0x4204c345);
    compare(reg(ax), reg(cx));
    at(0x4204c347);
    if (!(flags.read(cf) & cf)) {
        // A full buffer retains the digit writes beyond the first word.
        at(0x4204c349);
        set(ax, slot(0xc));
        at(0x4204c34c);
        clear(cx);
        at(0x4204c34e);
        write_from(ax, 0, cx, 2);
        runtime(0x4204c351, 0x42026fb4);
        at(0x4204c356);
        immediate(0x22);
        at(0x4204c358);
        pop(si);
        at(0x4204c359);
        write_from(ax, 0, si);
        child(0x4204c35b, 0x42028cdf);
        at(0x4204c360);
        copy(ax, si);
        at(0x4204c362);
    } else {
        at(0x4204c364);
        clear(ax);
        at(0x4204c366);
        write_from(dx, 0, ax, 2);
        // Even a single digit takes the first swap through both WORD stores.
        do {
            at(0x4204c369);
            part(ax, load(reg(si), 2), 16);
            at(0x4204c36c);
            set(cx, load(reg(di), 2));
            at(0x4204c36f);
            write_from(di, 0, ax, 2);
            at(0x4204c372);
            sub(di, 2);
            at(0x4204c375);
            write_from(si, 0, cx, 2);
            at(0x4204c378);
            add(si, 2);
            at(0x4204c37b);
            compare(reg(si), reg(di));
            at(0x4204c37d);
        } while (flags.read(cf) & cf);
        at(0x4204c37f);
        clear(ax);
    }
    at(0x4204c381);
    pop(di);
    at(0x4204c382);
    pop(si);
    at(0x4204c383);
    pop(bx);
    at(0x4204c384);
    leave();
    at(0x4204c385);
    ret(call);
}
} // namespace fc::text_detail
