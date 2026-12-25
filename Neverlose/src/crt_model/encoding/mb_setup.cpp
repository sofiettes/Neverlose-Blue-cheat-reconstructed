#include "move_ops.hpp"

namespace fc::text_detail {
namespace {
constexpr U below(U distance) {
    return 0u - distance;
}

struct TableOps : MoveOps {
    explicit TableOps(const NameEngine& engine) : MoveOps{engine} {}

    void xor_frame(R dst) const {
        const auto value = m.cpu.reg(dst), frame = m.cpu.reg(bp);
        const U a = value.read(), b = frame.read(), result = a ^ b;
        m.set(dst, result);
        m.logical(result);
    }

    void mark(R base, U bits) const {
        const U address = m.reg(base), value = m.load(address, 1) | bits;
        m.store(address, value, 1);
        m.logical(value, 8);
    }

    void mark_current() const {
        const auto base = m.cpu.reg(bx), source = m.cpu.reg(ax);
        const U address = base.read(), bits = source.read_masked(255);
        const U value = m.load(address, 1) | bits;
        m.store(address, value, 1);
        m.logical(value, 8);
    }

    // STOSD updates EDI only after a successful checked store.
    void store_dword() const {
        const auto base = m.cpu.reg(di), source = m.cpu.reg(ax);
        const U address = base.read(), value = source.read();
        const U next = m.upper_writes.backward ? address - 4 : address + 4;
        m.store(address, value);
        m.set(di, next);
    }

    void compare_fallback() const {
        const U value = m.reg(di);
        m.compare(m.load(0x42528af8), value);
    }

    void row_offset() const {
        const auto index = std::bit_cast<std::int32_t>(m.slot(below(0x1c)));
        const auto product = std::int64_t(index) * 0x30;
        const U value = U(product);
        const bool overflow = std::int64_t(std::bit_cast<std::int32_t>(value)) != product;
        m.set(ax, value);
        m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | zf | sf});
    }

    void copy_byte(R index, U offset) const {
        const auto base = m.cpu.reg(bx), position = m.cpu.reg(index), source = m.cpu.reg(ax);
        const U address = base.read() + position.read() + offset, byte = source.read_masked(255);
        m.store(address, byte, 1);
    }
};

bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}
} // namespace

