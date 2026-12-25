#include "locale.hpp"

namespace fc::text_detail {
namespace {
constexpr U back(U n) {
    return 0u - n;
}
}

// The enclosing context initializer passes three distinct argument
// addresses. Resolve the third one in the cleanup rather than reusing
// the first argument or its earlier lock number.
void LocaleEngine::initialize_reference(const Call& call) const {
    at(0x4203df67);
    immediate(8);
    at(0x4203df69);
    immediate(0x422381c0);
    runtime(0x4203df6e, 0x41e02a10);
    at(0x4203df73);
    set(ax, slot(8));
    at(0x4203df76);
    push_data(ax, 0);
    runtime(0x4203df78, 0x4202a185);
    at(0x4203df7d);
    pop(cx);
    at(0x4203df7e);
    clear_local(back(4));
    at(0x4203df82);
    set(ax, slot(12));
    at(0x4203df85);
    set(ax, load(reg(ax)));
    at(0x4203df87);
    set(ax, load(reg(ax)));
    at(0x4203df89);
    set(ax, load(reg(ax) + 0x48));
    at(0x4203df8c);
    locked_increment(reg(ax), true);
    at(0x4203df8f);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x4203df96, 0x4203dfad);
    at(0x4203df9b);
    set(cx, slot(back(16)));
    at(0x4203df9e);
    cpu.define_exception_chain_head(reg(cx));
    at(0x4203dfa5);
    pop(cx);
    at(0x4203dfa6);
    pop(di);
    at(0x4203dfa7);
    pop(si);
    at(0x4203dfa8);
    pop(bx);
    at(0x4203dfa9);
    leave();
    at(0x4203dfaa);
    ret(call, 12);
}

void LocaleEngine::finish_reference(const Call& call) const {
    at(0x4203dfad);
    set(ax, slot(16));
    at(0x4203dfb0);
    push_data(ax, 0);
    runtime(0x4203dfb2, 0x4202a19c);
    at(0x4203dfb7);
    pop(cx);
    at(0x4203dfb8);
    ret(call);
}

// The entry at each unlock is reached by an ordinary local CALL. The
// preceding three-byte unwind-only loads are outside these two entries.
void LocaleEngine::unlock(const Call& call, bool primary) const {
    if (primary) {
        at(0x4204cc44);
        immediate(4);
        runtime(0x4204cc46, 0x4202a19c);
        at(0x4204cc4b);
        pop(cx);
        at(0x4204cc4c);
        ret(call);
    } else {
        at(0x42041854);
        immediate(5);
        runtime(0x42041856, 0x4202a19c);
        at(0x4204185b);
        pop(cx);
        at(0x4204185c);
        ret(call);
    }
}

void LocaleEngine::primary_refresh(const Call& call) const {
    at(0x4204cbe4);
    immediate(12);
    at(0x4204cbe6);
    immediate(0x422384f0);
    runtime(0x4204cbeb, 0x41e02a10);
    at(0x4204cbf0);
    clear_local(back(28));
    child(0x4204cbf4, 0x4203dac4);
    at(0x4204cbf9);
    set(di, reg(ax) + 0x4c);
    at(0x4204cbfc);
    set(cx, load(0x424ae8b0));
    at(0x4204cc02);
    masked(reg(ax), cx);
    at(0x4204cc08);
    if (!zero()) {
        at(0x4204cc0a);
        set(si, load(reg(di)));
        at(0x4204cc0c);
        test(si);
        at(0x4204cc0e);
        if (!zero())
            goto finish;
    }
    at(0x4204cc10);
    immediate(4);
    runtime(0x4204cc12, 0x4202a185);
    at(0x4204cc17);
    pop(cx);
    at(0x4204cc18);
    clear_local(back(4));
    at(0x4204cc1c);
    push_absolute(0x4252870c);
    at(0x4204cc22);
    push(di);
    child(0x4204cc23, 0x4204cc65);
    at(0x4204cc28);
    pop(cx);
    at(0x4204cc29);
    pop(cx);
    at(0x4204cc2a);
    copy(si, ax);
    at(0x4204cc2c);
    save(back(28), si);
    at(0x4204cc2f);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x4204cc36, 0x4204cc44);
    at(0x4204cc3b);
    test(si);
    at(0x4204cc3d);
    if (zero())
        terminal(0x4204cc5f, 0x4204cc64);
    at(0x4204cc3f);
finish:
    at(0x4204cc4d);
    copy(ax, si);
    at(0x4204cc4f);
    set(cx, slot(back(16)));
    at(0x4204cc52);
    cpu.define_exception_chain_head(reg(cx));
    at(0x4204cc59);
    pop(cx);
    at(0x4204cc5a);
    pop(di);
    at(0x4204cc5b);
    pop(si);
    at(0x4204cc5c);
    pop(bx);
    at(0x4204cc5d);
    leave();
    at(0x4204cc5e);
    ret(call);
}

