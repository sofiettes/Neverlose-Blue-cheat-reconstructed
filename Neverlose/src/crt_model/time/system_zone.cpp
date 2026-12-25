#include "names.hpp"

namespace fc::text_detail {
namespace {
void minutes_to_seconds(const Integer& m, R dst, U raw) {
    const auto minutes = std::bit_cast<std::int32_t>(raw);
    const auto product = std::int64_t(minutes) * 60;
    const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
    m.set(dst, U(product));
    m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | sf | zf});
}

// Resolve SI from the supplied call before the checked data read.
void compare_standard_month(const NameEngine& m) {
    const U prior = m.word(si);
    m.cmp16(m.load(0x4252885e, 2), prior);
}
} // namespace

void NameEngine::system_name(const Call& call) const {
    prologue(0x4204040e);
    at(0x42040413);
    immediate(0x20);
    at(0x42040415);
    push_slot(8);
    at(0x42040418);
    immediate(0x40);
    at(0x4204041a);
    push_slot(0xc);
    child(0x4204041d, 0x4204d88d);
    at(0x42040422);
    add(sp, 0x10);
    at(0x42040425);
    test(ax);
    at(0x42040427);
    if (!zero())
        goto bad_name;
    // The UTF-16 copy is bounded to 32 units. Conversion reads the
    // original source as a terminated string, even if the copy was short.
    at(0x42040429);
    push(ax);
    at(0x4204042a);
    push(ax);
    at(0x4204042b);
    immediate(0x40);
    at(0x4204042d);
    push_slot(0x10);
    at(0x42040430);
    immediate(0xffffffffu);
    at(0x42040432);
    push_slot(8);
    at(0x42040435);
    push(ax);
    at(0x42040436);
    push_slot(0x14);
    child(0x42040439, 0x4203d982);
    at(0x4204043e);
    add(sp, 0x20);
    at(0x42040441);
    pop(bp);
    at(0x42040442);
    ret(call);
    return;
bad_name:
    at(0x42040443);
    clear(ax);
    at(0x42040445);
    push(ax);
    at(0x42040446);
    push(ax);
    at(0x42040447);
    push(ax);
    at(0x42040448);
    push(ax);
    at(0x42040449);
    push(ax);
    terminal(0x4204044a, 0x4204044f);
}

