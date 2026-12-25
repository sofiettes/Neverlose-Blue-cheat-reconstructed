#include "names.hpp"

namespace fc::text_detail {
void NameEngine::locked_daylight(const Call& call) const {
    at(0x420402e6);
    immediate(0xc);
    at(0x420402e8);
    immediate(0x422382c0);
    LocaleEngine::runtime(0x420402ed, 0x41e02a10);
    at(0x420402f2);
    clear_local(0u - 0x1c);
    at(0x420402f6);
    immediate(6);
    LocaleEngine::runtime(0x420402f8, 0x4202a185);
    at(0x420402fd);
    pop(cx);
    at(0x420402fe);
    clear_local(0u - 4);
    at(0x42040302);
    push_slot(8);
    child(0x42040305, 0x42040a3c);
    at(0x4204030a);
    pop(cx);
    at(0x4204030b);
    copy(si, ax);
    at(0x4204030d);
    save(0u - 0x1c, si);
    at(0x42040310);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x42040317, 0x42040331);
    at(0x4204031c);
    copy(ax, si);
    at(0x4204031e);
    set(cx, slot(0u - 0x10));
    at(0x42040321);
    cpu.define_exception_chain_head(reg(cx));
    at(0x42040328);
    pop(cx);
    at(0x42040329);
    pop(di);
    at(0x4204032a);
    pop(si);
    at(0x4204032b);
    pop(bx);
    at(0x4204032c);
    leave();
    at(0x4204032d);
    ret(call);
}

// The exceptional entry at 0x4204032e would reload the saved result from
// [EBP-0x1c] into ESI. The ordinary call enters directly at the push below.
void NameEngine::daylight_unlock(const Call& call) const {
    at(0x42040331);
    immediate(6);
    LocaleEngine::runtime(0x42040333, 0x4202a19c);
    at(0x42040338);
    pop(cx);
    at(0x42040339);
    ret(call);
}

void NameEngine::ensure_zone(const Call& call) const {
    at(0x4204033a);
    immediate(8);
    at(0x4204033c);
    immediate(0x422382e0);
    LocaleEngine::runtime(0x42040341, 0x41e02a10);
    at(0x42040346);
    set(ax, load(0x42528814));
    at(0x4204034b);
    at(0x4204034c);
    test(ax);
    at(0x4204034e);
    if (!zero())
        goto done;
    at(0x42040350);
    immediate(6);
    LocaleEngine::runtime(0x42040352, 0x4202a185);
    at(0x42040357);
    pop(cx);
    at(0x42040358);
    clear_local(0u - 4);
    // The supplied acquisition can change the initialization word.
    at(0x4204035c);
    set(ax, load(0x42528814));
    at(0x42040361);
    at(0x42040362);
    test(ax);
    at(0x42040364);
    if (!zero())
        goto release;
    child(0x42040366, 0x42040883);
    // Single-threaded checked read, write and INC flags. The virtual
    // runtime provides no interthread atomicity or host synchronization.
    at(0x4204036b);
    locked_increment(0x42528814, true);
release:
    at(0x42040372);
    store(reg(bp) - 4, 0xfffffffeu, 4, true);
    child(0x42040379, 0x4204038e);
done:
    at(0x4204037e);
    set(cx, slot(0u - 0x10));
    at(0x42040381);
    cpu.define_exception_chain_head(reg(cx));
    at(0x42040388);
    pop(cx);
    at(0x42040389);
    pop(di);
    at(0x4204038a);
    pop(si);
    at(0x4204038b);
    pop(bx);
    at(0x4204038c);
    leave();
    at(0x4204038d);
    ret(call);
}

void NameEngine::zone_unlock(const Call& call) const {
    at(0x4204038e);
    immediate(6);
    LocaleEngine::runtime(0x42040390, 0x4202a19c);
    at(0x42040395);
    pop(cx);
    at(0x42040396);
    ret(call);
}
} // namespace fc::text_detail
