#include "names.hpp"

namespace fc::text_detail {
namespace {
void transition_product(const Integer& m, R dst, U raw, std::int32_t factor) {
    const auto value = std::bit_cast<std::int32_t>(raw);
    const auto product = std::int64_t(value) * factor;
    const bool overflow = product != std::bit_cast<std::int32_t>(U(product));
    m.set(dst, U(product));
    m.flags.apply({cf | of, overflow ? cf | of : 0u, pf | af | sf | zf});
}

// The weekday uses the signed remainder of EDX:EAX divided by ECX.
// Reject a divide fault before modifying either result or the flags.
void transition_divide(const Integer& m) {
    const auto high = m.cpu.reg(dx), low_word = m.cpu.reg(ax), source = m.cpu.reg(cx);
    const U hi = high.read(), lo = low_word.read(), raw = source.read();
    const auto bits = (std::uint64_t(hi) << 32) | lo;
    const auto dividend = std::bit_cast<std::int64_t>(bits);
    const auto divisor = std::bit_cast<std::int32_t>(raw);
    if (!divisor || (bits == 0x8000000000000000ull && divisor == -1))
        throw Reject("invalid signed weekday division");
    const auto quotient = dividend / divisor;
    if (quotient < -2147483648ll || quotient > 2147483647ll)
        throw Reject("weekday quotient outside signed 32-bit range");
    m.set(ax, U(quotient));
    m.set(dx, U(dividend % divisor));
    m.flags.apply({0, 0, all});
}

void transition_add_slot(const Integer& m, R dst, U offset) {
    const auto left = m.cpu.reg(dst), frame = m.cpu.reg(bp);
    const U a = left.read(), address = frame.read() + offset, b = m.load(address, 4, true);
    m.set(dst, a + b);
    m.arithmetic(a, b, a + b, true);
}

void transition_compare_slot(const Integer& m, R src, U offset) {
    const auto left = m.cpu.reg(src), frame = m.cpu.reg(bp);
    const U a = left.read(), address = frame.read() + offset;
    m.compare(a, m.load(address, 4, true));
}

// INC and DEC preserve carry and only change the remaining flags after
// the checked store succeeds.
void transition_adjust_day(const Integer& m, bool increase) {
    const U old = m.load(0x424ae340);
    const U day = increase ? old + 1 : old - 1;
    m.store(0x424ae340, day);
    m.arithmetic(old, 1, day, increase, true);
}
} // namespace

void NameEngine::transition(const Call& call) const {
    prologue(0x420408f9);
    at(0x420408fe);
    push(cx);
    at(0x420408ff);
    push(cx);
    at(0x42040900);
    clear_local(0u - 8);
    at(0x42040904);
    push(bx);
    at(0x42040905);
    set(bx, slot(0x10));
    at(0x42040908);
    push(si);
    at(0x42040909);
    push(bx);
    child(0x4204090a, 0x4200dc01);
    at(0x4204090f);
    compare(slot(0xc), 1);
    at(0x42040913);
    set(si, slot(0x14));
    at(0x42040916);
    pop(cx);
    at(0x42040917);
    save(0u - 1, ax, 1);
    at(0x4204091a);
    if (!zero())
        goto fixed_date;

    // Relative dates select the first day of this month, then move to
    // the requested occurrence of a weekday.
    at(0x4204091c);
    set(bx, reg(si) * 4 + 0x421660d0);
    at(0x42040923);
    push(di);
    at(0x42040924);
    set(di, reg(si) * 4 + 0x42166104);
    at(0x4204092b);
    logical(low(ax), 8);
    at(0x4204092d);
    if (zero())
        goto common_month;
    at(0x4204092f);
    set(si, load(reg(di) - 4));
    at(0x42040932);
    goto first_day;
common_month:
    at(0x42040934);
    set(si, load(reg(bx) - 4));
first_day:
    at(0x42040937);
    push_slot(0x10);
    at(0x4204093a);
    add(si, 1, true);
    child(0x4204093b, 0x42028632);
    at(0x42040940);
    pop(cx);
    at(0x42040941);
    transition_product(*this, cx, slot(0x10), 365);
    at(0x42040948);
    add(ax, reg(si));
    at(0x4204094a);
    immediate(7);
    at(0x4204094c);
    add(cx, 0xffff9c36u);
    at(0x42040952);
    add(ax, reg(cx));
    at(0x42040954);
    pop(cx);
    at(0x42040955);
    set(dx, 0u - (reg(ax) >> 31));
    at(0x42040956);
    transition_divide(*this);
    at(0x42040958);
    transition_product(*this, cx, slot(0x18), 7);
    at(0x4204095c);
    sub(cx, reg(dx));
    at(0x4204095e);
    add(si, reg(cx));
    at(0x42040960);
    transition_add_slot(*this, si, 0x1c);
    at(0x42040963);
    transition_compare_slot(*this, dx, 0x1c);
    at(0x42040966);
    if (!signed_le())
        goto choose_month_end;
    at(0x42040968);
    add(si, 0u - 7);
choose_month_end:
    at(0x4204096b);
    cmp_byte(slot(0u - 1, 1));
    at(0x4204096f);
    if (!zero())
        goto month_end;
    at(0x42040971);
    copy(di, bx);
month_end:
    // Week five means the final occurrence, even in a four-week month.
    at(0x42040973);
    compare(slot(0x18), 5);
    at(0x42040977);
    set(ax, load(reg(di)));
    at(0x42040979);
    set(bx, slot(0x10));
    at(0x4204097c);
    pop(di);
    at(0x4204097d);
    if (!zero())
        goto clock_time;
    at(0x4204097f);
    compare(reg(si), reg(ax));
    at(0x42040981);
    if (signed_le())
        goto clock_time;
    at(0x42040983);
    sub(si, 7);
    at(0x42040986);
    goto clock_time;

fixed_date:
    at(0x42040988);
    logical(low(ax), 8);
    at(0x4204098a);
    if (zero())
        goto common_date;
    at(0x4204098c);
    set(si, load(reg(si) * 4 + 0x42166100));
    at(0x42040993);
    goto month_day;
common_date:
    at(0x42040995);
    set(si, load(reg(si) * 4 + 0x421660cc));
month_day:
    at(0x4204099c);
    transition_add_slot(*this, si, 0x20);

clock_time:
    at(0x4204099f);
    transition_product(*this, ax, slot(0x24), 60);
    at(0x420409a3);
    transition_add_slot(*this, ax, 0x28);
    at(0x420409a6);
    transition_product(*this, ax, reg(ax), 60);
    at(0x420409a9);
    transition_add_slot(*this, ax, 0x2c);
    at(0x420409ac);
    transition_product(*this, cx, reg(ax), 1000);
    at(0x420409b2);
    set(ax, slot(0x30));
    at(0x420409b5);
    add(ax, reg(cx));
    at(0x420409b7);
    compare(slot(8), 0);
    at(0x420409bb);
    if (!zero())
        goto end_transition;
    at(0x420409bd);
    store(0x424ae334, reg(si));
    at(0x420409c3);
    store(0x424ae338, reg(ax));
    at(0x420409c8);
    store(0x424ae330, reg(bx));
finish:
    at(0x420409ce);
    pop(si);
    at(0x420409cf);
    pop(bx);
    at(0x420409d0);
    leave();
    at(0x420409d1);
    ret(call);
    return;

end_transition:
    // Publish the unadjusted time first. Reload it after the bias getter
    // and correct a midnight crossing by at most one day.
    at(0x420409d2);
    store(0x424ae344, reg(ax));
    at(0x420409d7);
    set(ax, reg(bp) - 8);
    at(0x420409da);
    push(ax);
    at(0x420409db);
    store(0x424ae340, reg(si));
    child(0x420409e1, 0x42040253);
    at(0x420409e6);
    pop(cx);
    at(0x420409e7);
    test(ax);
    at(0x420409e9);
    if (!zero())
        goto report_error;
    at(0x420409eb);
    transition_product(*this, cx, slot(0u - 8), 1000);
    at(0x420409f2);
    set(ax, load(0x424ae344));
    at(0x420409f7);
    add(ax, reg(cx));
    at(0x420409f9);
    store(0x424ae344, reg(ax));
    at(0x420409fe);
    if (flags.read(sf) & sf) {
        at(0x42040a00);
        add(ax, 0x5265c00);
        at(0x42040a05);
        transition_adjust_day(*this, false);
        at(0x42040a0b);
        goto correction;
    }
    at(0x42040a0d);
    compare(reg(ax), 0x5265c00);
    at(0x42040a12);
    if (bool(flags.read(sf) & sf) != bool(flags.read(of) & of))
        goto end_year;
    at(0x42040a14);
    add(ax, 0xfad9a400u);
    at(0x42040a19);
    transition_adjust_day(*this, true);
correction:
    at(0x42040a1f);
    store(0x424ae344, reg(ax));
end_year:
    at(0x42040a24);
    store(0x424ae33c, reg(bx));
    at(0x42040a2a);
    goto finish;
report_error:
    at(0x42040a2c);
    immediate(0);
    at(0x42040a2e);
    immediate(0);
    at(0x42040a30);
    immediate(0);
    at(0x42040a32);
    immediate(0);
    at(0x42040a34);
    immediate(0);
    terminal(0x42040a36, 0x42040a3b);
}
} // namespace fc::text_detail