void NameEngine::mb_build(const Call& call) const {
    const TableOps t{*this};
    prologue(0x420414fc);
    at(0x42041501);
    sub(sp, 0x24);
    at(0x42041504);
    set(ax, load(0x42262700));
    at(0x42041509);
    t.xor_frame(ax);
    at(0x4204150b);
    save(below(4), ax);
    at(0x4204150e);
    push(bx);
    at(0x4204150f);
    push(si);
    at(0x42041510);
    set(si, slot(0xc));
    at(0x42041513);
    push(di);
    at(0x42041514);
    push_slot(8);
    child(0x42041517, 0x42041701);
    at(0x4204151c);
    copy(bx, ax);
    at(0x4204151e);
    save(below(0x20), bx);
    at(0x42041521);
    pop(cx);
    at(0x42041522);
    test(bx);
    at(0x42041524);
    if (zero())
        goto reset;
    // Look for a preset among five 48-byte records before querying the page.
    at(0x4204152a);
    clear(di);
    at(0x4204152c);
    copy(cx, di);
    at(0x4204152e);
    copy(ax, di);
    at(0x42041530);
    save(below(0x1c), cx);
find_row:
    at(0x42041533);
    compare_data_register(ax, 0x424ae7b0, bx);
    at(0x42041539);
    if (zero())
        goto builtin;
    at(0x4204153f);
    add(cx, 1, true);
    at(0x42041540);
    add(ax, 0x30);
    at(0x42041543);
    save(below(0x1c), cx);
    at(0x42041546);
    compare(reg(ax), 0xf0);
    at(0x4204154b);
    if (flags.read(cf) & cf)
        goto find_row;
    at(0x4204154d);
    compare(reg(bx), 0xfde8);
    at(0x42041553);
    if (zero())
        goto invalid_page;
    at(0x42041559);
    set(ax, word(bx));
    at(0x4204155c);
    push(ax);
    indirect(0x4204155d, 0x421b8eac);
    at(0x42041563);
    test(ax);
    at(0x42041565);
    if (zero())
        goto invalid_page;
    at(0x4204156b);
    set(ax, 0xfde9);
    at(0x42041570);
    t.compare(bx, ax);
    at(0x42041572);
    if (!zero())
        goto query_page;
    // UTF-8 clears only these fields before entering the ASCII case path.
    at(0x42041574);
    write_from(si, 4, ax);
    at(0x42041577);
    write_from(si, 0x21c, di);
    at(0x4204157d);
    write_from(si, 0x18, di);
    at(0x42041580);
    write_from(si, 0x1c, di, 2);
clear_words:
    at(0x42041584);
    write_from(si, 8, di);
    at(0x42041587);
    clear(ax);
    at(0x42041589);
    set(di, reg(si) + 0xc);
    at(0x4204158c);
    t.store_dword();
    at(0x4204158d);
    t.store_dword();
    at(0x4204158e);
    t.store_dword();
    at(0x4204158f);
    goto build_case;
query_page:
    at(0x42041594);
    set(ax, reg(bp) - 0x18);
    at(0x42041597);
    push(ax);
    at(0x42041598);
    push(bx);
    indirect(0x42041599, 0x421b8d8c);
    at(0x4204159f);
    test(ax);
    at(0x420415a1);
    if (zero())
        goto missing_info;
    at(0x420415a3);
    immediate(0x101);
    at(0x420415a8);
    set(ax, reg(si) + 0x18);
    at(0x420415ab);
    push(di);
    at(0x420415ac);
    push(ax);
    child(0x420415ad, 0x4200cf20);
    at(0x420415b2);
    add(sp, 0xc);
    at(0x420415b5);
    write_from(si, 4, bx);
    at(0x420415b8);
    compare(slot(below(0x18)), 2);
    at(0x420415bc);
    write_from(si, 0x21c, di);
    at(0x420415c2);
    if (!zero())
        goto clear_words;
    at(0x420415c4);
    cmp_byte(slot(below(0x12), 1));
    at(0x420415c8);
    set(ax, reg(bp) - 0x12);
    at(0x420415cb);
    if (zero())
        goto trail_bytes;
read_range:
    // Each nonempty pair supplies an inclusive lead-byte interval.
    at(0x420415cd);
    part(cx, load(reg(ax) + 1, 1), 8);
    at(0x420415d0);
    logical(low(cx), 8);
    at(0x420415d2);
    if (zero())
        goto trail_bytes;
    at(0x420415d4);
    set(di, load(reg(ax), 1));
    at(0x420415d7);
    set(cx, low(cx));
    at(0x420415da);
    t.compare(di, cx);
    at(0x420415dc);
    if (above())
        goto next_range;
    at(0x420415de);
    set(dx, reg(si) + 0x19);
    at(0x420415e1);
    t.combine(cx, di, false);
    at(0x420415e3);
    t.combine(dx, di, true);
    at(0x420415e5);
    add(cx, 1, true);
mark_lead:
    at(0x420415e6);
    t.mark(dx, 4);
    at(0x420415e9);
    add(dx, 1, true);
    at(0x420415ea);
    sub(cx, 1);
    at(0x420415ed);
    if (!zero())
        goto mark_lead;
next_range:
    at(0x420415ef);
    add(ax, 2);
    at(0x420415f2);
    cmp_byte(load(reg(ax), 1));
    at(0x420415f5);
    if (!zero())
        goto read_range;
trail_bytes:
    // Mark trail bytes 1 through 254, preserving any existing lead bits.
    at(0x420415f7);
    set(ax, reg(si) + 0x1a);
    at(0x420415fa);
    set(cx, 0xfe);
mark_trail:
    at(0x420415ff);
    t.mark(ax, 8);
    at(0x42041602);
    add(ax, 1, true);
    at(0x42041603);
    sub(cx, 1);
    at(0x42041606);
    if (!zero())
        goto mark_trail;
    at(0x42041608);
    push_data(si, 4);
    child(0x4204160b, 0x42041a4d);
    at(0x42041610);
    clear(di);
    at(0x42041612);
    write_from(si, 0x21c, ax);
    at(0x42041618);
    add(sp, 4);
    at(0x4204161b);
    add(di, 1, true);
    at(0x4204161c);
    goto clear_words;
missing_info:
    at(0x42041621);
    t.compare_fallback();
    at(0x42041627);
    if (!zero())
        goto reset;
invalid_page:
    at(0x4204162d);
    set(ax, full);
    logical(full);
    at(0x42041630);
    goto finish;
builtin:
    // The preset has four groups of eight bytes. The last byte of each
    // pair is read again after every update of the output table.
    at(0x42041635);
    immediate(0x101);
    at(0x4204163a);
    set(ax, reg(si) + 0x18);
    at(0x4204163d);
    push(di);
    at(0x4204163e);
    push(ax);
    child(0x4204163f, 0x4200cf20);
    at(0x42041644);
    add(sp, 0xc);
    at(0x42041647);
    t.row_offset();
    at(0x4204164b);
    save(below(0x24), ax);
    at(0x4204164e);
    set(ax, reg(ax) + 0x424ae7c0);
    at(0x42041654);
    save(below(0x1c), ax);
read_group:
    at(0x42041657);
    cmp_byte(load(reg(ax), 1));
    at(0x4204165a);
    copy(cx, ax);
    at(0x4204165c);
    if (zero())
        goto next_group;
read_pair:
    at(0x4204165e);
    part(ax, load(reg(cx) + 1, 1), 8);
    at(0x42041661);
    logical(low(ax), 8);
    at(0x42041663);
    if (zero())
        goto restore_group;
    at(0x42041665);
    set(dx, load(reg(cx), 1));
    at(0x42041668);
    set(ax, low(ax));
    at(0x4204166b);
    t.compare(dx, ax);
    at(0x4204166d);
    if (above())
        goto next_pair;
    at(0x4204166f);
    set(bx, reg(si) + 0x19);
    at(0x42041672);
    t.combine(bx, dx, true);
mark_byte:
    at(0x42041674);
    compare(reg(dx), 0x100);
    at(0x4204167a);
    if (!(flags.read(cf) & cf))
        goto next_pair;
    at(0x4204167c);
    part(ax, load(reg(di) + 0x424ae7a8, 1), 8);
    at(0x42041682);
    t.mark_current();
    at(0x42041684);
    add(dx, 1, true);
    at(0x42041685);
    set(ax, load(reg(cx) + 1, 1));
    at(0x42041689);
    add(bx, 1, true);
    at(0x4204168a);
    t.compare(dx, ax);
    at(0x4204168c);
    if (!above())
        goto mark_byte;
next_pair:
    at(0x4204168e);
    add(cx, 2);
    at(0x42041691);
    cmp_byte(load(reg(cx), 1));
    at(0x42041694);
    if (!zero())
        goto read_pair;
restore_group:
    at(0x42041696);
    set(ax, slot(below(0x1c)));
next_group:
    at(0x42041699);
    add(di, 1, true);
    at(0x4204169a);
    add(ax, 8);
    at(0x4204169d);
    save(below(0x1c), ax);
    at(0x420416a0);
    compare(reg(di), 4);
    at(0x420416a3);
    if (flags.read(cf) & cf)
        goto read_group;
    at(0x420416a5);
    set(bx, slot(below(0x20)));
    at(0x420416a8);
    push(bx);
    at(0x420416a9);
    write_from(si, 4, bx);
    at(0x420416ac);
    store(reg(si) + 8, 1);
    child(0x420416b3, 0x42041a4d);
    at(0x420416b8);
    add(sp, 4);
    at(0x420416bb);
    write_from(si, 0x21c, ax);
    at(0x420416c1);
    set(ax, slot(below(0x24)));
    at(0x420416c4);
    set(cx, reg(si) + 0xc);
    at(0x420416c7);
    immediate(6);
    at(0x420416c9);
    set(dx, reg(ax) + 0x424ae7b4);
    at(0x420416cf);
    pop(di);
copy_word:
    // Copy six words in order, preserving partial AX updates.
    at(0x420416d0);
    part(ax, load(reg(dx), 2), 16);
    at(0x420416d3);
    set(dx, reg(dx) + 2);
    at(0x420416d6);
    write_from(cx, 0, ax, 2);
    at(0x420416d9);
    set(cx, reg(cx) + 2);
    at(0x420416dc);
    sub(di, 1);
    at(0x420416df);
    if (!zero())
        goto copy_word;
build_case:
    at(0x420416e1);
    push(si);
    child(0x420416e2, 0x42041a8b);
    at(0x420416e7);
    goto success;
reset:
    at(0x420416e9);
    push(si);
    child(0x420416ea, 0x42041772);
success:
    at(0x420416ef);
    clear(ax);
    at(0x420416f1);
    pop(cx);
finish:
    at(0x420416f2);
    set(cx, slot(below(4)));
    at(0x420416f5);
    pop(di);
    at(0x420416f6);
    pop(si);
    at(0x420416f7);
    t.xor_frame(cx);
    at(0x420416f9);
    pop(bx);
    runtime(0x420416fa, 0x41da7c5c);
    at(0x420416ff);
    leave();
    at(0x42041700);
    ret(call);
}

