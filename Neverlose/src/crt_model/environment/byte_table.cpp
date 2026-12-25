#include "names.hpp"

namespace fc::text_detail {
namespace {
void compare_saved_table(const Integer& m, U address) {
    const U current = m.reg(ax);
    m.compare(current, m.load(address));
}

void compare_byte_head(const Integer& m, R src) {
    const U value = m.low(src);
    m.arithmetic(value, 0x3d, (value - 0x3d) & 255u, false, false, 0x80);
}

void combine_cursor(const Integer& m, R dst, R src, bool plus) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
    const U a = left.read(), b = right.read(), value = plus ? a + b : a - b;
    m.set(dst, value);
    m.arithmetic(a, b, value, plus);
}
} // namespace

void NameEngine::byte_table_init_entry(const Call& call) const {
    at(0x420287b6);
    return prepare_byte_table(call);
}

void NameEngine::byte_table_entry(const Call& call) const {
    at(0x420287bb);
    return query_byte_table(call);
}

void NameEngine::prepare_byte_table(const Call& call) const {
    at(0x42028816);
    compare(load(0x42528438), 0);
    at(0x4202881d);
    if (zero())
        goto acquire;
    at(0x4202881f);
    clear(ax);
    at(0x42028821);
    ret(call);
    return;
acquire:
    at(0x42028822);
    push(si);
    child(0x42028823, 0x420414b4);
    block_child(0x42028828, 0x42045781);
    at(0x4202882d);
    copy(si, ax);
    at(0x4202882f);
    test(si);
    at(0x42028831);
    if (!zero())
        goto build;
    at(0x42028833);
    push(ax);
    runtime(0x42028834, 0x4203d838);
    at(0x42028839);
    pop(cx);
    at(0x4202883a);
    set(ax, full);
    logical(full);
    at(0x4202883d);
    pop(si);
    at(0x4202883e);
    ret(call);
    return;
build:
    at(0x4202883f);
    push(di);
    at(0x42028840);
    push(si);
    child(0x42028841, 0x42028982);
    at(0x42028846);
    pop(cx);
    at(0x42028847);
    test(ax);
    at(0x42028849);
    if (!zero())
        goto publish;
    at(0x4202884b);
    set(di, full);
    logical(full);
    at(0x4202884e);
    goto release;
publish:
    // Publish the initial pointer before the current one.
    at(0x42028850);
    store(0x42528444, reg(ax));
    at(0x42028855);
    clear(di);
    at(0x42028857);
    store(0x42528438, reg(ax));
release:
    at(0x4202885c);
    immediate(0);
    runtime(0x4202885e, 0x4203d838);
    at(0x42028863);
    push(si);
    runtime(0x42028864, 0x4203d838);
    at(0x42028869);
    pop(cx);
    at(0x4202886a);
    pop(cx);
    at(0x4202886b);
    copy(ax, di);
    at(0x4202886d);
    pop(di);
    at(0x4202886e);
    pop(si);
    at(0x4202886f);
    ret(call);
}

void NameEngine::release_byte_slot(const Call& call) const {
    prologue(0x420288c5);
    at(0x420288ca);
    set(ax, slot(8));
    at(0x420288cd);
    set(ax, load(reg(ax)));
    // The initial table belongs to the runtime. Only a replacement is released.
    at(0x420288cf);
    compare_saved_table(*this, 0x42528444);
    at(0x420288d5);
    if (zero())
        goto done;
    at(0x420288d7);
    push(ax);
    child(0x420288d8, 0x420288fb);
    at(0x420288dd);
    pop(cx);
done:
    at(0x420288de);
    pop(bp);
    at(0x420288df);
    ret(call);
}

void NameEngine::release_wide_slot(const Call& call) const {
    prologue(0x420288e0);
    at(0x420288e5);
    set(ax, slot(8));
    at(0x420288e8);
    set(ax, load(reg(ax)));
    at(0x420288ea);
    compare_saved_table(*this, 0x42528440);
    at(0x420288f0);
    if (zero())
        goto done;
    at(0x420288f2);
    push(ax);
    child(0x420288f3, 0x420288fb);
    at(0x420288f8);
    pop(cx);
done:
    at(0x420288f9);
    pop(bp);
    at(0x420288fa);
    ret(call);
}

