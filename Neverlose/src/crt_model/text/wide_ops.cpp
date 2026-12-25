#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U back(U n) {
    return 0u - n;
}

// Capture register inputs together before any callback-backed acquisition.
void subtract_registers(const Integer& machine, R destination, R source) {
    const auto left = machine.cpu.reg(destination), right = machine.cpu.reg(source);
    const U a = left.read(), b = right.read(), value = a - b;
    machine.set(destination, value);
    machine.arithmetic(a, b, value, false);
}

void load_copy_word(const Integer& machine) {
    const auto offset = machine.cpu.reg(bx), cursor = machine.cpu.reg(dx);
    const U address = offset.read() + cursor.read();
    machine.set(ax, machine.load(address, 2));
}

void compare_to_ax(const NameEngine& machine, R base_register, U offset, bool stack = false) {
    const auto pointer = machine.cpu.reg(base_register), accumulator = machine.cpu.reg(ax);
    const U address = pointer.read() + offset, right = accumulator.read_masked(0xffffu);
    machine.cmp16(machine.load(address, 2, stack), right);
}
} // namespace

void NameEngine::copy_entry(const Call& call) const {
    prologue(0x4204d88d);
    at(0x4204d892);
    pop(bp);
    at(0x4204d893);
    return copy_counted(call);
}

void NameEngine::copy_counted(const Call& call) const {
    prologue(0x4204d898);
    at(0x4204d89d);
    push(cx);
    at(0x4204d89e);
    set(cx, slot(8));
    at(0x4204d8a1);
    push(bx);
    at(0x4204d8a2);
    set(bx, slot(16));
    at(0x4204d8a5);
    push(si);
    at(0x4204d8a6);
    set(si, slot(20));
    at(0x4204d8a9);
    push(di);
    at(0x4204d8aa);
    test(si);
    at(0x4204d8ac);
    if (zero()) {
        at(0x4204d8ae);
        test(cx);
        at(0x4204d8b0);
        if (zero()) {
            // A null destination is valid only when both sizes are zero.
            at(0x4204d8b2);
            const auto frame = cpu.reg(bp), count = cpu.reg(si);
            const U address = frame.read() + 12, right = count.read();
            compare(load(address, 4, true), right);
            at(0x4204d8b5);
            if (zero())
                goto success;
            goto invalid;
        }
    } else {
        at(0x4204d8cd);
        test(cx);
        at(0x4204d8cf);
        if (zero())
            goto invalid;
    }

    at(0x4204d8d1);
    set(ax, slot(12));
    at(0x4204d8d4);
    test(ax);
    at(0x4204d8d6);
    if (zero())
        goto invalid;
    at(0x4204d8d8);
    test(si);
    at(0x4204d8da);
    if (zero()) {
        at(0x4204d8dc);
        clear(ax);
        at(0x4204d8de);
        write_from(cx, 0, ax, 2);
        goto success;
    }
    at(0x4204d8e5);
    test(bx);
    at(0x4204d8e7);
    if (zero()) {
        at(0x4204d8e9);
        clear(ax);
        at(0x4204d8eb);
        write_from(cx, 0, ax, 2);
        at(0x4204d8ee);
        goto invalid;
    }

    // EBX becomes the byte displacement from destination to source.
    // Read each WORD at the time of its MOVZX, including on overlap.
    at(0x4204d8f0);
    subtract_registers(*this, bx, cx);
    at(0x4204d8f2);
    save(back(4), si);
    at(0x4204d8f5);
    copy(dx, cx);
    at(0x4204d8f7);
    copy(di, ax);
    at(0x4204d8f9);
    compare(reg(si), full);
    at(0x4204d8fc);
    if (zero()) {
        do {
            at(0x4204d8fe);
            load_copy_word(*this);
            at(0x4204d902);
            write_from(dx, 0, ax, 2);
            at(0x4204d905);
            set(dx, reg(dx) + 2);
            at(0x4204d908);
            logical(word(ax), 16);
            at(0x4204d90b);
            if (zero())
                goto success;
            at(0x4204d90d);
            sub(di, 1);
            at(0x4204d910);
        } while (!zero());
        at(0x4204d912);
    } else {
        do {
            at(0x4204d914);
            load_copy_word(*this);
            at(0x4204d918);
            write_from(dx, 0, ax, 2);
            at(0x4204d91b);
            set(dx, reg(dx) + 2);
            at(0x4204d91e);
            logical(word(ax), 16);
            at(0x4204d921);
            if (zero())
                goto success;
            at(0x4204d923);
            set(ax, slot(back(4)));
            at(0x4204d926);
            sub(di, 1);
            at(0x4204d929);
            if (zero())
                break;
            at(0x4204d92b);
            sub(ax, 1);
            at(0x4204d92e);
            save(back(4), ax);
            at(0x4204d931);
        } while (!zero());
        at(0x4204d933);
        test(ax);
        at(0x4204d935);
        if (zero()) {
            at(0x4204d937);
            write_from(dx, 0, ax, 2);
        }
    }

    at(0x4204d93a);
    test(di);
    at(0x4204d93c);
    if (!zero())
        goto success;
    at(0x4204d93e);
    compare(reg(si), full);
    at(0x4204d941);
    if (zero()) {
        // Truncation replaces the last copied WORD and returns 80.
        at(0x4204d943);
        set(ax, slot(12));
        at(0x4204d946);
        clear(dx);
        at(0x4204d948);
        immediate(80);
        at(0x4204d94a);
        const auto start = cpu.reg(cx), size = cpu.reg(ax), source = cpu.reg(dx);
        const U address = start.read() + size.read() * 2 - 2;
        store(address, source.read_masked(0xffffu), 2);
        at(0x4204d94f);
        pop(ax);
        at(0x4204d950);
        goto done;
    }
    at(0x4204d955);
    clear(ax);
    at(0x4204d957);
    write_from(cx, 0, ax, 2);
    runtime(0x4204d95a, 0x42026fb4);
    at(0x4204d95f);
    immediate(34);
    at(0x4204d961);
    goto report;

invalid:
    runtime(0x4204d8b7, 0x42026fb4);
    at(0x4204d8bc);
    immediate(22);
report:
    at(0x4204d8be);
    pop(si);
    at(0x4204d8bf);
    write_from(ax, 0, si);
    child(0x4204d8c1, 0x42028cdf);
    at(0x4204d8c6);
    copy(ax, si);
    goto done;

success:
    at(0x4204d8e1);
    clear(ax);
    at(0x4204d8e3);
done:
    at(0x4204d8c8);
    pop(di);
    at(0x4204d8c9);
    pop(si);
    at(0x4204d8ca);
    pop(bx);
    at(0x4204d8cb);
    leave();
    at(0x4204d8cc);
    ret(call);
}

