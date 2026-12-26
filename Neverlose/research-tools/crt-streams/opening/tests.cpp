#include "open.hpp"
#include "descriptor.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace file_open;

static void require(bool test) {
    if (!test)
        throw std::logic_error("Unexpected header, error code or call order");
}

struct Fixture {
    Stream stream{0x80000020u, 55};
    Stream reserved{0x2000, 11};
    Buffer fields{1, 2, 3, 4, 5, 6};
    std::array<Stream*, 5> table{nullptr, nullptr, nullptr, &reserved, &stream};
    bool table_lock = false;
    Stream* held = nullptr;
    bool supply = true;
    bool fail = false;
    Word expected_flags = 0;
    Word expected_share = 64;
    std::string calls;
    // This fixture checks lock and service order. The selector suite also records the branch trace.
    void block(std::string_view) {}
    Buffer& buffer(Stream& s) {
        require(&s == held && held == &stream);
        return fields;
    }
    void enter_table(Word index) {
        require(!table_lock && !held && index == 8);
        table_lock = true;
        calls += 'T';
    }
    void leave_table(Word index) {
        require(table_lock && index == 8);
        if (held) {
            require(held == &stream && stream.descriptor == 0xffffffffu);
            require(!fields.count && !fields.cursor && !fields.base && !fields.marker);
        }
        table_lock = false;
        calls += 't';
    }
    void acquire(Stream& s) {
        require(!held && table_lock && &s == &stream);
        held = &s;
        calls += 'L';
    }
    Word compare_exchange(Stream& s, Word observed, Word replacement) {
        require(&s == held && observed == s.flags && replacement == (observed | 0x2000u));
        s.flags = replacement;
        return observed;
    }
    Stream* allocate(Word n, Word size) {
        require(table_lock && !held && !table[4] && n == 1 && size == 56);
        calls += 'A';
        if (!supply)
            return nullptr;
        stream = {};
        fields = {};
        return &stream;
    }
    void after_install(Stream* result, Word argument) {
        require(!argument && table[4] == result && table_lock);
    }
    void initialize(Stream& s, Word offset, Word spins, Word flags) {
        require(table_lock && &s == &stream && offset == 32 && spins == 4000 && !flags);
        calls += 'I';
    }
    void reserve(Stream& s, Word mask) {
        require(table_lock && &s == &stream && mask == 0x2000);
        s.flags |= mask;
    }
    void invalid() {
        require(!table_lock);
        calls += 'X';
    }
    void release(Stream& s) {
        require(!table_lock && &s == held);
        if (!s.flags)
            require(s.descriptor == 0xffffffffu && fields == Buffer{});
        held = nullptr;
        calls += 'U';
    }
    template <class Unit>
    Reply open(std::span<const Unit> path, Word flags, Word sharing, Word permissions, Word secure,
               Word& error) {
        require(held == &stream && !table_lock && path.front() == 'p');
        require(flags == expected_flags && sharing == expected_share && permissions == 384 &&
                secure == 1);
        require((stream.flags & 0x2000) && stream.descriptor == 0xffffffffu);
        // The stream owns a separate output slot. Only the checked result can
        // reach its header, even if the operation supplied a number on failure.
        constexpr auto width = sizeof(Unit) == 1 ? descriptor::Width::byte : descriptor::Width::wide;
        const descriptor::Request request{width, true, 1, flags, sharing, permissions, secure};
        const auto result = descriptor::run(request, [&](const descriptor::OpenInput& input) {
            require(input.request == request && input.initial_descriptor == no_descriptor);
            require(input.initial_acquired == 0);
            calls += 'O';
            if (fail) {
                error = 19;
                return descriptor::Reply{66, 2, 1, 0xdb};
            }
            return descriptor::Reply{70, 1, 0, 0x81};
        });
        require(result.output == (fail ? no_descriptor : 70u));
        require(result.flags_written.has_value() == fail);
        if (fail)
            require(*result.flags_written == 0xda);
        return {result.status, result.output.value()};
    }
};

static void record(std::size_t width, std::string_view mode, Word share, int kind, bool fail,
                   bool retry, const Fixture& api, State state, const Stream* result) {
    std::cout << width << '|' << mode << '|' << share << '|' << kind << '|' << fail << '|' << retry
              << '|' << api.calls << '|' << state.error << '|' << state.opened << '|'
              << (result != nullptr) << '|' << api.stream.flags << '|' << api.stream.descriptor << '|'
              << api.fields.cursor << '|' << api.fields.base << '|' << api.fields.count << '|'
              << api.fields.auxiliary << '|' << api.fields.capacity << '|' << api.fields.marker << '\n';
}

