#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U by_id = 0x4216b138, by_name = 0x4216b858;
constexpr U row_count = 228;

void indirect_esi(const NameEngine& m, U site) {
    m.at(site);
    const auto top = m.cpu.reg(sp), target = m.cpu.reg(si);
    const U before = top.read(), address = target.read();
    const auto call = m.cpu.begin_call_with_captured_esp(site, 2, before);
    m.external(call, address, false);
}

void subtract(const NameEngine& m, R dest, R source) {
    const auto left = m.cpu.reg(dest), right = m.cpu.reg(source);
    const U a = left.read(), b = right.read();
    m.set(dest, a - b);
    m.arithmetic(a, b, a - b, false);
}

bool negative(const NameEngine& m) {
    return (m.flags.read(sf) & sf) != 0;
}

bool less(const NameEngine& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

void sum_bounds(const NameEngine& m) {
    const auto last = m.cpu.reg(bx), first = m.cpu.reg(di);
    m.set(ax, last.read() + first.read());
}
} // namespace

void NameEngine::lookup_id_to_name(const Call& call) const {
    at(0x4204011f);
    immediate(0x42165fa4);
    at(0x42040124);
    immediate(0x42165f9c);
    at(0x42040129);
    immediate(0x42194480);
    at(0x4204012e);
    immediate(0x12);
    runtime(0x42040130, 0x4203ffb0);
    at(0x42040135);
    add(sp, 16);
    at(0x42040138);
    ret(call);
}

void NameEngine::lookup_name_to_id(const Call& call) const {
    at(0x42040139);
    immediate(0x42165fac);
    at(0x4204013e);
    immediate(0x42165fa4);
    at(0x42040143);
    immediate(0x4219dae8);
    at(0x42040148);
    immediate(0x13);
    runtime(0x4204014a, 0x4203ffb0);
    at(0x4204014f);
    add(sp, 16);
    at(0x42040152);
    ret(call);
}

void NameEngine::id_to_name(const Call& call) const {
    prologue(0x4203fd0a);
    at(0x4203fd0f);
    push(si);
    child(0x4203fd10, 0x4204011f);
    at(0x4203fd15);
    copy(si, ax);
    at(0x4203fd17);
    test(si);
    at(0x4203fd19);
    if (!zero()) {
        at(0x4203fd1b);
        push_slot(20);
        at(0x4203fd1e);
        copy(cx, si);
        at(0x4203fd20);
        push_slot(16);
        at(0x4203fd23);
        push_slot(12);
        at(0x4203fd26);
        push_slot(8);
        indirect(0x4203fd29, 0x42529000);
        indirect_esi(*this, 0x4203fd2f);
        at(0x4203fd31);
    } else {
        at(0x4203fd33);
        push_slot(16);
        at(0x4203fd36);
        push_slot(12);
        at(0x4203fd39);
        push_slot(8);
        child(0x4203fd3c, 0x4204ec81);
        at(0x4203fd41);
        add(sp, 12);
    }
    at(0x4203fd44);
    pop(si);
    at(0x4203fd45);
    pop(bp);
    at(0x4203fd46);
    ret(call, 16);
}

void NameEngine::name_to_id(const Call& call) const {
    prologue(0x4203fd49);
    at(0x4203fd4e);
    push(si);
    child(0x4203fd4f, 0x42040139);
    at(0x4203fd54);
    copy(si, ax);
    at(0x4203fd56);
    test(si);
    at(0x4203fd58);
    if (!zero()) {
        at(0x4203fd5a);
        push_slot(12);
        at(0x4203fd5d);
        copy(cx, si);
        at(0x4203fd5f);
        push_slot(8);
        indirect(0x4203fd62, 0x42529000);
        indirect_esi(*this, 0x4203fd68);
        at(0x4203fd6a);
    } else {
        at(0x4203fd6c);
        push_slot(8);
        child(0x4203fd6f, 0x4204ec55);
        at(0x4203fd74);
        pop(cx);
    }
    at(0x4203fd75);
    pop(si);
    at(0x4203fd76);
    pop(bp);
    at(0x4203fd77);
    ret(call, 8);
}

void NameEngine::id_from_table(const Call& call) const {
    prologue(0x4204ec55);
    at(0x4204ec5a);
    compare(slot(8), 0);
    at(0x4204ec5e);
    if (zero())
        goto absent;
    at(0x4204ec60);
    push_slot(8);
    child(0x4204ec63, 0x4204ed24);
    at(0x4204ec68);
    pop(cx);
    at(0x4204ec69);
    test(ax);
    at(0x4204ec6b);
    if (negative(*this))
        goto absent;
    at(0x4204ec6d);
    compare(reg(ax), row_count);
    at(0x4204ec72);
    if (!(flags.read(cf) & cf))
        goto absent;
    at(0x4204ec74);
    set(ax, load(by_id + reg(ax) * 8));
    at(0x4204ec7b);
    pop(bp);
    at(0x4204ec7c);
    ret(call);
    return;
absent:
    at(0x4204ec7d);
    clear(ax);
    at(0x4204ec7f);
    pop(bp);
    at(0x4204ec80);
    ret(call);
}

