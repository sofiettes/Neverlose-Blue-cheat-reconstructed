#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U below(U distance) {
    return 0u - distance;
}

// Installation realigns ESP. EBX keeps the original parameter frame.
void push_original(const Integer& m, U offset) {
    const auto top = m.cpu.reg(sp), frame = m.cpu.reg(bx);
    const U before = top.read(), address = frame.read() + offset;
    m.cpu.push_word_with_captured_esp(before, m.load(address, 4, true));
}

void copy_mb_words(const NameEngine& m) {
    const U step = m.upper_writes.backward ? 0u - 4u : 4u;
    for (;;) {
        const auto count = m.cpu.reg(cx), source = m.cpu.reg(si), destination = m.cpu.reg(di);
        const U left = count.read();
        if (!left)
            return;
        const U from = source.read(), to = destination.read();
        const U value = m.load(from);
        m.store(to, value);
        m.set(si, from + step);
        m.set(di, to + step);
        m.set(cx, left - 1);
    }
}

void compare_capacity(const NameEngine& m) {
    const auto frame = m.cpu.reg(bp), count = m.cpu.reg(si);
    const U address = frame.read() + 12, value = count.read();
    m.compare(m.load(address, 4, true), value);
}

void table_policy(const Integer& m) {
    const auto base = m.cpu.reg(cx), mask = m.cpu.reg(ax);
    const U address = base.read() + 0x350, value = mask.read();
    m.logical(m.load(address) & value);
}
} // namespace

// The failure path clears the whole destination before testing capacity
// again. Preserve that second read, including when clears overlap the frame.
void NameEngine::mb_copy(const Call& call) const {
    prologue(0x4201b218);
    at(0x4201b21d);
    push(si);
    at(0x4201b21e);
    set(si, slot(0x14));
    at(0x4201b221);
    test(si);
    at(0x4201b223);
    if (!zero())
        goto check;
    at(0x4201b225);
    clear(ax);
    at(0x4201b227);
    goto done;
check:
    at(0x4201b229);
    set(ax, slot(8));
    at(0x4201b22c);
    test(ax);
    at(0x4201b22e);
    if (!zero())
        goto source;
    runtime(0x4201b230, 0x42026fb4);
    at(0x4201b235);
    immediate(22);
    at(0x4201b237);
    pop(si);
    at(0x4201b238);
    write_from(ax, 0, si);
    child(0x4201b23a, 0x42028cdf);
    at(0x4201b23f);
    copy(ax, si);
    at(0x4201b241);
    goto done;
source:
    at(0x4201b243);
    push(di);
    at(0x4201b244);
    set(di, slot(0x10));
    at(0x4201b247);
    test(di);
    at(0x4201b249);
    if (zero())
        goto erase;
    at(0x4201b24b);
    compare_capacity(*this);
    at(0x4201b24e);
    if (flags.read(cf) & cf)
        goto erase;
    at(0x4201b250);
    push(si);
    at(0x4201b251);
    push(di);
    at(0x4201b252);
    push(ax);
    child(0x4201b253, 0x4200c9a0);
    at(0x4201b258);
    add(sp, 12);
    at(0x4201b25b);
    clear(ax);
    at(0x4201b25d);
    goto restore;
erase:
    at(0x4201b25f);
    push_slot(12);
    at(0x4201b262);
    immediate(0);
    at(0x4201b264);
    push(ax);
    child(0x4201b265, 0x4200cf20);
    at(0x4201b26a);
    add(sp, 12);
    at(0x4201b26d);
    test(di);
    at(0x4201b26f);
    if (!zero())
        goto size;
    runtime(0x4201b271, 0x42026fb4);
    at(0x4201b276);
    immediate(22);
    at(0x4201b278);
    goto report;
size:
    at(0x4201b27a);
    compare_capacity(*this);
    at(0x4201b27d);
    if (!(flags.read(cf) & cf))
        goto changed;
    runtime(0x4201b27f, 0x42026fb4);
    at(0x4201b284);
    immediate(34);
report:
    at(0x4201b286);
    pop(si);
    at(0x4201b287);
    write_from(ax, 0, si);
    child(0x4201b289, 0x42028cdf);
    at(0x4201b28e);
    copy(ax, si);
    at(0x4201b290);
    goto restore;
changed:
    at(0x4201b292);
    immediate(22);
    at(0x4201b294);
    pop(ax);
restore:
    at(0x4201b295);
    pop(di);
done:
    at(0x4201b296);
    pop(si);
    at(0x4201b297);
    pop(bp);
    at(0x4201b298);
    ret(call);
}

