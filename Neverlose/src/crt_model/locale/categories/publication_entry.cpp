#include "names.hpp"

namespace fc::text_detail {
void NameEngine::activate_locale(const Call& call) const {
    at(0x4203e1ef);
    clear(ax);
    at(0x4203e1f1);
    set(cx, 0x42528708);
    at(0x4203e1f6);
    add(ax, 1, true);
    // XCHG leaves the preceding INC flags intact and returns the old DWORD.
    at(0x4203e1f7);
    {
        const auto pointer = cpu.reg(cx), source = cpu.reg(ax);
        const U address = pointer.read(), value = source.read(), previous = load(address);
        store(address, value);
        set(ax, previous);
    }
    at(0x4203e1f9);
    ret(call);
}

void NameEngine::set_locale(const Call& call) const {
    prologue(0x4203e1fa);
    at(0x4203e1ff);
    sub(sp, 0x28);
    at(0x4203e202);
    clear_local(0u - 12);
    at(0x4203e206);
    clear_local(0u - 16);
    at(0x4203e20a);
    compare(slot(8), 5);
    at(0x4203e20e);
    if (!above())
        goto valid;
    runtime(0x4203e210, 0x42026fb4);
    at(0x4203e215);
    store(reg(ax), 0x16);
    child(0x4203e21b, 0x42028cdf);
    at(0x4203e220);
    clear(ax);
    at(0x4203e222);
    leave();
    at(0x4203e223);
    ret(call);
    return;

valid:
    runtime(0x4203e224, 0x4203dac4);
    at(0x4203e229);
    save(0u - 8, ax);
    child(0x4203e22c, 0x4203feae);
    runtime(0x4203e231, 0x4204cbe4);
    at(0x4203e236);
    set(ax, slot(0u - 8));
    at(0x4203e239);
    set(cx, reg(bp) - 1);
    at(0x4203e23c);
    {
        const U address = reg(ax) + 0x350, value = load(address) | 0x10u;
        store(address, value);
        logical(value);
    }

    // Both the publication work and its cleanup receive the address
    // of the saved thread pointer. The result is a separate local.
    at(0x4203e243);
    set(ax, reg(bp) - 8);
    at(0x4203e246);
    save(0u - 0x14, ax);
    at(0x4203e249);
    set(ax, reg(bp) - 0x10);
    at(0x4203e24c);
    save(0u - 0x28, ax);
    at(0x4203e24f);
    set(ax, reg(bp) - 8);
    at(0x4203e252);
    save(0u - 0x24, ax);
    at(0x4203e255);
    set(ax, reg(bp) - 12);
    at(0x4203e258);
    save(0u - 0x20, ax);
    at(0x4203e25b);
    set(ax, reg(bp) + 8);
    at(0x4203e25e);
    save(0u - 0x1c, ax);
    at(0x4203e261);
    set(ax, reg(bp) + 12);
    at(0x4203e264);
    save(0u - 0x18, ax);
    at(0x4203e267);
    set(ax, reg(bp) - 0x14);
    at(0x4203e26a);
    push(ax);
    at(0x4203e26b);
    set(ax, reg(bp) - 0x28);
    at(0x4203e26e);
    push(ax);
    at(0x4203e26f);
    set(ax, reg(bp) - 1);
    at(0x4203e272);
    push(ax);
    child(0x4203e273, 0x4203f80f);
    at(0x4203e278);
    set(ax, slot(0u - 12));
    at(0x4203e27b);
    leave();
    at(0x4203e27c);
    ret(call);
}
} // namespace fc::text_detail
