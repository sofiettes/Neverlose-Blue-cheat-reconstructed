#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
struct FlushOps : MoveOps {
    explicit FlushOps(const NameEngine& engine) : MoveOps{engine} {}

    void compare_local(U displacement) const {
        const auto lhs = m.cpu.reg(ax), frame = m.cpu.reg(bp);
        const U value = lhs.read(), address = frame.read() - displacement;
        m.compare(value, m.load(address, 4, true));
    }

    // Treat each LOCK as a single-threaded checked read and write. An
    // interrupted write leaves the previous arithmetic flags in place.
    void locked_bits(bool merge) const {
        const auto pointer = m.cpu.reg(ax), operand = m.cpu.reg(cx);
        const U address = pointer.read(), bits = operand.read(), old = m.load(address);
        const U value = merge ? (old | bits) : (old & bits);
        m.store(address, value);
        m.logical(value);
    }
};
} // namespace

// Both forwarding entries discard their own frame before transferring
// control. The worker returns directly to the original caller.
void NameEngine::flush_byte(const Call& call) const {
    prologue(0x420498de);
    at(0x420498e3);
    pop(bp);
    at(0x420498e4);
    return flush_narrow(call);
}

void NameEngine::flush_unit(const Call& call) const {
    prologue(0x420498e9);
    at(0x420498ee);
    pop(bp);
    at(0x420498ef);
    return flush_wide(call);
}

void NameEngine::flush_check(const Call& call) const {
    const FlushOps s{*this};
    prologue(0x420498f4);
    at(0x420498f9);
    set(ax, slot(8));
    at(0x420498fc);
    sub(sp, 0x10);
    at(0x420498ff);
    set(ax, load(reg(ax) + 0xc));
    at(0x42049902);
    at(0x42049903);
    s.shift(ax, 3);
    at(0x42049906);
    logical(low(ax) & 1, 8);
    at(0x42049908);
    if (zero())
        goto inspect;
    at(0x4204990a);
    part(ax, 1, 8);
    at(0x4204990c);
    leave();
    at(0x4204990d);
    ret(call);
    return;
inspect:
    at(0x4204990e);
    set(ax, slot(8));
    at(0x42049911);
    push(bx);
    at(0x42049912);
    push(si);
    at(0x42049913);
    set(ax, load(reg(ax) + 0xc));
    at(0x42049916);
    at(0x42049917);
    logical(low(ax) & 0xc0, 8);
    at(0x42049919);
    set(ax, slot(8));
    at(0x4204991c);
    if (zero())
        goto query;
    at(0x4204991e);
    set(cx, load(reg(ax)));
    at(0x42049920);
    compare_register_data(cx, ax, 4);
    at(0x42049923);
    if (zero())
        goto reject;
query:
    at(0x42049925);
    set(ax, load(reg(ax) + 0x10));
    at(0x42049928);
    at(0x42049929);
    push(ax);
    runtime(0x4204992a, 0x4204355b);
    at(0x4204992f);
    copy(si, ax);
    at(0x42049931);
    pop(cx);
    at(0x42049932);
    compare(reg(si), full);
    at(0x42049935);
    if (zero())
        goto reject;
    at(0x42049937);
    clear(bx);
    // The two scripted queries write separate pairs of stack words.
    at(0x42049939);
    set(ax, reg(bp) - 8);
    at(0x4204993c);
    add(bx, 1, true);
    at(0x4204993d);
    push(bx);
    at(0x4204993e);
    push(ax);
    at(0x4204993f);
    immediate(0);
    at(0x42049941);
    immediate(0);
    at(0x42049943);
    push(si);
    indirect(0x42049944, 0x421b8f48);
    at(0x4204994a);
    test(ax);
    at(0x4204994c);
    if (zero())
        goto reject;
    at(0x4204994e);
    set(ax, reg(bp) - 0x10);
    at(0x42049951);
    push(ax);
    at(0x42049952);
    push(si);
    indirect(0x42049953, 0x421b8dd8);
    at(0x42049959);
    test(ax);
    at(0x4204995b);
    if (zero())
        goto reject;
    // Read the high words only after the low words match.
    at(0x4204995d);
    set(ax, slot(0u - 8));
    at(0x42049960);
    s.compare_local(0x10);
    at(0x42049963);
    if (!zero())
        goto mismatch;
    at(0x42049965);
    set(ax, slot(0u - 4));
    at(0x42049968);
    s.compare_local(0xc);
    at(0x4204996b);
    if (zero())
        goto answer;
mismatch:
    at(0x4204996d);
    part(bx, 0, 8);
    logical(0, 8);
answer:
    at(0x4204996f);
    part(ax, low(bx), 8);
    at(0x42049971);
    goto restore;
reject:
    at(0x42049973);
    part(ax, 0, 8);
    logical(0, 8);
restore:
    at(0x42049975);
    pop(si);
    at(0x42049976);
    pop(bx);
    at(0x42049977);
    leave();
    at(0x42049978);
    ret(call);
}

