#include "selector.hpp"

#include <array>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace stream_table;
using Actions = std::vector<std::string>;
constexpr Word initial_flags = 0xa5790101u;

static void check(bool valid) {
    if (!valid)
        throw std::logic_error("Stream table invariant failed");
}

struct Comparison {
    Word expected;
    Word observed;
    Word desired;
    bool operator==(const Comparison&) const = default;
};

struct Script {
    struct Plan {
        bool late_owner = false;
        int failures = 0;
        int attempts = 0;
    };
    std::array<Stream, 12> storage{};
    std::array<Plan, 12> plans{};
    Stream* held = nullptr;
    Stream* fresh = nullptr;
    Stream** hole = nullptr;
    std::vector<std::string_view> blocks;
    std::vector<Comparison> comparisons;
    std::string calls;
    bool installed = false;
    bool initialized = false;

    void block(std::string_view name) {
        if (name == "advance")
            check(!held);
        blocks.push_back(name);
    }

    Plan& plan(Stream& s) {
        const auto n = &s - storage.data();
        check(n >= 3 && n < 12);
        return plans.at(static_cast<std::size_t>(n));
    }
    Stream* allocate(Word count, Word bytes) {
        check(!held && hole && !*hole && count == 1 && bytes == 56);
        calls += 'A';
        return fresh;
    }
    void after_install(Stream* result, Word arg) {
        check(arg == 0 && result == fresh && *hole == fresh);
        installed = true;
        calls += 'P';
    }
    bool initialize(Stream& s, Word offset, Word spins, Word flags) {
        check(&s == fresh && s.descriptor == 0xffffffffu && installed);
        check(offset == 32 && spins == 4000 && flags == 0);
        initialized = true;
        calls += 'I';
        return false; // The ordinary path ignores the return register.
    }
    void reserve(Stream& s, Word mask) {
        check(initialized && mask == 0x2000 && &s == fresh && !held);
        s.flags |= mask;
        calls += 'R';
    }
    void acquire(Stream& s) {
        check(!held);
        held = &s;
        calls += 'L';
        if (&s == fresh) {
            check(s.flags == reserved);
            return;
        }
        auto& p = plan(s);
        check(!(s.flags & reserved));
        if (p.late_owner && !p.failures)
            s.flags |= reserved;
    }
    Word compare_exchange(Stream& s, Word expected, Word desired) {
        check(held == &s && &s != fresh && expected == s.flags && desired == (expected | reserved));
        check(!blocks.empty() && blocks.back() == "compare");
        calls += 'C';
        auto& p = plan(s);
        if (p.attempts++ < p.failures) {
            // Inject an unrelated flag change after the load. The last
            // interfering writer can also reserve the entry.
            s.flags ^= Word(1) << p.attempts;
            if (p.failures == p.attempts && p.late_owner)
                s.flags |= reserved;
        }
        const Word old = s.flags;
        comparisons.push_back({expected, old, desired});
        if (old == expected)
            s.flags = desired;
        return old;
    }
    void release(Stream& s) {
        check(held == &s && plan(s).late_owner && (s.flags & reserved));
        check(!blocks.empty() && blocks.back() == "release");
        calls += 'U';
        held = nullptr;
    }
};

