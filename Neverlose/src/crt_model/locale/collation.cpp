#include "names.hpp"

namespace fc::text_detail {
namespace {
constexpr U below(U distance) {
    return 0u - distance;
}

bool signed_less(const Integer& m) {
    const U f = m.flags.read(sf | of);
    return bool(f & sf) != bool(f & of);
}

struct CollationOps {
    const NameEngine& m;

    void xor_frame(R dst) const {
        const auto value = m.cpu.reg(dst), frame = m.cpu.reg(bp);
        const U a = value.read(), b = frame.read(), result = a ^ b;
        m.set(dst, result);
        m.logical(result);
    }

    void compare(R lhs, R rhs) const {
        const auto left = m.cpu.reg(lhs), right = m.cpu.reg(rhs);
        const U a = left.read(), b = right.read();
        m.compare(a, b);
    }

    void compare_slot(R lhs, U offset) const {
        const auto left = m.cpu.reg(lhs), frame = m.cpu.reg(bp);
        const U a = left.read(), address = frame.read() + offset;
        m.compare(a, m.load(address, 4, true));
    }

    void subtract(R dst, R src) const {
        const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
        const U a = left.read(), b = right.read(), result = a - b;
        m.set(dst, result);
        m.arithmetic(a, b, result, false);
    }

    void sign_mask(R dst) const {
        const U old = m.reg(dst), value = 0u - (old >> 31);
        m.set(dst, value);
        m.flags.apply(
            {cf | pf | zf | sf, Integer::value_flags(value, 0x80000000u) | ((old >> 30) & 1), af | of});
    }

    void mask(R dst, U bits) const {
        const U result = m.reg(dst) & bits;
        m.set(dst, result);
        m.logical(result);
    }

    void and_register(R dst, R src) const {
        const auto left = m.cpu.reg(dst), right = m.cpu.reg(src);
        const U a = left.read(), b = right.read(), result = a & b;
        m.set(dst, result);
        m.logical(result);
    }

    void cmp8(U a, U b) const {
        m.arithmetic(a, b, (a - b) & 255u, false, false, 0x80);
    }

    void compare_first() const {
        const auto pointer = m.cpu.reg(cx), source = m.cpu.reg(ax);
        const U address = pointer.read(), value = source.read_masked(255);
        cmp8(m.load(address, 1), value);
    }

    void compare_next() const {
        const auto index = m.cpu.reg(ax), base = m.cpu.reg(cx);
        const U offset = index.read(), address = base.read();
        m.cmp_byte(m.load(address + offset, 1));
    }

    void compare_lower() const {
        const auto byte = m.cpu.reg(dx), pointer = m.cpu.reg(ax);
        const U value = byte.read_masked(255), address = pointer.read();
        cmp8(value, m.load(address, 1));
    }