void NameEngine::mb_select(const Call& call) const {
    prologue(0x42041701);
    at(0x42041706);
    sub(sp, 0x10);
    at(0x42041709);
    set(cx, reg(bp) - 0x10);
    at(0x4204170c);
    immediate(0);
    runtime(0x4204170e, 0x4200d7bb);
    at(0x42041713);
    and_data(0x42528af8, 0);
    at(0x4204171a);
    set(ax, slot(8));
    at(0x4204171d);
    compare(reg(ax), 0u - 2);
    at(0x42041720);
    if (!zero())
        goto check_ansi;
    at(0x42041722);
    store(0x42528af8, 1);
    indirect(0x4204172c, 0x421b8e10);
    at(0x42041732);
    goto cleanup;
check_ansi:
    at(0x42041734);
    compare(reg(ax), 0u - 3);
    at(0x42041737);
    if (!zero())
        goto check_locale;
    at(0x42041739);
    store(0x42528af8, 1);
    indirect(0x42041743, 0x421b8d88);
    at(0x42041749);
    goto cleanup;
check_locale:
    at(0x4204174b);
    compare(reg(ax), 0u - 4);
    at(0x4204174e);
    if (!zero())
        goto cleanup;
    at(0x42041750);
    set(ax, slot(below(0xc)));
    at(0x42041753);
    store(0x42528af8, 1);
    at(0x4204175d);
    set(ax, load(reg(ax) + 8));
cleanup:
    at(0x42041760);
    cmp_byte(slot(below(4), 1));
    at(0x42041764);
    if (zero())
        goto done;
    at(0x42041766);
    set(cx, slot(below(0x10)));
    at(0x42041769);
    and_data(reg(cx) + 0x350, 0xfffffffdu);
done:
    at(0x42041770);
    leave();
    at(0x42041771);
    ret(call);
}