template <class Unit> struct Input {
    std::vector<Unit> data;
    explicit Input(std::string_view text) : data(text.begin(), text.end()) { data.push_back(0); }
    Text<Unit> span() const { return std::span<const Unit>(data); }
};

struct Mode {
    std::string_view name;
    Word access;
    Word attributes;
    bool valid;

    modes::Result expected_parse(Word initial_error) const {
        return {access, attributes, valid, !valid, valid ? initial_error : invalid_argument};
    }
};
// Rejection preserves the flag words accumulated before the offending unit.
constexpr Mode modes_to_try[] = {
    {"r", 0, 1, true},
    {"w", 0x301, 2, true},
    {"a", 0x109, 2, true},
    {"r+", 2, 4, true},
    {"wb", 0x8301, 2, true},
    {"a+t", 0x410a, 4, true},
    {"w+x", 0x702, 4, true},
    {"w,c cs=UTF-8", 0x301, 2, false},
    {"rb+", 0x8002, 4, true},
    {"w,ccs=UTF-8", 0x40301, 2, true},
    {"r,ccs=UTF-16LE", 0x20000, 1, true},
    {"a,ccs=UNICODE", 0x10109, 2, true},
    {"wcc", 0x301, 0x802, false},
    {"rx", 0, 1, false},
    {"rbt", 0x8000, 1, false},
    {"r++", 2, 4, false},
    {"r?", 0, 1, false},
};

template <class Unit> void run() {
    const Input<Unit> path("path"), empty(""), read("r");
    unsigned issued = 0, rejected = 0, success = 0, errors = 0;
    for (const auto& mode : modes_to_try) {
        const Input<Unit> options(mode.name);
        const bool valid = mode.valid;
        require(modes::parse(options.data, 0, 7) == mode.expected_parse(7));
        for (Word share : {0x10u, 0x20u, 0x40u, 0x80000041u}) {
            for (int kind = 0; kind < 5; ++kind) {
                for (bool fail : {false, true}) {
                    Fixture api;
                    State state{7, 0xffffffffu, 0};
                    api.fail = fail;
                    api.expected_flags = mode.access;
                    api.expected_share = share;
                    if (kind == 1 || kind == 2) {
                        api.table[4] = nullptr;
                        api.supply = kind == 1;
                    } else if (kind == 3)
                        api.stream.flags |= 0x2000;
                    const std::span<Stream*> table(api.table.data(), kind == 4 ? 3 : 5);
                    auto* selected =
                        open_stream<Unit>(state, api, table, path.span(), options.span(), share);
                    record(sizeof(Unit), mode.name, share, kind, fail, false, api, state, selected);
                    ++issued;
                    require(!api.held && !api.table_lock && api.reserved.flags == 0x2000);
                    const bool allocated = kind <= 1;
                    const bool accepted = allocated && valid && !fail;
                    const std::string before = kind == 0 ? "TLt" : "TAILt";
                    const std::string expected = allocated   ? before + (valid ? "OU" : "XU")
                                                 : kind == 2 ? "TAt"
                                                             : "Tt";
                    require(api.calls == expected);
                    require(state.error == (!allocated ? 24u : !valid ? 22u : fail ? 19u : 7u));
                    require(state.opened == (accepted ? 0u : 0xffffffffu));
                    require(selected == (accepted ? &api.stream : nullptr));
                    if (!allocated)
                        continue;
                    if (accepted) {
                        ++success;
                        Word initial = kind == 0 ? 0x80002020u : 0x2000u;
                        require(api.stream.flags == (initial | mode.attributes) &&
                                selected->descriptor == 70);
                        require(api.fields == (kind == 0 ? Buffer{0, 0, 0, 4, 5, 0} : Buffer{}));
                        continue;
                    }
                    valid ? ++errors : ++rejected;
                    require(!api.stream.flags && api.stream.descriptor == 0xffffffffu &&
                            api.fields == Buffer{});
                    // A failed attempt can be followed by a successful open
                    // in the same slot. A successful call preserves errno.
                    api.fail = false;
                    api.calls.clear();
                    api.expected_share = 64;
                    api.expected_flags = 0;
                    auto* reused = open_stream<Unit>(state, api, table, path.span(), read.span());
                    record(sizeof(Unit), mode.name, share, kind, fail, true, api, state, reused);
                    require(reused == &api.stream && state.error == (valid ? 19u : 22u));
                    require(api.calls == "TLtOU" && api.stream.flags == 0x2001 && !state.opened);
                }
            }
        }
    }
    for (int i = 0; i < 5; ++i) {
        Fixture api;
        State state{7, 5, 0};
        Text<Unit> name = i == 0 ? Text<Unit>{} : i >= 3 ? empty.span() : path.span();
        Text<Unit> option = i == 1 ? Text<Unit>{} : i == 2 || i == 3 ? empty.span() : read.span();
        require(!open_stream<Unit>(state, api, api.table, name, option));
        record(sizeof(Unit), "", 64, 5 + i, false, false, api, state, nullptr);
        require(api.calls == (i == 4 ? "" : "X") && state.error == 22 && state.opened == 5);
    }
    std::cout << "summary " << sizeof(Unit) << " " << issued << " " << success << " " << errors << " "
              << rejected << " " << 5 << '\n';
}