void LocaleEngine::secondary_refresh(const Call& call) const {
    at(0x420417d5);
    immediate(12);
    at(0x420417d7);
    immediate(0x42238320);
    runtime(0x420417dc, 0x41e02a10);
    at(0x420417e1);
    clear(si);
    at(0x420417e3);
    save(back(28), si);
    at(0x420417e6);
    set(di, slot(8));
    at(0x420417e9);
    set(ax, load(0x424ae8b0));
    at(0x420417ee);
    masked(reg(di), ax);
    at(0x420417f4);
    if (!zero()) {
        at(0x420417f6);
        compare_data_register(di, 0x4c, si);
        at(0x420417f9);
        if (!zero()) {
            at(0x420417fb);
            set(si, load(reg(di) + 0x48));
            goto validate;
        }
    }
    at(0x42041804);
    immediate(5);
    runtime(0x42041806, 0x4202a185);
    at(0x4204180b);
    pop(cx);
    at(0x4204180c);
    save(back(4), si);
    at(0x4204180f);
    set(si, load(reg(di) + 0x48));
    at(0x42041812);
    save(back(28), si);
    at(0x42041815);
    set(bx, slot(12));
    at(0x42041818);
    compare_register_data(si, bx, 0);
    at(0x4204181a);
    if (zero())
        goto release_lock;
    at(0x4204181c);
    test(si);
    at(0x4204181e);
    if (!zero()) {
        at(0x42041820);
        set(ax, full);
        logical(full);
        at(0x42041823);
        locked_xadd(reg(si), ax);
        at(0x42041827);
        if (zero()) {
            at(0x42041829);
            compare(reg(si), 0x424ae380);
            at(0x4204182f);
            if (!zero()) {
                at(0x42041831);
                push(si);
                runtime(0x42041832, 0x4203d838);
                at(0x42041837);
                pop(cx);
            }
        }
    }
    at(0x42041838);
    set(si, load(reg(bx)));
    at(0x4204183a);
    write_from(di, 0x48, si);
    at(0x4204183d);
    save(back(28), si);
    at(0x42041840);
    locked_increment(reg(si), true);
release_lock:
    at(0x42041843);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x4204184a, 0x42041854);
    at(0x4204184f);
validate:
    at(0x420417fe);
    test(si);
    at(0x42041800);
    if (zero())
        terminal(0x4204186f, 0x42041874);
    at(0x42041802);
    at(0x4204185d);
    copy(ax, si);
    at(0x4204185f);
    set(cx, slot(back(16)));
    at(0x42041862);
    cpu.define_exception_chain_head(reg(cx));
    at(0x42041869);
    pop(cx);
    at(0x4204186a);
    pop(di);
    at(0x4204186b);
    pop(si);
    at(0x4204186c);
    pop(bx);
    at(0x4204186d);
    leave();
    at(0x4204186e);
    ret(call);
}

void LocaleEngine::replace_primary(const Call& call) const {
    prologue(0x4204cc65);
    at(0x4204cc6a);
    push(si);
    at(0x4204cc6b);
    set(si, slot(12));
    at(0x4204cc6e);
    push(di);
    at(0x4204cc6f);
    test(si);
    at(0x4204cc71);
    if (zero())
        goto missing;
    at(0x4204cc73);
    set(ax, slot(8));
    at(0x4204cc76);
    test(ax);
    at(0x4204cc78);
    if (zero())
        goto missing;
    at(0x4204cc7a);
    set(di, load(reg(ax)));
    at(0x4204cc7c);
    compare(reg(di), reg(si));
    at(0x4204cc7e);
    if (zero())
        goto present;
    at(0x4204cc84);
    push(si);
    at(0x4204cc85);
    write_from(ax, 0, si);
    child(0x4204cc87, 0x4204c91b);
    at(0x4204cc8c);
    pop(cx);
    at(0x4204cc8d);
    test(di);
    at(0x4204cc8f);
    if (zero())
        goto present;
    at(0x4204cc91);
    push(di);
    child(0x4204cc92, 0x4204c998);
    at(0x4204cc97);
    compare(load(reg(di) + 12), 0);
    at(0x4204cc9b);
    pop(cx);
    at(0x4204cc9c);
    if (!zero())
        goto present;
    at(0x4204cc9e);
    compare(reg(di), 0x424ae0d8);
    at(0x4204cca4);
    if (zero())
        goto present;
    at(0x4204cca6);
    push(di);
    runtime(0x4204cca7, 0x4204ca19);
    at(0x4204ccac);
    pop(cx);
    at(0x4204ccad);
present:
    at(0x4204cc80);
    copy(ax, si);
    at(0x4204cc82);
    goto finish;
missing:
    at(0x4204ccaf);
    clear(ax);
finish:
    at(0x4204ccb1);
    pop(di);
    at(0x4204ccb2);
    pop(si);
    at(0x4204ccb3);
    pop(bp);
    at(0x4204ccb4);
    ret(call);
}
} // namespace fc::text_detail
