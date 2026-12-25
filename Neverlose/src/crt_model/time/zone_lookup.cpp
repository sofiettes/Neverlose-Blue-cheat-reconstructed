#include "names.hpp"

namespace fc::text_detail {
namespace {
void double_size(const Integer& m) {
    const U count = m.reg(ax), size = count + count;
    m.set(ax, size);
    m.arithmetic(count, count, size, true);
}

void xor_frame(const Integer& m, R dst) {
    const auto value = m.cpu.reg(dst), frame = m.cpu.reg(bp);
    const U a = value.read(), b = frame.read(), result = a ^ b;
    m.set(dst, result);
    m.logical(result);
}

void reset_transition(const Integer& m, U address) {
    // OR with all bits set still reads the old word before writing it.
    (void)m.load(address);
    m.store(address, full);
    m.logical(full);
}

void subtract_buffer(const Integer& m) {
    const auto returned = m.cpu.reg(si), buffer = m.cpu.reg(cx);
    const U a = returned.read(), b = buffer.read();
    m.set(si, a - b);
    m.arithmetic(a, b, a - b, false);
}

void mask_pointer(const Integer& m) {
    const auto mask = m.cpu.reg(si), pointer = m.cpu.reg(ax);
    const U a = mask.read(), b = pointer.read(), result = a & b;
    m.set(si, result);
    m.logical(result);
}
} // namespace

void NameEngine::zone_defaults(const Call& call) const {
    at(0x420402b1);
    store(0x425287f8, 0x7080);
    at(0x420402bb);
    clear(ax);
    at(0x420402bd);
    store(0x425287fc, 1);
    at(0x420402c7);
    store(0x42528800, 0xfffff1f0u);
    at(0x420402d1);
    store(0x42528804, 0x424ae320);
    at(0x420402db);
    store(0x42528808, 0x424ae328);
    at(0x420402e5);
    ret(call);
}

void NameEngine::zone_lookup(const Call& call) const {
    prologue(0x42040397);
    at(0x4204039c);
    push(cx);
    at(0x4204039d);
    push(cx);
    at(0x4204039e);
    push(di);
    at(0x4204039f);
    set(di, 0x421a95b0);
    at(0x420403a4);
    set(ax, reg(bp) - 4);
    at(0x420403a7);
    push(di);
    at(0x420403a8);
    immediate(0x100);
    at(0x420403ad);
    push_slot(8);
    at(0x420403b0);
    push(ax);
    runtime(0x420403b1, 0x42031ad9);
    at(0x420403b6);
    add(sp, 0x10);
    at(0x420403b9);
    test(ax);
    at(0x420403bb);
    if (!zero())
        goto check_size;
    at(0x420403bd);
    set(ax, slot(8));
    at(0x420403c0);
    goto done;
check_size:
    at(0x420403c2);
    compare(reg(ax), 0x22);
    at(0x420403c5);
    if (zero())
        goto allocate;
    at(0x420403c7);
    clear(ax);
    at(0x420403c9);
    goto done;
allocate:
    // The first result is a count of UTF-16 units. Allocation takes
    // bytes, while the retry reloads the original count from the frame.
    at(0x420403cb);
    set(ax, slot(0u - 4));
    at(0x420403ce);
    double_size(*this);
    at(0x420403d0);
    push(si);
    at(0x420403d1);
    push(ax);
    runtime(0x420403d2, 0x4203d872);
    at(0x420403d7);
    copy(si, ax);
    at(0x420403d9);
    pop(cx);
    at(0x420403da);
    test(si);
    at(0x420403dc);
    if (!zero())
        goto retry;
    at(0x420403de);
    push(ax);
release:
    runtime(0x420403df, 0x4203d838);
    at(0x420403e4);
    clear(ax);
    at(0x420403e6);
    goto cleanup;
retry:
    at(0x420403e8);
    push(di);
    at(0x420403e9);
    push_slot(0u - 4);
    at(0x420403ec);
    set(ax, reg(bp) - 8);
    at(0x420403ef);
    push(si);
    at(0x420403f0);
    push(ax);
    runtime(0x420403f1, 0x42031ad9);
    at(0x420403f6);
    add(sp, 0x10);
    at(0x420403f9);
    test(ax);
    at(0x420403fb);
    if (zero())
        goto success;
    at(0x420403fd);
    push(si);
    at(0x420403fe);
    goto release;
success:
    at(0x42040400);
    immediate(0);
    runtime(0x42040402, 0x4203d838);
    at(0x42040407);
    copy(ax, si);
cleanup:
    at(0x42040409);
    pop(cx);
    at(0x4204040a);
    pop(si);
done:
    at(0x4204040b);
    pop(di);
    at(0x4204040c);
    leave();
    at(0x4204040d);
    ret(call);
}

void NameEngine::choose_zone(const Call& call) const {
    prologue(0x42040883);
    at(0x42040888);
    sub(sp, 0x204);
    at(0x4204088e);
    set(ax, load(0x42262700));
    at(0x42040893);
    xor_frame(*this, ax);
    at(0x42040895);
    save(0u - 4, ax);
    at(0x42040898);
    reset_transition(*this, 0x424ae33c);
    at(0x4204089f);
    set(ax, reg(bp) - 0x204);
    at(0x420408a5);
    reset_transition(*this, 0x424ae330);
    at(0x420408ac);
    push(si);
    at(0x420408ad);
    push(di);
    at(0x420408ae);
    clear(di);
    at(0x420408b0);
    push(ax);
    at(0x420408b1);
    store(0x42528810, reg(di));
    child(0x420408b7, 0x42040397);
    at(0x420408bc);
    pop(cx);
    // Keep the lookup result in EAX. ESI becomes the argument to release,
    // which must be null when the result points to the local buffer.
    at(0x420408bd);
    set(cx, reg(bp) - 0x204);
    at(0x420408c3);
    copy(si, ax);
    at(0x420408c5);
    subtract_buffer(*this);
    at(0x420408c7);
    negate(si);
    at(0x420408c9);
    borrow_mask(si);
    at(0x420408cb);
    mask_pointer(*this);
    at(0x420408cd);
    test(ax);
    at(0x420408cf);
    if (zero())
        goto fallback;
    at(0x420408d1);
    compare_unit(ax, 0, di, true);
    at(0x420408d4);
    if (zero())
        goto fallback;
    at(0x420408d6);
    push(ax);
    child(0x420408d7, 0x420405f1);
    at(0x420408dc);
    pop(cx);
    at(0x420408dd);
    goto release;
fallback:
    child(0x420408df, 0x42040450);
release:
    at(0x420408e4);
    push(si);
    runtime(0x420408e5, 0x4203d838);
    at(0x420408ea);
    pop(cx);
    at(0x420408eb);
    set(cx, slot(0u - 4));
    at(0x420408ee);
    pop(di);
    at(0x420408ef);
    xor_frame(*this, cx);
    at(0x420408f1);
    pop(si);
    runtime(0x420408f2, 0x41da7c5c);
    at(0x420408f7);
    leave();
    at(0x420408f8);
    ret(call);
}

void NameEngine::active_page(const Call& call) const {
    prologue(0x4200f9a4);
    at(0x4200f9a9);
    push(cx);
    runtime(0x4200f9aa, 0x4203dac4);
    at(0x4200f9af);
    set(cx, load(reg(ax) + 0x4c));
    at(0x4200f9b2);
    save(0u - 4, cx);
    at(0x4200f9b5);
    set(cx, reg(bp) - 4);
    at(0x4200f9b8);
    push(cx);
    at(0x4200f9b9);
    push(ax);
    runtime(0x4200f9ba, 0x4203e0d3);
    at(0x4200f9bf);
    set(ax, slot(0u - 4));
    at(0x4200f9c2);
    pop(cx);
    at(0x4200f9c3);
    pop(cx);
    at(0x4200f9c4);
    set(ax, load(reg(ax) + 8));
    at(0x4200f9c7);
    leave();
    at(0x4200f9c8);
    ret(call);
}
} // namespace fc::text_detail