    void compare_upper() const {
        const auto byte = m.cpu.reg(dx), bound = m.cpu.reg(cx);
        const U value = byte.read_masked(255), limit = bound.read_masked(255);
        cmp8(value, limit);
    }
};
} // namespace

// The first byte is inspected even for limit zero. Subsequent limit
// checks likewise follow the read at the current position.
void NameEngine::byte_limit(const Call& call) const {
    const CollationOps c{*this};
    prologue(0x42025cd3);
    at(0x42025cd8);
    set(cx, slot(8));
    at(0x42025cdb);
    clear(ax);
    at(0x42025cdd);
    c.compare_first();
    at(0x42025cdf);
    if (zero())
        goto done;
check_bound:
    at(0x42025ce1);
    c.compare_slot(ax, 12);
    at(0x42025ce4);
    if (zero())
        goto done;
    at(0x42025ce6);
    add(ax, 1, true);
    at(0x42025ce7);
    c.compare_next();
    at(0x42025ceb);
    if (!zero())
        goto check_bound;
done:
    at(0x42025ced);
    pop(bp);
    at(0x42025cee);
    ret(call);
}

void NameEngine::compare_api(const Call& call) const {
    prologue(0x4203f921);
    at(0x4203f926);
    push(si);
    child(0x4203f927, 0x4204004f);
    at(0x4203f92c);
    copy(si, ax);
    at(0x4203f92e);
    test(si);
    at(0x4203f930);
    if (zero())
        goto legacy;
    at(0x4203f932);
    push_slot(0x28);
    at(0x4203f935);
    copy(cx, si);
    at(0x4203f937);
    push_slot(0x24);
    at(0x4203f93a);
    push_slot(0x20);
    at(0x4203f93d);
    push_slot(0x1c);
    at(0x4203f940);
    push_slot(0x18);
    at(0x4203f943);
    push_slot(0x14);
    at(0x4203f946);
    push_slot(0x10);
    at(0x4203f949);
    push_slot(0xc);
    at(0x4203f94c);
    push_slot(8);
    indirect(0x4203f94f, 0x42529000);
    // The supplied reply can change the stack and ESI. Capture both afresh.
    at(0x4203f955);
    {
        const auto top = cpu.reg(sp), target = cpu.reg(si);
        const U before = top.read(), address = target.read();
        const auto nested = cpu.begin_call_with_captured_esp(0x4203f955, 2, before);
        external(nested, address, false);
    }
    at(0x4203f957);
    goto done;
legacy:
    at(0x4203f959);
    push_slot(0x1c);
    at(0x4203f95c);
    push_slot(0x18);
    at(0x4203f95f);
    push_slot(0x14);
    at(0x4203f962);
    push_slot(0x10);
    at(0x4203f965);
    push_slot(0xc);
    at(0x4203f968);
    immediate(0);
    at(0x4203f96a);
    push_slot(8);
    child(0x4203f96d, 0x4203fd49);
    at(0x4203f972);
    push(ax);
    indirect(0x4203f973, 0x421b8cdc);
done:
    at(0x4203f979);
    pop(si);
    at(0x4203f97a);
    pop(bp);
    at(0x4203f97b);
    ret(call, 36);
}

void NameEngine::compare_wide(const Call& call) const {
    const CollationOps c{*this};
    prologue(0x42051610);
    at(0x42051615);
    push(si);
    at(0x42051616);
    set(si, slot(0x14));
    at(0x42051619);
    test(si);
    at(0x4205161b);
    if (signed_le())
        goto second;
    at(0x4205161d);
    push(si);
    at(0x4205161e);
    push_slot(0x10);
    child(0x42051621, 0x42034fb2);
    at(0x42051626);
    pop(cx);
    at(0x42051627);
    pop(cx);
    at(0x42051628);
    copy(si, ax);
second:
    at(0x4205162a);
    set(ax, slot(0x1c));
    at(0x4205162d);
    test(ax);
    at(0x4205162f);
    if (signed_le())
        goto lengths;
    at(0x42051631);
    push(ax);
    at(0x42051632);
    push_slot(0x18);
    child(0x42051635, 0x42034fb2);
    at(0x4205163a);
    pop(cx);
    at(0x4205163b);
    pop(cx);
lengths:
    at(0x4205163c);
    test(si);
    at(0x4205163e);
    if (zero())
        goto empty;
    at(0x42051640);
    test(ax);
    at(0x42051642);
    if (zero())
        goto empty;
    at(0x42051644);
    clear(cx);
    at(0x42051646);
    push(cx);
    at(0x42051647);
    push(cx);
    at(0x42051648);
    push(cx);
    at(0x42051649);
    push(ax);
    at(0x4205164a);
    push_slot(0x18);
    at(0x4205164d);
    push(si);
    at(0x4205164e);
    push_slot(0x10);
    at(0x42051651);
    push_slot(0xc);
    at(0x42051654);
    push_slot(8);
    child(0x42051657, 0x4203f921);
    at(0x4205165c);
    goto done;
empty:
    at(0x4205165e);
    c.subtract(si, ax);
    at(0x42051660);
    if (!zero())
        goto order;
    at(0x42051662);
    immediate(2);
    at(0x42051664);
    pop(si);
    at(0x42051665);
    goto result;
order:
    at(0x42051667);
    c.sign_mask(si);
    at(0x4205166a);
    c.mask(si, 0xfffffffeu);
    at(0x4205166d);
    add(si, 3);
result:
    at(0x42051670);
    copy(ax, si);
done:
    at(0x42051672);
    pop(si);
    at(0x42051673);
    pop(bp);
    at(0x42051674);
    ret(call);
}

void NameEngine::collate_bytes(const Call& call) const {
    prologue(0x42051675);
    at(0x4205167a);
    sub(sp, 0x10);
    at(0x4205167d);
    push_slot(8);
    at(0x42051680);
    set(cx, reg(bp) - 0x10);
    runtime(0x42051683, 0x4200d7bb);
    at(0x42051688);
    push_slot(0x24);
    at(0x4205168b);
    set(ax, reg(bp) - 0xc);
    at(0x4205168e);
    push_slot(0x20);
    at(0x42051691);
    push_slot(0x1c);
    at(0x42051694);
    push_slot(0x18);
    at(0x42051697);
    push_slot(0x14);
    at(0x4205169a);
    push_slot(0x10);
    at(0x4205169d);
    push_slot(0xc);
    at(0x420516a0);
    push(ax);
    child(0x420516a1, 0x420516bb);
    at(0x420516a6);
    add(sp, 0x20);
    at(0x420516a9);
    cmp_byte(slot(below(4), 1));
    at(0x420516ad);
    if (zero())
        goto done;
    at(0x420516af);
    set(cx, slot(below(0x10)));
    at(0x420516b2);
    and_data(reg(cx) + 0x350, 0xfffffffdu);
done:
    at(0x420516b9);
    leave();
    at(0x420516ba);
    ret(call);
}

void NameEngine::compare_narrow(const Call& call) const {
    const CollationOps c{*this};
    prologue(0x420516bb);
    at(0x420516c0);
    sub(sp, 0x28);
    at(0x420516c3);
    set(ax, load(0x42262700));
    at(0x420516c8);
    c.xor_frame(ax);
    at(0x420516ca);
    save(below(4), ax);
    at(0x420516cd);
    set(ax, slot(8));
    at(0x420516d0);
    set(cx, slot(0x1c));
    at(0x420516d3);
    push(bx);
    at(0x420516d4);
    save(below(0x24), ax);
    at(0x420516d7);
    set(ax, slot(0xc));
    at(0x420516da);
    push(si);
    at(0x420516db);
    set(si, slot(0x18));
    at(0x420516de);
    save(below(0x28), ax);
    at(0x420516e1);
    set(ax, slot(0x14));
    at(0x420516e4);
    save(below(0x1c), ax);
    at(0x420516e7);
    save(below(0x20), cx);
    at(0x420516ea);
    push(di);

    // Keep -1 for terminated inputs. Positive counts are shortened at
    // the first zero, and the second count is written back to its slot.
    at(0x420516eb);
    test(si);
    at(0x420516ed);
    if (signed_le())
        goto first_nonpositive;
    at(0x420516ef);
    push(si);
    at(0x420516f0);
    push(ax);
    child(0x420516f1, 0x42025cd3);
    at(0x420516f6);
    pop(cx);
    at(0x420516f7);
    pop(cx);
    at(0x420516f8);
    set(cx, slot(below(0x20)));
    at(0x420516fb);
    copy(si, ax);
    at(0x420516fd);
    goto second;
first_nonpositive:
    at(0x420516ff);
    compare(reg(si), full);
    at(0x42051702);
    if (signed_less(*this))
        goto failed;
second:
    at(0x42051708);
    set(di, slot(0x20));
    at(0x4205170b);
    test(di);
    at(0x4205170d);
    if (signed_le())
        goto second_nonpositive;
    at(0x4205170f);
    push(di);
    at(0x42051710);
    push(cx);
    child(0x42051711, 0x42025cd3);
    at(0x42051716);
    pop(cx);
    at(0x42051717);
    copy(di, ax);
    at(0x42051719);
    pop(cx);
    at(0x4205171a);
    save(0x20, di);
    at(0x4205171d);
    goto page;
second_nonpositive:
    at(0x4205171f);
    compare(reg(di), full);
    at(0x42051722);
    if (signed_less(*this))
        goto failed;
page:
    at(0x42051728);
    set(bx, slot(0x24));
    at(0x4205172b);
    test(bx);
    at(0x4205172d);
    if (!zero())
        goto lengths;
    at(0x4205172f);
    set(ax, slot(below(0x24)));
    at(0x42051732);
    set(ax, load(reg(ax)));
    at(0x42051734);
    set(bx, load(reg(ax) + 8));
    at(0x42051737);
    save(0x24, bx);
lengths:
    at(0x4205173a);
    test(si);
    at(0x4205173c);
    if (zero())
        goto empty;
    at(0x4205173e);
    test(di);
    at(0x42051740);
    if (!zero())
        goto convert;
empty:
    // A lone lead byte can compare equal to an empty string. The byte
    // ranges are inclusive and terminate on a zero lower or upper bound.
    at(0x42051746);
    c.compare(si, di);
    at(0x42051748);
    if (zero())
        goto equal;
    at(0x4205174e);
    compare(reg(di), 1);
    at(0x42051751);
    if (!signed_le())
        goto less;
    at(0x42051757);
    compare(reg(si), 1);
    at(0x4205175a);
    if (!signed_le())
        goto greater;
    at(0x4205175c);
    set(ax, reg(bp) - 0x18);
    at(0x4205175f);
    push(ax);
    at(0x42051760);
    push(bx);
    indirect(0x42051761, 0x421b8d8c);
    at(0x42051767);
    test(ax);
    at(0x42051769);
    if (zero())
        goto failed;
    at(0x4205176f);
    test(si);
    at(0x42051771);
    if (signed_le())
        goto check_right;
    at(0x42051773);
    compare(slot(below(0x18)), 2);
    at(0x42051777);
    if (flags.read(cf) & cf)
        goto greater;
    at(0x42051779);
    cmp_byte(slot(below(0x12), 1));
    at(0x4205177d);
    set(ax, reg(bp) - 0x12);
    at(0x42051780);
    if (zero())
        goto greater;
    at(0x42051782);
    set(si, slot(below(0x1c)));
left_range:
    at(0x42051785);
    part(cx, load(reg(ax) + 1, 1), 8);
    at(0x42051788);
    logical(low(cx), 8);
    at(0x4205178a);
    if (zero())
        goto greater;
    at(0x4205178c);
    part(dx, load(reg(si), 1), 8);
    at(0x4205178e);
    c.compare_lower();
    at(0x42051790);
    if (flags.read(cf) & cf)
        goto next_left;
    at(0x42051792);
    c.compare_upper();
    at(0x42051794);
    if (!above())
        goto equal;
next_left:
    at(0x4205179a);
    add(ax, 2);
    at(0x4205179d);
    cmp_byte(load(reg(ax), 1));
    at(0x420517a0);
    if (!zero())
        goto left_range;
greater:
    at(0x420517a2);
    immediate(3);
pop_order:
    at(0x420517a4);
    pop(ax);
    at(0x420517a5);
    goto finish;
check_right:
    at(0x420517aa);
    test(di);
    at(0x420517ac);
    if (signed_le())
        goto convert;
    at(0x420517ae);
    compare(slot(below(0x18)), 2);
    at(0x420517b2);
    if (flags.read(cf) & cf)
        goto less;
    at(0x420517b4);
    cmp_byte(slot(below(0x12), 1));
    at(0x420517b8);
    set(ax, reg(bp) - 0x12);
    at(0x420517bb);
    if (zero())
        goto less;
    at(0x420517bd);
    set(di, slot(below(0x20)));
right_range:
    at(0x420517c0);
    part(cx, load(reg(ax) + 1, 1), 8);
    at(0x420517c3);
    logical(low(cx), 8);
    at(0x420517c5);
    if (zero())
        goto less;
    at(0x420517c7);
    part(dx, load(reg(di), 1), 8);
    at(0x420517c9);
    c.compare_lower();
    at(0x420517cb);
    if (flags.read(cf) & cf)
        goto next_right;
    at(0x420517cd);
    c.compare_upper();
    at(0x420517cf);
    if (!above())
        goto equal;
next_right:
    at(0x420517d5);
    add(ax, 2);
    at(0x420517d8);
    cmp_byte(load(reg(ax), 1));
    at(0x420517db);
    if (!zero())
        goto right_range;
less:
    at(0x420517dd);
    clear(ax);
    at(0x420517df);
    add(ax, 1, true);
    at(0x420517e0);
    goto finish;

convert:
    // Query the left count with flags 9, then convert with flags 1.
    // The byte count wraps before the separate eight-byte header check.
    at(0x420517e5);
    immediate(0);
    at(0x420517e7);
    immediate(0);
    at(0x420517e9);
    push(si);
    at(0x420517ea);
    push_slot(below(0x1c));
    at(0x420517ed);
    immediate(9);
    at(0x420517ef);
    push(bx);
    runtime(0x420517f0, 0x4203d8c0);
    at(0x420517f5);
    add(sp, 0x18);
    at(0x420517f8);
    save(below(0x24), ax);
    at(0x420517fb);
    test(ax);
    at(0x420517fd);
    if (zero())
        goto failed;
    at(0x42051803);
    set(cx, reg(ax) * 2);
    at(0x42051806);
    set(dx, reg(cx) + 8);
    at(0x42051809);
    c.compare(cx, dx);
    at(0x4205180b);
    borrow_mask(ax);
    at(0x4205180d);
    c.and_register(ax, dx);
    at(0x4205180f);
    if (zero())
        goto no_left;
    at(0x42051815);
    compare(reg(ax), 0x400);
    at(0x4205181a);
    if (above())
        goto left_heap;
    runtime(0x4205181c, 0x41e02c10);
    at(0x42051821);
    copy(bx, sp);
    at(0x42051823);
    test(bx);
    at(0x42051825);
    if (zero())
        goto no_left;
    at(0x4205182b);
    store(reg(bx), 0xcccc);
    at(0x42051831);
    goto left_buffer;
left_heap:
    at(0x42051833);
    push(ax);
    runtime(0x42051834, 0x4203d872);
    at(0x42051839);
    copy(bx, ax);
    at(0x4205183b);
    pop(cx);
    at(0x4205183c);
    test(bx);
    at(0x4205183e);
    if (zero())
        goto no_left;
    at(0x42051844);
    store(reg(bx), 0xdddd);
left_buffer:
    at(0x4205184a);
    add(bx, 8);
    at(0x4205184d);
    test(bx);
    at(0x4205184f);
    if (zero())
        goto no_left;
    at(0x42051855);
    push_slot(below(0x24));
    at(0x42051858);
    push(bx);
    at(0x42051859);
    push(si);
    at(0x4205185a);
    push_slot(below(0x1c));
    at(0x4205185d);
    set(si, slot(0x24));
    at(0x42051860);
    immediate(1);
    at(0x42051862);
    push(si);
    runtime(0x42051863, 0x4203d8c0);
    at(0x42051868);
    add(sp, 0x18);
    at(0x4205186b);
    test(ax);
    at(0x4205186d);
    if (zero())
        goto release_left;

    // The right side has its own count and allocation. Keep the two
    // temporaries live through the comparison and discard right first.
    at(0x42051873);
    immediate(0);
    at(0x42051875);
    immediate(0);
    at(0x42051877);
    push(di);
    at(0x42051878);
    set(di, slot(below(0x20)));
    at(0x4205187b);
    push(di);
    at(0x4205187c);
    immediate(9);
    at(0x4205187e);
    push(si);
    runtime(0x4205187f, 0x4203d8c0);
    at(0x42051884);
    add(sp, 0x18);
    at(0x42051887);
    save(below(0x1c), ax);
    at(0x4205188a);
    test(ax);
    at(0x4205188c);
    if (zero())
        goto release_left;
    at(0x42051892);
    set(cx, reg(ax) * 2);
    at(0x42051895);
    set(dx, reg(cx) + 8);
    at(0x42051898);
    c.compare(cx, dx);
    at(0x4205189a);
    borrow_mask(ax);
    at(0x4205189c);
    c.and_register(ax, dx);
    at(0x4205189e);
    if (zero())
        goto no_right;
    at(0x420518a4);
    compare(reg(ax), 0x400);
    at(0x420518a9);
    if (above())
        goto right_heap;
    runtime(0x420518ab, 0x41e02c10);
    at(0x420518b0);
    copy(di, sp);
    at(0x420518b2);
    test(di);
    at(0x420518b4);
    if (zero())
        goto no_right;
    at(0x420518ba);
    store(reg(di), 0xcccc);
    at(0x420518c0);
    goto right_buffer;
right_heap:
    at(0x420518c2);
    push(ax);
    runtime(0x420518c3, 0x4203d872);
    at(0x420518c8);
    copy(di, ax);
    at(0x420518ca);
    pop(cx);
    at(0x420518cb);
    test(di);
    at(0x420518cd);
    if (zero())
        goto no_right;
    at(0x420518cf);
    store(reg(di), 0xdddd);
right_buffer:
    at(0x420518d5);
    add(di, 8);
    at(0x420518d8);
    test(di);
    at(0x420518da);
    if (zero())
        goto no_right;
    at(0x420518dc);
    push_slot(below(0x1c));
    at(0x420518df);
    push(di);
    at(0x420518e0);
    push_slot(0x20);
    at(0x420518e3);
    push_slot(below(0x20));
    at(0x420518e6);
    immediate(1);
    at(0x420518e8);
    push(si);
    runtime(0x420518e9, 0x4203d8c0);
    at(0x420518ee);
    add(sp, 0x18);
    at(0x420518f1);
    test(ax);
    at(0x420518f3);
    if (!zero())
        goto compare_buffers;
    at(0x420518f5);
    push(di);
discard_both:
    child(0x420518f6, 0x41e02c3c);
    at(0x420518fb);
    push(bx);
    child(0x420518fc, 0x41e02c3c);
    at(0x42051901);
    pop(cx);
pop_last:
    at(0x42051902);
    pop(cx);
failed:
    at(0x42051903);
    clear(ax);
finish:
    at(0x42051905);
    set(sp, reg(bp) - 0x34);
    at(0x42051908);
    pop(di);
    at(0x42051909);
    pop(si);
    at(0x4205190a);
    pop(bx);
    at(0x4205190b);
    set(cx, slot(below(4)));
    at(0x4205190e);
    c.xor_frame(cx);
    runtime(0x42051910, 0x41da7c5c);
    at(0x42051915);
    leave();
    at(0x42051916);
    ret(call);
    return;

compare_buffers:
    at(0x42051917);
    clear(ax);
    at(0x42051919);
    push(ax);
    at(0x4205191a);
    push(ax);
    at(0x4205191b);
    push(ax);
    at(0x4205191c);
    push_slot(below(0x1c));
    at(0x4205191f);
    push(di);
    at(0x42051920);
    push_slot(below(0x24));
    at(0x42051923);
    push(bx);
    at(0x42051924);
    push_slot(0x10);
    at(0x42051927);
    push_slot(below(0x28));
    child(0x4205192a, 0x4203f921);
    at(0x4205192f);
    push(di);
    at(0x42051930);
    copy(si, ax);
    child(0x42051932, 0x41e02c3c);
    at(0x42051937);
    push(bx);
    child(0x42051938, 0x41e02c3c);
    at(0x4205193d);
    pop(cx);
    at(0x4205193e);
    pop(cx);
    at(0x4205193f);
    copy(ax, si);
    at(0x42051941);
    goto finish;
no_right:
    at(0x42051943);
    immediate(0);
    at(0x42051945);
    goto discard_both;
release_left:
    at(0x42051947);
    push(bx);
discard_left:
    child(0x42051948, 0x41e02c3c);
    at(0x4205194d);
    goto pop_last;
no_left:
    at(0x4205194f);
    immediate(0);
    at(0x42051951);
    goto discard_left;
equal:
    at(0x42051953);
    immediate(2);
    at(0x42051955);
    goto pop_order;
}
} // namespace fc::text_detail
