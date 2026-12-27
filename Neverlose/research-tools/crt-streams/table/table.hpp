#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>

namespace descriptor_table {

using Word = std::uint32_t;
using Byte = std::uint8_t;
inline constexpr Word page_size = 64;
inline constexpr Word page_count = 128;
inline constexpr Word limit = page_size * page_count;
inline constexpr Word invalid_handle = 0xffffffffu;
inline constexpr Word no_console = 0xfffffffeu;
inline constexpr Byte open_flag = 0x01;
inline constexpr Byte pipe_flag = 0x08;
inline constexpr Byte device_flag = 0x40;
inline constexpr Byte text_flag = 0x80;

struct Record {
    Word handle = invalid_handle;
    Byte flags = 0;
    bool operator==(const Record&) const = default;
};

using Page = std::array<Record, page_size>;
using Directory = std::array<std::unique_ptr<Page>, page_count>;

// Shutdown scans the full directory, including pages beyond a gap.
// Return the number released so callers can check the simulated service calls.
inline Word release_pages(Directory& pages) {
    Word released = 0;
    for (auto& page : pages) {
        if (page) {
            page.reset();
            ++released;
        }
    }
    return released;
}

struct Inherited {
    Byte flags;
    Word handle;
    Word kind; // Scripted file type, consulted only for open, non-pipe handles.
};

struct Reply {
    Word handle = invalid_handle;
    Word kind = 0;
};

struct Startup {
    std::optional<std::span<const Inherited>> inherited;
    std::array<Reply, 3> standard{}; // Input, output, error.
    bool mounted = false;            // Are the three stream objects available?
};

struct Counts {
    Word requests = 0;
    Word invalid = 0;
    Word entered = 0;
    Word left = 0;
    Word inherited_queries = 0;
    Word standard_calls = 0;
    Word standard_queries = 0;
    Word released = 0;
};

inline void prepare_standard(Record& slot, Reply reply, Word* stream, Counts& counts) {
    if (slot.handle != invalid_handle && slot.handle != no_console) {
        slot.flags |= text_flag;
        return;
    }

    ++counts.standard_calls;
    slot.flags = open_flag | text_flag;
    if (reply.handle != invalid_handle && reply.handle != 0) {
        ++counts.standard_queries;
        if (reply.kind != 0) {
            slot.handle = reply.handle;
            // Failure uses the full reply. Classification uses only the low byte.
            const auto kind = static_cast<Byte>(reply.kind);
            if (kind == 2) {
                slot.flags |= device_flag;
            } else if (kind == 3) {
                slot.flags |= pipe_flag;
            }
            return;
        }
    }
    slot.handle = no_console;
    slot.flags |= device_flag;
    if (stream) {
        *stream = no_console;
    }
}

// One thread, with counters in place of lock operations and scripted allocation failures.
class Table {
public:
    Table() = default;
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;

    Word remaining_pages = page_count;
    Word error = 0;
    Counts counts;
    std::array<Word, 3> streams{0, 1, 2};

    Word capacity() const { return published; }

    const Record* lookup(Word index) const {
        if (index >= published || disposed) {
            return nullptr;
        }
        return &record(index);
    }

    Word ensure(Word index) {
        if (disposed) {
            throw std::logic_error("The example ends at shutdown");
        }
        if (index >= limit) {
            error = 9;
            ++counts.invalid;
            return error;
        }

        LockScope lock(counts);
        while (index >= published) {
            ++counts.requests;
            if (remaining_pages == 0) {
                error = 12;
                return error;
            }
            pages[published / page_size] = std::make_unique<Page>();
            --remaining_pages;
            published += page_size;
        }
        return 0; // A successful retry leaves the earlier error intact.
    }

    bool start(const Startup& input) {
        LockScope lock(counts);
        if (ensure(0) != 0) {
            return false;
        }
        if (input.inherited) {
            import_records(*input.inherited);
        }
        for (Word i = 0; i < input.standard.size(); ++i) {
            prepare_standard(record(i), input.standard[i], input.mounted ? &streams[i] : nullptr,
                             counts);
        }
        return true;
    }

    void shutdown() {
        counts.released += release_pages(pages);
        // The published count survives even though the records are gone.
        disposed = true;
    }

private:
    Directory pages{};
    Word published = 0;
    bool disposed = false;

    struct LockScope {
        Counts& events;
        explicit LockScope(Counts& counts) : events(counts) { ++events.entered; }
        ~LockScope() { ++events.left; }
    };

    Record& record(Word index) const { return (*pages[index / page_size])[index % page_size]; }

    void import_records(std::span<const Inherited> entries) {
        const auto count = static_cast<Word>(std::min<std::size_t>(entries.size(), limit));
        // Startup passes the count itself as an index, then uses whatever capacity survived.
        ensure(count);
        const Word usable = std::min(count, published);
        for (Word i = 0; i < usable; ++i) {
            const auto& entry = entries[i];
            if (entry.handle == invalid_handle || entry.handle == no_console ||
                !(entry.flags & open_flag)) {
                continue;
            }
            if (!(entry.flags & pipe_flag)) {
                ++counts.inherited_queries;
                if (entry.kind == 0) {
                    continue;
                }
            }
            record(i) = {entry.handle, entry.flags};
        }
    }
};

} // namespace descriptor_table