void NameEngine::system_zone(const Call& call) const {
    prologue(0x42040450);
    at(0x42040455);
    sub(sp, 0xc);
    at(0x42040458);
    push(bx);
    at(0x42040459);
    push(si);
    at(0x4204045a);
    push(di);
    child(0x4204045b, 0x42040221);
    at(0x42040460);
    copy(di, ax);
    child(0x42040462, 0x420402ab);
    at(0x42040467);
    copy(bx, ax);
    // Keep all three current values for publication if the query fails.
    at(0x42040469);
    clear(si);
    at(0x4204046b);
    set(ax, reg(bp) - 4);
    at(0x4204046e);
    save(0u - 4, si);
    at(0x42040471);
    push(ax);
    at(0x42040472);
    save(0u - 8, si);
    at(0x42040475);
    save(0u - 0xc, si);
    child(0x42040478, 0x4204027f);
    at(0x4204047d);
    pop(cx);
    at(0x4204047e);
    test(ax);
    at(0x42040480);
    if (!zero())
        goto report_error;
    at(0x42040486);
    set(ax, reg(bp) - 8);
    at(0x42040489);
    push(ax);
    child(0x4204048a, 0x42040227);
    at(0x4204048f);
    pop(cx);
    at(0x42040490);
    test(ax);
    at(0x42040492);
    if (!zero())
        goto report_error;
    at(0x42040498);
    set(ax, reg(bp) - 0xc);
    at(0x4204049b);
    push(ax);
    child(0x4204049c, 0x42040253);
    at(0x420404a1);
    pop(cx);
    at(0x420404a2);
    test(ax);
    at(0x420404a4);
    if (!zero())
        goto report_error;
    // Reuse the release argument for the supplied query. Its callee
    // removes that stack word, including on the failed-query path.
    at(0x420404aa);
    push_absolute(0x425288c4);
    runtime(0x420404b0, 0x4203d838);
    at(0x420404b5);
    store(0x425288c4, reg(si));
    at(0x420404bb);
    store(reg(sp), 0x42528818, 4, true);
    indirect(0x420404c2, 0x421b8e50);
    at(0x420404c8);
    compare(reg(ax), 0xffffffffu);
    at(0x420404cb);
    if (zero())
        goto publish;
    at(0x420404d1);
    minutes_to_seconds(*this, dx, load(0x42528818));
    at(0x420404d8);
    clear(cx);
    at(0x420404da);
    add(cx, 1, true);
    at(0x420404db);
    compare_standard_month(*this);
    at(0x420404e2);
    set(si, load(0x4252886c));
    at(0x420404e8);
    store(0x42528810, reg(cx));
    at(0x420404ee);
    save(0u - 4, dx);
    at(0x420404f1);
    if (zero())
        goto daylight_month;
    at(0x420404f3);
    minutes_to_seconds(*this, ax, reg(si));
    at(0x420404f6);
    add(ax, reg(dx));
    at(0x420404f8);
    save(0u - 4, ax);
daylight_month:
    // The daylight adjustment subtracts the standard bias even when
    // the standard month was zero and the offset skipped that bias.
    at(0x420404fb);
    cmp16(load(0x425288b2, 2), 0);
    at(0x42040503);
    if (zero())
        goto no_daylight;
    at(0x42040505);
    set(ax, load(0x425288c0));
    at(0x4204050a);
    test(ax);
    at(0x4204050c);
    if (zero())
        goto no_daylight;
    at(0x4204050e);
    sub(ax, reg(si));
    at(0x42040510);
    minutes_to_seconds(*this, ax, reg(ax));
    at(0x42040513);
    goto names;
no_daylight:
    at(0x42040515);
    clear(ax);
    at(0x42040517);
    clear(cx);
names:
    at(0x42040519);
    set(si, 0x80);
    at(0x4204051e);
    save(0u - 8, cx);
    at(0x42040521);
    push(si);
    at(0x42040522);
    save(0u - 0xc, ax);
    at(0x42040525);
    immediate(0);
    at(0x42040527);
    push_data(bx, 0);
    child(0x42040529, 0x4200cf20);
    at(0x4204052e);
    push(si);
    at(0x4204052f);
    clear(si);
    at(0x42040531);
    push(si);
    at(0x42040532);
    push_data(bx, 4);
    child(0x42040535, 0x4200cf20);
    at(0x4204053a);
    immediate(0x40);
    at(0x4204053c);
    push(si);
    at(0x4204053d);
    push_data(di, 0);
    child(0x4204053f, 0x4200cf20);
    at(0x42040544);
    immediate(0x40);
    at(0x42040546);
    push(si);
    at(0x42040547);
    push_data(di, 4);
    child(0x4204054a, 0x4200cf20);
    child(0x4204054f, 0x4200f9a4);
    at(0x42040554);
    copy(si, ax);
    at(0x42040556);
    push(si);
    at(0x42040557);
    push_data(di, 0);
    at(0x42040559);
    push_data(bx, 0);
    at(0x4204055b);
    immediate(0x4252881c);
    child(0x42040560, 0x4204040e);
    at(0x42040565);
    add(sp, 0x40);
    at(0x42040568);
    push(si);
    at(0x42040569);
    push_data(di, 4);
    at(0x4204056c);
    push_data(bx, 4);
    at(0x4204056f);
    immediate(0x42528870);
    child(0x42040574, 0x4204040e);
    at(0x42040579);
    add(sp, 0x10);
publish:
    at(0x4204057c);
    set(si, slot(0u - 4));
    child(0x4204057f, 0x4204021b);
    at(0x42040584);
    write_from(ax, 0, si);
    at(0x42040586);
    set(si, slot(0u - 8));
    child(0x42040589, 0x4204020f);
    at(0x4204058e);
    write_from(ax, 0, si);
    at(0x42040590);
    set(si, slot(0u - 0xc));
    child(0x42040593, 0x42040215);
    at(0x42040598);
    pop(di);
    at(0x42040599);
    write_from(ax, 0, si);
    at(0x4204059b);
    pop(si);
    at(0x4204059c);
    pop(bx);
    at(0x4204059d);
    leave();
    at(0x4204059e);
    ret(call);
    return;
report_error:
    at(0x4204059f);
    push(si);
    at(0x420405a0);
    push(si);
    at(0x420405a1);
    push(si);
    at(0x420405a2);
    push(si);
    at(0x420405a3);
    push(si);
    terminal(0x420405a4, 0x420405a9);
}
} // namespace fc::text_detail
