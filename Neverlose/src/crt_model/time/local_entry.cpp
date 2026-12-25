#include "names.hpp"

namespace fc::text_detail {
// Keep the current call boundary through each tail transfer. Neither
// forwarding entry adds a second return address or changes the arguments.
void NameEngine::utc_forward(const Call& call) const {
    prologue(0x42028530);
    at(0x42028535);
    pop(bp);
    at(0x42028536);
    return utc_fields(call);
}

void NameEngine::local_static(const Call& call) const {
    prologue(0x42029e50);
    at(0x42029e55);
    push(si);
    child(0x42029e56, 0x4202853b);
    at(0x42029e5b);
    copy(si, ax);
    at(0x42029e5d);
    test(si);
    at(0x42029e5f);
    if (zero())
        goto finish;
    at(0x42029e61);
    push_slot(8);
    at(0x42029e64);
    push(si);
    child(0x42029e65, 0x42029e82);
    at(0x42029e6a);
    negate(ax);
    at(0x42029e6c);
    pop(cx);
    at(0x42029e6d);
    borrow_mask(ax);
    at(0x42029e6f);
    set(ax, ~reg(ax));
    at(0x42029e71);
    pop(cx);
    at(0x42029e72);
    {
        const auto mask = cpu.reg(ax), pointer = cpu.reg(si);
        const U a = mask.read(), b = pointer.read();
        set(ax, a & b);
        logical(a & b);
    }
finish:
    at(0x42029e74);
    pop(si);
    at(0x42029e75);
    pop(bp);
    at(0x42029e76);
    ret(call);
}

void NameEngine::local_forward(const Call& call) const {
    prologue(0x42029e77);
    at(0x42029e7c);
    pop(bp);
    at(0x42029e7d);
    return local_fields(call);
}
} // namespace fc::text_detail