void NameEngine::flush_narrow(const Call& call) const {
    const FlushOps s{*this};
    prologue(0x42049979);
    at(0x4204997e);
    push_slot(0xc);
    child(0x42049981, 0x420278ba);
    at(0x42049986);
    set(ax, slot(0xc));
    at(0x42049989);
    pop(cx);
    at(0x4204998a);
    set(ax, load(reg(ax) + 0xc));
    at(0x4204998d);
    at(0x4204998e);
    logical(low(ax) & 6, 8);
    at(0x42049990);
    if (!zero())
        goto check_string;
    at(0x42049992);
    set(ax, slot(0x10));
    at(0x42049995);
    store(reg(ax) + 0x18, 9);
error_written:
    at(0x4204999c);
    store(reg(ax) + 0x1c, 1, 1);
    at(0x420499a0);
    set(ax, slot(0xc));
mark_failure:
    at(0x420499a3);
    immediate(0x10);
    at(0x420499a5);
    pop(cx);
    at(0x420499a6);
    add(ax, 0xc);
    at(0x420499a9);
    s.locked_bits(true);
    at(0x420499ac);
    set(ax, full);
    logical(full);
    at(0x420499af);
    pop(bp);
    at(0x420499b0);
    ret(call);
    return;
check_string:
    at(0x420499b1);
    set(ax, slot(0xc));
    at(0x420499b4);
    set(ax, load(reg(ax) + 0xc));
    at(0x420499b7);
    at(0x420499b8);
    s.shift(ax, 0xc);
    at(0x420499bb);
    logical(low(ax) & 1, 8);
    at(0x420499bd);
    if (zero())
        goto check_input;
    at(0x420499bf);
    set(ax, slot(0x10));
    at(0x420499c2);
    store(reg(ax) + 0x18, 0x22);
    at(0x420499c9);
    goto error_written;
check_input:
    at(0x420499cb);
    set(ax, slot(0xc));
    at(0x420499ce);
    set(ax, load(reg(ax) + 0xc));
    at(0x420499d1);
    at(0x420499d2);
    logical(low(ax) & 1, 8);
    at(0x420499d4);
    if (zero())
        goto prepare;
    at(0x420499d6);
    push_slot(0xc);
    child(0x420499d9, 0x420498f4);
    // The count is cleared even when the stream check fails.
    at(0x420499de);
    pop(cx);
    at(0x420499df);
    set(cx, slot(0xc));
    at(0x420499e2);
    and_data(reg(cx) + 8, 0);
    at(0x420499e6);
    logical(low(ax), 8);
    at(0x420499e8);
    set(ax, slot(0xc));
    at(0x420499eb);
    if (zero())
        goto mark_failure;
    at(0x420499ed);
    set(cx, load(reg(ax) + 4));
    at(0x420499f0);
    write_from(ax, 0, cx);
    at(0x420499f2);
    set(ax, slot(0xc));
    at(0x420499f5);
    immediate(0xfffffffeu);
    at(0x420499f7);
    pop(cx);
    at(0x420499f8);
    add(ax, 0xc);
    at(0x420499fb);
    s.locked_bits(false);
prepare:
    at(0x420499fe);
    set(ax, slot(0xc));
    at(0x42049a01);
    immediate(2);
    at(0x42049a03);
    pop(cx);
    at(0x42049a04);
    add(ax, 0xc);
    at(0x42049a07);
    s.locked_bits(true);
    at(0x42049a0a);
    set(ax, slot(0xc));
    at(0x42049a0d);
    immediate(0xfffffff7u);
    at(0x42049a0f);
    pop(cx);
    at(0x42049a10);
    add(ax, 0xc);
    at(0x42049a13);
    s.locked_bits(false);
    at(0x42049a16);
    set(ax, slot(0xc));
    at(0x42049a19);
    and_data(reg(ax) + 8, 0);
    at(0x42049a1d);
    set(ax, slot(0xc));
    at(0x42049a20);
    set(ax, load(reg(ax) + 0xc));
    at(0x42049a23);
    at(0x42049a24);
    logical(reg(ax) & 0x4c0);
    at(0x42049a29);
    if (!zero())
        goto output;
    at(0x42049a2b);
    push_slot(0xc);
    runtime(0x42049a2e, 0x42041e23);
    at(0x42049a33);
    pop(cx);
    at(0x42049a34);
    logical(low(ax), 8);
    at(0x42049a36);
    if (!zero())
        goto output;
    at(0x42049a38);
    push_slot(0xc);
    child(0x42049a3b, 0x4204c4f2);
    at(0x42049a40);
    pop(cx);
output:
    at(0x42049a41);
    push(bx);
    at(0x42049a42);
    push_slot(0x10);
    // Forward all 32 input bits and narrow only the successful return value.
    at(0x42049a45);
    set(bx, slot(8));
    at(0x42049a48);
    push_slot(0xc);
    at(0x42049a4b);
    push(bx);
    runtime(0x42049a4c, 0x42049b69);
    at(0x42049a51);
    add(sp, 0xc);
    at(0x42049a54);
    logical(low(ax), 8);
    at(0x42049a56);
    if (!zero())
        goto success;
    at(0x42049a58);
    set(ax, slot(0xc));
    at(0x42049a5b);
    immediate(0x10);
    at(0x42049a5d);
    pop(cx);
    at(0x42049a5e);
    add(ax, 0xc);
    at(0x42049a61);
    s.locked_bits(true);
    at(0x42049a64);
    set(ax, full);
    logical(full);
    at(0x42049a67);
    goto restore;
success:
    at(0x42049a69);
    set(ax, low(bx));
restore:
    at(0x42049a6c);
    pop(bx);
    at(0x42049a6d);
    pop(bp);
    at(0x42049a6e);
    ret(call);
}