void NameEngine::mb_install(const Call& call) const {
    at(0x42041875);
    copy(di, di);
    at(0x42041877);
    push(bx);
    at(0x42041878);
    copy(bx, sp);
    at(0x4204187a);
    push(cx);
    at(0x4204187b);
    push(cx);
    at(0x4204187c);
    set(sp, reg(sp) & 0xfffffff8u);
    logical(reg(sp));
    at(0x4204187f);
    add(sp, 4);
    at(0x42041882);
    push(bp);
    at(0x42041883);
    set(bp, load(reg(bx) + 4, 4, true));
    at(0x42041886);
    write_from(sp, 4, bp, 4, true);
    at(0x4204188a);
    copy(bp, sp);
    at(0x4204188c);
    sub(sp, 0x238);
    at(0x42041892);
    push(si);
    at(0x42041893);
    push(di);
    at(0x42041894);
    push_original(*this, 0x14);
    at(0x42041897);
    push_original(*this, 0x10);
    runtime(0x4204189a, 0x420417d5);
    at(0x4204189f);
    push_original(*this, 8);
    child(0x420418a2, 0x42041701);
    at(0x420418a7);
    set(cx, load(reg(bx) + 0x10, 4, true));
    at(0x420418aa);
    add(sp, 12);
    at(0x420418ad);
    save(below(12), ax);
    at(0x420418b0);
    set(cx, load(reg(cx) + 0x48));
    at(0x420418b3);
    compare_register_data(ax, cx, 4);
    at(0x420418b6);
    if (!zero())
        goto allocate;
    at(0x420418b8);
    clear(ax);
    at(0x420418ba);
    goto finish;
allocate:
    at(0x420418bf);
    immediate(0x220);
    runtime(0x420418c4, 0x4203d872);
    at(0x420418c9);
    save(below(4), ax);
    at(0x420418cc);
    pop(cx);
    at(0x420418cd);
    test(ax);
    at(0x420418cf);
    if (!zero())
        goto clone;
    at(0x420418d1);
    push(ax);
    runtime(0x420418d2, 0x4203d838);
    at(0x420418d7);
    set(ax, full);
    logical(full);
    at(0x420418da);
    goto discard_argument;
clone:
    // Preserve both word copies and the intermediate stack snapshot.
    at(0x420418df);
    set(si, load(reg(bx) + 0x10, 4, true));
    at(0x420418e2);
    set(di, reg(bp) - 0x238);
    at(0x420418e8);
    set(dx, 0x88);
    at(0x420418ed);
    copy(cx, dx);
    at(0x420418ef);
    push(ax);
    at(0x420418f0);
    set(si, load(reg(si) + 0x48));
    at(0x420418f3);
    push_slot(below(12));
    at(0x420418f6);
    copy_mb_words(*this);
    at(0x420418f8);
    copy(cx, dx);
    at(0x420418fa);
    set(si, reg(bp) - 0x238);
    at(0x42041900);
    copy(di, ax);
    at(0x42041902);
    copy_mb_words(*this);
    at(0x42041904);
    and_data(reg(ax), 0);
    child(0x42041907, 0x420414fc);
    at(0x4204190c);
    copy(di, ax);
    at(0x4204190e);
    set(si, full);
    logical(full);
    at(0x42041911);
    pop(cx);
    at(0x42041912);
    pop(cx);
    at(0x42041913);
    compare(reg(di), reg(si));
    at(0x42041915);
    if (!zero())
        goto commit;
    runtime(0x42041917, 0x42026fb4);
    at(0x4204191c);
    store(reg(ax), 22);
    at(0x42041922);
    set(ax, slot(below(4)));
    at(0x42041925);
    push(ax);
    runtime(0x42041926, 0x4203d838);
    at(0x4204192b);
    copy(ax, si);
    at(0x4204192d);
    goto discard_argument;
commit:
    at(0x42041932);
    cmp_byte(load(reg(bx) + 12, 1, true));
    at(0x42041936);
    if (!zero())
        goto release;
    child(0x42041938, 0x4203e1ef);
release:
    at(0x4204193d);
    set(ax, load(reg(bx) + 0x10, 4, true));
    at(0x42041940);
    set(ax, load(reg(ax) + 0x48));
    at(0x42041943);
    locked_xadd(reg(ax), si);
    at(0x42041947);
    sub(si, 1, true);
    at(0x42041948);
    if (!zero())
        goto set_local;
    at(0x4204194a);
    set(ax, load(reg(bx) + 0x10, 4, true));
    at(0x4204194d);
    compare(load(reg(ax) + 0x48), 0x424ae380);
    at(0x42041954);
    if (zero())
        goto set_local;
    at(0x42041956);
    push_data(ax, 0x48);
    runtime(0x42041959, 0x4203d838);
    at(0x4204195e);
    pop(cx);
set_local:
    at(0x4204195f);
    set(ax, slot(below(4)));
    at(0x42041962);
    store(reg(ax), 1);
    at(0x42041968);
    set(cx, load(reg(bx) + 0x10, 4, true));
    at(0x4204196b);
    write_from(cx, 0x48, ax);
    at(0x4204196e);
    set(cx, load(reg(bx) + 0x10, 4, true));
    at(0x42041971);
    set(ax, load(0x424ae8b0));
    at(0x42041976);
    table_policy(*this);
    at(0x4204197c);
    if (!zero())
        goto committed;
    at(0x4204197e);
    set(ax, reg(bx) + 0x10);
    at(0x42041981);
    save(below(0x14), ax);
    at(0x42041984);
    set(cx, reg(bp) - 5);
    at(0x42041987);
    immediate(5);
    at(0x42041989);
    set(ax, reg(bx) + 0x14);
    at(0x4204198c);
    save(below(0x10), ax);
    at(0x4204198f);
    pop(ax);
    at(0x42041990);
    save(below(12), ax);
    at(0x42041993);
    save(below(4), ax);
    at(0x42041996);
    set(ax, reg(bp) - 12);
    at(0x42041999);
    push(ax);
    at(0x4204199a);
    set(ax, reg(bp) - 0x14);
    at(0x4204199d);
    push(ax);
    at(0x4204199e);
    set(ax, reg(bp) - 4);
    at(0x420419a1);
    push(ax);
    child(0x420419a2, 0x42041c30);
    at(0x420419a7);
    cmp_byte(load(reg(bx) + 12, 1, true));
    at(0x420419ab);
    if (zero())
        goto committed;
    at(0x420419ad);
    set(ax, load(reg(bx) + 0x14, 4, true));
    at(0x420419b0);
    set(ax, load(reg(ax)));
    at(0x420419b2);
    store(0x424ae194, reg(ax));
committed:
    at(0x420419b7);
    immediate(0);
    runtime(0x420419b9, 0x4203d838);
    at(0x420419be);
    copy(ax, di);
discard_argument:
    at(0x420419c0);
    pop(cx);
finish:
    at(0x420419c1);
    pop(di);
    at(0x420419c2);
    pop(si);
    at(0x420419c3);
    copy(sp, bp);
    at(0x420419c5);
    pop(bp);
    at(0x420419c6);
    copy(sp, bx);
    at(0x420419c8);
    pop(bx);
    at(0x420419c9);
    ret(call);
}

