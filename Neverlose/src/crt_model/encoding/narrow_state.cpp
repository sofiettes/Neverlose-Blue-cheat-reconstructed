#include "names.hpp"

namespace fc::text_detail {
namespace {
void double_index(const Integer& m, R index) {
    const U value = m.reg(index);
    m.set(index, value + value);
    m.arithmetic(value, value, value + value, true);
}

U category_slot(const Integer& m, R index, U offset) {
    const auto base = m.cpu.reg(di), scaled = m.cpu.reg(index);
    const U table = base.read(), position = scaled.read();
    return table + position * 8 + offset;
}

void push_element(const Integer& m, R base, R index, U scale, U offset) {
    const auto top = m.cpu.reg(sp), first = m.cpu.reg(base), second = m.cpu.reg(index);
    const U before = top.read(), start = first.read(), position = second.read();
    m.cpu.push_word_with_captured_esp(before, m.load(start + position * scale + offset));
}

void publish_field(const Integer& m, U offset, R source) {
    const auto input = m.cpu.reg(source);
    const U address = category_slot(m, cx, offset);
    m.store(address, input.read());
}

void test_policy(const Integer& m) {
    const auto base = m.cpu.reg(dx), mask = m.cpu.reg(ax);
    const U address = base.read() + 0x350, value = mask.read();
    m.logical(m.load(address) & value);
}
} // namespace

void NameEngine::narrow_set(const Call& call) const {
    prologue(0x4203347c);
    at(0x42033481);
    push(cx);
    at(0x42033482);
    compare(slot(12), 0);
    at(0x42033486);
    if (!zero())
        goto convert;
    at(0x42033488);
    immediate(0);
    at(0x4203348a);
    push_slot(8);
    child(0x4203348d, 0x4203e1fa);
    at(0x42033492);
    pop(cx);
    at(0x42033493);
    pop(cx);
    at(0x42033494);
    leave();
    at(0x42033495);
    ret(call);
    return;

convert:
    at(0x42033496);
    push(si);
    at(0x42033497);
    push(di);
    at(0x42033498);
    immediate(0x7fffffff);
    at(0x4203349d);
    push_slot(12);
    at(0x420334a0);
    clear(di);
    at(0x420334a2);
    set(ax, reg(bp) - 4);
    at(0x420334a5);
    push(di);
    at(0x420334a6);
    push(di);
    at(0x420334a7);
    push(ax);
    child(0x420334a8, 0x4203249e);
    at(0x420334ad);
    add(sp, 20);
    at(0x420334b0);
    test(ax);
    at(0x420334b2);
    if (zero())
        goto allocate;
    at(0x420334b4);
    compare(reg(ax), 22);
    at(0x420334b7);
    if (zero())
        goto invalid;
    at(0x420334b9);
    compare(reg(ax), 34);
    at(0x420334bc);
    if (zero())
        goto invalid;
allocate:
    // The sizing pass also falls through here on errors other than 22/34.
    at(0x420334be);
    immediate(2);
    at(0x420334c0);
    push_slot(0u - 4);
    LocaleEngine::runtime(0x420334c3, 0x42040c56);
    at(0x420334c8);
    copy(si, ax);
    at(0x420334ca);
    pop(cx);
    at(0x420334cb);
    pop(cx);
    at(0x420334cc);
    test(si);
    at(0x420334ce);
    if (zero())
        goto release;
    at(0x420334d0);
    immediate(0u - 1);
    at(0x420334d2);
    push_slot(12);
    at(0x420334d5);
    push_slot(0u - 4);
    at(0x420334d8);
    push(si);
    at(0x420334d9);
    push(di);
    child(0x420334da, 0x4203249e);
    at(0x420334df);
    add(sp, 20);
    at(0x420334e2);
    test(ax);
    at(0x420334e4);
    if (zero())
        goto apply;
    at(0x420334e6);
    compare(reg(ax), 22);
    at(0x420334e9);
    if (zero())
        goto invalid;
    at(0x420334eb);
    compare(reg(ax), 34);
    at(0x420334ee);
    if (zero())
        goto invalid;
    at(0x420334f0);
    goto release;
apply:
    at(0x420334f2);
    push(si);
    at(0x420334f3);
    push_slot(8);
    child(0x420334f6, 0x4203e1fa);
    at(0x420334fb);
    pop(cx);
    at(0x420334fc);
    pop(cx);
    at(0x420334fd);
    copy(di, ax);
release:
    at(0x420334ff);
    push(si);
    runtime(0x42033500, 0x4203d838);
    at(0x42033505);
    pop(cx);
    at(0x42033506);
    copy(ax, di);
    at(0x42033508);
    pop(di);
    at(0x42033509);
    pop(si);
    at(0x4203350a);
    leave();
    at(0x4203350b);
    ret(call);
    return;
invalid:
    at(0x4203350c);
    push(di);
    at(0x4203350d);
    push(di);
    at(0x4203350e);
    push(di);
    at(0x4203350f);
    push(di);
    at(0x42033510);
    push(di);
    terminal(0x42033511, 0x42033516);
}

void NameEngine::narrow_publish(const Call& call) const {
    prologue(0x42033517);
    at(0x4203351c);
    sub(sp, 16);
    at(0x4203351f);
    push(bx);
    at(0x42033520);
    push(si);
    at(0x42033521);
    copy(si, cx);
    at(0x42033523);
    push(di);
    at(0x42033524);
    set(ax, load(reg(si) + 4));
    at(0x42033527);
    push_data(ax, 0);
    at(0x42033529);
    set(ax, load(reg(si)));
    at(0x4203352b);
    push_data(ax, 0);
    child(0x4203352d, 0x4203347c);
    at(0x42033532);
    copy(di, ax);
    at(0x42033534);
    pop(cx);
    at(0x42033535);
    pop(cx);
    at(0x42033536);
    test(di);
    at(0x42033538);
    if (zero())
        goto fail;
    runtime(0x4203353a, 0x4203dac4);
    at(0x4203353f);
    save(0u - 8, ax);
    at(0x42033542);
    clear(bx);
    at(0x42033544);
    set(cx, load(reg(ax) + 0x4c));
    at(0x42033547);
    save(0u - 16, cx);
    at(0x4203354a);
    set(cx, load(reg(ax) + 0x48));
    at(0x4203354d);
    set(ax, reg(bp) - 16);
    at(0x42033550);
    push(ax);
    at(0x42033551);
    push(bx);
    at(0x42033552);
    push(di);
    at(0x42033553);
    push(bx);
    at(0x42033554);
    set(ax, reg(bp) - 4);
    at(0x42033557);
    save(0u - 12, cx);
    at(0x4203355a);
    push(bx);
    at(0x4203355b);
    push(ax);
    at(0x4203355c);
    save(0u - 4, bx);
    child(0x4203355f, 0x42035309);
    at(0x42033564);
    add(sp, 24);
    at(0x42033567);
    test(ax);
    at(0x42033569);
    if (zero())
        goto allocate;
    at(0x4203356b);
    compare(reg(ax), 22);
    at(0x4203356e);
    if (zero())
        goto invalid;
    at(0x42033574);
    compare(reg(ax), 34);
    at(0x42033577);
    if (zero())
        goto invalid;
fail:
    at(0x4203357d);
    clear(ax);
finish:
    at(0x4203357f);
    pop(di);
    at(0x42033580);
    pop(si);
    at(0x42033581);
    pop(bx);
    at(0x42033582);
    leave();
    at(0x42033583);
    ret(call);
    return;

allocate:
    at(0x42033584);
    set(ax, slot(0u - 4));
    at(0x42033587);
    add(ax, 4);
    at(0x4203358a);
    push(ax);
    runtime(0x4203358b, 0x4203d872);
    at(0x42033590);
    copy(bx, ax);
    at(0x42033592);
    pop(cx);
    at(0x42033593);
    test(bx);
    at(0x42033595);
    if (zero())
        goto fail;
    at(0x42033597);
    set(cx, reg(bp) - 16);
    at(0x4203359a);
    push(cx);
    at(0x4203359b);
    immediate(0u - 1);
    at(0x4203359d);
    push(di);
    at(0x4203359e);
    push_slot(0u - 4);
    at(0x420335a1);
    set(ax, reg(bx) + 4);
    at(0x420335a4);
    push(ax);
    at(0x420335a5);
    immediate(0);
    child(0x420335a7, 0x42035309);
    at(0x420335ac);
    add(sp, 24);
    at(0x420335af);
    test(ax);
    at(0x420335b1);
    if (zero())
        goto replace;
    at(0x420335b3);
    compare(reg(ax), 22);
    at(0x420335b6);
    if (zero())
        goto reset_error;
    at(0x420335bc);
    compare(reg(ax), 34);
    at(0x420335bf);
    if (zero())
        goto reset_error;
    at(0x420335c5);
    push(bx);
    runtime(0x420335c6, 0x4203d838);
    at(0x420335cb);
    pop(cx);
    at(0x420335cc);
    goto fail;

replace:
    // The first decrement branches on XADD's result flags. The second
    // decrements the returned old count in ECX before testing for zero.
    at(0x420335ce);
    set(ax, load(reg(si)));
    at(0x420335d0);
    set(cx, full);
    logical(full);
    at(0x420335d3);
    set(di, slot(0u - 16));
    at(0x420335d6);
    set(ax, load(reg(ax)));
    at(0x420335d8);
    double_index(*this, ax);
    at(0x420335da);
    set(dx, load(category_slot(*this, ax, 0x24)));
    at(0x420335de);
    test(dx);
    at(0x420335e0);
    if (zero())
        goto policy;
    at(0x420335e2);
    copy(ax, cx);
    at(0x420335e4);
    locked_xadd(reg(dx), ax);
    at(0x420335e8);
    if (!zero())
        goto policy;
    at(0x420335ea);
    set(ax, load(reg(si)));
    at(0x420335ec);
    set(ax, load(reg(ax)));
    at(0x420335ee);
    double_index(*this, ax);
    at(0x420335f0);
    push_element(*this, di, ax, 8, 0x24);
    runtime(0x420335f4, 0x4203d838);
    at(0x420335f9);
    set(ax, load(reg(si)));
    at(0x420335fb);
    pop(cx);
    at(0x420335fc);
    set(ax, load(reg(ax)));
    at(0x420335fe);
    double_index(*this, ax);
    at(0x42033600);
    and_data(category_slot(*this, ax, 0x24), 0);
    at(0x42033605);
    set(cx, full);
    logical(full);
policy:
    at(0x42033608);
    set(dx, slot(0u - 8));
    at(0x4203360b);
    set(ax, load(0x424ae8b0));
    at(0x42033610);
    test_policy(*this);
    at(0x42033616);
    if (!zero())
        goto install;
    at(0x42033618);
    set(ax, load(reg(si)));
    at(0x4203361a);
    set(ax, load(reg(ax)));
    at(0x4203361c);
    double_index(*this, ax);
    at(0x4203361e);
    set(ax, load(category_slot(*this, ax, 0x24)));
    at(0x42033622);
    test(ax);
    at(0x42033624);
    if (zero())
        goto install;
    at(0x42033626);
    locked_xadd(reg(ax), cx);
    at(0x4203362a);
    sub(cx, 1, true);
    at(0x4203362b);
    if (!zero())
        goto install;
    at(0x4203362d);
    set(ax, load(reg(si)));
    at(0x4203362f);
    set(ax, load(reg(ax)));
    at(0x42033631);
    double_index(*this, ax);
    at(0x42033633);
    push_element(*this, di, ax, 8, 0x24);
    runtime(0x42033637, 0x4203d838);
    at(0x4203363c);
    set(ax, load(reg(si)));
    at(0x4203363e);
    pop(cx);
    at(0x4203363f);
    set(ax, load(reg(ax)));
    at(0x42033641);
    double_index(*this, ax);
    at(0x42033643);
    and_data(category_slot(*this, ax, 0x24), 0);
install:
    // The category index is reloaded independently for the reference
    // cell and for the pointer to the bytes just past its count.
    at(0x42033648);
    set(cx, load(reg(di) + 12));
    at(0x4203364b);
    set(ax, reg(bx) + 4);
    at(0x4203364e);
    write_from(bx, 0, cx);
    at(0x42033650);
    set(cx, load(reg(si)));
    at(0x42033652);
    set(cx, load(reg(cx)));
    at(0x42033654);
    double_index(*this, cx);
    at(0x42033656);
    publish_field(*this, 0x24, bx);
    at(0x4203365a);
    set(cx, load(reg(si)));
    at(0x4203365c);
    set(cx, load(reg(cx)));
    at(0x4203365e);
    double_index(*this, cx);
    at(0x42033660);
    publish_field(*this, 0x1c, ax);
    at(0x42033664);
    goto finish;
reset_error:
    at(0x42033669);
    clear(bx);
invalid:
    at(0x4203366b);
    push(bx);
    at(0x4203366c);
    push(bx);
    at(0x4203366d);
    push(bx);
    at(0x4203366e);
    push(bx);
    at(0x4203366f);
    push(bx);
    terminal(0x42033670, 0x42033675);
}
} // namespace fc::text_detail