void NameEngine::span(const Call& call) const {
    prologue(0x4204d966);
    at(0x4204d96b);
    push(cx);
    at(0x4204d96c);
    push(cx);
    at(0x4204d96d);
    set(dx, slot(8));
    at(0x4204d970);
    clear(ax);
    at(0x4204d972);
    push(bx);
    at(0x4204d973);
    push(si);
    at(0x4204d974);
    push(di);
    at(0x4204d975);
    copy(cx, dx);
    at(0x4204d977);
    compare_to_ax(*this, dx, 0);
    at(0x4204d97a);
    if (zero())
        goto distance;

    // Cache only the first delimiter. A mismatch reloads the next one
    // and restores the original string pointer from the argument slot.
    at(0x4204d97c);
    set(si, slot(12));
    at(0x4204d97f);
    set(bx, load(reg(si), 2));
    do {
        at(0x4204d982);
        copy(di, si);
        at(0x4204d984);
        logical(word(bx), 16);
        at(0x4204d987);
        if (!zero()) {
            at(0x4204d989);
            set(ax, load(reg(cx), 2));
            at(0x4204d98c);
            save(back(4), ax);
            at(0x4204d98f);
            copy(ax, bx);
            do {
                at(0x4204d991);
                compare_to_ax(*this, bp, back(4), true);
                at(0x4204d995);
                if (zero())
                    goto distance;
                at(0x4204d997);
                add(di, 2);
                at(0x4204d99a);
                set(ax, load(reg(di), 2));
                at(0x4204d99d);
                copy(dx, ax);
                at(0x4204d99f);
                save(back(8), dx);
                at(0x4204d9a2);
                set(dx, slot(8));
                at(0x4204d9a5);
                logical(word(ax), 16);
                at(0x4204d9a8);
            } while (!zero());
            at(0x4204d9aa);
            clear(ax);
        }
        at(0x4204d9ac);
        add(cx, 2);
        at(0x4204d9af);
        compare_to_ax(*this, cx, 0);
        at(0x4204d9b2);
    } while (!zero());

distance:
    at(0x4204d9b4);
    pop(di);
    at(0x4204d9b5);
    subtract_registers(*this, cx, dx);
    at(0x4204d9b7);
    sar1(cx);
    at(0x4204d9b9);
    pop(si);
    at(0x4204d9ba);
    copy(ax, cx);
    at(0x4204d9bc);
    pop(bx);
    at(0x4204d9bd);
    leave();
    at(0x4204d9be);
    ret(call);
}

