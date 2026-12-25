#include "move_ops.hpp"

namespace fc::text_detail {
void NameEngine::move_bytes(const Call& call) const {
    const MoveOps op{*this};

    // Move backward only when the destination begins inside the source
    // range above its start. Pointer arithmetic wraps at 32 bits.
    at(0x4200c9a0);
    push(di);
    at(0x4200c9a1);
    push(si);
    at(0x4200c9a2);
    set(si, load(reg(sp) + 16, 4, true));
    at(0x4200c9a6);
    set(cx, load(reg(sp) + 20, 4, true));
    at(0x4200c9aa);
    set(di, load(reg(sp) + 12, 4, true));
    at(0x4200c9ae);
    copy(ax, cx);
    at(0x4200c9b0);
    copy(dx, cx);
    at(0x4200c9b2);
    op.combine(ax, si, true);
    at(0x4200c9b4);
    op.compare(di, si);
    at(0x4200c9b6);
    if (!above())
        goto forward;
    at(0x4200c9b8);
    op.compare(di, ax);
    at(0x4200c9ba);
    if (flags.read(cf) & cf)
        goto backward;
forward:
    at(0x4200c9c0);
    compare(reg(cx), 0x20);
    at(0x4200c9c3);
    if (flags.read(cf) & cf)
        goto forward_remainder;
    at(0x4200c9c9);
    compare(reg(cx), 0x80);
    at(0x4200c9cf);
    if (!(flags.read(cf) & cf))
        goto large_forward;
    at(0x4200c9d1);
    op.feature(0x424aa08c, 1);
    at(0x4200c9d9);
    if (flags.read(cf) & cf)
        goto forward_pairs;
    at(0x4200c9df);
    goto align_forward;

large_forward:
    at(0x4200c9e4);
    op.feature(0x42523918, 1);
    at(0x4200c9ec);
    if (!(flags.read(cf) & cf))
        goto check_alignment;
    at(0x4200c9ee);
    op.repeat(1);
    at(0x4200c9f0);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200c9f4);
    pop(si);
    at(0x4200c9f5);
    pop(di);
    at(0x4200c9f6);
    ret(call);
    return;

check_alignment:
    at(0x4200c9f7);
    copy(ax, di);
    at(0x4200c9f9);
    op.xor_source();
    at(0x4200c9fb);
    logical(reg(ax) & 0xf);
    at(0x4200ca00);
    if (!zero())
        goto check_shuffle;
    at(0x4200ca02);
    op.feature(0x424aa08c, 1);
    at(0x4200ca0a);
    if (flags.read(cf) & cf)
        goto same_alignment;

check_shuffle:
    // For the shuffle path, consume a DWORD and/or a QWORD to align
    // the destination. The source remains on a DWORD boundary.
    at(0x4200ca10);
    op.feature(0x42523918, 0);
    at(0x4200ca18);
    if (!(flags.read(cf) & cf))
        goto align_forward;
    at(0x4200ca1e);
    logical(reg(di) & 3);
    at(0x4200ca24);
    if (!zero())
        goto align_forward;
    at(0x4200ca2a);
    logical(reg(si) & 3);
    at(0x4200ca30);
    if (!zero())
        goto forward_words;
    at(0x4200ca36);
    bit_test(di, 2);
    at(0x4200ca3a);
    if (!(flags.read(cf) & cf))
        goto align_eight;
    at(0x4200ca3c);
    set(ax, load(reg(si)));
    at(0x4200ca3e);
    sub(cx, 4);
    at(0x4200ca41);
    set(si, reg(si) + 4);
    at(0x4200ca44);
    write_from(di, 0, ax);
    at(0x4200ca46);
    set(di, reg(di) + 4);
align_eight:
    at(0x4200ca49);
    bit_test(di, 3);
    at(0x4200ca4d);
    if (!(flags.read(cf) & cf))
        goto choose_shift;
    at(0x4200ca4f);
    op.load_vector(1, 0, 8, false);
    at(0x4200ca53);
    sub(cx, 8);
    at(0x4200ca56);
    set(si, reg(si) + 8);
    at(0x4200ca59);
    op.store_vector(1, 0, 8, false);
    at(0x4200ca5d);
    set(di, reg(di) + 8);

choose_shift:
    // The three PALIGNR loops carry one aligned input block in XMM1.
    // The initial read can start before the requested source address.
    // Keep all three reads before the first store of each 48-byte group.
    at(0x4200ca60);
    logical(reg(si) & 7);
    at(0x4200ca66);
    if (zero())
        goto start_eight;
    at(0x4200ca68);
    bit_test(si, 3);
    at(0x4200ca6c);
    if (!(flags.read(cf) & cf))
        goto start_four;
    at(0x4200ca72);
    op.load_vector(1, 0u - 12, 16, true);
    at(0x4200ca77);
    set(si, reg(si) - 12);
    at(0x4200ca7a);
    copy(di, di);
shift_twelve:
    at(0x4200ca7c);
    op.load_vector(3, 16, 16, true);
    at(0x4200ca81);
    sub(cx, 0x30);
    at(0x4200ca84);
    op.load_vector(0, 0x20, 16, true);
    at(0x4200ca89);
    op.load_vector(5, 0x30, 16, true);
    at(0x4200ca8e);
    set(si, reg(si) + 0x30);
    at(0x4200ca91);
    compare(reg(cx), 0x30);
    at(0x4200ca94);
    op.copy_vector(2, 3);
    at(0x4200ca98);
    op.align_right(3, 1, 12);
    at(0x4200ca9e);
    op.store_vector(3, 0, 16, true);
    at(0x4200caa2);
    op.copy_vector(4, 0);
    at(0x4200caa6);
    op.align_right(0, 2, 12);
    at(0x4200caac);
    op.store_vector(0, 16, 16, true);
    at(0x4200cab1);
    op.copy_vector(1, 5);
    at(0x4200cab5);
    op.align_right(5, 4, 12);
    at(0x4200cabb);
    op.store_vector(5, 0x20, 16, true);
    at(0x4200cac0);
    set(di, reg(di) + 0x30);
    at(0x4200cac3);
    if (!(flags.read(cf) & cf))
        goto shift_twelve;
    at(0x4200cac5);
    set(si, reg(si) + 12);
    at(0x4200cac8);
    goto vector_remainder;

start_eight:
    at(0x4200cacd);
    op.load_vector(1, 0u - 8, 16, true);
    at(0x4200cad2);
    set(si, reg(si) - 8);
    at(0x4200cad5);
    copy(cx, cx);
shift_eight:
    at(0x4200cad8);
    op.load_vector(3, 16, 16, true);
    at(0x4200cadd);
    sub(cx, 0x30);
    at(0x4200cae0);
    op.load_vector(0, 0x20, 16, true);
    at(0x4200cae5);
    op.load_vector(5, 0x30, 16, true);
    at(0x4200caea);
    set(si, reg(si) + 0x30);
    at(0x4200caed);
    compare(reg(cx), 0x30);
    at(0x4200caf0);
    op.copy_vector(2, 3);
    at(0x4200caf4);
    op.align_right(3, 1, 8);
    at(0x4200cafa);
    op.store_vector(3, 0, 16, true);
    at(0x4200cafe);
    op.copy_vector(4, 0);
    at(0x4200cb02);
    op.align_right(0, 2, 8);
    at(0x4200cb08);
    op.store_vector(0, 16, 16, true);
    at(0x4200cb0d);
    op.copy_vector(1, 5);
    at(0x4200cb11);
    op.align_right(5, 4, 8);
    at(0x4200cb17);
    op.store_vector(5, 0x20, 16, true);
    at(0x4200cb1c);
    set(di, reg(di) + 0x30);
    at(0x4200cb1f);
    if (!(flags.read(cf) & cf))
        goto shift_eight;
    at(0x4200cb21);
    set(si, reg(si) + 8);
    at(0x4200cb24);
    goto vector_remainder;

start_four:
    at(0x4200cb26);
    op.load_vector(1, 0u - 4, 16, true);
    at(0x4200cb2b);
    set(si, reg(si) - 4);
    at(0x4200cb2e);
    copy(di, di);
shift_four:
    at(0x4200cb30);
    op.load_vector(3, 16, 16, true);
    at(0x4200cb35);
    sub(cx, 0x30);
    at(0x4200cb38);
    op.load_vector(0, 0x20, 16, true);
    at(0x4200cb3d);
    op.load_vector(5, 0x30, 16, true);
    at(0x4200cb42);
    set(si, reg(si) + 0x30);
    at(0x4200cb45);
    compare(reg(cx), 0x30);
    at(0x4200cb48);
    op.copy_vector(2, 3);
    at(0x4200cb4c);
    op.align_right(3, 1, 4);
    at(0x4200cb52);
    op.store_vector(3, 0, 16, true);
    at(0x4200cb56);
    op.copy_vector(4, 0);
    at(0x4200cb5a);
    op.align_right(0, 2, 4);
    at(0x4200cb60);
    op.store_vector(0, 16, 16, true);
    at(0x4200cb65);
    op.copy_vector(1, 5);
    at(0x4200cb69);
    op.align_right(5, 4, 4);
    at(0x4200cb6f);
    op.store_vector(5, 0x20, 16, true);
    at(0x4200cb74);
    set(di, reg(di) + 0x30);
    at(0x4200cb77);
    if (!(flags.read(cf) & cf))
        goto shift_four;
    at(0x4200cb79);
    set(si, reg(si) + 4);

vector_remainder:
    // Finish the shuffled copy with individual 16-, 4- and 8-byte
    // transfers, then dispatch by the remaining byte count.
    at(0x4200cb7c);
    compare(reg(cx), 16);
    at(0x4200cb7f);
    if (flags.read(cf) & cf)
        goto trailing_dword;
    at(0x4200cb81);
    op.load_vector(1, 0, 16, false);
    at(0x4200cb85);
    sub(cx, 16);
    at(0x4200cb88);
    set(si, reg(si) + 16);
    at(0x4200cb8b);
    op.store_vector(1, 0, 16, true);
    at(0x4200cb8f);
    set(di, reg(di) + 16);
    at(0x4200cb92);
    goto vector_remainder;
trailing_dword:
    at(0x4200cb94);
    bit_test(cx, 2);
    at(0x4200cb98);
    if (!(flags.read(cf) & cf))
        goto trailing_qword;
    at(0x4200cb9a);
    set(ax, load(reg(si)));
    at(0x4200cb9c);
    sub(cx, 4);
    at(0x4200cb9f);
    set(si, reg(si) + 4);
    at(0x4200cba2);
    write_from(di, 0, ax);
    at(0x4200cba4);
    set(di, reg(di) + 4);
trailing_qword:
    at(0x4200cba7);
    bit_test(cx, 3);
    at(0x4200cbab);
    if (!(flags.read(cf) & cf))
        goto trailing_bytes;
    at(0x4200cbad);
    op.load_vector(1, 0, 8, false);
    at(0x4200cbb1);
    sub(cx, 8);
    at(0x4200cbb4);
    set(si, reg(si) + 8);
    at(0x4200cbb7);
    op.store_vector(1, 0, 8, false);
    at(0x4200cbbb);
    set(di, reg(di) + 8);
trailing_bytes:
    at(0x4200cbbe);
    set(ax, op.tail(cx, 0x4200cc04));
    at(0x4200cbc5);
    switch (reg(ax)) {
        case 0x4200cc14:
            goto forward0;
        case 0x4200cc1c:
            goto forward1;
        case 0x4200cc28:
            goto forward2;
        case 0x4200cc3c:
            goto forward3;
        default:
            throw Reject("unrecognized copy tail");
    }

align_forward:
    // Scalar forward path. The destination alignment prefix can leave
    // fewer than 32 bytes, bypassing REP MOVSD.
    at(0x4200cbc7);
    logical(reg(di) & 3);
    at(0x4200cbcd);
    if (zero())
        goto forward_words;
prefix_byte:
    at(0x4200cbcf);
    part(ax, load(reg(si), 1), 8);
    at(0x4200cbd1);
    write_from(di, 0, ax, 1);
    at(0x4200cbd3);
    sub(cx, 1, true);
    at(0x4200cbd4);
    add(si, 1);
    at(0x4200cbd7);
    add(di, 1);
    at(0x4200cbda);
    logical(reg(di) & 3);
    at(0x4200cbe0);
    if (!zero())
        goto prefix_byte;
forward_words:
    at(0x4200cbe2);
    copy(dx, cx);
    at(0x4200cbe4);
    compare(reg(cx), 0x20);
    at(0x4200cbe7);
    if (flags.read(cf) & cf)
        goto forward_remainder;
    at(0x4200cbed);
    op.shift(cx, 2);
    at(0x4200cbf0);
    op.repeat(4);
    at(0x4200cbf2);
    op.mask(dx, 3);
    at(0x4200cbf5);
    switch (op.tail(dx, 0x4200cc04)) {
        case 0x4200cc14:
            goto forward0;
        case 0x4200cc1c:
            goto forward1;
        case 0x4200cc28:
            goto forward2;
        case 0x4200cc3c:
            goto forward3;
        default:
            throw Reject("unrecognized copy tail");
    }

forward0:
    // The forward table selects an exact tail length. Each exit
    // reloads the original destination through the live stack.
    at(0x4200cc14);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200cc18);
    pop(si);
    at(0x4200cc19);
    pop(di);
    at(0x4200cc1a);
    ret(call);
    return;
