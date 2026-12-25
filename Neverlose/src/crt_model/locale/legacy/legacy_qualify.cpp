#include "names.hpp"

namespace fc::text_detail {
namespace {
void xor_frame(const Integer& m, R dst) {
    const auto left = m.cpu.reg(dst), right = m.cpu.reg(bp);
    const U result = left.read() ^ right.read();
    m.set(dst, result);
    m.logical(result);
}

// The ordinary CRT calling convention has DF clear. The three STOSD
// instructions target the local record on the checked virtual stack.
void store_next(const Integer& m) {
    const auto destination = m.cpu.reg(di), source = m.cpu.reg(ax);
    const U address = destination.read();
    m.store(address, source.read(), 4, true);
    m.set(di, address + 4);
}
} // namespace

void NameEngine::legacy_qualify(const Call& call) const {
    prologue(0x4204e2f5);
    at(0x4204e2fa);
    sub(sp, 0x18);
    at(0x4204e2fd);
    set(ax, load(0x42262700));
    at(0x4204e302);
    xor_frame(*this, ax);
    at(0x4204e304);
    save(0u - 4, ax);
    at(0x4204e307);
    set(ax, slot(12));
    at(0x4204e30a);
    push(bx);
    at(0x4204e30b);
    set(bx, slot(16));
    at(0x4204e30e);
    push(si);
    at(0x4204e30f);
    set(si, slot(8));
    at(0x4204e312);
    push(di);
    at(0x4204e313);
    save(0u - 0x18, ax);

    // Keep the first thread's scratch pointer while publishing the local
    // status and two locale IDs through a second thread lookup.
    runtime(0x4204e316, 0x4203dac4);
    at(0x4204e31b);
    add(ax, 0x50);
    at(0x4204e31e);
    set(di, reg(bp) - 0x10);
    at(0x4204e321);
    save(0u - 0x14, ax);
    at(0x4204e324);
    clear(ax);
    at(0x4204e326);
    store_next(*this);
    at(0x4204e327);
    store_next(*this);
    at(0x4204e328);
    store_next(*this);
    runtime(0x4204e329, 0x4203dac4);
    at(0x4204e32e);
    set(cx, reg(bp) - 0x10);
    at(0x4204e331);
    clear(dx);
    at(0x4204e333);
    write_from(ax, 0x34c, cx);
    at(0x4204e339);
    set(cx, reg(si) + 0x80);
    at(0x4204e33f);
    set(ax, slot(0u - 0x14));
    at(0x4204e342);
    write_from(ax, 0, si);
    at(0x4204e344);
    set(di, reg(ax) + 4);
    at(0x4204e347);
    write_from(di, 0, cx);
    at(0x4204e349);
    test(cx);
    at(0x4204e34b);
    if (zero())
        goto language;
    at(0x4204e34d);
    compare_unit(cx, 0, dx, true);
    at(0x4204e350);
    if (zero())
        goto language;
    at(0x4204e352);
    set(ax, load(0x4216b11c));
    at(0x4204e357);
    push(di);
    at(0x4204e358);
    sub(ax, 1, true);
    at(0x4204e359);
    push(ax);
    at(0x4204e35a);
    immediate(0x4216b008);
    child(0x4204e35f, 0x4204e4e5);
    at(0x4204e364);
    set(ax, slot(0u - 0x14));
    at(0x4204e367);
    add(sp, 12);
    at(0x4204e36a);
    clear(dx);
language:
    at(0x4204e36c);
    save(0u - 0x10, dx);
    at(0x4204e36f);
    set(ax, load(reg(ax)));
    at(0x4204e371);
    test(ax);
    at(0x4204e373);
    if (zero())
        goto country;
    at(0x4204e375);
    compare_unit(ax, 0, dx, true);
    at(0x4204e378);
    if (zero())
        goto country;
    at(0x4204e37a);
    set(ax, load(reg(di)));
    at(0x4204e37c);
    test(ax);
    at(0x4204e37e);
    if (zero())
        goto language_only;
    at(0x4204e380);
    compare_unit(ax, 0, dx, true);
    at(0x4204e383);
    if (zero())
        goto language_only;
    at(0x4204e385);
    set(ax, reg(bp) - 0x10);
    at(0x4204e388);
    push(ax);
    child(0x4204e389, 0x4204e546);
    at(0x4204e38e);
    goto first_result;
language_only:
    at(0x4204e390);
    set(ax, reg(bp) - 0x10);
    at(0x4204e393);
    push(ax);
    child(0x4204e394, 0x4204e834);
first_result:
    at(0x4204e399);
    compare(slot(0u - 0x10), 0);
    at(0x4204e39d);
    pop(cx);
    at(0x4204e39e);
    if (!zero())
        goto status;

    // A failed language lookup permits one alias substitution and retry.
    at(0x4204e3a0);
    set(ax, load(0x4216b004));
    at(0x4204e3a5);
    push_slot(0u - 0x14);
    at(0x4204e3a8);
    sub(ax, 1, true);
    at(0x4204e3a9);
    push(ax);
    at(0x4204e3aa);
    immediate(0x4216acf8);
    child(0x4204e3af, 0x4204e4e5);
    at(0x4204e3b4);
    add(sp, 12);
    at(0x4204e3b7);
    logical(low(ax), 8);
    at(0x4204e3b9);
    if (zero())
        goto status;
    at(0x4204e3bb);
    set(ax, load(reg(di)));
    at(0x4204e3bd);
    clear(di);
    at(0x4204e3bf);
    test(ax);
    at(0x4204e3c1);
    if (zero())
        goto retry_language;
    at(0x4204e3c3);
    compare_unit(ax, 0, di, true);
    at(0x4204e3c6);
    if (zero())
        goto retry_language;
    at(0x4204e3c8);
    set(ax, reg(bp) - 0x10);
    at(0x4204e3cb);
    push(ax);
    child(0x4204e3cc, 0x4204e546);
retry_done:
    at(0x4204e3d1);
    pop(cx);
    at(0x4204e3d2);
    goto validate;
retry_language:
    at(0x4204e3d4);
    set(ax, reg(bp) - 0x10);
    at(0x4204e3d7);
    push(ax);
    child(0x4204e3d8, 0x4204e834);
    at(0x4204e3dd);
    goto retry_done;
country:
    at(0x4204e3df);
    set(ax, load(reg(di)));
    at(0x4204e3e1);
    test(ax);
    at(0x4204e3e3);
    if (zero())
        goto default_id;
    at(0x4204e3e5);
    compare_unit(ax, 0, dx, true);
    at(0x4204e3e8);
    if (zero())
        goto default_id;
    at(0x4204e3ea);
    set(ax, reg(bp) - 0x10);
    at(0x4204e3ed);
    push(ax);
    child(0x4204e3ee, 0x4204e968);
    at(0x4204e3f3);
    pop(cx);
    at(0x4204e3f4);
    goto status;
default_id:
    at(0x4204e3f6);
    store(reg(bp) - 0x10, 0x104, 4, true);
    indirect(0x4204e3fd, 0x421b8e54);
    at(0x4204e403);
    save(0u - 8, ax);
    at(0x4204e406);
    save(0u - 12, ax);
status:
    at(0x4204e409);
    clear(di);
validate:
    at(0x4204e40b);
    compare(slot(0u - 0x10), 0);
    at(0x4204e40f);
    if (zero())
        goto fail;
    at(0x4204e415);
    set(ax, reg(bp) - 0x10);
    at(0x4204e418);
    push(ax);
    at(0x4204e419);
    set(ax, reg(si) + 0x100);
    at(0x4204e41f);
    negate(si);
    at(0x4204e421);
    borrow_mask(si);
    at(0x4204e423);
    set(si, reg(si) & reg(ax));
    logical(reg(si));
    at(0x4204e425);
    push(si);
    child(0x4204e426, 0x4204ea5a);
    at(0x4204e42b);
    copy(si, ax);
    at(0x4204e42d);
    pop(cx);
    at(0x4204e42e);
    pop(cx);
    at(0x4204e42f);
    test(si);
    at(0x4204e431);
    if (zero())
        goto fail;
    at(0x4204e437);
    set(cx, word(si));
    at(0x4204e43a);
    push(cx);
    indirect(0x4204e43b, 0x421b8eac);
    at(0x4204e441);
    test(ax);
    at(0x4204e443);
    if (zero())
        goto fail;
    at(0x4204e449);
    immediate(1);
    at(0x4204e44b);
    push_slot(0u - 12);
    indirect(0x4204e44e, 0x421b8eb0);
    at(0x4204e454);
    test(ax);
    at(0x4204e456);
    if (zero())
        goto fail;

    // Publish the code page before either name conversion. Only the two
    // field queries below branch on the provider's return value.
    at(0x4204e458);
    set(ax, slot(0u - 0x18));
    at(0x4204e45b);
    test(ax);
    at(0x4204e45d);
    if (!zero()) {
        at(0x4204e45f);
        write_from(ax, 0, si);
    }
    at(0x4204e461);
    set(ax, slot(0u - 0x14));
    at(0x4204e464);
    push(di);
    at(0x4204e465);
    immediate(0x55);
    at(0x4204e467);
    add(ax, 0x250);
    at(0x4204e46c);
    push(ax);
    at(0x4204e46d);
    push_slot(0u - 12);
    child(0x4204e470, 0x4203fd0a);
    at(0x4204e475);
    test(bx);
    at(0x4204e477);
    if (zero())
        goto success;
    at(0x4204e479);
    push(di);
    at(0x4204e47a);
    immediate(0x55);
    at(0x4204e47c);
    set(ax, reg(bx) + 0x120);
    at(0x4204e482);
    push(ax);
    at(0x4204e483);
    push_slot(0u - 12);
    child(0x4204e486, 0x4203fd0a);
    at(0x4204e48b);
    immediate(64);
    at(0x4204e48d);
    push(bx);
    at(0x4204e48e);
    immediate(0x1001);
    at(0x4204e493);
    push_slot(0u - 12);
    indirect(0x4204e496, 0x421b8df0);
    at(0x4204e49c);
    test(ax);
    at(0x4204e49e);
    if (zero())
        goto fail;
    at(0x4204e4a0);
    immediate(64);
    at(0x4204e4a2);
    set(ax, reg(bx) + 0x80);
    at(0x4204e4a8);
    push(ax);
    at(0x4204e4a9);
    immediate(0x1002);
    at(0x4204e4ae);
    push_slot(0u - 8);
    indirect(0x4204e4b1, 0x421b8df0);
    at(0x4204e4b7);
    test(ax);
    at(0x4204e4b9);
    if (zero())
        goto fail;
    at(0x4204e4bb);
    immediate(10);
    at(0x4204e4bd);
    immediate(16);
    at(0x4204e4bf);
    set(cx, reg(bx) + 0x100);
    at(0x4204e4c5);
    push(cx);
    at(0x4204e4c6);
    push(si);
    child(0x4204e4c7, 0x4204c0b0);
    at(0x4204e4cc);
    add(sp, 16);
success:
    at(0x4204e4cf);
    clear(ax);
    at(0x4204e4d1);
    add(ax, 1, true);
    at(0x4204e4d2);
    goto finish;
fail:
    at(0x4204e4d4);
    clear(ax);
finish:
    at(0x4204e4d6);
    set(cx, slot(0u - 4));
    at(0x4204e4d9);
    pop(di);
    at(0x4204e4da);
    pop(si);
    at(0x4204e4db);
    xor_frame(*this, cx);
    at(0x4204e4dd);
    pop(bx);
    runtime(0x4204e4de, 0x41da7c5c);
    at(0x4204e4e3);
    leave();
    at(0x4204e4e4);
    ret(call);
}

void NameEngine::legacy_alias(const Call& call) const {
    prologue(0x4204e4e5);
    at(0x4204e4ea);
    push(cx);
    at(0x4204e4eb);
    push(bx);
    at(0x4204e4ec);
    push(si);
    at(0x4204e4ed);
    set(si, slot(12));
    at(0x4204e4f0);
    push(di);
    at(0x4204e4f1);
    clear(di);
    at(0x4204e4f3);
    test(si);
    at(0x4204e4f5);
    if (flags.read(sf) & sf)
        goto miss;
    do {
        at(0x4204e4f7);
        set(ax, reg(di) + reg(si));
        at(0x4204e4fa);
        set(dx, (reg(ax) >> 31) ? full : 0u);
        at(0x4204e4fb);
        sub(ax, reg(dx));
        at(0x4204e4fd);
        copy(bx, ax);
        at(0x4204e4ff);
        set(ax, slot(8));
        at(0x4204e502);
        sar1(bx);
        at(0x4204e504);
        const auto product = std::int64_t(std::bit_cast<std::int32_t>(reg(bx))) * 12;
        const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
        set(cx, U(product));
        flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | zf | sf});
        at(0x4204e507);
        save(0u - 4, cx);
        at(0x4204e50a);
        const auto top = cpu.reg(sp), offset = cpu.reg(cx), base = cpu.reg(ax);
        const U before = top.read(), address = offset.read() + base.read();
        cpu.push_word_with_captured_esp(before, load(address));
        at(0x4204e50d);
        set(ax, slot(16));
        at(0x4204e510);
        push_data(ax, 0);
        child(0x4204e512, 0x4202de0b);
        at(0x4204e517);
        pop(cx);
        at(0x4204e518);
        pop(cx);
        at(0x4204e519);
        test(ax);
        at(0x4204e51b);
        if (zero())
            goto found;
        at(0x4204e51d);
        if (flags.read(sf) & sf) {
            at(0x4204e51f);
            set(si, reg(bx) - 1);
            at(0x4204e522);
        } else {
            at(0x4204e524);
            set(di, reg(bx) + 1);
        }
        at(0x4204e527);
        compare(reg(di), reg(si));
        at(0x4204e529);
    } while (signed_le());
miss:
    at(0x4204e52b);
    part(ax, 0, 8);
    logical(0, 8);
done:
    at(0x4204e52d);
    pop(di);
    at(0x4204e52e);
    pop(si);
    at(0x4204e52f);
    pop(bx);
    at(0x4204e530);
    leave();
    at(0x4204e531);
    ret(call);
    return;
found:
    at(0x4204e532);
    set(cx, slot(0u - 4));
    at(0x4204e535);
    set(ax, slot(8));
    at(0x4204e538);
    add(cx, 4);
    at(0x4204e53b);
    add(ax, reg(cx));
    at(0x4204e53d);
    set(cx, slot(16));
    at(0x4204e540);
    write_from(cx, 0, ax);
    at(0x4204e542);
    part(ax, 1, 8);
    at(0x4204e544);
    goto done;
}
} // namespace fc::text_detail