// The two checkable copies run before the shared reference changes.
void NameEngine::mb_publish(const Call& call) const {
    at(0x420419ca);
    copy(di, di);
    at(0x420419cc);
    push(si);
    at(0x420419cd);
    copy(si, cx);
    at(0x420419cf);
    set(cx, 0x101);
    at(0x420419d4);
    push(cx);
    at(0x420419d5);
    set(ax, load(reg(si)));
    at(0x420419d7);
    set(ax, load(reg(ax)));
    at(0x420419d9);
    set(ax, load(reg(ax) + 0x48));
    at(0x420419dc);
    add(ax, 0x18);
    at(0x420419df);
    push(ax);
    at(0x420419e0);
    push(cx);
    at(0x420419e1);
    push_absolute(0x42528aec);
    child(0x420419e7, 0x4201b218);
    at(0x420419ec);
    set(ax, load(reg(si)));
    at(0x420419ee);
    set(cx, 0x100);
    at(0x420419f3);
    push(cx);
    at(0x420419f4);
    set(ax, load(reg(ax)));
    at(0x420419f6);
    set(ax, load(reg(ax) + 0x48));
    at(0x420419f9);
    add(ax, 0x119);
    at(0x420419fe);
    push(ax);
    at(0x420419ff);
    push(cx);
    at(0x42041a00);
    push_absolute(0x42528af0);
    child(0x42041a06, 0x4201b218);
    at(0x42041a0b);
    set(ax, load(reg(si) + 4));
    at(0x42041a0e);
    add(sp, 0x20);
    at(0x42041a11);
    set(cx, full);
    logical(full);
    at(0x42041a14);
    set(ax, load(reg(ax)));
    at(0x42041a16);
    set(ax, load(reg(ax)));
    at(0x42041a18);
    locked_xadd(reg(ax), cx);
    at(0x42041a1c);
    if (!zero())
        goto publish;
    at(0x42041a1e);
    set(ax, load(reg(si) + 4));
    at(0x42041a21);
    set(ax, load(reg(ax)));
    at(0x42041a23);
    compare(load(reg(ax)), 0x424ae380);
    at(0x42041a29);
    if (zero())
        goto publish;
    at(0x42041a2b);
    push_data(ax, 0);
    runtime(0x42041a2d, 0x4203d838);
    at(0x42041a32);
    pop(cx);
publish:
    at(0x42041a33);
    set(ax, load(reg(si)));
    at(0x42041a35);
    set(dx, load(reg(ax)));
    at(0x42041a37);
    set(ax, load(reg(si) + 4));
    at(0x42041a3a);
    set(cx, load(reg(ax)));
    at(0x42041a3c);
    set(ax, load(reg(dx) + 0x48));
    at(0x42041a3f);
    write_from(cx, 0, ax);
    at(0x42041a41);
    set(ax, load(reg(si)));
    at(0x42041a43);
    set(ax, load(reg(ax)));
    at(0x42041a45);
    set(ax, load(reg(ax) + 0x48));
    at(0x42041a48);
    locked_increment(reg(ax), true);
    at(0x42041a4b);
    pop(si);
    at(0x42041a4c);
    ret(call);
}