void NameEngine::query_byte_table(const Call& call) const {
    at(0x4202892a);
    set(ax, load(0x42528438));
    at(0x4202892f);
    test(ax);
    at(0x42028931);
    if (!zero())
        goto done;
    at(0x42028933);
    compare(load(0x4252843c), reg(ax));
    at(0x42028939);
    if (zero())
        goto unavailable;
    child(0x4202893b, 0x42028816);
    at(0x42028940);
    test(ax);
    at(0x42028942);
    if (zero())
        goto reload;
    child(0x42028944, 0x42028b82);
    at(0x42028949);
    test(ax);
    at(0x4202894b);
    if (!zero())
        goto unavailable;
reload:
    at(0x4202894d);
    set(ax, load(0x42528438));
    at(0x42028952);
    ret(call);
    return;
unavailable:
    at(0x42028953);
    clear(ax);
done:
    at(0x42028955);
    ret(call);
}

void NameEngine::build_byte_table(const Call& call) const {
    prologue(0x42028982);
    at(0x42028987);
    push(cx);
    at(0x42028988);
    push(cx);
    at(0x42028989);
    push(bx);
    at(0x4202898a);
    set(bx, slot(8));
    at(0x4202898d);
    clear(dx);
    at(0x4202898f);
    push(si);
    at(0x42028990);
    push(di);
    at(0x42028991);
    copy(si, bx);
    // Count nonempty rows except those beginning with '='.
    at(0x42028993);
    part(ax, load(reg(bx), 1), 8);
    at(0x42028995);
    goto test_row;
count_row:
    at(0x42028997);
    compare_byte_head(*this, ax);
    at(0x42028999);
    if (zero())
        goto measure;
    at(0x4202899b);
    add(dx, 1, true);
measure:
    at(0x4202899c);
    copy(cx, si);
    at(0x4202899e);
    set(di, reg(cx) + 1);
count_bytes:
    at(0x420289a1);
    part(ax, load(reg(cx), 1), 8);
    at(0x420289a3);
    add(cx, 1, true);
    at(0x420289a4);
    logical(low(ax), 8);
    at(0x420289a6);
    if (!zero())
        goto count_bytes;
    at(0x420289a8);
    combine_cursor(*this, cx, di, false);
    at(0x420289aa);
    add(si, 1, true);
    at(0x420289ab);
    combine_cursor(*this, si, cx, true);
    at(0x420289ad);
    part(ax, load(reg(si), 1), 8);
test_row:
    at(0x420289af);
    logical(low(ax), 8);
    at(0x420289b1);
    if (!zero())
        goto count_row;
    // One extra zeroed pointer terminates the vector.
    at(0x420289b3);
    set(ax, reg(dx) + 1);
    at(0x420289b6);
    immediate(4);
    at(0x420289b8);
    push(ax);
    LocaleEngine::runtime(0x420289b9, 0x42040c56);
    at(0x420289be);
    copy(si, ax);
    at(0x420289c0);
    pop(cx);
    at(0x420289c1);
    pop(cx);
    at(0x420289c2);
    test(si);
    at(0x420289c4);
    if (!zero())
        goto copy_rows;
    at(0x420289c6);
    push(ax);
    runtime(0x420289c7, 0x4203d838);
    at(0x420289cc);
    clear(ax);
    at(0x420289ce);
    goto finish;
copy_rows:
    // Save the next output slot in the frame and rescan the original byte block.
    at(0x420289d0);
    save(0u - 4, si);
    at(0x420289d3);
    goto next_row;
copy_row:
    at(0x420289d5);
    copy(cx, bx);
    at(0x420289d7);
    set(di, reg(cx) + 1);
measure_bytes:
    at(0x420289da);
    part(ax, load(reg(cx), 1), 8);
    at(0x420289dc);
    add(cx, 1, true);
    at(0x420289dd);
    logical(low(ax), 8);
    at(0x420289df);
    if (!zero())
        goto measure_bytes;
    at(0x420289e1);
    combine_cursor(*this, cx, di, false);
    at(0x420289e3);
    set(ax, reg(cx) + 1);
    at(0x420289e6);
    save(0u - 8, ax);
    at(0x420289e9);
    compare_byte_head(*this, dx);
    at(0x420289ec);
    if (zero())
        goto advance;
    at(0x420289ee);
    immediate(1);
    at(0x420289f0);
    push(ax);
    LocaleEngine::runtime(0x420289f1, 0x42040c56);
    at(0x420289f6);
    copy(di, ax);
    at(0x420289f8);
    pop(cx);
    at(0x420289f9);
    pop(cx);
    at(0x420289fa);
    test(di);
    at(0x420289fc);
    if (zero())
        goto release_partial;
    at(0x420289fe);
    push(bx);
    at(0x420289ff);
    push_slot(0u - 8);
    at(0x42028a02);
    push(di);
    child(0x42028a03, 0x420339bc);
    at(0x42028a08);
    add(sp, 0xc);
    at(0x42028a0b);
    test(ax);
    at(0x42028a0d);
    if (!zero())
        goto report_error;
    at(0x42028a0f);
    set(ax, slot(0u - 4));
    at(0x42028a12);
    immediate(0);
    at(0x42028a14);
    write_from(ax, 0, di);
    at(0x42028a16);
    add(ax, 4);
    at(0x42028a19);
    save(0u - 4, ax);
    runtime(0x42028a1c, 0x4203d838);
    at(0x42028a21);
    set(ax, slot(0u - 8));
    at(0x42028a24);
    pop(cx);
advance:
    at(0x42028a25);
    combine_cursor(*this, bx, ax, true);
next_row:
    at(0x42028a27);
    part(dx, load(reg(bx), 1), 8);
    at(0x42028a29);
    logical(low(dx), 8);
    at(0x42028a2b);
    if (!zero())
        goto copy_row;
    at(0x42028a2d);
    immediate(0);
    runtime(0x42028a2f, 0x4203d838);
    at(0x42028a34);
    copy(ax, si);
finish:
    at(0x42028a36);
    pop(cx);
restore:
    at(0x42028a37);
    pop(di);
    at(0x42028a38);
    pop(si);
    at(0x42028a39);
    pop(bx);
    at(0x42028a3a);
    leave();
    at(0x42028a3b);
    ret(call);
    return;
release_partial:
    // The same null-terminated pointer cleanup serves byte and wide tables.
    at(0x42028a3c);
    push(si);
    child(0x42028a3d, 0x420288fb);
    at(0x42028a42);
    immediate(0);
    runtime(0x42028a44, 0x4203d838);
    at(0x42028a49);
    immediate(0);
    runtime(0x42028a4b, 0x4203d838);
    at(0x42028a50);
    add(sp, 0xc);
    at(0x42028a53);
    clear(ax);
    at(0x42028a55);
    goto restore;
report_error:
    at(0x42028a57);
    clear(ax);
    at(0x42028a59);
    push(ax);
    at(0x42028a5a);
    push(ax);
    at(0x42028a5b);
    push(ax);
    at(0x42028a5c);
    push(ax);
    at(0x42028a5d);
    push(ax);
    terminal(0x42028a5e, 0x42028a63);
}

