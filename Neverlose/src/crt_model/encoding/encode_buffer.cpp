#include "names.hpp"

namespace fc::text_detail {
namespace {
void compare_ownership(const Integer& m) {
    const auto p = m.cpu.reg(cx), source = m.cpu.reg(ax);
    const U frame = p.read(), value = source.read_masked(255);
    const U old = m.load(frame + 0x14, 1);
    m.arithmetic(old, value, (old - value) & 255, false, false, 0x80);
}
} // namespace

// This descriptor accepts a supplied destination. A growth request clears
// capacity and ownership, leaves the pointer and used count intact, and fails.
void NameEngine::reject_byte_growth(const Call& call) const {
    at(0x4200da11);
    copy(di, di);
    at(0x4200da13);
    push(si);
    at(0x4200da14);
    copy(si, cx);
    at(0x4200da16);
    cmp_byte(load(reg(si) + 0x14, 1));
    at(0x4200da1a);
    if (zero())
        goto report;
    at(0x4200da1c);
    store(reg(si) + 0x14, 0, 1);
report:
    runtime(0x4200da20, 0x42026fb4);
    at(0x4200da25);
    immediate(34);
    at(0x4200da27);
    pop(cx);
    at(0x4200da28);
    write_from(ax, 0, cx);
    at(0x4200da2a);
    copy(ax, cx);
    at(0x4200da2c);
    and_data(reg(si) + 12, 0);
    at(0x4200da30);
    store(reg(si) + 0x14, 0, 1);
    at(0x4200da34);
    pop(si);
    at(0x4200da35);
    ret(call, 4);
}

void NameEngine::reset_byte_buffer(const Call& call) const {
    at(0x4200da38);
    clear(ax);
    at(0x4200da3a);
    compare_ownership(*this);
    at(0x4200da3d);
    if (zero())
        goto reset;
    at(0x4200da3f);
    write_from(cx, 0x14, ax, 1);
reset:
    at(0x4200da42);
    write_from(cx, 8, ax);
    at(0x4200da45);
    write_from(cx, 12, ax);
    at(0x4200da48);
    write_from(cx, 16, ax);
    at(0x4200da4b);
    ret(call);
}

void NameEngine::encode_request(const Call& call) const {
    prologue(0x4200da4c);
    at(0x4200da51);
    push(cx);
    at(0x4200da52);
    push_slot(16);
    at(0x4200da55);
    set(ax, reg(bp) - 1);
    at(0x4200da58);
    push(ax);
    at(0x4200da59);
    push_slot(12);
    at(0x4200da5c);
    push_slot(8);
    child(0x4200da5f, 0x4200db3f);
    at(0x4200da64);
    add(sp, 16);
    at(0x4200da67);
    leave();
    at(0x4200da68);
    ret(call);
}

void NameEngine::encode_into_buffer(const Call& call) const {
    prologue(0x4200db1b);
    at(0x4200db20);
    clear(ax);
    at(0x4200db22);
    push(ax);
    at(0x4200db23);
    push(ax);
    at(0x4200db24);
    push_slot(20);
    at(0x4200db27);
    push_slot(16);
    at(0x4200db2a);
    immediate(full);
    at(0x4200db2c);
    push_slot(12);
    at(0x4200db2f);
    push(ax);
    at(0x4200db30);
    push_slot(8);
    child(0x4200db33, 0x4203d982);
    at(0x4200db38);
    add(sp, 32);
    at(0x4200db3b);
    pop(bp);
    at(0x4200db3c);
    ret(call, 16);
}

void NameEngine::encode_buffer(const Call& call) const {
    prologue(0x4200db3f);
    at(0x4200db44);
    push(si);
    at(0x4200db45);
    set(si, slot(8));
    at(0x4200db48);
    test(si);
    at(0x4200db4a);
    if (!zero())
        goto inspect;
    at(0x4200db4c);
    set(cx, slot(12));
    child(0x4200db4f, 0x4200da38);
    at(0x4200db54);
    clear(ax);
    at(0x4200db56);
    goto finish;

    // A non-null empty string requires room for one byte. Its used count
    // excludes that byte. Neither the size nor the output service runs.
inspect:
    at(0x4200db5b);
    push(bx);
    at(0x4200db5c);
    clear(bx);
    at(0x4200db5e);
    compare_unit(si, 0, bx, true);
    at(0x4200db61);
    if (!zero())
        goto measure;
    at(0x4200db63);
    set(si, slot(12));
    at(0x4200db66);
    compare_data_register(si, 12, bx);
    at(0x4200db69);
    if (!zero())
        goto empty;
    at(0x4200db6b);
    immediate(1);
    at(0x4200db6d);
    copy(cx, si);
    child(0x4200db6f, 0x4200da11);
    at(0x4200db74);
    test(ax);
    at(0x4200db76);
    if (!zero())
        goto restore;
empty:
    at(0x4200db7c);
    set(ax, load(reg(si) + 8));
    at(0x4200db7f);
    write_from(ax, 0, bx, 1);
    at(0x4200db81);
    clear(ax);
    at(0x4200db83);
    write_from(si, 16, bx);
    at(0x4200db86);
    goto restore;

measure:
    at(0x4200db88);
    push(bx);
    at(0x4200db89);
    push(bx);
    at(0x4200db8a);
    push(bx);
    at(0x4200db8b);
    push(bx);
    at(0x4200db8c);
    immediate(full);
    at(0x4200db8e);
    push(si);
    at(0x4200db8f);
    push(bx);
    at(0x4200db90);
    push_slot(20);
    child(0x4200db93, 0x4203d982);
    at(0x4200db98);
    add(sp, 32);
    at(0x4200db9b);
    test(ax);
    at(0x4200db9d);
    if (!zero())
        goto capacity;
    indirect(0x4200db9f, 0x421b8de8);
    at(0x4200dba5);
    push(ax);
    runtime(0x4200dba6, 0x42026fda);
    at(0x4200dbab);
    pop(cx);
    runtime(0x4200dbac, 0x42026fb4);
    at(0x4200dbb1);
    set(ax, load(reg(ax)));
    at(0x4200dbb3);
    goto restore;
capacity:
    at(0x4200dbb5);
    push(di);
    at(0x4200dbb6);
    set(di, slot(12));
    at(0x4200dbb9);
    compare_register_data(ax, di, 12);
    at(0x4200dbbc);
    if (!above())
        goto convert;
    at(0x4200dbbe);
    push(ax);
    at(0x4200dbbf);
    copy(cx, di);
    child(0x4200dbc1, 0x4200da11);
    at(0x4200dbc6);
    test(ax);
    at(0x4200dbc8);
    if (!zero())
        goto restore_dest;
convert:
    at(0x4200dbca);
    push_data(di, 12);
    at(0x4200dbcd);
    set(cx, slot(16));
    at(0x4200dbd0);
    push_data(di, 8);
    at(0x4200dbd3);
    push(si);
    at(0x4200dbd4);
    push_slot(20);
    child(0x4200dbd7, 0x4200db1b);
    at(0x4200dbdc);
    test(ax);
    at(0x4200dbde);
    if (!zero())
        goto count_bytes;
    indirect(0x4200dbe0, 0x421b8de8);
    at(0x4200dbe6);
    push(ax);
    runtime(0x4200dbe7, 0x42026fda);
    at(0x4200dbec);
    pop(cx);
    runtime(0x4200dbed, 0x42026fb4);
    at(0x4200dbf2);
    set(ax, load(reg(ax)));
    at(0x4200dbf4);
    goto restore_dest;
count_bytes:
    at(0x4200dbf6);
    sub(ax, 1, true);
    at(0x4200dbf7);
    write_from(di, 16, ax);
    at(0x4200dbfa);
    clear(ax);
restore_dest:
    at(0x4200dbfc);
    pop(di);
restore:
    at(0x4200dbfd);
    pop(bx);
finish:
    at(0x4200dbfe);
    pop(si);
    at(0x4200dbff);
    pop(bp);
    at(0x4200dc00);
    ret(call);
}
} // namespace fc::text_detail