void NameEngine::flush_wide(const Call& call) const {
    const FlushOps s{*this};
    prologue(0x42049a6f);
    at(0x42049a74);
    push_slot(0xc);
    child(0x42049a77, 0x420278ba);
    at(0x42049a7c);
    set(ax, slot(0xc));
    at(0x42049a7f);
    pop(cx);
    at(0x42049a80);
    set(ax, load(reg(ax) + 0xc));
    at(0x42049a83);
    at(0x42049a84);
    logical(low(ax) & 6, 8);
    at(0x42049a86);
    if (!zero())
        goto check_string;
    at(0x42049a88);
    set(ax, slot(0x10));
    at(0x42049a8b);
    store(reg(ax) + 0x18, 9);
error_written:
    at(0x42049a92);
    store(reg(ax) + 0x1c, 1, 1);
    at(0x42049a96);
    set(ax, slot(0xc));
mark_failure:
    at(0x42049a99);
    immediate(0x10);
    at(0x42049a9b);
    pop(cx);
    at(0x42049a9c);
    add(ax, 0xc);
    at(0x42049a9f);
    s.locked_bits(true);
    at(0x42049aa2);
    set(ax, 0xffff);
    at(0x42049aa7);
    pop(bp);
    at(0x42049aa8);
    ret(call);
    return;
check_string:
    at(0x42049aa9);
    set(ax, slot(0xc));
    at(0x42049aac);
    set(ax, load(reg(ax) + 0xc));
    at(0x42049aaf);
    at(0x42049ab0);
    s.shift(ax, 0xc);
    at(0x42049ab3);
    logical(low(ax) & 1, 8);
    at(0x42049ab5);
    if (zero())
        goto check_input;
    at(0x42049ab7);
    set(ax, slot(0x10));
    at(0x42049aba);
    store(reg(ax) + 0x18, 0x22);
    at(0x42049ac1);
    goto error_written;
check_input:
    at(0x42049ac3);
    set(ax, slot(0xc));
    at(0x42049ac6);
    set(ax, load(reg(ax) + 0xc));
    at(0x42049ac9);
    at(0x42049aca);
    logical(low(ax) & 1, 8);
    at(0x42049acc);
    if (zero())
        goto prepare;
    at(0x42049ace);
    push_slot(0xc);
    child(0x42049ad1, 0x420498f4);
    // The count is cleared even when the stream check fails.
    at(0x42049ad6);
    pop(cx);
    at(0x42049ad7);
    set(cx, slot(0xc));
    at(0x42049ada);
    and_data(reg(cx) + 8, 0);
    at(0x42049ade);
    logical(low(ax), 8);
    at(0x42049ae0);
    set(ax, slot(0xc));
    at(0x42049ae3);
    if (zero())
        goto mark_failure;
    at(0x42049ae5);
    set(cx, load(reg(ax) + 4));
    at(0x42049ae8);
    write_from(ax, 0, cx);
    at(0x42049aea);
    set(ax, slot(0xc));
    at(0x42049aed);
    immediate(0xfffffffeu);
    at(0x42049aef);
    pop(cx);
    at(0x42049af0);
    add(ax, 0xc);
    at(0x42049af3);
    s.locked_bits(false);
prepare:
    at(0x42049af6);
    set(ax, slot(0xc));
    at(0x42049af9);
    immediate(2);
    at(0x42049afb);
    pop(cx);
    at(0x42049afc);
    add(ax, 0xc);
    at(0x42049aff);
    s.locked_bits(true);
    at(0x42049b02);
    set(ax, slot(0xc));
    at(0x42049b05);
    immediate(0xfffffff7u);
    at(0x42049b07);
    pop(cx);
    at(0x42049b08);
    add(ax, 0xc);
    at(0x42049b0b);
    s.locked_bits(false);
    at(0x42049b0e);
    set(ax, slot(0xc));
    at(0x42049b11);
    and_data(reg(ax) + 8, 0);
    at(0x42049b15);
    set(ax, slot(0xc));
    at(0x42049b18);
    set(ax, load(reg(ax) + 0xc));
    at(0x42049b1b);
    at(0x42049b1c);
    logical(reg(ax) & 0x4c0);
    at(0x42049b21);
    if (!zero())
        goto output;
    at(0x42049b23);
    push_slot(0xc);
    runtime(0x42049b26, 0x42041e23);
    at(0x42049b2b);
    pop(cx);
    at(0x42049b2c);
    logical(low(ax), 8);
    at(0x42049b2e);
    if (!zero())
        goto output;
    at(0x42049b30);
    push_slot(0xc);
    child(0x42049b33, 0x4204c4f2);
    at(0x42049b38);
    pop(cx);
output:
    at(0x42049b39);
    push(si);
    at(0x42049b3a);
    push_slot(0x10);
    // Forward all 32 input bits and narrow only the successful return value.
    at(0x42049b3d);
    set(si, slot(8));
    at(0x42049b40);
    push_slot(0xc);
    at(0x42049b43);
    push(si);
    runtime(0x42049b44, 0x42049c3b);
    at(0x42049b49);
    add(sp, 0xc);
    at(0x42049b4c);
    logical(low(ax), 8);
    at(0x42049b4e);
    if (!zero())
        goto success;
    at(0x42049b50);
    set(ax, slot(0xc));
    at(0x42049b53);
    immediate(0x10);
    at(0x42049b55);
    pop(cx);
    at(0x42049b56);
    add(ax, 0xc);
    at(0x42049b59);
    s.locked_bits(true);
    at(0x42049b5c);
    set(ax, 0xffff);
    at(0x42049b61);
    goto restore;
success:
    at(0x42049b63);
    set(ax, word(si));
restore:
    at(0x42049b66);
    pop(si);
    at(0x42049b67);
    pop(bp);
    at(0x42049b68);
    ret(call);
}
} // namespace fc::text_detail