void NameEngine::narrow_table(const Call& call) const {
    at(0x42028b82);
    copy(di, di);
    at(0x42028b84);
    push(bx);
    at(0x42028b85);
    push(si);
    at(0x42028b86);
    push(di);
    at(0x42028b87);
    set(di, load(0x4252843c));
    at(0x42028b8d);
    test(di);
    at(0x42028b8f);
    if (zero())
        goto failed;
    at(0x42028b91);
    set(ax, load(reg(di)));
    at(0x42028b93);
    test(ax);
    at(0x42028b95);
    if (zero())
        goto success;
    at(0x42028b97);
    clear(bx);
size_row:
    // Measure one terminated wide row before requesting its byte buffer.
    at(0x42028b99);
    push(bx);
    at(0x42028b9a);
    push(bx);
    at(0x42028b9b);
    push(bx);
    at(0x42028b9c);
    push(bx);
    at(0x42028b9d);
    immediate(0xffffffffu);
    at(0x42028b9f);
    push(ax);
    at(0x42028ba0);
    push(bx);
    at(0x42028ba1);
    push(bx);
    child(0x42028ba2, 0x4203d982);
    at(0x42028ba7);
    copy(bx, ax);
    at(0x42028ba9);
    add(sp, 0x20);
    at(0x42028bac);
    test(bx);
    at(0x42028bae);
    if (zero())
        goto failed;
    at(0x42028bb0);
    immediate(1);
    at(0x42028bb2);
    push(bx);
    LocaleEngine::runtime(0x42028bb3, 0x42040c56);
    at(0x42028bb8);
    pop(cx);
    at(0x42028bb9);
    copy(si, ax);
    at(0x42028bbb);
    pop(cx);
    // This zero doubles as the null release argument on allocation failure.
    at(0x42028bbc);
    immediate(0);
    at(0x42028bbe);
    test(si);
    at(0x42028bc0);
    if (zero())
        goto release;
    at(0x42028bc2);
    immediate(0);
    at(0x42028bc4);
    push(bx);
    at(0x42028bc5);
    push(si);
    at(0x42028bc6);
    immediate(0xffffffffu);
    at(0x42028bc8);
    push_data(di, 0);
    at(0x42028bca);
    clear(bx);
    at(0x42028bcc);
    push(bx);
    at(0x42028bcd);
    push(bx);
    child(0x42028bce, 0x4203d982);
    at(0x42028bd3);
    add(sp, 0x20);
    at(0x42028bd6);
    test(ax);
    at(0x42028bd8);
    if (zero())
        goto release_buffer;
    at(0x42028bda);
    push(bx);
    at(0x42028bdb);
    push(si);
    // The insertion status is ignored. The next row still gets a size query.
    block_child(0x42028bdc, 0x420458a6);
    at(0x42028be1);
    push(bx);
    runtime(0x42028be2, 0x4203d838);
    at(0x42028be7);
    add(di, 4);
    at(0x42028bea);
    add(sp, 0xc);
    at(0x42028bed);
    set(ax, load(reg(di)));
    at(0x42028bef);
    test(ax);
    at(0x42028bf1);
    if (!zero())
        goto size_row;
success:
    at(0x42028bf3);
    clear(ax);
    at(0x42028bf5);
    goto done;
release_buffer:
    at(0x42028bf7);
    push(si);
release:
    runtime(0x42028bf8, 0x4203d838);
    at(0x42028bfd);
    pop(cx);
failed:
    at(0x42028bfe);
    set(ax, full);
    logical(full);
done:
    at(0x42028c01);
    pop(di);
    at(0x42028c02);
    pop(si);
    at(0x42028c03);
    pop(bx);
    at(0x42028c04);
    ret(call);
}

void NameEngine::initialize_byte_settings(const Call& call) const {
    at(0x420414b4);
    cmp_byte(load(0x42528afc, 1));
    at(0x420414bb);
    if (!zero())
        goto done;
    at(0x420414bd);
    store(0x42528af4, 0x424ae380);
    at(0x420414c7);
    store(0x42528af0, 0x424ae6a8);
    at(0x420414d1);
    store(0x42528aec, 0x424ae5a0);
    runtime(0x420414db, 0x4203db7f);
    at(0x420414e0);
    immediate(0x42528af4);
    at(0x420414e5);
    push(ax);
    at(0x420414e6);
    immediate(1);
    at(0x420414e8);
    immediate(0xfffffffdu);
    mbtable_step(0x420414ea, 0x42041875);
    at(0x420414ef);
    add(sp, 0x10);
    at(0x420414f2);
    store(0x42528afc, 1, 1);
done:
    // Only AL is defined here. Leave the other bytes of EAX intact.
    at(0x420414f9);
    part(ax, 1, 8);
    at(0x420414fb);
    ret(call);
}
} // namespace fc::text_detail
