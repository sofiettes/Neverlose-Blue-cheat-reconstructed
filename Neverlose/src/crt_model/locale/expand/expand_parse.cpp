#include "names.hpp"

namespace fc::text_detail {
namespace {
void xor_frame(const NameEngine& m, R dest) {
    const auto source = m.cpu.reg(dest), frame = m.cpu.reg(bp);
    const U result = source.read() ^ frame.read();
    m.set(dest, result);
    m.logical(result);
}

void subtract_register(const NameEngine& m, R dest, R src) {
    const auto left = m.cpu.reg(dest), right = m.cpu.reg(src);
    const U a = left.read(), b = right.read();
    m.set(dest, a - b);
    m.arithmetic(a, b, a - b, false);
}

void advance_field(const NameEngine& m) {
    const U address = m.reg(bp) - 0x38, old = m.load(address, 4, true);
    m.store(address, old + 12, 4, true);
    m.arithmetic(old, 12, old + 12, true);
}

void advance_text(const NameEngine& m) {
    const auto cursor = m.cpu.reg(dx), length = m.cpu.reg(cx);
    m.set(dx, cursor.read() + length.read() * 2u);
}
} // namespace

void NameEngine::split_tag(const Call& call) const {
    prologue(0x4203f458);
    at(0x4203f45d);
    sub(sp, 0x44);
    at(0x4203f460);
    set(ax, load(0x42262700));
    at(0x4203f465);
    xor_frame(*this, ax);
    at(0x4203f467);
    save(0u - 4, ax);
    at(0x4203f46a);
    set(ax, slot(12));
    at(0x4203f46d);
    push(bx);
    at(0x4203f46e);
    push(si);
    at(0x4203f46f);
    set(si, slot(8));
    at(0x4203f472);
    clear(bx);
    at(0x4203f474);
    push(di);
    at(0x4203f475);
    immediate(0x1ca);
    at(0x4203f47a);
    push(bx);
    at(0x4203f47b);
    push(si);
    at(0x4203f47c);
    save(0u - 0x44, si);
    at(0x4203f47f);
    save(0u - 0x3c, ax);
    runtime(0x4203f482, 0x4200cf20);
    at(0x4203f487);
    set(dx, slot(0u - 0x3c));
    at(0x4203f48a);
    set(cx, reg(bp) - 0x30);
    at(0x4203f48d);
    add(sp, 12);
    at(0x4203f490);
    save(0u - 0x38, cx);
    at(0x4203f493);
    copy(di, bx);
next:
    at(0x4203f495);
    copy(ax, bx);
component:
    at(0x4203f497);
    save(0u - 0x40, ax);
    at(0x4203f49a);
    compare(reg(di), 4);
    at(0x4203f49d);
    if (!(flags.read(cf) & cf))
        goto invalid;
    at(0x4203f4a3);
    compare(reg(ax), 2);
    at(0x4203f4a6);
    if (zero())
        goto suffix;
    at(0x4203f4a8);
    immediate(0x421aa0c8);
    at(0x4203f4ad);
    push(dx);
    child(0x4203f4ae, 0x4204d966);
    at(0x4203f4b3);
    set(dx, slot(0u - 0x3c));
    at(0x4203f4b6);
    pop(cx);
    at(0x4203f4b7);
    pop(cx);
    at(0x4203f4b8);
    copy(cx, ax);
    at(0x4203f4ba);
    goto record;
suffix:
    // The entire remainder following a dot is a single component.
    at(0x4203f4bc);
    copy(cx, dx);
    at(0x4203f4be);
    set(si, reg(cx) + 2);
    do {
        at(0x4203f4c1);
        part(ax, load(reg(cx), 2), 16);
        at(0x4203f4c4);
        add(cx, 2);
        at(0x4203f4c7);
        cmp16(word(ax), word(bx));
        at(0x4203f4ca);
    } while (!zero());
    at(0x4203f4cc);
    subtract_register(*this, cx, si);
    at(0x4203f4ce);
    sar1(cx);
record:
    // The cursor points to the middle DWORD of a local descriptor
    // containing the start address, count in WORDs, and component type.
    at(0x4203f4d0);
    set(ax, slot(0u - 0x38));
    at(0x4203f4d3);
    add(di, 1, true);
    at(0x4203f4d4);
    set(si, slot(0u - 0x38));
    at(0x4203f4d7);
    advance_field(*this);
    at(0x4203f4db);
    write_from(ax, 0u - 4, dx);
    at(0x4203f4de);
    advance_text(*this);
    at(0x4203f4e1);
    write_from(ax, 0, cx);
    at(0x4203f4e3);
    set(ax, slot(0u - 0x40));
    at(0x4203f4e6);
    write_from(si, 4, ax);
    at(0x4203f4e9);
    set(ax, load(reg(dx), 2));
    at(0x4203f4ec);
    add(dx, 2);
    at(0x4203f4ef);
    set(si, slot(0u - 0x44));
    at(0x4203f4f2);
    save(0u - 0x3c, dx);
    at(0x4203f4f5);
    subtract_register(*this, ax, bx);
    at(0x4203f4f7);
    if (zero())
        goto fields;
    at(0x4203f4f9);
    sub(ax, 0x2d);
    at(0x4203f4fc);
    if (zero())
        goto next;
    at(0x4203f4fe);
    sub(ax, 1);
    at(0x4203f501);
    if (zero())
        goto dot;
    at(0x4203f503);
    sub(ax, 0x31);
    at(0x4203f506);
    if (zero())
        goto next;
fields:
    at(0x4203f508);
    sub(di, 1);
    at(0x4203f50b);
    if (zero())
        goto one;
    at(0x4203f511);
    sub(di, 1);
    at(0x4203f514);
    if (zero())
        goto two;
    at(0x4203f51a);
    sub(di, 1);
    at(0x4203f51d);
    if (zero())
        goto three;
    at(0x4203f51f);
    sub(di, 1);
    at(0x4203f522);
    if (!zero())
        goto invalid;

    // All four components are required in order on this path.
    at(0x4203f528);
    set(ax, reg(bp) - 0x34);
    at(0x4203f52b);
    push(ax);
    at(0x4203f52c);
    push(si);
    child(0x4203f52d, 0x4203f279);
    at(0x4203f532);
    pop(cx);
    at(0x4203f533);
    pop(cx);
    at(0x4203f534);
    logical(low(ax), 8);
    at(0x4203f536);
    if (zero())
        goto result;
    at(0x4203f53c);
    set(ax, reg(bp) - 0x28);
    at(0x4203f53f);
    push(ax);
    at(0x4203f540);
    push(si);
    child(0x4203f541, 0x4203f2eb);
    at(0x4203f546);
    pop(cx);
    at(0x4203f547);
    pop(cx);
    at(0x4203f548);
    logical(low(ax), 8);
    at(0x4203f54a);
    if (zero())
        goto result;
    at(0x4203f550);
    set(ax, reg(bp) - 0x1c);
    at(0x4203f553);
    push(ax);
    at(0x4203f554);
    push(si);
    child(0x4203f555, 0x4203f35b);
    at(0x4203f55a);
    pop(cx);
    at(0x4203f55b);
    pop(cx);
    at(0x4203f55c);
    logical(low(ax), 8);
    at(0x4203f55e);
    if (zero())
        goto result;
    at(0x4203f564);
    set(ax, reg(bp) - 0x10);
    at(0x4203f567);
    goto check_suffix;
dot:
    at(0x4203f56c);
    immediate(2);
    at(0x4203f56e);
    pop(ax);
    at(0x4203f56f);
    goto component;
three:
    at(0x4203f574);
    set(ax, reg(bp) - 0x34);
    at(0x4203f577);
    push(ax);
    at(0x4203f578);
    push(si);
    child(0x4203f579, 0x4203f279);
    at(0x4203f57e);
    pop(cx);
    at(0x4203f57f);
    pop(cx);
    at(0x4203f580);
    logical(low(ax), 8);
    at(0x4203f582);
    if (zero())
        goto result;
    at(0x4203f588);
    set(ax, reg(bp) - 0x28);
    at(0x4203f58b);
    push(ax);
    at(0x4203f58c);
    push(si);
    child(0x4203f58d, 0x4203f2eb);
    at(0x4203f592);
    pop(cx);
    at(0x4203f593);
    pop(cx);
    at(0x4203f594);
    logical(low(ax), 8);
    at(0x4203f596);
    if (zero())
        goto try_region;
    at(0x4203f598);
    set(ax, reg(bp) - 0x1c);
    at(0x4203f59b);
    push(ax);
    at(0x4203f59c);
    push(si);
    child(0x4203f59d, 0x4203f35b);
    at(0x4203f5a2);
    pop(cx);
    at(0x4203f5a3);
    pop(cx);
    at(0x4203f5a4);
    logical(low(ax), 8);
    at(0x4203f5a6);
    if (!zero())
        goto success;
    at(0x4203f5a8);
    set(ax, reg(bp) - 0x1c);
    at(0x4203f5ab);
    push(ax);
    at(0x4203f5ac);
    push(si);
    child(0x4203f5ad, 0x4203f419);
    at(0x4203f5b2);
    pop(cx);
    at(0x4203f5b3);
    pop(cx);
    at(0x4203f5b4);
    logical(low(ax), 8);
    at(0x4203f5b6);
    if (!zero())
        goto success;
try_region:
    // Retry the second component as a two-letter or numeric region.
    at(0x4203f5b8);
    set(ax, reg(bp) - 0x28);
    at(0x4203f5bb);
    push(ax);
    at(0x4203f5bc);
    push(si);
    child(0x4203f5bd, 0x4203f35b);
    at(0x4203f5c2);
    pop(cx);
    at(0x4203f5c3);
    pop(cx);
    at(0x4203f5c4);
    logical(low(ax), 8);
    at(0x4203f5c6);
    if (zero())
        goto result;
    at(0x4203f5c8);
    set(ax, reg(bp) - 0x1c);
    at(0x4203f5cb);
    goto check_suffix;
two:
    at(0x4203f5cd);
    set(ax, reg(bp) - 0x34);
    at(0x4203f5d0);
    push(ax);
    at(0x4203f5d1);
    push(si);
    child(0x4203f5d2, 0x4203f279);
    at(0x4203f5d7);
    pop(cx);
    at(0x4203f5d8);
    pop(cx);
    at(0x4203f5d9);
    logical(low(ax), 8);
    at(0x4203f5db);
    if (zero())
        goto result;
    at(0x4203f5dd);
    set(ax, reg(bp) - 0x28);
    at(0x4203f5e0);
    push(ax);
    at(0x4203f5e1);
    push(si);
    child(0x4203f5e2, 0x4203f2eb);
    at(0x4203f5e7);
    pop(cx);
    at(0x4203f5e8);
    pop(cx);
    at(0x4203f5e9);
    logical(low(ax), 8);
    at(0x4203f5eb);
    if (!zero())
        goto success;
    at(0x4203f5ed);
    set(ax, reg(bp) - 0x28);
    at(0x4203f5f0);
    push(ax);
    at(0x4203f5f1);
    push(si);
    child(0x4203f5f2, 0x4203f35b);
    at(0x4203f5f7);
    pop(cx);
    at(0x4203f5f8);
    pop(cx);
    at(0x4203f5f9);
    logical(low(ax), 8);
    at(0x4203f5fb);
    if (!zero())
        goto success;
    at(0x4203f5fd);
    set(ax, reg(bp) - 0x28);
check_suffix:
    at(0x4203f600);
    push(ax);
    at(0x4203f601);
    push(si);
    child(0x4203f602, 0x4203f419);
    at(0x4203f607);
    pop(cx);
    at(0x4203f608);
    pop(cx);
    at(0x4203f609);
    logical(low(ax), 8);
    at(0x4203f60b);
    if (zero())
        goto result;
success:
    at(0x4203f60d);
    part(bx, 1, 8);
result:
    at(0x4203f60f);
    part(ax, low(bx), 8);
    at(0x4203f611);
    goto finish;
one:
    at(0x4203f613);
    set(ax, reg(bp) - 0x34);
    at(0x4203f616);
    push(ax);
    at(0x4203f617);
    push(si);
    child(0x4203f618, 0x4203f279);
    at(0x4203f61d);
    pop(cx);
    at(0x4203f61e);
    pop(cx);
    at(0x4203f61f);
    goto finish;
invalid:
    at(0x4203f621);
    part(ax, 0, 8);
    logical(0, 8);
finish:
    at(0x4203f623);
    set(cx, slot(0u - 4));
    at(0x4203f626);
    pop(di);
    at(0x4203f627);
    pop(si);
    at(0x4203f628);
    xor_frame(*this, cx);
    at(0x4203f62a);
    pop(bx);
    runtime(0x4203f62b, 0x41da7c5c);
    at(0x4203f630);
    leave();
    at(0x4203f631);
    ret(call);
}
} // namespace fc::text_detail