void NameEngine::mb_lock(const Call& call) const {
    at(0x42041c30);
    immediate(8);
    at(0x42041c32);
    immediate(0x42238340);
    LocaleEngine::runtime(0x42041c37, 0x41e02a10);
    at(0x42041c3c);
    set(ax, slot(8));
    at(0x42041c3f);
    push_data(ax, 0);
    LocaleEngine::runtime(0x42041c41, 0x4202a185);
    at(0x42041c46);
    pop(cx);
    at(0x42041c47);
    clear_local(below(4));
    at(0x42041c4b);
    set(cx, slot(12));
    child(0x42041c4e, 0x420419ca);
    at(0x42041c53);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x42041c5a, 0x42041c71);
    at(0x42041c5f);
    set(cx, slot(below(16)));
    at(0x42041c62);
    cpu.define_exception_chain_head(reg(cx));
    at(0x42041c69);
    pop(cx);
    at(0x42041c6a);
    pop(di);
    at(0x42041c6b);
    pop(si);
    at(0x42041c6c);
    pop(bx);
    at(0x42041c6d);
    leave();
    at(0x42041c6e);
    ret(call, 12);
}

void NameEngine::mb_unlock(const Call& call) const {
    at(0x42041c71);
    set(ax, slot(16));
    at(0x42041c74);
    push_data(ax, 0);
    LocaleEngine::runtime(0x42041c76, 0x4202a19c);
    at(0x42041c7b);
    pop(cx);
    at(0x42041c7c);
    ret(call);
}
} // namespace fc::text_detail