void NameEngine::compare_entry(const Call& call) const {
    prologue(0x4202de0b);
    at(0x4202de10);
    compare(load(0x42528708), 0);
    at(0x4202de17);
    if (!zero()) {
        at(0x4202de42);
        immediate(0);
        at(0x4202de44);
        push_slot(12);
        at(0x4202de47);
        push_slot(8);
        child(0x4202de4a, 0x4202de54);
        at(0x4202de4f);
        add(sp, 12);
        at(0x4202de52);
        pop(bp);
        at(0x4202de53);
        ret(call);
        return;
    }
    at(0x4202de19);
    compare(slot(8), 0);
    at(0x4202de1d);
    if (!zero()) {
        at(0x4202de36);
        compare(slot(12), 0);
        at(0x4202de3a);
        if (!zero()) {
            at(0x4202de3c);
            pop(bp);
            at(0x4202de3d);
            return compare_ascii(call);
        }
    }
    runtime(0x4202de1f, 0x42026fb4);
    at(0x4202de24);
    store(reg(ax), 22);
    child(0x4202de2a, 0x42028cdf);
    at(0x4202de2f);
    set(ax, 0x7fffffffu);
    at(0x4202de34);
    pop(bp);
    at(0x4202de35);
    ret(call);
}

void NameEngine::compare_locale(const Call& call) const {
    prologue(0x4202de54);
    at(0x4202de59);
    sub(sp, 16);
    at(0x4202de5c);
    push(si);
    at(0x4202de5d);
    set(si, slot(8));
    at(0x4202de60);
    test(si);
    at(0x4202de62);
    if (zero()) {
        runtime(0x4202de64, 0x42026fb4);
        at(0x4202de69);
        store(reg(ax), 22);
        child(0x4202de6f, 0x42028cdf);
        at(0x4202de74);
        set(ax, 0x7fffffffu);
        at(0x4202de79);
        goto restore_si;
    }
    at(0x4202de7e);
    push(di);
    at(0x4202de7f);
    set(di, slot(12));
    at(0x4202de82);
    test(di);
    at(0x4202de84);
    if (zero()) {
        runtime(0x4202de86, 0x42026fb4);
        at(0x4202de8b);
        store(reg(ax), 22);
        child(0x4202de91, 0x42028cdf);
        at(0x4202de96);
        set(ax, 0x7fffffffu);
        at(0x4202de9b);
        goto restore_di;
    }
    at(0x4202de9d);
    push_slot(16);
    at(0x4202dea0);
    set(cx, reg(bp) - 16);
    runtime(0x4202dea3, 0x4200d7bb);
    at(0x4202dea8);
    set(ax, slot(back(12)));
    at(0x4202deab);
    compare(load(reg(ax) + 0xa8), 0);
    at(0x4202deb2);
    if (zero()) {
        at(0x4202deb4);
        push(di);
        at(0x4202deb5);
        push(si);
        child(0x4202deb6, 0x4202df0c);
        at(0x4202debb);
        pop(cx);
        at(0x4202debc);
        pop(cx);
        at(0x4202debd);
        copy(cx, ax);
        at(0x4202debf);
    } else {
        at(0x4202dec1);
        push(bx);
        do {
            // The first two arguments remain on the stack through the
            // second fold. Only the low WORD of each result is compared.
            at(0x4202dec2);
            set(ax, load(reg(si), 2));
            at(0x4202dec5);
            set(cx, reg(bp) - 12);
            at(0x4202dec8);
            push(cx);
            at(0x4202dec9);
            push(ax);
            at(0x4202deca);
            set(si, reg(si) + 2);
            child(0x4202decd, 0x4202df49);
            at(0x4202ded2);
            set(cx, reg(bp) - 12);
            at(0x4202ded5);
            set(bx, word(ax));
            at(0x4202ded8);
            set(ax, load(reg(di), 2));
            at(0x4202dedb);
            set(di, reg(di) + 2);
            at(0x4202dede);
            push(cx);
            at(0x4202dedf);
            push(ax);
            child(0x4202dee0, 0x4202df49);
            at(0x4202dee5);
            set(ax, word(ax));
            at(0x4202dee8);
            copy(cx, bx);
            at(0x4202deea);
            add(sp, 16);
            at(0x4202deed);
            subtract_registers(*this, cx, ax);
            at(0x4202deef);
            if (!zero())
                break;
            at(0x4202def1);
            test(bx);
            at(0x4202def3);
        } while (!zero());
        at(0x4202def5);
        pop(bx);
    }

    at(0x4202def6);
    cmp_byte(slot(back(4), 1));
    at(0x4202defa);
    if (!zero()) {
        at(0x4202defc);
        set(ax, slot(back(16)));
        at(0x4202deff);
        and_data(reg(ax) + 0x350, 0xfffffffdu);
    }
    at(0x4202df06);
    copy(ax, cx);
restore_di:
    at(0x4202df08);
    pop(di);
restore_si:
    at(0x4202df09);
    pop(si);
    at(0x4202df0a);
    leave();
    at(0x4202df0b);
    ret(call);
}

