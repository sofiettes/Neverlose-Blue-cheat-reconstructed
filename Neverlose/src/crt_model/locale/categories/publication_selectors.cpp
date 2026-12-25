#include "names.hpp"

namespace fc::text_detail {
// Keep the lookup order, including calls whose return values are discarded.
// The final selector inherits the caller's existing return address.
void NameEngine::prime_lookups(const Call& call) const {
    runtime(0x4203feae, 0x42040035);
    child(0x4203feb3, 0x4204004f);
    child(0x4203feb8, 0x42040069);
    child(0x4203febd, 0x42040083);
    child(0x4203fec2, 0x4204009d);
    child(0x4203fec7, 0x420400b7);
    child(0x4203fecc, 0x420400d1);
    child(0x4203fed1, 0x420400eb);
    child(0x4203fed6, 0x42040105);
    child(0x4203fedb, 0x4204011f);
    at(0x4203fee0);
    return lookup_name_to_id(call);
}

void NameEngine::lookup_four(const Call& call) const {
    at(0x42040083);
    immediate(0x42165f64);
    at(0x42040088);
    immediate(0x42165f5c);
    at(0x4204008d);
    immediate(0x42181268);
    at(0x42040092);
    immediate(4);
    runtime(0x42040094, 0x4203ffb0);
    at(0x42040099);
    add(sp, 16);
    at(0x4204009c);
    ret(call);
}

void NameEngine::lookup_eleven(const Call& call) const {
    at(0x420400b7);
    immediate(0x42165f7c);
    at(0x420400bc);
    immediate(0x42165f74);
    at(0x420400c1);
    immediate(0x42181278);
    at(0x420400c6);
    immediate(11);
    runtime(0x420400c8, 0x4203ffb0);
    at(0x420400cd);
    add(sp, 16);
    at(0x420400d0);
    ret(call);
}
} // namespace fc::text_detail
