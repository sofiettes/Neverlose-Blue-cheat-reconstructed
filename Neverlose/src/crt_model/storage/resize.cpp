#include "division_ops.hpp"

namespace fc::text_detail {
namespace {
void compare_width(const Integer& m) {
    const auto quotient = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U available = quotient.read(), address = frame.read() + 16;
    m.compare(available, m.load(address, 4, true));
}

// The bound was unsigned. The two-operand IMUL still reports signed
// overflow in CF and OF, and rereads the width from the caller's frame.
void multiply_width(const Integer& m) {
    const auto count = m.cpu.reg(si), frame = m.cpu.reg(bp);
    const U n = count.read(), address = frame.read() + 16;
    const U bytes = m.load(address, 4, true);
    const auto product = std::int64_t(std::int32_t(n)) * std::int32_t(bytes);
    const U low_word = U(product);
    const bool overflow = product != std::int64_t(std::int32_t(low_word));
    m.set(si, low_word);
    m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | zf | sf});
}

void compare_sizes(const Integer& m) {
    const auto before = m.cpu.reg(di), after = m.cpu.reg(si);
    const U old_size = before.read(), new_size = after.read();
    m.compare(old_size, new_size);
}

void extra_bytes(const Integer& m) {
    const auto after = m.cpu.reg(si), before = m.cpu.reg(di);
    const U size = after.read(), old = before.read();
    m.set(si, size - old);
    m.arithmetic(size, old, size - old, false);
}

void first_extra(const Integer& m) {
    const auto base = m.cpu.reg(bx), before = m.cpu.reg(di);
    const U address = base.read(), length = before.read();
    m.set(ax, address + length);
}
} // namespace

void NameEngine::allocation_size(const Call& call) const {
    prologue(0x420434a2);
    at(0x420434a7);
    compare(slot(8), 0);
    at(0x420434ab);
    if (!zero())
        goto query;
    runtime(0x420434ad, 0x42026fb4);
    at(0x420434b2);
    store(reg(ax), 0x16);
    child(0x420434b8, 0x42028cdf);
    at(0x420434bd);
    set(ax, full);
    logical(full);
    at(0x420434c0);
    pop(bp);
    at(0x420434c1);
    ret(call);
    return;
query:
    at(0x420434c2);
    push_slot(8);
    at(0x420434c5);
    immediate(0);
    at(0x420434c7);
    push_absolute(0x425288c8);
    indirect(0x420434cd, 0x421b8e84);
    at(0x420434d3);
    pop(bp);
    at(0x420434d4);
    ret(call);
}

void NameEngine::resize_and_clear(const Call& call) const {
    const DivisionOps op{*this};
    prologue(0x4204411c);
    at(0x42044121);
    push(si);
    at(0x42044122);
    set(si, slot(0xc));
    at(0x42044125);
    test(si);
    at(0x42044127);
    if (zero())
        goto measure;
    at(0x42044129);
    immediate(0xffffffe0u);
    at(0x4204412b);
    clear(dx);
    at(0x4204412d);
    pop(ax);
    at(0x4204412e);
    op.divide(si);
    at(0x42044130);
    compare_width(*this);
    at(0x42044133);
    if (!(flags.read(cf) & cf))
        goto measure;
    runtime(0x42044135, 0x42026fb4);
    at(0x4204413a);
    store(reg(ax), 0xc);
    at(0x42044140);
    clear(ax);
    at(0x42044142);
    goto finish;
measure:
    at(0x42044144);
    push(bx);
    at(0x42044145);
    set(bx, slot(8));
    at(0x42044148);
    push(di);
    at(0x42044149);
    test(bx);
    at(0x4204414b);
    if (zero())
        goto fresh;
    at(0x4204414d);
    push(bx);
    child(0x4204414e, 0x420434a2);
    at(0x42044153);
    pop(cx);
    at(0x42044154);
    copy(di, ax);
    at(0x42044156);
    goto resize;
fresh:
    at(0x42044158);
    clear(di);
resize:
    at(0x4204415a);
    multiply_width(*this);
    at(0x4204415e);
    push(si);
    at(0x4204415f);
    push(bx);
    child(0x42044160, 0x4204b130);
    at(0x42044165);
    copy(bx, ax);
    at(0x42044167);
    pop(cx);
    at(0x42044168);
    pop(cx);
    at(0x42044169);
    test(bx);
    at(0x4204416b);
    if (zero())
        goto result;
    at(0x4204416d);
    compare_sizes(*this);
    at(0x4204416f);
    if (!(flags.read(cf) & cf))
        goto result;
    at(0x42044171);
    extra_bytes(*this);
    at(0x42044173);
    first_extra(*this);
    at(0x42044176);
    push(si);
    at(0x42044177);
    immediate(0);
    at(0x42044179);
    push(ax);
    child(0x4204417a, 0x4200cf20);
    at(0x4204417f);
    add(sp, 0xc);
result:
    at(0x42044182);
    pop(di);
    at(0x42044183);
    copy(ax, bx);
    at(0x42044185);
    pop(bx);
finish:
    at(0x42044186);
    pop(si);
    at(0x42044187);
    pop(bp);
    at(0x42044188);
    ret(call);
}

void NameEngine::resize_storage(const Call& call) const {
    prologue(0x4204b130);
    at(0x4204b135);
    push(di);
    at(0x4204b136);
    set(di, slot(8));
    at(0x4204b139);
    test(di);
    at(0x4204b13b);
    if (!zero())
        goto existing;
    at(0x4204b13d);
    push_slot(0xc);
    runtime(0x4204b140, 0x4203d872);
    at(0x4204b145);
    pop(cx);
    at(0x4204b146);
    goto finish;
existing:
    at(0x4204b148);
    push(si);
    at(0x4204b149);
    set(si, slot(0xc));
    at(0x4204b14c);
    test(si);
    at(0x4204b14e);
    if (!zero())
        goto check;
    at(0x4204b150);
    push(di);
    runtime(0x4204b151, 0x4203d838);
    at(0x4204b156);
    pop(cx);
    at(0x4204b157);
    goto clear_result;
check:
    at(0x4204b159);
    compare(reg(si), 0xffffffe0u);
    at(0x4204b15c);
    if (!above())
        goto attempt;
failed:
    runtime(0x4204b15e, 0x42026fb4);
    at(0x4204b163);
    store(reg(ax), 0xc);
clear_result:
    at(0x4204b169);
    clear(ax);
restore:
    at(0x4204b16b);
    pop(si);
finish:
    at(0x4204b16c);
    pop(di);
    at(0x4204b16d);
    pop(bp);
    at(0x4204b16e);
    ret(call);
    return;
retry:
    runtime(0x4204b16f, 0x4204c914);
    at(0x4204b174);
    test(ax);
    at(0x4204b176);
    if (zero())
        goto failed;
    at(0x4204b178);
    push(si);
    runtime(0x4204b179, 0x42025f67);
    at(0x4204b17e);
    pop(cx);
    at(0x4204b17f);
    test(ax);
    at(0x4204b181);
    if (zero())
        goto failed;
attempt:
    at(0x4204b183);
    push(si);
    at(0x4204b184);
    push(di);
    at(0x4204b185);
    immediate(0);
    at(0x4204b187);
    push_absolute(0x425288c8);
    indirect(0x4204b18d, 0x421b8e80);
    at(0x4204b193);
    test(ax);
    at(0x4204b195);
    if (zero())
        goto retry;
    at(0x4204b197);
    goto restore;
}
} // namespace fc::text_detail