// Search the actual stored order. Compare at most 85 UTF-16 units with
// the earlier ASCII routine. Do not repair out-of-order table entries.
void NameEngine::index_by_name(const Call& call) const {
    prologue(0x4204ed24);
    at(0x4204ed29);
    push(bx);
    at(0x4204ed2a);
    push(si);
    at(0x4204ed2b);
    push(di);
    at(0x4204ed2c);
    clear(di);
    at(0x4204ed2e);
    set(bx, row_count - 1);
    do {
        at(0x4204ed33);
        sum_bounds(*this);
        at(0x4204ed36);
        set(dx, (reg(ax) >> 31) ? full : 0u);
        at(0x4204ed37);
        subtract(*this, ax, dx);
        at(0x4204ed39);
        copy(si, ax);
        at(0x4204ed3b);
        sar1(si);
        at(0x4204ed3d);
        immediate(85);
        at(0x4204ed3f);
        const auto top = cpu.reg(sp), index = cpu.reg(si);
        const U before = top.read(), address = by_name + index.read() * 8;
        cpu.push_word_with_captured_esp(before, load(address));
        at(0x4204ed46);
        push_slot(8);
        child(0x4204ed49, 0x4202e0a7);
        at(0x4204ed4e);
        add(sp, 12);
        at(0x4204ed51);
        test(ax);
        at(0x4204ed53);
        if (zero())
            goto found;
        at(0x4204ed55);
        if (negative(*this)) {
            at(0x4204ed57);
            set(bx, reg(si) - 1);
            at(0x4204ed5a);
        } else {
            at(0x4204ed5c);
            set(di, reg(si) + 1);
        }
        at(0x4204ed5f);
        compare(reg(di), reg(bx));
        at(0x4204ed61);
    } while (signed_le());
    at(0x4204ed63);
    set(ax, full);
    logical(full);
    at(0x4204ed66);
    goto done;
found:
    at(0x4204ed68);
    set(ax, load(by_name + reg(si) * 8 + 4));
done:
    at(0x4204ed6f);
    pop(di);
    at(0x4204ed70);
    pop(si);
    at(0x4204ed71);
    pop(bx);
    at(0x4204ed72);
    pop(bp);
    at(0x4204ed73);
    ret(call);
}

