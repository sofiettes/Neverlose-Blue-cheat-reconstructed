#include "names.hpp"

namespace fc::text_detail {
// Keep the cached slot on a conversion error, but only return it if the
// checked conversion reports zero. The result mask is formed by NEG/SBB.
void NameEngine::utc_static(const Call& call) const {
    prologue(0x42028509);
    at(0x4202850e);
    push(si);
    child(0x4202850f, 0x4202853b);
    at(0x42028514);
    copy(si, ax);
    at(0x42028516);
    test(si);
    at(0x42028518);
    if (zero())
        goto finish;
    at(0x4202851a);
    push_slot(8);
    at(0x4202851d);
    push(si);
    child(0x4202851e, 0x4202866c);
    at(0x42028523);
    negate(ax);
    at(0x42028525);
    pop(cx);
    at(0x42028526);
    borrow_mask(ax);
    at(0x42028528);
    set(ax, ~reg(ax));
    at(0x4202852a);
    pop(cx);
    at(0x4202852b);
    {
        const auto mask = cpu.reg(ax), pointer = cpu.reg(si);
        const U a = mask.read(), b = pointer.read();
        set(ax, a & b);
        logical(a & b);
    }
finish:
    at(0x4202852d);
    pop(si);
    at(0x4202852e);
    pop(bp);
    at(0x4202852f);
    ret(call);
}

void NameEngine::time_buffer(const Call& call) const {
    at(0x4202853b);
    copy(di, di);
    at(0x4202853d);
    push(si);
    runtime(0x4202853e, 0x4203dc15);
    at(0x42028543);
    copy(si, ax);
    at(0x42028545);
    test(si);
    at(0x42028547);
    if (zero())
        goto unavailable;
    at(0x42028549);
    set(ax, load(reg(si) + 0x38));
    at(0x4202854c);
    test(ax);
    at(0x4202854e);
    if (!zero())
        goto finish;
    // The buffer contains nine 32-bit fields. Reload the slot after
    // releasing a null temporary, as the original entry does.
    at(0x42028550);
    immediate(0x24);
    runtime(0x42028552, 0x4203d872);
    at(0x42028557);
    immediate(0);
    at(0x42028559);
    write_from(si, 0x38, ax);
    runtime(0x4202855c, 0x4203d838);
    at(0x42028561);
    set(ax, load(reg(si) + 0x38));
    at(0x42028564);
    pop(cx);
    at(0x42028565);
    pop(cx);
    at(0x42028566);
    test(ax);
    at(0x42028568);
    if (!zero())
        goto finish;
unavailable:
    runtime(0x4202856a, 0x42026fb4);
    at(0x4202856f);
    store(reg(ax), 12);
    at(0x42028575);
    clear(ax);
finish:
    at(0x42028577);
    pop(si);
    at(0x42028578);
    ret(call);
}
} // namespace fc::text_detail
