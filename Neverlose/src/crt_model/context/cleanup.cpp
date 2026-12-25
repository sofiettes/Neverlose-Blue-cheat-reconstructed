#include "context.hpp"

namespace fc::text_detail {
namespace {
constexpr U back(U n) {
    return 0u - n;
}
}

void ContextEngine::destroy(const Call& call) const {
    prologue(0x4203dd95);
    at(0x4203dd9a);
    compare(slot(8), 0);
    at(0x4203dd9e);
    if (!zero()) {
        at(0x4203dda0);
        push_slot(8);
        child(0x4203dda3, 0x4203de9a);
        at(0x4203dda8);
        push_slot(8);
        runtime(0x4203ddab, 0x4203d838);
        at(0x4203ddb0);
        pop(cx);
        at(0x4203ddb1);
        pop(cx);
    }
    at(0x4203ddb2);
    pop(bp);
    at(0x4203ddb3);
    ret(call, 4);
}

void ContextEngine::clear_fields(const Call& call) const {
    prologue(0x4203de9a);
    at(0x4203de9f);
    set(ax, slot(8));
    at(0x4203dea2);
    sub(sp, 16);
    at(0x4203dea5);
    set(cx, load(reg(ax)));
    at(0x4203dea7);
    compare(reg(cx), 0x421655b8);
    at(0x4203dead);
    if (!zero()) {
        at(0x4203deaf);
        push(cx);
        runtime(0x4203deb0, 0x4203d838);
        at(0x4203deb5);
        set(ax, slot(8));
        at(0x4203deb8);
        pop(cx);
    }

    // Reload the context argument after each release. All nine pushed
    // arguments stay on the physical stack until the single ADD ESP,36.
    at(0x4203deb9);
    push_data(ax, 0x3c);
    runtime(0x4203debc, 0x4203d838);
    at(0x4203dec1);
    set(ax, slot(8));
    at(0x4203dec4);
    push_data(ax, 0x30);
    runtime(0x4203dec7, 0x4203d838);
    at(0x4203decc);
    set(ax, slot(8));
    at(0x4203decf);
    push_data(ax, 0x34);
    runtime(0x4203ded2, 0x4203d838);
    at(0x4203ded7);
    set(ax, slot(8));
    at(0x4203deda);
    push_data(ax, 0x38);
    runtime(0x4203dedd, 0x4203d838);
    at(0x4203dee2);
    set(ax, slot(8));
    at(0x4203dee5);
    push_data(ax, 0x28);
    runtime(0x4203dee8, 0x4203d838);
    at(0x4203deed);
    set(ax, slot(8));
    at(0x4203def0);
    push_data(ax, 0x2c);
    runtime(0x4203def3, 0x4203d838);
    at(0x4203def8);
    set(ax, slot(8));
    at(0x4203defb);
    push_data(ax, 0x40);
    runtime(0x4203defe, 0x4203d838);
    at(0x4203df03);
    set(ax, slot(8));
    at(0x4203df06);
    push_data(ax, 0x44);
    runtime(0x4203df09, 0x4203d838);
    at(0x4203df0e);
    set(ax, slot(8));
    at(0x4203df11);
    push_data(ax, 0x360);
    runtime(0x4203df17, 0x4203d838);
    at(0x4203df1c);
    add(sp, 36);

    // Each child takes pointers to separate enter and leave numbers.
    // Their local slots exchange roles between secondary and primary.
    at(0x4203df1f);
    set(ax, reg(bp) + 8);
    at(0x4203df22);
    save(back(12), ax);
    at(0x4203df25);
    set(cx, reg(bp) - 1);
    at(0x4203df28);
    immediate(5);
    at(0x4203df2a);
    pop(ax);
    at(0x4203df2b);
    save(back(8), ax);
    at(0x4203df2e);
    save(back(16), ax);
    at(0x4203df31);
    set(ax, reg(bp) - 8);
    at(0x4203df34);
    push(ax);
    at(0x4203df35);
    set(ax, reg(bp) - 12);
    at(0x4203df38);
    push(ax);
    at(0x4203df39);
    set(ax, reg(bp) - 16);
    at(0x4203df3c);
    push(ax);
    child(0x4203df3d, 0x4203e013);

    at(0x4203df42);
    immediate(4);
    at(0x4203df44);
    set(ax, reg(bp) + 8);
    at(0x4203df47);
    save(back(12), ax);
    at(0x4203df4a);
    set(cx, reg(bp) - 1);
    at(0x4203df4d);
    pop(ax);
    at(0x4203df4e);
    save(back(16), ax);
    at(0x4203df51);
    save(back(8), ax);
    at(0x4203df54);
    set(ax, reg(bp) - 16);
    at(0x4203df57);
    push(ax);
    at(0x4203df58);
    set(ax, reg(bp) - 12);
    at(0x4203df5b);
    push(ax);
    at(0x4203df5c);
    set(ax, reg(bp) - 8);
    at(0x4203df5f);
    push(ax);
    child(0x4203df60, 0x4203e07e);
    at(0x4203df65);
    leave();
    at(0x4203df66);
    ret(call);
}

void ContextEngine::drop_reference(const Call& call, bool primary) const {
    at(primary ? 0x4203e07e : 0x4203e013);
    immediate(8);
    at(primary ? 0x4203e080 : 0x4203e015);
    immediate(primary ? 0x42238220 : 0x42238200);
    runtime(primary ? 0x4203e085 : 0x4203e01a, 0x41e02a10);
    at(primary ? 0x4203e08a : 0x4203e01f);
    set(ax, slot(8));
    at(primary ? 0x4203e08d : 0x4203e022);
    push_data(ax, 0);
    runtime(primary ? 0x4203e08f : 0x4203e024, 0x4202a185);
    at(primary ? 0x4203e094 : 0x4203e029);
    pop(cx);
    at(primary ? 0x4203e095 : 0x4203e02a);
    clear_local(back(4));

    if (primary) {
        at(0x4203e099);
        immediate(0);
        at(0x4203e09b);
        set(ax, slot(12));
        at(0x4203e09e);
        set(ax, load(reg(ax)));
        at(0x4203e0a0);
        push_data(ax, 0);
        runtime(0x4203e0a2, 0x4203ddb6);
        at(0x4203e0a7);
        pop(cx);
        at(0x4203e0a8);
        pop(cx);
    } else {
        at(0x4203e02e);
        set(ax, slot(12));
        at(0x4203e031);
        set(ax, load(reg(ax)));
        at(0x4203e033);
        set(ax, load(reg(ax)));
        at(0x4203e035);
        set(cx, load(reg(ax) + 0x48));
        at(0x4203e038);
        test(cx);
        at(0x4203e03a);
        if (!zero()) {
            // XADD leaves the old count in EAX. ZF reports whether the
            // new count reached zero, even for the shared object.
            at(0x4203e03c);
            set(ax, full);
            logical(full);
            at(0x4203e03f);
            locked_xadd(reg(cx), ax);
            at(0x4203e043);
            if (zero()) {
                at(0x4203e045);
                compare(reg(cx), 0x424ae380);
                at(0x4203e04b);
                if (!zero()) {
                    at(0x4203e04d);
                    push(cx);
                    runtime(0x4203e04e, 0x4203d838);
                    at(0x4203e053);
                    pop(cx);
                }
            }
        }
    }

    at(primary ? 0x4203e0a9 : 0x4203e054);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    if (primary)
        child(0x4203e0b0, 0x4203e0c7);
    else
        child(0x4203e05b, 0x4203e072);
    at(primary ? 0x4203e0b5 : 0x4203e060);
    set(cx, slot(back(16)));
    at(primary ? 0x4203e0b8 : 0x4203e063);
    cpu.define_exception_chain_head(reg(cx));
    at(primary ? 0x4203e0bf : 0x4203e06a);
    pop(cx);
    at(primary ? 0x4203e0c0 : 0x4203e06b);
    pop(di);
    at(primary ? 0x4203e0c1 : 0x4203e06c);
    pop(si);
    at(primary ? 0x4203e0c2 : 0x4203e06d);
    pop(bx);
    at(primary ? 0x4203e0c3 : 0x4203e06e);
    leave();
    at(primary ? 0x4203e0c4 : 0x4203e06f);
    ret(call, 12);
}

void ContextEngine::finish_drop(const Call& call, bool primary) const {
    // This local CALL uses the parent's EBP and the third pointer argument.
    at(primary ? 0x4203e0c7 : 0x4203e072);
    set(ax, slot(16));
    at(primary ? 0x4203e0ca : 0x4203e075);
    push_data(ax, 0);
    runtime(primary ? 0x4203e0cc : 0x4203e077, 0x4202a19c);
    at(primary ? 0x4203e0d1 : 0x4203e07c);
    pop(cx);
    at(primary ? 0x4203e0d2 : 0x4203e07d);
    ret(call);
}

} // namespace fc::text_detail