// Drive the encoding clause through the same stream slot and descriptor
// fixture. A bad suffix can retain parsed flags but must never request a file.
template <class Unit> void check_encoding_opens() {
    constexpr Mode cases[] = {
        {"r,ccs=UTF-8", 0x40000, 1, true},
        {"w,ccs=UTF-16LE", 0x20301, 2, true},
        {"a,ccs=UNICODE", 0x10109, 2, true},
        {"w+, ccs = uTf-8 ", 0x40302, 4, true},
        {"r,ccs=utf-16le", 0x20000, 1, true},
        {"r,ccs=unicode", 0x10000, 1, true},
        {"r,CCS=UTF-8", 0, 1, false},
        {"r,ccs=ASCII", 0, 1, false},
        {"r,c", 0, 1, false},
        {"r,ccs", 0, 1, false},
        {"r,ccs=UTF-8X", 0x40000, 1, false},
        {"r,ccs=UNICODe ", 0x10000, 1, true},
    };
    const Input<Unit> path("path");
    for (const auto& mode : cases) {
        const Input<Unit> options(mode.name);
        require(modes::parse(options.data, 0, 7) == mode.expected_parse(7));
        for (bool fail : {false, true}) {
            if (fail && !mode.valid)
                continue; // Rejection stops before the descriptor reply.
            Fixture api;
            api.fail = fail;
            api.expected_flags = mode.access;
            State state{7, 5, 0};
            const auto* result = open_stream<Unit>(state, api, api.table, path.span(), options.span());
            require(!api.held && !api.table_lock);
            require(api.calls == (mode.valid ? "TLtOU" : "TLtXU"));
            if (mode.valid && !fail) {
                require(result == &api.stream && result->descriptor == 70);
                require(result->flags == (0x80002020u | mode.attributes));
                require(state.error == 7 && state.opened == 6);
            } else {
                require(!result && !api.stream.flags && api.stream.descriptor == no_descriptor);
                require(api.fields == Buffer{} && state.opened == 5);
                require(state.error == (mode.valid ? 19u : invalid_argument));
            }
        }
    }
}

// The wide unit has a zero low byte. Both modes are nonempty, so a full
// table stops the open before the parser can reject the first unit.
template <class Unit> void check_high_unit(Unit first) {
    const Input<Unit> path("path");
    const std::array<Unit, 2> units{first, 0};
    const std::span<const Unit> mode(units);
    require(modes::parse(mode, 0x800, 7) == modes::Result{0, 0x800, false, true, 22});
    for (bool available : {false, true}) {
        Fixture api;
        State state{7, 5, 0x800};
        const std::span<Stream*> table(api.table.data(), available ? 5 : 4);
        require(!open_stream<Unit>(state, api, table, path.span(), mode));
        require(!api.held && !api.table_lock && state.opened == 5);
        if (available) {
            require(api.calls == "TLtXU" && state.error == invalid_argument);
            require(!api.stream.flags && api.stream.descriptor == no_descriptor);
            require(api.fields == Buffer{});
        } else {
            require(api.calls == "Tt" && state.error == table_exhausted);
            require(api.stream.flags == 0x80000020u && api.stream.descriptor == 55);
            require(api.fields == Buffer{1, 2, 3, 4, 5, 6});
        }
    }
}

// The selector must release a lost slot while it still holds the table lock.
// Only the eventual winner is released after the table lock is dropped.
enum class Claim { on_acquire, on_first_compare, on_retry };

struct ContendedFixture : Fixture {
    Stream candidate{0x100u, 91};
    Claim claim;
    unsigned attempts = 0;

    explicit ContendedFixture(Claim when) : claim(when) { table[3] = &candidate; }

    void acquire(Stream& slot) {
        if (&slot != &candidate)
            return Fixture::acquire(slot);
        require(table_lock && !held && !(slot.flags & stream_table::reserved));
        held = &slot;
        calls += 'L';
        if (claim == Claim::on_acquire)
            slot.flags |= stream_table::reserved;
    }