static void trial(const Actions& actions, const std::vector<Comparison>& expected = {}) {
    Script api;
    std::vector<Stream*> table;
    std::string calls;
    Stream* winner = nullptr;
    std::array<Word, 12> flags{};
    for (std::size_t i = 0; i < 3; ++i) {
        api.storage[i].descriptor = 41;
        table.push_back(&api.storage[i]);
    }
    for (const auto& action : actions) {
        const auto i = table.size();
        auto& s = api.storage.at(i);
        auto& p = api.plans.at(i);
        if (action == "new" || action == "failed") {
            table.push_back(nullptr);
            calls += "AP";
            if (action == "new") {
                api.fresh = winner = &s;
                flags[i] = reserved;
                calls += "IRL";
            }
            // A valid unused entry exists after the hole.
            table.push_back(&api.storage.at(i + 1));
            api.hole = &table.at(i);
            break;
        }
        s.descriptor = 73;
        s.flags = flags[i] = initial_flags;
        table.push_back(&s);
        if (action == "busy") {
            flags[i] = s.flags |= reserved;
            continue;
        }
        p.late_owner = action.starts_with("lost");
        p.failures = action.back() - '0';
        check(p.failures >= 0 && p.failures <= 3);
        flags[i] = (flags[i] ^ ((2u << p.failures) - 2u)) | reserved;
        calls += "L" + std::string(static_cast<std::size_t>(p.failures + 1), 'C');
        if (p.late_owner)
            calls += 'U';
        else {
            winner = &s;
            table.push_back(nullptr);
            break;
        }
    }
    auto before = table;
    Stream* result = &api.storage[0];
    check(stream_table::select(&result, table, api) == &result);
    check(result == winner && api.held == winner && calls == api.calls);
    for (std::size_t i = 0; i < table.size(); ++i) {
        auto& s = api.storage.at(i);
        const bool hole = api.hole == &table[i];
        check(table[i] == (hole ? api.fresh : before[i]));
        check(s.flags == flags[i]);
        Word descriptor = 0;
        if (i < first_candidate)
            descriptor = 41;
        else if (&s == api.fresh)
            descriptor = 0xffffffffu;
        else if (flags[i])
            descriptor = 73;
        check(s.descriptor == descriptor);
    }
    if (!expected.empty()) {
        check(api.comparisons == expected);
        return;
    }
    for (const auto& a : actions)
        std::cout << a << ' ';
    std::cout << '|';
    for (auto step : api.blocks)
        std::cout << ' ' << step;
    std::cout << '\n';
}

// Check the words seen on each attempt separately from the printed matrix.
// The final successful comparison can still reveal someone else's reservation.
static void check_retries() {
    constexpr Word start = initial_flags;
    constexpr Word first = start | 0x02u;
    constexpr Word second = first | 0x04u;
    constexpr Comparison win{start, start, start | reserved};
    constexpr Comparison lost_on_lock{start | reserved, start | reserved, start | reserved};
    constexpr Comparison changed{start, first, start | reserved};
    constexpr Comparison changed_again{first, second, first | reserved};
    constexpr Comparison claimed{start, first | reserved, start | reserved};
    constexpr Comparison lost_on_retry{first | reserved, first | reserved, first | reserved};

    trial({"won:0"}, {win});
    trial({"lost:0"}, {lost_on_lock});
    trial({"lost:0", "won:0"}, {lost_on_lock, win});
    trial({"won:1"}, {changed, {first, first, first | reserved}});
    trial({"won:2"}, {changed, changed_again, {second, second, second | reserved}});
    trial({"lost:1"}, {claimed, lost_on_retry});
    trial({"lost:1", "won:0"}, {claimed, lost_on_retry, win});
}

static void visit(Actions prefix) {
    trial(prefix);
    for (const char* terminal : {"won:0", "won:1", "won:3", "new", "failed"}) {
        auto actions = prefix;
        actions.emplace_back(terminal);
        trial(actions);
    }
    if (prefix.size() < 4)
        for (const char* next : {"busy", "lost:0", "lost:1", "lost:2"}) {
            auto longer = prefix;
            longer.emplace_back(next);
            visit(longer);
        }
}

int main() {
    check_retries();
    visit({});
    Script api;
    std::array<Stream*, 3> table{};
    Stream* result = nullptr;
    int caught = 0;
    try {
        stream_table::select(nullptr, table, api);
    } catch (const std::invalid_argument&) {
        ++caught;
    }
    try {
        stream_table::select(&result, std::span(table).first(2), api);
    } catch (const std::invalid_argument&) {
        ++caught;
    }
    check(caught == 2 && api.blocks.empty());
}