void NameEngine::mb_reset(const Call& call) const {
    const TableOps t{*this};
    prologue(0x42041772);
    at(0x42041777);
    push(bx);
    at(0x42041778);
    set(bx, slot(8));
    at(0x4204177b);
    push(si);
    at(0x4204177c);
    push(di);
    at(0x4204177d);
    immediate(0x101);
    at(0x42041782);
    clear(si);
    at(0x42041784);
    set(ax, reg(bx) + 0x18);
    at(0x42041787);
    push(si);
    at(0x42041788);
    push(ax);
    child(0x42041789, 0x4200cf20);
    at(0x4204178e);
    add(sp, 0xc);
    at(0x42041791);
    write_from(bx, 4, si);
    at(0x42041794);
    write_from(bx, 8, si);
    at(0x42041797);
    set(di, reg(bx) + 0xc);
    at(0x4204179a);
    write_from(bx, 0x21c, si);
    at(0x420417a0);
    clear(ax);
    at(0x420417a2);
    t.store_dword();
    at(0x420417a3);
    copy(cx, si);
    at(0x420417a5);
    t.store_dword();
    at(0x420417a6);
    t.store_dword();
copy_types:
    // The classification table starts with a sentinel. The case table has
    // precisely one entry per byte.
    at(0x420417a7);
    part(ax, load(reg(cx) + 0x424ae398, 1), 8);
    at(0x420417ad);
    t.copy_byte(cx, 0x18);
    at(0x420417b1);
    add(cx, 1, true);
    at(0x420417b2);
    compare(reg(cx), 0x101);
    at(0x420417b8);
    if (signed_less(*this))
        goto copy_types;
copy_cases:
    at(0x420417ba);
    part(ax, load(reg(si) + 0x424ae499, 1), 8);
    at(0x420417c0);
    t.copy_byte(si, 0x119);
    at(0x420417c7);
    add(si, 1, true);
    at(0x420417c8);
    compare(reg(si), 0x100);
    at(0x420417ce);
    if (signed_less(*this))
        goto copy_cases;
    at(0x420417d0);
    pop(di);
    at(0x420417d1);
    pop(si);
    at(0x420417d2);
    pop(bx);
    at(0x420417d3);
    pop(bp);
    at(0x420417d4);
    ret(call);
}
} // namespace fc::text_detail