void NameEngine::compare_ascii(const Call& call) const {
    prologue(0x4202df0c);
    at(0x4202df11);
    push(si);
    at(0x4202df12);
    set(si, slot(8));
    at(0x4202df15);
    push(di);
    at(0x4202df16);
    set(di, slot(12));
    do {
        at(0x4202df19);
        set(cx, load(reg(si), 2));
        at(0x4202df1c);
        set(si, reg(si) + 2);
        at(0x4202df1f);
        set(ax, reg(cx) - 0x41);
        at(0x4202df22);
        compare(reg(ax), 25);
        at(0x4202df25);
        if (!above()) {
            at(0x4202df27);
            add(cx, 32);
        }
        at(0x4202df2a);
        set(dx, load(reg(di), 2));
        at(0x4202df2d);
        add(di, 2);
        at(0x4202df30);
        set(ax, reg(dx) - 0x41);
        at(0x4202df33);
        compare(reg(ax), 25);
        at(0x4202df36);
        if (!above()) {
            at(0x4202df38);
            add(dx, 32);
        }
        at(0x4202df3b);
        copy(ax, cx);
        at(0x4202df3d);
        subtract_registers(*this, ax, dx);
        at(0x4202df3f);
        if (!zero())
            break;
        at(0x4202df41);
        test(cx);
        at(0x4202df43);
    } while (!zero());
    at(0x4202df45);
    pop(di);
    at(0x4202df46);
    pop(si);
    at(0x4202df47);
    pop(bp);
    at(0x4202df48);
    ret(call);
}

void NameEngine::fold(const Call& call) const {
    prologue(0x4202df49);
    at(0x4202df4e);
    set(ax, slot(8));
    at(0x4202df51);
    set(cx, 256);
    at(0x4202df56);
    cmp16(word(ax), word(cx));
    at(0x4202df59);
    if ((flags.read(cf) & cf) == 0) {
        // The range check consumes AX, but the helper gets the whole DWORD.
        at(0x4202df7b);
        push_slot(12);
        at(0x4202df7e);
        push(ax);
        child(0x4202df7f, 0x42034b21);
        at(0x4202df84);
        pop(cx);
        at(0x4202df85);
        pop(cx);
        at(0x4202df86);
        pop(bp);
        at(0x4202df87);
        ret(call);
        return;
    }
    at(0x4202df5b);
    set(cx, low(ax));
    at(0x4202df5e);
    logical(load(0x42164062 + 2 * reg(cx), 1) & 1, 8);
    at(0x4202df66);
    if (!zero()) {
        at(0x4202df68);
        set(ax, slot(12));
        at(0x4202df6b);
        set(ax, load(reg(ax)));
        at(0x4202df6d);
        set(ax, load(reg(ax) + 0x94));
        at(0x4202df73);
        const auto index = cpu.reg(cx), table = cpu.reg(ax);
        const U address = index.read() + table.read();
        part(ax, load(address, 1), 8);
    }
    at(0x4202df76);
    set(ax, low(ax));
    at(0x4202df79);
    pop(bp);
    at(0x4202df7a);
    ret(call);
}

} // namespace fc::text_detail
