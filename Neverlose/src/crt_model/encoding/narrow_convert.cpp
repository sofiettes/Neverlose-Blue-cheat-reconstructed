#include "names.hpp"

namespace fc::text_detail {
namespace {
void compare_limit(const Integer& m) {
    const auto frame = m.cpu.reg(bp), capacity = m.cpu.reg(ax);
    const U address = frame.read() + 0x18, limit = capacity.read();
    m.compare(m.load(address, 4, true), limit);
}

void compare_capacity(const Integer& m) {
    const auto count = m.cpu.reg(cx), capacity = m.cpu.reg(ax);
    const U units = count.read(), limit = capacity.read();
    m.compare(units, limit);
}

void compare_error_flag(const Integer& m) {
    const auto context = m.cpu.reg(si), source = m.cpu.reg(bx);
    const U address = context.read() + 0x1c, value = source.read_masked(0xff);
    const U flag = m.load(address, 1);
    m.arithmetic(flag, value, (flag - value) & 0xffu, false, false, 0x80);
}

void terminate_wide(const Integer& m) {
    const auto buffer = m.cpu.reg(bx), count = m.cpu.reg(cx), source = m.cpu.reg(ax);
    const U base = buffer.read(), units = count.read(), value = source.read_masked(0xffff);
    m.store(base + units * 2u - 2, value, 2);
}

void terminate_bytes(const Integer& m) {
    const auto count = m.cpu.reg(cx), buffer = m.cpu.reg(di), source = m.cpu.reg(bx);
    const U bytes = count.read(), base = buffer.read(), value = source.read_masked(0xff);
    m.store(bytes + base - 1, value, 1);
}
} // namespace

void NameEngine::from_bytes(const Call& call) const {
    prologue(0x4203249e);
    at(0x420324a3);
    sub(sp, 0x28);
    at(0x420324a6);
    set(cx, reg(bp) - 0x28);
    at(0x420324a9);
    push(si);
    at(0x420324aa);
    immediate(0);
    child(0x420324ac, 0x420103d0);
    at(0x420324b1);
    set(ax, reg(bp) - 0x28);
    at(0x420324b4);
    push(ax);
    at(0x420324b5);
    push_slot(0x18);
    at(0x420324b8);
    push_slot(0x14);
    at(0x420324bb);
    push_slot(0x10);
    at(0x420324be);
    push_slot(12);
    at(0x420324c1);
    push_slot(8);
    child(0x420324c4, 0x420326a2);
    at(0x420324c9);
    add(sp, 24);
    at(0x420324cc);
    set(cx, reg(bp) - 0x28);
    at(0x420324cf);
    copy(si, ax);
    child(0x420324d1, 0x42010430);
    at(0x420324d6);
    copy(ax, si);
    at(0x420324d8);
    pop(si);
    at(0x420324d9);
    leave();
    at(0x420324da);
    ret(call);
}

void NameEngine::from_bytes_checked(const Call& call) const {
    prologue(0x420326a2);
    at(0x420326a7);
    set(ax, slot(0x10));
    at(0x420326aa);
    push(bx);
    at(0x420326ab);
    set(bx, slot(12));
    at(0x420326ae);
    push(si);
    at(0x420326af);
    clear(si);
    at(0x420326b1);
    test(bx);
    at(0x420326b3);
    if (!zero())
        goto buffer;
    at(0x420326b5);
    test(ax);
    at(0x420326b7);
    if (zero())
        goto count;
    at(0x420326b9);
    goto invalid;
buffer:
    at(0x420326bb);
    test(ax);
    at(0x420326bd);
    if (!zero())
        goto initialize;
invalid:
    // The early parameter failure precedes the optional count write
    // and the EDI save. It has a distinct stack cleanup.
    at(0x420326bf);
    set(ax, slot(0x1c));
    at(0x420326c2);
    immediate(0x16);
    at(0x420326c4);
    pop(bx);
    at(0x420326c5);
    push(ax);
    at(0x420326c6);
    push(si);
    at(0x420326c7);
    push(si);
    at(0x420326c8);
    push(si);
    at(0x420326c9);
    push(si);
    at(0x420326ca);
    push(si);
    at(0x420326cb);
    store(reg(ax) + 0x1c, 1, 1);
    at(0x420326cf);
    write_from(ax, 0x18, bx);
    child(0x420326d2, 0x42028e88);
    at(0x420326d7);
    add(sp, 24);
    at(0x420326da);
    copy(ax, bx);
    at(0x420326dc);
    goto finish;
initialize:
    at(0x420326e1);
    clear(cx);
    at(0x420326e3);
    write_from(bx, 0, cx, 2);
count:
    at(0x420326e6);
    set(cx, slot(8));
    at(0x420326e9);
    test(cx);
    at(0x420326eb);
    if (zero())
        goto limit;
    at(0x420326ed);
    write_from(cx, 0, si);
limit:
    at(0x420326ef);
    compare_limit(*this);
    at(0x420326f2);
    if (above())
        goto check_size;
    at(0x420326f4);
    set(ax, slot(0x18));
check_size:
    at(0x420326f7);
    push(di);
    at(0x420326f8);
    set(di, slot(0x1c));
    at(0x420326fb);
    compare(reg(ax), 0x7fffffff);
    at(0x42032700);
    if (!above())
        goto convert;
    at(0x42032702);
    immediate(0x16);
    at(0x42032704);
    goto report;
convert:
    at(0x42032706);
    push(di);
    at(0x42032707);
    push(ax);
    at(0x42032708);
    push_slot(0x14);
    at(0x4203270b);
    push(bx);
    runtime(0x4203270c, 0x420324db);
    at(0x42032711);
    copy(cx, ax);
    at(0x42032713);
    add(sp, 16);
    at(0x42032716);
    compare(reg(cx), full);
    at(0x42032719);
    if (!zero())
        goto converted;
    at(0x4203271b);
    test(bx);
    at(0x4203271d);
    if (zero())
        goto error;
    at(0x4203271f);
    clear(ax);
    at(0x42032721);
    write_from(bx, 0, ax, 2);
error:
    at(0x42032724);
    cmp_byte(load(reg(di) + 0x1c, 1));
    at(0x42032728);
    if (zero())
        goto result;
    at(0x4203272a);
    set(si, load(reg(di) + 0x18));
    at(0x4203272d);
    goto result;
converted:
    // Include the terminator in the output count. Only the all-ones
    // limit permits truncation when the count exceeds the capacity.
    at(0x4203272f);
    add(cx, 1, true);
    at(0x42032730);
    test(bx);
    at(0x42032732);
    if (zero())
        goto output;
    at(0x42032734);
    set(ax, slot(0x10));
    at(0x42032737);
    compare_capacity(*this);
    at(0x42032739);
    if (!above())
        goto terminate;
    at(0x4203273b);
    compare(slot(0x18), full);
    at(0x4203273f);
    if (zero())
        goto truncate;
    at(0x42032741);
    clear(ax);
    at(0x42032743);
    write_from(bx, 0, ax, 2);
    at(0x42032746);
    immediate(0x22);
report:
    at(0x42032748);
    pop(bx);
    at(0x42032749);
    push(di);
    at(0x4203274a);
    push(si);
    at(0x4203274b);
    push(si);
    at(0x4203274c);
    push(si);
    at(0x4203274d);
    push(si);
    at(0x4203274e);
    write_from(di, 0x18, bx);
    at(0x42032751);
    push(si);
    at(0x42032752);
    store(reg(di) + 0x1c, 1, 1);
    child(0x42032756, 0x42028e88);
    at(0x4203275b);
    add(sp, 24);
    at(0x4203275e);
    copy(ax, bx);
    at(0x42032760);
    goto restore;
truncate:
    at(0x42032762);
    immediate(0x50);
    at(0x42032764);
    copy(cx, ax);
    at(0x42032766);
    pop(si);
terminate:
    at(0x42032767);
    clear(ax);
    at(0x42032769);
    terminate_wide(*this);
output:
    at(0x4203276e);
    set(ax, slot(8));
    at(0x42032771);
    test(ax);
    at(0x42032773);
    if (zero())
        goto result;
    at(0x42032775);
    write_from(ax, 0, cx);
result:
    at(0x42032777);
    copy(ax, si);
restore:
    at(0x42032779);
    pop(di);
finish:
    at(0x4203277a);
    pop(si);
    at(0x4203277b);
    pop(bx);
    at(0x4203277c);
    pop(bp);
    at(0x4203277d);
    ret(call);
}

void NameEngine::to_bytes(const Call& call) const {
    prologue(0x42035309);
    at(0x4203530e);
    sub(sp, 0x28);
    at(0x42035311);
    set(cx, reg(bp) - 0x28);
    at(0x42035314);
    push(si);
    at(0x42035315);
    push_slot(0x1c);
    child(0x42035318, 0x420103d0);
    at(0x4203531d);
    set(ax, reg(bp) - 0x28);
    at(0x42035320);
    push(ax);
    at(0x42035321);
    push_slot(0x18);
    at(0x42035324);
    push_slot(0x14);
    at(0x42035327);
    push_slot(0x10);
    at(0x4203532a);
    push_slot(12);
    at(0x4203532d);
    push_slot(8);
    child(0x42035330, 0x420355ee);
    at(0x42035335);
    add(sp, 24);
    at(0x42035338);
    set(cx, reg(bp) - 0x28);
    at(0x4203533b);
    copy(si, ax);
    child(0x4203533d, 0x42010430);
    at(0x42035342);
    copy(ax, si);
    at(0x42035344);
    pop(si);
    at(0x42035345);
    leave();
    at(0x42035346);
    ret(call);
}

void NameEngine::to_bytes_checked(const Call& call) const {
    prologue(0x420355ee);
    at(0x420355f3);
    push(cx);
    at(0x420355f4);
    set(ax, slot(0x10));
    at(0x420355f7);
    push(bx);
    at(0x420355f8);
    push(di);
    at(0x420355f9);
    set(di, slot(12));
    at(0x420355fc);
    clear(bx);
    at(0x420355fe);
    save(0u - 4, bx);
    at(0x42035601);
    test(di);
    at(0x42035603);
    if (zero())
        goto no_buffer;
    at(0x42035605);
    test(ax);
    at(0x42035607);
    if (zero())
        goto invalid;
    at(0x42035609);
    write_from(di, 0, bx, 1);
count:
    at(0x4203560b);
    set(cx, slot(8));
    at(0x4203560e);
    test(cx);
    at(0x42035610);
    if (zero())
        goto limit;
    at(0x42035612);
    write_from(cx, 0, bx);
limit:
    at(0x42035614);
    compare_limit(*this);
    at(0x42035617);
    if (above())
        goto check_size;
    at(0x42035619);
    set(ax, slot(0x18));
check_size:
    at(0x4203561c);
    push(si);
    at(0x4203561d);
    set(si, slot(0x1c));
    at(0x42035620);
    compare(reg(ax), 0x7fffffff);
    at(0x42035625);
    if (!above())
        goto convert;
    at(0x42035627);
    immediate(0x16);
    at(0x42035629);
    goto report;
no_buffer:
    at(0x4203562b);
    test(ax);
    at(0x4203562d);
    if (zero())
        goto count;
invalid:
    at(0x4203562f);
    set(ax, slot(0x1c));
    at(0x42035632);
    immediate(0x16);
    at(0x42035634);
    pop(di);
    at(0x42035635);
    push(ax);
    at(0x42035636);
    push(bx);
    at(0x42035637);
    push(bx);
    at(0x42035638);
    push(bx);
    at(0x42035639);
    push(bx);
    at(0x4203563a);
    push(bx);
    at(0x4203563b);
    store(reg(ax) + 0x1c, 1, 1);
    at(0x4203563f);
    write_from(ax, 0x18, di);
    child(0x42035642, 0x42028e88);
    at(0x42035647);
    add(sp, 24);
    at(0x4203564a);
    copy(ax, di);
    at(0x4203564c);
    goto finish;
convert:
    at(0x4203564e);
    push(si);
    at(0x4203564f);
    push(ax);
    at(0x42035650);
    push_slot(0x14);
    at(0x42035653);
    push(di);
    runtime(0x42035654, 0x42035347);
    at(0x42035659);
    copy(cx, ax);
    at(0x4203565b);
    add(sp, 16);
    at(0x4203565e);
    compare(reg(cx), full);
    at(0x42035661);
    if (!zero())
        goto converted;
    at(0x42035663);
    test(di);
    at(0x42035665);
    if (zero())
        goto error;
    at(0x42035667);
    write_from(di, 0, bx, 1);
error:
    at(0x42035669);
    compare_error_flag(*this);
    at(0x4203566c);
    if (zero())
        goto error_result;
    at(0x4203566e);
    set(bx, load(reg(si) + 0x18));
error_result:
    at(0x42035671);
    copy(ax, bx);
    at(0x42035673);
    goto restore;
converted:
    at(0x42035675);
    add(cx, 1, true);
    at(0x42035676);
    test(di);
    at(0x42035678);
    if (zero())
        goto output;
    at(0x4203567a);
    set(ax, slot(0x10));
    at(0x4203567d);
    compare_capacity(*this);
    at(0x4203567f);
    if (!above())
        goto terminate;
    at(0x42035681);
    compare(slot(0x18), full);
    at(0x42035685);
    if (zero())
        goto truncate;
    at(0x42035687);
    write_from(di, 0, bx, 1);
    at(0x42035689);
    immediate(0x22);
report:
    at(0x4203568b);
    pop(di);
    at(0x4203568c);
    push(si);
    at(0x4203568d);
    push(bx);
    at(0x4203568e);
    push(bx);
    at(0x4203568f);
    push(bx);
    at(0x42035690);
    push(bx);
    at(0x42035691);
    write_from(si, 0x18, di);
    at(0x42035694);
    push(bx);
    at(0x42035695);
    store(reg(si) + 0x1c, 1, 1);
    child(0x42035699, 0x42028e88);
    at(0x4203569e);
    add(sp, 24);
    at(0x420356a1);
    copy(ax, di);
    at(0x420356a3);
    goto restore;
truncate:
    // The narrow path keeps its success or truncation status on the
    // stack and reloads it after the optional count store.
    at(0x420356a5);
    copy(cx, ax);
    at(0x420356a7);
    store(reg(bp) - 4, 0x50, 4, true);
terminate:
    at(0x420356ae);
    terminate_bytes(*this);
output:
    at(0x420356b2);
    set(ax, slot(8));
    at(0x420356b5);
    test(ax);
    at(0x420356b7);
    if (zero())
        goto result;
    at(0x420356b9);
    write_from(ax, 0, cx);
result:
    at(0x420356bb);
    set(ax, slot(0u - 4));
restore:
    at(0x420356be);
    pop(si);
finish:
    at(0x420356bf);
    pop(di);
    at(0x420356c0);
    pop(bx);
    at(0x420356c1);
    leave();
    at(0x420356c2);
    ret(call);
}
} // namespace fc::text_detail