    Word compare_exchange(Stream& slot, Word observed, Word replacement) {
        if (&slot != &candidate)
            return Fixture::compare_exchange(slot, observed, replacement);
        require(table_lock && held == &slot && observed == slot.flags);
        require(replacement == (observed | stream_table::reserved));
        ++attempts;
        if (claim == Claim::on_first_compare && attempts == 1)
            slot.flags |= stream_table::reserved;
        if (claim == Claim::on_retry) {
            // An unrelated flag forces the first retry. A competing claim
            // wins during that retry. The third comparison sees both bits.
            if (attempts == 1)
                slot.flags |= 0x40u;
            if (attempts == 2)
                slot.flags |= stream_table::reserved;
        }
        const Word old = slot.flags;
        if (old == observed)
            slot.flags = replacement;
        return old;
    }

    void release(Stream& slot) {
        if (&slot != &candidate)
            return Fixture::release(slot);
        require(table_lock && held == &slot && (slot.flags & stream_table::reserved));
        held = nullptr;
        calls += 'U';
    }
};

template <class Unit> void lost_claims() {
    const Input<Unit> path("path"), read("r");
    struct Loss {
        Claim when;
        unsigned attempts;
        Word flags;
    };
    constexpr Loss losses[] = {
        {Claim::on_acquire, 1, 0x2100u},
        {Claim::on_first_compare, 2, 0x2100u},
        {Claim::on_retry, 3, 0x2140u},
    };
    for (const auto& loss : losses) {
        for (bool fallback : {false, true}) {
            ContendedFixture api(loss.when);
            State state{7, 5, 0};
            const std::span<Stream*> table(api.table.data(), fallback ? 5 : 4);
            auto* result = open_stream<Unit>(state, api, table, path.span(), read.span());

            require(api.attempts == loss.attempts && api.candidate.flags == loss.flags);
            require(api.candidate.descriptor == 91 && api.table[3] == &api.candidate);
            require(!api.held && !api.table_lock && api.table[4] == &api.stream);
            if (fallback) {
                require(api.calls == "TLULtOU" && result == &api.stream);
                require(state.error == 7 && state.opened == 6);
                require(api.stream.flags == 0x80002021u && api.stream.descriptor == 70);
                require(api.fields == Buffer{0, 0, 0, 4, 5, 0});
            } else {
                require(api.calls == "TLUt" && !result);
                require(state.error == 24 && state.opened == 5);
                require(api.stream.flags == 0x80000020u && api.stream.descriptor == 55);
                require(api.fields == Buffer{1, 2, 3, 4, 5, 6});
            }
        }
    }
}

// Neither supplied word reserves the stream. The first sets bit 6 and the
// second clears bit 5, so a stale merge would preserve the wrong flags.
struct RetryFixture : Fixture {
    static constexpr std::array<Word, 2> replies{0x80000060u, 0x80000040u};
    std::size_t changes;
    std::size_t attempts = 0;

    explicit RetryFixture(std::size_t count) : changes(count) {}

    Word compare_exchange(Stream& slot, Word observed, Word replacement) {
        require(table_lock && held == &slot && &slot == &stream);
        require(observed == slot.flags && replacement == (observed | stream_table::reserved));
        if (attempts < changes) {
            slot.flags = replies.at(attempts++);
            return slot.flags;
        }
        ++attempts;
        return Fixture::compare_exchange(slot, observed, replacement);
    }
};

template <class Unit> void won_after_retry() {
    const Input<Unit> path("path"), read("r");
    for (std::size_t changes = 1; changes <= RetryFixture::replies.size(); ++changes) {
        for (bool fail : {false, true}) {
            RetryFixture api(changes);
            api.fail = fail;
            State state{7, 5, 0};
            auto* result = open_stream<Unit>(state, api, api.table, path.span(), read.span());

            require(api.attempts == changes + 1 && api.calls == "TLtOU");
            require(!api.held && !api.table_lock && api.table[4] == &api.stream);
            require(api.reserved.flags == 0x2000u && api.reserved.descriptor == 11);
            if (fail) {
                require(!result && state.error == 19 && state.opened == 5);
                require(!api.stream.flags && api.stream.descriptor == no_descriptor);
                require(api.fields == Buffer{});
            } else {
                require(result == &api.stream && state.error == 7 && state.opened == 6);
                require(api.stream.flags == (changes == 1 ? 0x80002061u : 0x80002041u));
                require(api.stream.descriptor == 70 && api.fields == Buffer{0, 0, 0, 4, 5, 0});
            }
        }
    }
}

int main() {
    run<std::uint8_t>();
    run<std::uint16_t>();
    check_encoding_opens<std::uint8_t>();
    check_encoding_opens<std::uint16_t>();
    check_high_unit<std::uint8_t>(0xff);
    check_high_unit<std::uint16_t>(0x0200);
    lost_claims<std::uint8_t>();
    lost_claims<std::uint16_t>();
    won_after_retry<std::uint8_t>();
    won_after_retry<std::uint16_t>();
}