void NameEngine::name_from_table(const Call& call) const {
    prologue(0x4204ec81);
    at(0x4204ec86);
    set(cx, slot(8));
    at(0x4204ec89);
    push(bx);
    at(0x4204ec8a);
    push(si);
    at(0x4204ec8b);
    push(di);
    at(0x4204ec8c);
    test(cx);
    at(0x4204ec8e);
    if (zero())
        goto fail;
    at(0x4204ec90);
    compare(reg(cx), 0x400);
    at(0x4204ec96);
    if (zero())
        goto fail;
    at(0x4204ec98);
    compare(reg(cx), 0x800);
    at(0x4204ec9e);
    if (zero())
        goto fail;
    at(0x4204eca0);
    compare(slot(12), 0);
    at(0x4204eca4);
    set(si, slot(16));
    at(0x4204eca7);
    if (zero()) {
        at(0x4204eca9);
        test(si);
        at(0x4204ecab);
        if (!signed_le())
            goto fail;
    }
    at(0x4204ecad);
    test(si);
    at(0x4204ecaf);
    if (negative(*this))
        goto fail;
    at(0x4204ecb1);
    clear(di);
    at(0x4204ecb3);
    set(bx, row_count - 1);
    do {
        at(0x4204ecb8);
        sum_bounds(*this);
        at(0x4204ecbb);
        set(dx, (reg(ax) >> 31) ? full : 0u);
        at(0x4204ecbc);
        subtract(*this, ax, dx);
        at(0x4204ecbe);
        copy(dx, cx);
        at(0x4204ecc0);
        sar1(ax);
        at(0x4204ecc2);
        const auto left = cpu.reg(dx), index = cpu.reg(ax);
        const U a = left.read(), b = load(by_id + index.read() * 8);
        set(dx, a - b);
        arithmetic(a, b, a - b, false);
        at(0x4204ecc9);
        if (zero())
            goto found;
        at(0x4204eccb);
        test(dx);
        at(0x4204eccd);
        if (negative(*this)) {
            at(0x4204eccf);
            set(bx, reg(ax) - 1);
            at(0x4204ecd2);
        } else {
            at(0x4204ecd4);
            set(di, reg(ax) + 1);
        }
        at(0x4204ecd7);
        compare(reg(di), reg(bx));
        at(0x4204ecd9);
    } while (signed_le());
fail:
    at(0x4204ecdb);
    clear(ax);
done:
    at(0x4204ecdd);
    pop(di);
    at(0x4204ecde);
    pop(si);
    at(0x4204ecdf);
    pop(bx);
    at(0x4204ece0);
    pop(bp);
    at(0x4204ece1);
    ret(call);
    return;
found:
    at(0x4204ece2);
    test(ax);
    at(0x4204ece4);
    if (negative(*this))
        goto fail;
    at(0x4204ece6);
    set(bx, load(by_id + reg(ax) * 8 + 4));
    at(0x4204eced);
    immediate(85);
    at(0x4204ecef);
    push(bx);
    child(0x4204ecf0, 0x42034fb2);
    at(0x4204ecf5);
    copy(di, ax);
    at(0x4204ecf7);
    pop(cx);
    at(0x4204ecf8);
    pop(cx);
    at(0x4204ecf9);
    test(si);
    at(0x4204ecfb);
    if (signed_le())
        goto length;
    at(0x4204ecfd);
    compare(reg(di), reg(si));
    at(0x4204ecff);
    if (!less(*this))
        goto fail;
    at(0x4204ed01);
    push(bx);
    at(0x4204ed02);
    push(si);
    at(0x4204ed03);
    push_slot(12);
    child(0x4204ed06, 0x4203f854);
    at(0x4204ed0b);
    add(sp, 12);
    at(0x4204ed0e);
    test(ax);
    at(0x4204ed10);
    if (!zero())
        goto invalid;
length:
    at(0x4204ed12);
    set(ax, reg(di) + 1);
    at(0x4204ed15);
    goto done;
invalid:
    at(0x4204ed17);
    clear(ax);
    at(0x4204ed19);
    push(ax);
    at(0x4204ed1a);
    push(ax);
    at(0x4204ed1b);
    push(ax);
    at(0x4204ed1c);
    push(ax);
    at(0x4204ed1d);
    push(ax);
    terminal(0x4204ed1e, 0x4204ed23);
}

void NameEngine::copy_terminated(const Call& call) const {
    prologue(0x4203f854);
    at(0x4203f859);
    set(dx, slot(8));
    at(0x4203f85c);
    push(si);
    at(0x4203f85d);
    push(di);
    at(0x4203f85e);
    test(dx);
    at(0x4203f860);
    if (zero())
        goto invalid;
    at(0x4203f862);
    set(cx, slot(12));
    at(0x4203f865);
    test(cx);
    at(0x4203f867);
    if (zero())
        goto invalid;
    at(0x4203f869);
    set(si, slot(16));
    at(0x4203f86c);
    test(si);
    at(0x4203f86e);
    if (!zero())
        goto begin;
    at(0x4203f870);
    clear(ax);
    at(0x4203f872);
    write_from(dx, 0, ax, 2);
invalid:
    runtime(0x4203f875, 0x42026fb4);
    at(0x4203f87a);
    immediate(22);
report:
    at(0x4203f87c);
    pop(si);
    at(0x4203f87d);
    write_from(ax, 0, si);
    child(0x4203f87f, 0x42028cdf);
finish:
    at(0x4203f884);
    pop(di);
    at(0x4203f885);
    copy(ax, si);
    at(0x4203f887);
    pop(si);
    at(0x4203f888);
    pop(bp);
    at(0x4203f889);
    ret(call);
    return;
begin:
    at(0x4203f88a);
    copy(di, dx);
    at(0x4203f88c);
    subtract(*this, si, dx);
    do {
        at(0x4203f88e);
        const auto offset = cpu.reg(si), cursor = cpu.reg(di);
        set(ax, load(offset.read() + cursor.read(), 2));
        at(0x4203f892);
        write_from(di, 0, ax, 2);
        at(0x4203f895);
        set(di, reg(di) + 2);
        at(0x4203f898);
        logical(word(ax), 16);
        at(0x4203f89b);
        if (zero())
            goto success;
        at(0x4203f89d);
        sub(cx, 1);
        at(0x4203f8a0);
    } while (!zero());
    at(0x4203f8a2);
    test(cx);
    at(0x4203f8a4);
    if (!zero())
        goto success;
    at(0x4203f8a6);
    clear(ax);
    at(0x4203f8a8);
    write_from(dx, 0, ax, 2);
    runtime(0x4203f8ab, 0x42026fb4);
    at(0x4203f8b0);
    immediate(34);
    at(0x4203f8b2);
    goto report;
success:
    at(0x4203f8b4);
    clear(si);
    at(0x4203f8b6);
    goto finish;
}
} // namespace fc::text_detail