forward1:
    at(0x4200cc1c);
    part(ax, load(reg(si), 1), 8);
    at(0x4200cc1e);
    write_from(di, 0, ax, 1);
    at(0x4200cc20);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200cc24);
    pop(si);
    at(0x4200cc25);
    pop(di);
    at(0x4200cc26);
    ret(call);
    return;
forward2:
    at(0x4200cc28);
    part(ax, load(reg(si), 1), 8);
    at(0x4200cc2a);
    write_from(di, 0, ax, 1);
    at(0x4200cc2c);
    part(ax, load(reg(si) + 1, 1), 8);
    at(0x4200cc2f);
    write_from(di, 1, ax, 1);
    at(0x4200cc32);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200cc36);
    pop(si);
    at(0x4200cc37);
    pop(di);
    at(0x4200cc38);
    ret(call);
    return;
forward3:
    at(0x4200cc3c);
    part(ax, load(reg(si), 1), 8);
    at(0x4200cc3e);
    write_from(di, 0, ax, 1);
    at(0x4200cc40);
    part(ax, load(reg(si) + 1, 1), 8);
    at(0x4200cc43);
    write_from(di, 1, ax, 1);
    at(0x4200cc46);
    part(ax, load(reg(si) + 2, 1), 8);
    at(0x4200cc49);
    write_from(di, 2, ax, 1);
    at(0x4200cc4c);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200cc50);
    pop(si);
    at(0x4200cc51);
    pop(di);
    at(0x4200cc52);
    ret(call);
    return;

