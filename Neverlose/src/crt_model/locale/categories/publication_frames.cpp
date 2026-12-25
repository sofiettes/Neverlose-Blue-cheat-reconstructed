#include "names.hpp"

namespace fc::text_detail {
// The three ordinary cleanup helpers inherit EBP. Each uses the
// third argument of its enclosing frame to locate the cleanup data.
void NameEngine::reset_locked(const Call& call) const {
    at(0x4203f754);
    immediate(12);
    at(0x4203f756);
    immediate(0x42238240);
    LocaleEngine::runtime(0x4203f75b, 0x41e02a10);
    at(0x4203f760);
    set(ax, slot(8));
    at(0x4203f763);
    push_data(ax, 0);
    LocaleEngine::runtime(0x4203f765, 0x4202a185);
    at(0x4203f76a);
    pop(cx);
    at(0x4203f76b);
    clear_local(0u - 4);
    at(0x4203f76f);
    set(si, 0x4252870c);
    at(0x4203f774);
    set(di, 0x424ae0d8);
    for (;;) {
        // The cursor is saved on the final pass as well.
        at(0x4203f779);
        save(0u - 28, si);
        at(0x4203f77c);
        compare(reg(si), 0x42528710);
        at(0x4203f782);
        if (zero())
            break;
        at(0x4203f784);
        compare_data_register(si, 0, di);
        at(0x4203f786);
        if (!zero()) {
            at(0x4203f788);
            push(di);
            at(0x4203f789);
            push(si);
            runtime(0x4203f78a, 0x4204cc65);
            at(0x4203f78f);
            pop(cx);
            at(0x4203f790);
            pop(cx);
            at(0x4203f791);
            write_from(si, 0, ax);
        }
        at(0x4203f793);
        add(si, 4);
        at(0x4203f796);
    }
    at(0x4203f798);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x4203f79f, 0x4203f7b6);
    at(0x4203f7a4);
    set(cx, slot(0u - 16));
    at(0x4203f7a7);
    cpu.define_exception_chain_head(reg(cx));
    at(0x4203f7ae);
    pop(cx);
    at(0x4203f7af);
    pop(di);
    at(0x4203f7b0);
    pop(si);
    at(0x4203f7b1);
    pop(bx);
    at(0x4203f7b2);
    leave();
    at(0x4203f7b3);
    ret(call, 12);
}

void NameEngine::reset_unlock(const Call& call) const {
    at(0x4203f7b6);
    set(ax, slot(16));
    at(0x4203f7b9);
    push_data(ax, 0);
    LocaleEngine::runtime(0x4203f7bb, 0x4202a19c);
    at(0x4203f7c0);
    pop(cx);
    at(0x4203f7c1);
    ret(call);
}

void NameEngine::publish_locked(const Call& call) const {
    at(0x4203f7c2);
    immediate(8);
    at(0x4203f7c4);
    immediate(0x42238260);
    LocaleEngine::runtime(0x4203f7c9, 0x41e02a10);
    at(0x4203f7ce);
    set(ax, slot(8));
    at(0x4203f7d1);
    push_data(ax, 0);
    LocaleEngine::runtime(0x4203f7d3, 0x4202a185);
    at(0x4203f7d8);
    pop(cx);
    at(0x4203f7d9);
    clear_local(0u - 4);
    at(0x4203f7dd);
    set(cx, slot(12));
    child(0x4203f7e0, 0x4203f13c);
    at(0x4203f7e5);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x4203f7ec, 0x4203f803);
    at(0x4203f7f1);
    set(cx, slot(0u - 16));
    at(0x4203f7f4);
    cpu.define_exception_chain_head(reg(cx));
    at(0x4203f7fb);
    pop(cx);
    at(0x4203f7fc);
    pop(di);
    at(0x4203f7fd);
    pop(si);
    at(0x4203f7fe);
    pop(bx);
    at(0x4203f7ff);
    leave();
    at(0x4203f800);
    ret(call, 12);
}

void NameEngine::publish_unlock(const Call& call) const {
    at(0x4203f803);
    set(ax, slot(16));
    at(0x4203f806);
    push_data(ax, 0);
    LocaleEngine::runtime(0x4203f808, 0x4202a19c);
    at(0x4203f80d);
    pop(cx);
    at(0x4203f80e);
    ret(call);
}

void NameEngine::publication_frame(const Call& call) const {
    at(0x4203f80f);
    immediate(8);
    at(0x4203f811);
    immediate(0x42238280);
    LocaleEngine::runtime(0x4203f816, 0x41e02a10);
    at(0x4203f81b);
    clear_local(0u - 4);
    at(0x4203f81f);
    set(cx, slot(12));
    child(0x4203f822, 0x4203f0d2);
    at(0x4203f827);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x4203f82e, 0x4203f845);
    at(0x4203f833);
    set(cx, slot(0u - 16));
    at(0x4203f836);
    cpu.define_exception_chain_head(reg(cx));
    at(0x4203f83d);
    pop(cx);
    at(0x4203f83e);
    pop(di);
    at(0x4203f83f);
    pop(si);
    at(0x4203f840);
    pop(bx);
    at(0x4203f841);
    leave();
    at(0x4203f842);
    ret(call, 12);
}

void NameEngine::publication_clear(const Call& call) const {
    at(0x4203f845);
    set(ax, slot(16));
    at(0x4203f848);
    set(ax, load(reg(ax)));
    at(0x4203f84a);
    set(ax, load(reg(ax)));
    at(0x4203f84c);
    and_data(reg(ax) + 0x350, 0xffffffefu);
    at(0x4203f853);
    ret(call);
}
} // namespace fc::text_detail
