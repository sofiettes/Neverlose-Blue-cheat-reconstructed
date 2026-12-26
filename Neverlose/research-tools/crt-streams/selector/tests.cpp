#include "selector.hpp"

#include <array>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace stream_table;
using Actions = std::vector<std::string>;

static void check(bool valid) {
    if (!valid)
        throw std::logic_error("Stream table invariant failed");
}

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
    std::string calls;
    bool installed = false;
    bool initialized = false;

    void block(std::string_view name) { blocks.push_back(name); }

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
        if (old == expected)
            s.flags = desired;
        return old;
    }
    void release(Stream& s) {
        check(held == &s && plan(s).late_owner && (s.flags & reserved));
        calls += 'U';
        held = nullptr;
    }
};

static void trial(const Actions& actions) {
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
        s.flags = flags[i] = 0xa5790101u;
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
        const Word descriptor = i < 3 ? 41u : &s == api.fresh ? 0xffffffffu : flags[i] ? 73u : 0u;
        check(s.descriptor == descriptor);
    }
    for (const auto& a : actions)
        std::cout << a << ' ';
    std::cout << '|';
    for (auto step : api.blocks)
        std::cout << ' ' << step;
    std::cout << '\n';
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