backward:
    // Reverse copies start one byte beyond each range. The repeated
    // DWORD path adjusts both cursors to the last complete word.
    at(0x4200cc54);
    op.end_pointer(si);
    at(0x4200cc57);
    op.end_pointer(di);
    at(0x4200cc5a);
    compare(reg(cx), 0x20);
    at(0x4200cc5d);
    if (flags.read(cf) & cf)
        goto reverse_remainder;
    at(0x4200cc63);
    op.feature(0x424aa08c, 1);
    at(0x4200cc6b);
    if (flags.read(cf) & cf)
        goto reverse_vectors;
    at(0x4200cc71);
    logical(reg(di) & 3);
    at(0x4200cc77);
    if (zero())
        goto reverse_words;
    at(0x4200cc79);
    copy(dx, di);
    at(0x4200cc7b);
    op.mask(dx, 3);
    at(0x4200cc7e);
    op.combine(cx, dx, false);
suffix_byte:
    at(0x4200cc80);
    part(ax, load(reg(si) - 1, 1), 8);
    at(0x4200cc83);
    write_from(di, 0u - 1, ax, 1);
    at(0x4200cc86);
    sub(si, 1, true);
    at(0x4200cc87);
    sub(di, 1, true);
    at(0x4200cc88);
    sub(dx, 1);
    at(0x4200cc8b);
    if (!zero())
        goto suffix_byte;
