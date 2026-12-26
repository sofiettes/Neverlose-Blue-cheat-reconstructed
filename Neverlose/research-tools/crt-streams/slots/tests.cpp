#include "slots.hpp"

#include <iostream>
#include <iterator>
#include <string>

namespace {
using namespace slots;
using Events = std::vector<Event>;

struct Case {
    Word number, path, mode, share;
    std::uint16_t path_first, mode_first;
    Word selected, result, primary, invalid;
};
#include "fixtures/cases.inc"

void check(bool valid, const char* message) {
    if (!valid)
        throw std::runtime_error(message);
}

Slot seed(Word value) {
    Slot slot{0xc0ffee01, {}, {}, 0xc0ffee02};
    Word marker = value;
    for (auto& field : slot.words) {
        field = marker;
        marker += 0x13572468u;
    }
    for (auto& field : slot.tail) {
        field = marker;
        marker ^= 0xaaaaaaaa;
    }
    return slot;
}

// Final bytes are checked separately from the order derived from the
// instruction stores. This catches accidental clearing of preserved fields.
Header allocated(const Header& old) {
    return {0, 0, 0, old[3], 0xffffffff, old[5], old[6], 0};
}
constexpr Header discarded{0, 0, 0, 0, 0xffffffff, 0, 0, 0};

Events allocation(Word stream) {
    Events result = {{Action::clear_output, 0, 0},
                     {Action::enter_table, 8, 0},
                     {Action::select, 8, stream},
                     {Action::store_output, 0, stream}};
    if (stream)
        result.insert(result.end(), std::begin(allocate_stores), std::end(allocate_stores));
    result.push_back({Action::leave_table, 8, stream});
    return result;
}

void append_discard(Events& events, Word old) {
    events.insert(events.end(), std::begin(discard_stores), std::end(discard_stores));
    events.push_back({Action::exchange, 12, old});
}

void direct(Word stream, Word initial, Word flags, Word output) {
    Slot slot = seed(initial);
    slot.words[3] = flags;
    Slot expected = slot;
    Runtime api(slot, {stream, 0, std::nullopt});
    struct Guarded {
        Word left, value, right;
    } cell{0x11111111, output, 0x55555555};
    const auto address = api.allocate(cell.value);
    check(address == &cell.value && cell.value == stream, "Output address versus slot value");
    check(cell.left == 0x11111111 && cell.right == 0x55555555, "Output guard");
    if (stream)
        expected.words = allocated(expected.words);
    check(slot == expected && !api.old_flags, "Allocation changed protected bytes");
    auto events = allocation(stream);
    check(api.events == events, "Table lock and initialization order");

    if (!stream)
        return;
    const auto residue = api.discard(stream);
    expected.words = discarded;
    append_discard(events, flags);
    check(residue == stream + 12 && api.old_flags == flags, "Discard register residue");
    check(api.events == events && slot == expected, "Discard order or final bytes");
    check(api.primary == 0x13572468 && api.secondary == 0x89abcdef, "Direct error slots");
}

void direct_discard(Word stream, Word initial, Word flags) {
    Slot slot = seed(initial);
    slot.words[3] = flags;
    Slot expected = slot;
    Runtime api(slot, {stream, 0, std::nullopt});
    check(api.discard(stream) == stream + 12 && api.old_flags == flags, "Independent discard");
    expected.words = discarded;
    Events events;
    append_discard(events, flags);
    check(slot == expected && api.events == events, "Independent discard must not lock");
    check(api.discard(stream) == stream + 12 && api.old_flags == 0u, "Second exchange");
    append_discard(events, 0);
    check(slot == expected && api.events == events, "Repeated discard");
}

void wide(const Case& q, Word initial, std::optional<Header> replacement) {
    auto slot = seed(initial);
    Slot expected = slot;
    Runtime api(slot, {q.selected, q.result, replacement});
    auto result = api.open_wide({q.path, q.path_first}, {q.mode, q.mode_first}, q.share);
    check(result == q.result && api.primary == q.primary && api.secondary == 0x89abcdef,
          "Wide result or error code");

    Events events;
    if (q.primary == 22) {
        events.push_back({Action::set_error, 22, 0});
        if (q.invalid)
            events.push_back({Action::invalid, 22, 0});
    } else {
        events = allocation(q.selected);
        if (!q.selected)
            events.push_back({Action::set_error, 24, 0});
    }
    if (q.selected) {
        expected.words = allocated(expected.words);
        check(api.request == OpenArgs{q.path, q.mode, q.share, q.selected}, "Open argument order");
        check(api.before_open == expected.words, "Wrong header supplied to opener");
        events.push_back({Action::open, q.selected, q.result});
        if (replacement)
            expected.words = *replacement;
        if (!q.result) {
            check(api.old_flags == expected.words[3], "Discard saw stale flags");
            append_discard(events, expected.words[3]);
            expected.words = discarded;
        }
        events.push_back({Action::unlock_stream, q.selected, q.result});
    } else {
        check(!api.request && !api.before_open, "Unexpected open request");
    }
    check(api.old_flags.has_value() == bool(q.selected && !q.result), "Unexpected discard");
    check(slot == expected && api.events == events, "Wrapper storage or release order");
}

void check_previous_observations() {
    Slot slot = seed(7);
    Runtime api(slot, {0x1000, 0, std::nullopt});
    const Argument path{1, 'p'}, mode{2, 'r'};
    check(!api.open_wide(path, mode, 64), "Expected a rejected open");
    const auto request = api.request;
    const auto header = api.before_open;
    const auto flags = api.old_flags;
    const auto count = api.events.size();
    check(request && header && flags, "Missing open and discard observations");

    check(!api.open_wide({}, mode, 64), "Expected argument validation");
    check(api.events.size() == count + 2 && api.events.back().action == Action::invalid,
          "Expected only an error and an invalid argument event");
    check(api.request == request && api.before_open == header && api.old_flags == flags,
          "Validation replaced a previous observation");
}

void run() {
    check_previous_observations();
    constexpr Word streams[] = {0, 0x1000, 0x780400, 0xf0000080};
    constexpr Word values[] = {0, 1, 0x80000000, 0xffffffff};
    constexpr Word masks[] = {0, 1, 2, 4, 0x80, 0x80000000, 0x6a55a55a, 0xffffffff};
    Word allocations = 0, discards = 0, repeats = 0, linked = 0;
    for (auto value : values) {
        for (auto stream : streams) {
            for (auto flags : masks) {
                for (auto output : values) {
                    direct(stream, value, flags, output);
                    ++allocations;
                    if (stream)
                        ++discards;
                }
                if (stream) {
                    direct_discard(stream, value, flags);
                    ++repeats;
                }
            }
        }
        for (const auto& test : cases) {
            try {
                wide(test, value, std::nullopt);
                wide(test, value, seed(~value).words);
                linked += 2;
            } catch (const std::exception& e) {
                throw std::runtime_error("Wide row " + std::to_string(test.number) + " failed. " +
                                         e.what());
            }
        }
    }
    check(allocations == 512 && discards == 384 && repeats == 96 && linked == 384, "Trial totals");
    std::cout << "Matched 512 allocations, 384 subsequent discards and 96 independent discard pairs.\n"
              << "Matched 48 wide opener examples across 384 runs, including changed headers.\n";
}
} // namespace

int main() {
    try {
        run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
