#include "names.hpp"

namespace fc::text_detail {
void NameEngine::number_init(const Call& call) const {
    prologue(0x420103d0);
    at(0x420103d5);
    copy(dx, cx);
    at(0x420103d7);
    set(cx, slot(8));
    at(0x420103da);
    store(reg(dx) + 0x14, 0, 1);
    at(0x420103de);
    store(reg(dx), 0);
    at(0x420103e4);
    store(reg(dx) + 8, 0, 1);
    at(0x420103e8);
    store(reg(dx) + 0x1c, 0, 1);
    at(0x420103ec);
    store(reg(dx) + 0x24, 0, 1);
    at(0x420103f0);
    test(cx);
    at(0x420103f2);
    if (!zero()) {
        at(0x420103f4);
        set(ax, load(reg(cx)));
        at(0x420103f6);
        set(cx, load(reg(cx) + 4));
        at(0x420103f9);
        write_from(dx, 0xc, ax);
        at(0x420103fc);
        copy(ax, dx);
        at(0x420103fe);
        store(reg(dx) + 0x14, 1, 1);
        at(0x42010402);
        write_from(dx, 0x10, cx);
        at(0x42010405);
        pop(bp);
        at(0x42010406);
        ret(call, 4);
        return;
    }
    at(0x42010409);
    compare(load(0x42528708), 0);
    at(0x42010410);
    if (zero()) {
        at(0x42010412);
        set(ax, load(0x424ae190));
        at(0x42010417);
        set(cx, load(0x424ae194));
        at(0x4201041d);
        store(reg(dx) + 0x14, 1, 1);
        at(0x42010421);
        write_from(dx, 0x10, cx);
        at(0x42010424);
        write_from(dx, 0xc, ax);
    }
    at(0x42010427);
    copy(ax, dx);
    at(0x42010429);
    pop(bp);
    at(0x4201042a);
    ret(call, 4);
}

void NameEngine::number_finish(const Call& call) const {
    at(0x42010430);
    copy(di, di);
    at(0x42010432);
    push(si);
    at(0x42010433);
    push(di);
    at(0x42010434);
    copy(di, cx);
    at(0x42010436);
    const U marker = load(reg(di) + 0x14, 1);
    arithmetic(marker, 2, (marker - 2) & 0xffu, false, false, 0x80);
    at(0x4201043a);
    if (zero()) {
        at(0x4201043c);
        set(ax, load(reg(di)));
        at(0x4201043e);
        and_data(reg(ax) + 0x350, 0xfffffffdu);
    }
    at(0x42010445);
    cmp_byte(load(reg(di) + 0x1c, 1));
    at(0x42010449);
    if (!zero()) {
        at(0x4201044b);
        set(si, load(reg(di) + 0x18));
        child(0x4201044e, 0x42010470);
        at(0x42010453);
        write_from(ax, 0x10, si);
    }
    at(0x42010456);
    cmp_byte(load(reg(di) + 0x24, 1));
    at(0x4201045a);
    if (!zero()) {
        at(0x4201045c);
        set(si, load(reg(di) + 0x20));
        at(0x4201045f);
        copy(cx, di);
        child(0x42010461, 0x42010470);
        at(0x42010466);
        write_from(ax, 0x14, si);
    }
    at(0x42010469);
    pop(di);
    at(0x4201046a);
    pop(si);
    at(0x4201046b);
    ret(call);
}

void NameEngine::number_thread(const Call& call) const {
    prologue(0x42010470);
    at(0x42010475);
    push(cx);
    at(0x42010476);
    push(di);
    at(0x42010477);
    copy(di, cx);
    at(0x42010479);
    compare(load(reg(di)), 0);
    at(0x4201047c);
    if (zero()) {
        indirect(0x4201047e, 0x421b8de8);
        at(0x42010484);
        cmp_byte(load(reg(di) + 8, 1));
        at(0x42010488);
        save(0u - 4, ax);
        at(0x4201048b);
        if (zero()) {
            at(0x4201048d);
            store(reg(di) + 4, 0);
            at(0x42010494);
            clear(ax);
            at(0x42010496);
            store(reg(di) + 8, 1, 1);
            at(0x4201049a);
        } else {
            at(0x4201049c);
            set(ax, load(reg(di) + 4));
        }
        at(0x4201049f);
        push(si);
        at(0x420104a0);
        push(ax);
        at(0x420104a1);
        set(ax, reg(bp) - 4);
        at(0x420104a4);
        push(ax);
        runtime(0x420104a5, 0x4203dcf2);
        at(0x420104aa);
        add(sp, 8);
        at(0x420104ad);
        copy(si, ax);
        at(0x420104af);
        write_from(di, 0, si);
        at(0x420104b1);
        push_slot(0u - 4);
        indirect(0x420104b4, 0x421b8f50);
        at(0x420104ba);
        test(si);
        at(0x420104bc);
        pop(si);
        at(0x420104bd);
        if (zero()) {
            runtime(0x420104c6, 0x4202f699);
            at(0x420104cb);
            throw LocaleTrap{0x420104cb};
        }
    }
    at(0x420104bf);
    set(ax, load(reg(di)));
    at(0x420104c1);
    pop(di);
    at(0x420104c2);
    copy(sp, bp);
    at(0x420104c4);
    pop(bp);
    at(0x420104c5);
    ret(call);
}

void NameEngine::number_acquire(const Call& call) const {
    prologue(0x420104d0);
    at(0x420104d5);
    push(cx);
    at(0x420104d6);
    push(bx);
    at(0x420104d7);
    push(si);
    at(0x420104d8);
    push(di);
    at(0x420104d9);
    copy(bx, cx);
    child(0x420104db, 0x42010470);
    at(0x420104e0);
    push_data(bx, 4);
    at(0x420104e3);
    set(si, reg(bx) + 0xc);
    at(0x420104e6);
    save(0u - 4, ax);
    at(0x420104e9);
    push(si);
    at(0x420104ea);
    set(dx, load(reg(ax) + 0x4c));
    at(0x420104ed);
    set(di, reg(bx) + 0x10);
    at(0x420104f0);
    write_from(si, 0, dx);
    at(0x420104f2);
    set(dx, load(reg(ax) + 0x48));
    at(0x420104f5);
    push(ax);
    at(0x420104f6);
    write_from(di, 0, dx);
    child(0x420104f8, 0x4203e12d);

    // Keep the first argument triple on the stack. The second call uses
    // freshly read state and the caller removes all six words together.
    at(0x420104fd);
    push_data(bx, 4);
    at(0x42010500);
    set(si, slot(0u - 4));
    at(0x42010503);
    push(di);
    at(0x42010504);
    push(si);
    child(0x42010505, 0x4203e15e);
    at(0x4201050a);
    set(ax, load(reg(si) + 0x350));
    at(0x42010510);
    add(sp, 0x18);
    at(0x42010513);
    logical(low(ax) & 2u, 8);
    at(0x42010515);
    if (zero()) {
        at(0x42010517);
        const U value = reg(ax) | 2u;
        set(ax, value);
        logical(value);
        at(0x4201051a);
        write_from(si, 0x350, ax);
        at(0x42010520);
        store(reg(bx) + 0x14, 2, 1);
    }
    at(0x42010524);
    pop(di);
    at(0x42010525);
    pop(si);
    at(0x42010526);
    pop(bx);
    at(0x42010527);
    copy(sp, bp);
    at(0x42010529);
    pop(bp);
    at(0x4201052a);
    ret(call);
}

namespace {
// The two indexed checks differ only at the data reference and call target.
void check_number_field(const NameEngine& m, const Call& call, U base, U table, U target) {
    m.prologue(base);
    m.at(base + 5);
    m.set(ax, m.slot(0x10));
    m.at(base + 8);
    m.push(si);
    m.at(base + 9);
    m.set(si, m.slot(0xc));
    m.at(base + 12);
    m.set(cx, m.load(m.reg(si)));
    m.at(base + 14);
    const auto current = m.cpu.reg(cx), index = m.cpu.reg(ax);
    const U value = current.read(), address = table + index.read() * 4u;
    m.compare(value, m.load(address));
    m.at(base + 21);
    if (!m.zero()) {
        m.at(base + 23);
        m.set(cx, m.slot(8));
        m.at(base + 26);
        m.set(ax, m.load(0x424ae8b0));
        m.at(base + 31);
        m.masked(m.reg(cx), ax);
        m.at(base + 37);
        if (m.zero()) {
            m.runtime(base + 39, target);
            m.at(base + 44);
            m.write_from(si, 0, ax);
        }
    }
    m.at(base + 46);
    m.pop(si);
    m.at(base + 47);
    m.pop(bp);
    m.at(base + 48);
    m.ret(call);
}
} // namespace

void NameEngine::number_primary(const Call& call) const {
    check_number_field(*this, call, 0x4203e12d, 0x4252870c, 0x4204cbe4);
}

void NameEngine::number_secondary(const Call& call) const {
    check_number_field(*this, call, 0x4203e15e, 0x42528af4, 0x420414a1);
}
} // namespace fc::text_detail
