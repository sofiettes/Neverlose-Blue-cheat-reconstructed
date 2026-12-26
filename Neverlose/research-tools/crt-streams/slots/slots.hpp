#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace slots {
using Word = std::uint32_t;
using Header = std::array<Word, 8>;
constexpr Word no_descriptor = 0xffffffffu;
constexpr Word table_lock = 8;

// The header occupies the first 32 bytes. Keep the adjacent lock storage
// opaque. The two guards and the tail are observable in the tests.
struct Slot {
    Word before;
    Header words;
    std::array<Word, 10> tail;
    Word after;
    bool operator==(const Slot&) const = default;
};

enum class Action {
    clear_output,
    enter_table,
    select,
    store_output,
    store,
    leave_table,
    invalid,
    set_error,
    open,
    exchange,
    unlock_stream
};
struct Event {
    Action action;
    Word argument;
    Word value;
    bool operator==(const Event&) const = default;
};
struct Argument {
    Word address;
    std::uint16_t first;
};
struct OpenArgs {
    Word path, mode, share, stream;
    bool operator==(const OpenArgs&) const = default;
};

// Replies at the two external boundaries. A nonzero selection supplies a
// stream with its lock already held. The opener can replace its header.
struct Script {
    Word selected;
    Word opened;
    std::optional<Header> replacement;
};

class Runtime {
public:
    Runtime(Slot& storage, const Script& replies) : slot_(storage), script_(replies) {}

    std::vector<Event> events;
    // Each field describes the most recent matching event. For example, an
    // invalid argument adds no open event and leaves the previous request intact.
    std::optional<OpenArgs> request;
    std::optional<Header> before_open;
    std::optional<Word> old_flags;
    Word primary = 0x13572468;
    Word secondary = 0x89abcdef;

    // The returned address identifies the caller's output cell, including
    // when the selector supplies zero. It never indicates success on its own.
    Word* allocate(Word& out) {
        out = 0;
        events.push_back({Action::clear_output, 0, out});
        events.push_back({Action::enter_table, table_lock, out});
        events.push_back({Action::select, table_lock, script_.selected});
        out = script_.selected;
        events.push_back({Action::store_output, 0, out});
        if (out) {
            store(8, 0);
            store(28, 0);
            store(0, 0);
            store(4, 0);
            store(16, no_descriptor);
        }
        events.push_back({Action::leave_table, table_lock, out});
        return &out;
    }

    // Ordinary register residue is observable even when the caller ignores
    // it. Model the final exchange as one event in a single-threaded replay.
    Word discard(Word stream) {
        require_slot(stream);
        store(0, 0);
        store(4, 0);
        store(8, 0);
        store(16, no_descriptor);
        store(20, 0);
        store(24, 0);
        store(28, 0);
        old_flags = std::exchange(slot_.words[3], 0u);
        events.push_back({Action::exchange, 12, *old_flags});
        return stream + 12;
    }

    Word open_wide(Argument path, Argument mode, Word share) {
        if (!path.address || !mode.address || !mode.first) {
            set_error(22);
            events.push_back({Action::invalid, primary, 0});
            return 0;
        }
        if (!path.first) {
            set_error(22);
            return 0;
        }

        Word acquired = no_descriptor;
        allocate(acquired);
        if (!acquired) {
            set_error(24);
            return 0;
        }

        request = OpenArgs{path.address, mode.address, share, acquired};
        before_open = slot_.words;
        events.push_back({Action::open, acquired, script_.opened});
        if (script_.replacement)
            slot_.words = *script_.replacement;
        const Word result = script_.opened;
        if (!result)
            discard(acquired);
        events.push_back({Action::unlock_stream, acquired, result});
        return result;
    }

private:
    Slot& slot_;
    Script script_;

    void set_error(Word value) {
        primary = value;
        events.push_back({Action::set_error, value, 0});
    }
    void require_slot(Word stream) const {
        if (!stream || stream != script_.selected)
            throw std::invalid_argument("A supplied stream is required for discard");
    }
    void store(Word offset, Word value) {
        slot_.words.at(offset / 4) = value;
        events.push_back({Action::store, offset, value});
    }
};
} // namespace slots