reverse_words:
    at(0x4200cc8d);
    compare(reg(cx), 0x20);
    at(0x4200cc90);
    if (flags.read(cf) & cf)
        goto reverse_remainder;
    at(0x4200cc96);
    copy(dx, cx);
    at(0x4200cc98);
    op.shift(cx, 2);
    at(0x4200cc9b);
    op.mask(dx, 3);
    at(0x4200cc9e);
    sub(si, 4);
    at(0x4200cca1);
    sub(di, 4);
    at(0x4200cca4);
    upper_writes.backward = true;
    at(0x4200cca5);
    op.repeat(4);
    at(0x4200cca7);
    upper_writes.backward = false;
    at(0x4200cca8);
    switch (op.tail(dx, 0x4200ccb0)) {
        case 0x4200ccc0:
            goto backward0;
        case 0x4200ccc8:
            goto backward1;
        case 0x4200ccd8:
            goto backward2;
        case 0x4200ccec:
            goto backward3;
        default:
            throw Reject("unrecognized copy tail");
    }

backward0:
    // After REP MOVSD each cursor sits four bytes before the remaining
    // range ends. Consume offsets 3, 2 and 1 in that order.
    at(0x4200ccc0);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200ccc4);
    pop(si);
    at(0x4200ccc5);
    pop(di);
    at(0x4200ccc6);
    ret(call);
    return;
