#include "names.hpp"

namespace fc::text_detail {
namespace {
void table_terminator(const NameEngine& m) {
    const auto unit = m.cpu.reg(ax), frame = m.cpu.reg(bp);
    const U value = unit.read_masked(0xffff), address = frame.read() - 4;
    m.cmp16(value, m.load(address, 2, true));
}

void table_advance(const Integer& m, R dst, R count) {
    const auto cursor = m.cpu.reg(dst), length = m.cpu.reg(count);
    const U address = cursor.read(), units = length.read();
    m.set(dst, address + units * 2);
}
} // namespace

void NameEngine::wide_table_entry(const Call& call) const {
    at(0x420287c0);
    return query_wide_table(call);
}

void NameEngine::prepare_wide_table(const Call& call) const {
    at(0x42028870);
    compare(load(0x4252843c), 0);
    at(0x42028877);
    if (zero())
        goto acquire;
    at(0x42028879);
    clear(ax);
    at(0x4202887b);
    ret(call);
    return;
acquire:
    at(0x4202887c);
    push(si);
    block_child(0x4202887d, 0x42045821);
    at(0x42028882);
    copy(si, ax);
    at(0x42028884);
    test(si);
    at(0x42028886);
    if (!zero())
        goto build;
    at(0x42028888);
    push(ax);
    runtime(0x42028889, 0x4203d838);
    at(0x4202888e);
    pop(cx);
    at(0x4202888f);
    set(ax, full);
    logical(full);
    at(0x42028892);
    pop(si);
    at(0x42028893);
    ret(call);
    return;
build:
    at(0x42028894);
    push(di);
    at(0x42028895);
    push(si);
    child(0x42028896, 0x42028a64);
    at(0x4202889b);
    pop(cx);
    at(0x4202889c);
    test(ax);
    at(0x4202889e);
    if (!zero())
        goto publish;
    at(0x420288a0);
    set(di, full);
    logical(full);
    at(0x420288a3);
    goto release;
publish:
    // The initial table pointer becomes visible before the current one.
    at(0x420288a5);
    store(0x42528440, reg(ax));
    at(0x420288aa);
    clear(di);
    at(0x420288ac);
    store(0x4252843c, reg(ax));
release:
    at(0x420288b1);
    immediate(0);
    runtime(0x420288b3, 0x4203d838);
    at(0x420288b8);
    push(si);
    runtime(0x420288b9, 0x4203d838);
    at(0x420288be);
    pop(cx);
    at(0x420288bf);
    pop(cx);
    at(0x420288c0);
    copy(ax, di);
    at(0x420288c2);
    pop(di);
    at(0x420288c3);
    pop(si);
    at(0x420288c4);
    ret(call);
}

void NameEngine::release_wide_table(const Call& call) const {
    prologue(0x420288fb);
    at(0x42028900);
    push(si);
    at(0x42028901);
    set(si, slot(8));
    at(0x42028904);
    test(si);
    at(0x42028906);
    if (zero())
        goto finish;
    at(0x42028908);
    set(ax, load(reg(si)));
    at(0x4202890a);
    push(di);
    at(0x4202890b);
    copy(di, si);
    at(0x4202890d);
    goto inspect;
release:
    at(0x4202890f);
    push(ax);
    runtime(0x42028910, 0x4203d838);
    at(0x42028915);
    set(di, reg(di) + 4);
    at(0x42028918);
    set(ax, load(reg(di)));
    at(0x4202891a);
    pop(cx);
inspect:
    at(0x4202891b);
    test(ax);
    at(0x4202891d);
    if (!zero())
        goto release;
    at(0x4202891f);
    push(si);
    runtime(0x42028920, 0x4203d838);
    at(0x42028925);
    pop(cx);
    at(0x42028926);
    pop(di);
finish:
    at(0x42028927);
    pop(si);
    at(0x42028928);
    pop(bp);
    at(0x42028929);
    ret(call);
}

void NameEngine::query_wide_table(const Call& call) const {
    at(0x42028956);
    set(ax, load(0x4252843c));
    at(0x4202895b);
    test(ax);
    at(0x4202895d);
    if (!zero())
        goto finish;
    at(0x4202895f);
    compare(load(0x42528438), reg(ax));
    at(0x42028965);
    if (zero())
        goto unavailable;
    child(0x42028967, 0x42028870);
    at(0x4202896c);
    test(ax);
    at(0x4202896e);
    if (zero())
        goto reload;
    child(0x42028970, 0x42028c05);
    at(0x42028975);
    test(ax);
    at(0x42028977);
    if (!zero())
        goto unavailable;
reload:
    at(0x42028979);
    set(ax, load(0x4252843c));
    at(0x4202897e);
    ret(call);
    return;
unavailable:
    at(0x4202897f);
    clear(ax);
finish:
    at(0x42028981);
    ret(call);
}

void NameEngine::build_wide_table(const Call& call) const {
    prologue(0x42028a64);
    at(0x42028a69);
    sub(sp, 0xc);
    at(0x42028a6c);
    push(bx);
    at(0x42028a6d);
    set(bx, slot(8));
    at(0x42028a70);
    push(si);
    at(0x42028a71);
    push(di);
    at(0x42028a72);
    clear(di);
    at(0x42028a74);
    copy(si, bx);
    at(0x42028a76);
    set(ax, load(reg(bx), 2));
    at(0x42028a79);
    copy(dx, di);
    at(0x42028a7b);
    save(0u - 4, di);
    at(0x42028a7e);
    logical(word(ax), 16);
    at(0x42028a81);
    if (zero())
        goto allocate;

    // Count only strings that do not begin with '='. The terminating
    // pointer gets its own zero-initialized slot even for an empty block.
    at(0x42028a83);
    immediate(0x3d);
    at(0x42028a85);
    copy(cx, ax);
    at(0x42028a87);
    pop(bx);
count:
    at(0x42028a88);
    cmp16(word(cx), word(bx));
    at(0x42028a8b);
    if (zero())
        goto measure;
    at(0x42028a8d);
    add(dx, 1, true);
measure:
    at(0x42028a8e);
    copy(cx, si);
    at(0x42028a90);
    set(di, reg(cx) + 2);
count_unit:
    at(0x42028a93);
    part(ax, load(reg(cx), 2), 16);
    at(0x42028a96);
    add(cx, 2);
    at(0x42028a99);
    table_terminator(*this);
    at(0x42028a9d);
    if (!zero())
        goto count_unit;
    at(0x42028a9f);
    sub(cx, reg(di));
    at(0x42028aa1);
    sar1(cx);
    at(0x42028aa3);
    table_advance(*this, si, cx);
    at(0x42028aa6);
    add(si, 2);
    at(0x42028aa9);
    set(ax, load(reg(si), 2));
    at(0x42028aac);
    copy(cx, ax);
    at(0x42028aae);
    logical(word(ax), 16);
    at(0x42028ab1);
    if (!zero())
        goto count;
    at(0x42028ab3);
    set(bx, slot(8));
    at(0x42028ab6);
    clear(di);
allocate:
    at(0x42028ab8);
    set(ax, reg(dx) + 1);
    at(0x42028abb);
    immediate(4);
    at(0x42028abd);
    push(ax);
    LocaleEngine::runtime(0x42028abe, 0x42040c56);
    at(0x42028ac3);
    copy(si, ax);
    at(0x42028ac5);
    pop(cx);
    at(0x42028ac6);
    pop(cx);
    at(0x42028ac7);
    test(si);
    at(0x42028ac9);
    if (!zero())
        goto copy_block;
    at(0x42028acb);
    push(di);
    runtime(0x42028acc, 0x4203d838);
    at(0x42028ad1);
    clear(ax);
    at(0x42028ad3);
    goto discard;

    // Rescan the input after allocation. Each string length includes
    // its terminator, even for an entry skipped on this second pass.
copy_block:
    at(0x42028ad5);
    set(ax, load(reg(bx), 2));
    at(0x42028ad8);
    save(0u - 8, si);
    at(0x42028adb);
    logical(word(ax), 16);
    at(0x42028ade);
    if (zero())
        goto complete;
    at(0x42028ae0);
    copy(dx, ax);
entry:
    at(0x42028ae2);
    copy(cx, bx);
    at(0x42028ae4);
    set(di, reg(cx) + 2);
copy_unit:
    at(0x42028ae7);
    part(ax, load(reg(cx), 2), 16);
    at(0x42028aea);
    add(cx, 2);
    at(0x42028aed);
    table_terminator(*this);
    at(0x42028af1);
    if (!zero())
        goto copy_unit;
    at(0x42028af3);
    sub(cx, reg(di));
    at(0x42028af5);
    sar1(cx);
    at(0x42028af7);
    immediate(0x3d);
    at(0x42028af9);
    set(ax, reg(cx) + 1);
    at(0x42028afc);
    pop(cx);
    at(0x42028afd);
    save(0u - 0xc, ax);
    at(0x42028b00);
    cmp16(word(dx), word(cx));
    at(0x42028b03);
    if (zero())
        goto advance;
    at(0x42028b05);
    immediate(2);
    at(0x42028b07);
    push(ax);
    LocaleEngine::runtime(0x42028b08, 0x42040c56);
    at(0x42028b0d);
    copy(di, ax);
    at(0x42028b0f);
    pop(cx);
    at(0x42028b10);
    pop(cx);
    at(0x42028b11);
    test(di);
    at(0x42028b13);
    if (zero())
        goto rollback;
    at(0x42028b15);
    push(bx);
    at(0x42028b16);
    push_slot(0u - 0xc);
    at(0x42028b19);
    push(di);
    child(0x42028b1a, 0x4203f854);
    at(0x42028b1f);
    add(sp, 0xc);
    at(0x42028b22);
    test(ax);
    at(0x42028b24);
    if (!zero())
        goto copy_failed;
    at(0x42028b26);
    set(ax, slot(0u - 8));
    at(0x42028b29);
    write_from(ax, 0, di);
    at(0x42028b2b);
    add(ax, 4);
    at(0x42028b2e);
    save(0u - 8, ax);
    at(0x42028b31);
    clear(ax);
    at(0x42028b33);
    push(ax);
    runtime(0x42028b34, 0x4203d838);
    at(0x42028b39);
    set(ax, slot(0u - 0xc));
    at(0x42028b3c);
    pop(cx);
advance:
    at(0x42028b3d);
    table_advance(*this, bx, ax);
    at(0x42028b40);
    set(ax, load(reg(bx), 2));
    at(0x42028b43);
    copy(dx, ax);
    at(0x42028b45);
    logical(word(ax), 16);
    at(0x42028b48);
    if (!zero())
        goto entry;
complete:
    at(0x42028b4a);
    clear(ax);
    at(0x42028b4c);
    push(ax);
    runtime(0x42028b4d, 0x4203d838);
    at(0x42028b52);
    copy(ax, si);
discard:
    at(0x42028b54);
    pop(cx);
finish:
    at(0x42028b55);
    pop(di);
    at(0x42028b56);
    pop(si);
    at(0x42028b57);
    pop(bx);
    at(0x42028b58);
    leave();
    at(0x42028b59);
    ret(call);
    return;
rollback:
    at(0x42028b5a);
    push(si);
    child(0x42028b5b, 0x420288fb);
    at(0x42028b60);
    clear(bx);
    at(0x42028b62);
    push(bx);
    runtime(0x42028b63, 0x4203d838);
    at(0x42028b68);
    push(bx);
    runtime(0x42028b69, 0x4203d838);
    at(0x42028b6e);
    add(sp, 0xc);
    at(0x42028b71);
    clear(ax);
    at(0x42028b73);
    goto finish;
copy_failed:
    at(0x42028b75);
    clear(ax);
    at(0x42028b77);
    push(ax);
    at(0x42028b78);
    push(ax);
    at(0x42028b79);
    push(ax);
    at(0x42028b7a);
    push(ax);
    at(0x42028b7b);
    push(ax);
    terminal(0x42028b7c, 0x42028b81);
}

void NameEngine::widen_table(const Call& call) const {
    at(0x42028c05);
    copy(di, di);
    at(0x42028c07);
    push(bx);
    at(0x42028c08);
    push(si);
    at(0x42028c09);
    push(di);
    at(0x42028c0a);
    set(di, load(0x42528438));
    at(0x42028c10);
    test(di);
    at(0x42028c12);
    if (zero())
        goto failure;
    at(0x42028c14);
    set(ax, load(reg(di)));
    at(0x42028c16);
    test(ax);
    at(0x42028c18);
    if (zero())
        goto success;
    at(0x42028c1a);
    clear(bx);
measure:
    at(0x42028c1c);
    push(bx);
    at(0x42028c1d);
    push(bx);
    at(0x42028c1e);
    immediate(full);
    at(0x42028c20);
    push(ax);
    at(0x42028c21);
    push(bx);
    at(0x42028c22);
    push(bx);
    runtime(0x42028c23, 0x4203d8c0);
    at(0x42028c28);
    copy(bx, ax);
    at(0x42028c2a);
    add(sp, 0x18);
    at(0x42028c2d);
    test(bx);
    at(0x42028c2f);
    if (zero())
        goto failure;
    at(0x42028c31);
    immediate(2);
    at(0x42028c33);
    push(bx);
    LocaleEngine::runtime(0x42028c34, 0x42040c56);
    at(0x42028c39);
    copy(si, ax);
    at(0x42028c3b);
    pop(cx);
    at(0x42028c3c);
    pop(cx);
    at(0x42028c3d);
    test(si);
    at(0x42028c3f);
    if (zero())
        goto no_buffer;
    // The second conversion reads the table slot again. The installer's
    // result is discarded before reading the next pointer.
    at(0x42028c41);
    push(bx);
    at(0x42028c42);
    push(si);
    at(0x42028c43);
    immediate(full);
    at(0x42028c45);
    push_data(di, 0);
    at(0x42028c47);
    clear(bx);
    at(0x42028c49);
    push(bx);
    at(0x42028c4a);
    push(bx);
    runtime(0x42028c4b, 0x4203d8c0);
    at(0x42028c50);
    add(sp, 0x18);
    at(0x42028c53);
    test(ax);
    at(0x42028c55);
    if (zero())
        goto release_buffer;
    at(0x42028c57);
    push(bx);
    at(0x42028c58);
    push(si);
    block_child(0x42028c59, 0x420458b1);
    at(0x42028c5e);
    push(bx);
    runtime(0x42028c5f, 0x4203d838);
    at(0x42028c64);
    add(di, 4);
    at(0x42028c67);
    add(sp, 0xc);
    at(0x42028c6a);
    set(ax, load(reg(di)));
    at(0x42028c6c);
    test(ax);
    at(0x42028c6e);
    if (!zero())
        goto measure;
success:
    at(0x42028c70);
    clear(ax);
    at(0x42028c72);
    goto finish;
release_buffer:
    at(0x42028c74);
    push(si);
release:
    runtime(0x42028c75, 0x4203d838);
    at(0x42028c7a);
    pop(cx);
failure:
    at(0x42028c7b);
    set(ax, full);
    logical(full);
finish:
    at(0x42028c7e);
    pop(di);
    at(0x42028c7f);
    pop(si);
    at(0x42028c80);
    pop(bx);
    at(0x42028c81);
    ret(call);
    return;
no_buffer:
    at(0x42028c82);
    immediate(0);
    at(0x42028c84);
    goto release;
}
} // namespace fc::text_detail