backward1:
    at(0x4200ccc8);
    part(ax, load(reg(si) + 3, 1), 8);
    at(0x4200cccb);
    write_from(di, 3, ax, 1);
    at(0x4200ccce);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200ccd2);
    pop(si);
    at(0x4200ccd3);
    pop(di);
    at(0x4200ccd4);
    ret(call);
    return;
backward2:
    at(0x4200ccd8);
    part(ax, load(reg(si) + 3, 1), 8);
    at(0x4200ccdb);
    write_from(di, 3, ax, 1);
    at(0x4200ccde);
    part(ax, load(reg(si) + 2, 1), 8);
    at(0x4200cce1);
    write_from(di, 2, ax, 1);
    at(0x4200cce4);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200cce8);
    pop(si);
    at(0x4200cce9);
    pop(di);
    at(0x4200ccea);
    ret(call);
    return;
backward3:
    at(0x4200ccec);
    part(ax, load(reg(si) + 3, 1), 8);
    at(0x4200ccef);
    write_from(di, 3, ax, 1);
    at(0x4200ccf2);
    part(ax, load(reg(si) + 2, 1), 8);
    at(0x4200ccf5);
    write_from(di, 2, ax, 1);
    at(0x4200ccf8);
    part(ax, load(reg(si) + 1, 1), 8);
    at(0x4200ccfb);
    write_from(di, 1, ax, 1);
    at(0x4200ccfe);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200cd02);
    pop(si);
    at(0x4200cd03);
    pop(di);
    at(0x4200cd04);
    ret(call);
    return;

reverse_vectors:
    // Align the end of the destination before copying in descending
    // blocks. Each 128-byte group is fully read before any stores.
    at(0x4200cd05);
    logical(reg(di) & 0xf);
    at(0x4200cd0b);
    if (zero())
        goto reverse_blocks;
align_reverse:
    at(0x4200cd0d);
    sub(cx, 1, true);
    at(0x4200cd0e);
    sub(si, 1, true);
    at(0x4200cd0f);
    sub(di, 1, true);
    at(0x4200cd10);
    part(ax, load(reg(si), 1), 8);
    at(0x4200cd12);
    write_from(di, 0, ax, 1);
    at(0x4200cd14);
    logical(reg(di) & 0xf);
    at(0x4200cd1a);
    if (!zero())
        goto align_reverse;
reverse_blocks:
    at(0x4200cd1c);
    compare(reg(cx), 0x80);
    at(0x4200cd22);
    if (flags.read(cf) & cf)
        goto reverse_pairs;
    at(0x4200cd24);
    sub(si, 0x80);
    at(0x4200cd2a);
    sub(di, 0x80);
    at(0x4200cd30);
    op.load_vector(0, 0, 16, false);
    at(0x4200cd34);
    op.load_vector(1, 16, 16, false);
    at(0x4200cd39);
    op.load_vector(2, 0x20, 16, false);
    at(0x4200cd3e);
    op.load_vector(3, 0x30, 16, false);
    at(0x4200cd43);
    op.load_vector(4, 0x40, 16, false);
    at(0x4200cd48);
    op.load_vector(5, 0x50, 16, false);
    at(0x4200cd4d);
    op.load_vector(6, 0x60, 16, false);
    at(0x4200cd52);
    op.load_vector(7, 0x70, 16, false);
    at(0x4200cd57);
    op.store_vector(0, 0, 16, false);
    at(0x4200cd5b);
    op.store_vector(1, 16, 16, false);
    at(0x4200cd60);
    op.store_vector(2, 0x20, 16, false);
    at(0x4200cd65);
    op.store_vector(3, 0x30, 16, false);
    at(0x4200cd6a);
    op.store_vector(4, 0x40, 16, false);
    at(0x4200cd6f);
    op.store_vector(5, 0x50, 16, false);
    at(0x4200cd74);
    op.store_vector(6, 0x60, 16, false);
    at(0x4200cd79);
    op.store_vector(7, 0x70, 16, false);
    at(0x4200cd7e);
    sub(cx, 0x80);
    at(0x4200cd84);
    logical(reg(cx) & 0xffffff80u);
    at(0x4200cd8a);
    if (!zero())
        goto reverse_blocks;

reverse_pairs:
    at(0x4200cd8c);
    compare(reg(cx), 0x20);
    at(0x4200cd8f);
    if (flags.read(cf) & cf)
        goto reverse_remainder;
reverse_pair:
    at(0x4200cd91);
    sub(si, 0x20);
    at(0x4200cd94);
    sub(di, 0x20);
    at(0x4200cd97);
    op.load_vector(0, 0, 16, false);
    at(0x4200cd9b);
    op.load_vector(1, 16, 16, false);
    at(0x4200cda0);
    op.store_vector(0, 0, 16, false);
    at(0x4200cda4);
    op.store_vector(1, 16, 16, false);
    at(0x4200cda9);
    sub(cx, 0x20);
    at(0x4200cdac);
    logical(reg(cx) & 0xffffffe0u);
    at(0x4200cdb2);
    if (!zero())
        goto reverse_pair;

reverse_remainder:
    at(0x4200cdb4);
    logical(reg(cx) & 0xfffffffcu);
    at(0x4200cdba);
    if (zero())
        goto reverse_bytes;
reverse_dword:
    at(0x4200cdbc);
    sub(di, 4);
    at(0x4200cdbf);
    sub(si, 4);
    at(0x4200cdc2);
    set(ax, load(reg(si)));
    at(0x4200cdc4);
    write_from(di, 0, ax);
    at(0x4200cdc6);
    sub(cx, 4);
    at(0x4200cdc9);
    logical(reg(cx) & 0xfffffffcu);
    at(0x4200cdcf);
    if (!zero())
        goto reverse_dword;
reverse_bytes:
    at(0x4200cdd1);
    test(cx);
    at(0x4200cdd3);
    if (zero())
        goto reverse_done;
reverse_byte:
    at(0x4200cdd5);
    sub(di, 1);
    at(0x4200cdd8);
    sub(si, 1);
    at(0x4200cddb);
    part(ax, load(reg(si), 1), 8);
    at(0x4200cddd);
    write_from(di, 0, ax, 1);
    at(0x4200cddf);
    sub(cx, 1);
    at(0x4200cde2);
    if (!zero())
        goto reverse_byte;
reverse_done:
    at(0x4200cde4);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200cde8);
    pop(si);
    at(0x4200cde9);
    pop(di);
    at(0x4200cdea);
    ret(call);
    return;

same_alignment:
    // Matching source and destination alignment permits aligned vector
    // transfers. An unaligned pair first takes the prefix at align_both.
    at(0x4200cdf0);
    copy(ax, si);
    at(0x4200cdf2);
    op.mask(ax, 0xf);
    at(0x4200cdf5);
    test(ax);
    at(0x4200cdf7);
    if (!zero())
        goto align_both;
forward_blocks:
    at(0x4200cdfd);
    copy(dx, cx);
    at(0x4200cdff);
    op.mask(cx, 0x7f);
    at(0x4200ce02);
    op.shift(dx, 7);
    at(0x4200ce05);
    if (zero())
        goto forward_pairs;
    at(0x4200ce07);
    copy(sp, sp);
    at(0x4200ce0e);
    copy(di, di);
forward_block:
    at(0x4200ce10);
    op.load_vector(0, 0, 16, true);
    at(0x4200ce14);
    op.load_vector(1, 16, 16, true);
    at(0x4200ce19);
    op.load_vector(2, 0x20, 16, true);
    at(0x4200ce1e);
    op.load_vector(3, 0x30, 16, true);
    at(0x4200ce23);
    op.store_vector(0, 0, 16, true);
    at(0x4200ce27);
    op.store_vector(1, 16, 16, true);
    at(0x4200ce2c);
    op.store_vector(2, 0x20, 16, true);
    at(0x4200ce31);
    op.store_vector(3, 0x30, 16, true);
    at(0x4200ce36);
    op.load_vector(4, 0x40, 16, true);
    at(0x4200ce3b);
    op.load_vector(5, 0x50, 16, true);
    at(0x4200ce40);
    op.load_vector(6, 0x60, 16, true);
    at(0x4200ce45);
    op.load_vector(7, 0x70, 16, true);
    at(0x4200ce4a);
    op.store_vector(4, 0x40, 16, true);
    at(0x4200ce4f);
    op.store_vector(5, 0x50, 16, true);
    at(0x4200ce54);
    op.store_vector(6, 0x60, 16, true);
    at(0x4200ce59);
    op.store_vector(7, 0x70, 16, true);
    at(0x4200ce5e);
    set(si, reg(si) + 0x80);
    at(0x4200ce64);
    set(di, reg(di) + 0x80);
    at(0x4200ce6a);
    sub(dx, 1, true);
    at(0x4200ce6b);
    if (!zero())
        goto forward_block;

forward_pairs:
    // Process any complete 32-byte groups, then the low five count bits.
    at(0x4200ce6d);
    test(cx);
    at(0x4200ce6f);
    if (zero())
        goto forward_done;
    at(0x4200ce71);
    copy(dx, cx);
    at(0x4200ce73);
    op.shift(dx, 5);
    at(0x4200ce76);
    test(dx);
    at(0x4200ce78);
    if (zero())
        goto forward_remainder;
    at(0x4200ce7a);
    copy(bx, bx);
forward_pair:
    at(0x4200ce80);
    op.load_vector(0, 0, 16, false);
    at(0x4200ce84);
    op.load_vector(1, 16, 16, false);
    at(0x4200ce89);
    op.store_vector(0, 0, 16, false);
    at(0x4200ce8d);
    op.store_vector(1, 16, 16, false);
    at(0x4200ce92);
    set(si, reg(si) + 0x20);
    at(0x4200ce95);
    set(di, reg(di) + 0x20);
    at(0x4200ce98);
    sub(dx, 1, true);
    at(0x4200ce99);
    if (!zero())
        goto forward_pair;

forward_remainder:
    at(0x4200ce9b);
    op.mask(cx, 0x1f);
    at(0x4200ce9e);
    if (zero())
        goto forward_done;
    at(0x4200cea0);
    copy(ax, cx);
    at(0x4200cea2);
    op.shift(cx, 2);
    at(0x4200cea5);
    if (zero())
        goto forward_bytes;
forward_dword:
    at(0x4200cea7);
    set(dx, load(reg(si)));
    at(0x4200cea9);
    write_from(di, 0, dx);
    at(0x4200ceab);
    add(di, 4);
    at(0x4200ceae);
    add(si, 4);
    at(0x4200ceb1);
    sub(cx, 1);
    at(0x4200ceb4);
    if (!zero())
        goto forward_dword;
forward_bytes:
    at(0x4200ceb6);
    copy(cx, ax);
    at(0x4200ceb8);
    op.mask(cx, 3);
    at(0x4200cebb);
    if (zero())
        goto forward_done;
forward_byte:
    at(0x4200cebd);
    part(ax, load(reg(si), 1), 8);
    at(0x4200cebf);
    write_from(di, 0, ax, 1);
    at(0x4200cec1);
    add(si, 1, true);
    at(0x4200cec2);
    add(di, 1, true);
    at(0x4200cec3);
    sub(cx, 1, true);
    at(0x4200cec4);
    if (!zero())
        goto forward_byte;
    at(0x4200cec6);
    copy(sp, sp);
    at(0x4200cecd);
    copy(cx, cx);
forward_done:
    at(0x4200ced0);
    set(ax, load(reg(sp) + 12, 4, true));
    at(0x4200ced4);
    pop(si);
    at(0x4200ced5);
    pop(di);
    at(0x4200ced6);
    ret(call);
    return;

align_both:
    // Preserve the remaining count on the checked stack while copying
    // the bytes and DWORDs up to the next 16-byte boundary.
    at(0x4200cee0);
    set(dx, 16);
    at(0x4200cee5);
    op.combine(dx, ax, false);
    at(0x4200cee7);
    op.combine(cx, dx, false);
    at(0x4200cee9);
    push(cx);
    at(0x4200ceea);
    copy(ax, dx);
    at(0x4200ceec);
    copy(cx, ax);
    at(0x4200ceee);
    op.mask(cx, 3);
    at(0x4200cef1);
    if (zero())
        goto align_words;
align_byte:
    at(0x4200cef3);
    part(dx, load(reg(si), 1), 8);
    at(0x4200cef5);
    write_from(di, 0, dx, 1);
    at(0x4200cef7);
    add(si, 1, true);
    at(0x4200cef8);
    add(di, 1, true);
    at(0x4200cef9);
    sub(cx, 1, true);
    at(0x4200cefa);
    if (!zero())
        goto align_byte;
align_words:
    at(0x4200cefc);
    op.shift(ax, 2);
    at(0x4200ceff);
    if (zero())
        goto aligned;
align_word:
    at(0x4200cf01);
    set(dx, load(reg(si)));
    at(0x4200cf03);
    write_from(di, 0, dx);
    at(0x4200cf05);
    set(si, reg(si) + 4);
    at(0x4200cf08);
    set(di, reg(di) + 4);
    at(0x4200cf0b);
    sub(ax, 1, true);
    at(0x4200cf0c);
    if (!zero())
        goto align_word;
aligned:
    at(0x4200cf0e);
    pop(cx);
    at(0x4200cf0f);
    goto forward_blocks;
}
} // namespace fc::text_detail
