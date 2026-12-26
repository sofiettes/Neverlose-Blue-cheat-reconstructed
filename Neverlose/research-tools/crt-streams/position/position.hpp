#pragma once

#include <cstdint>
#include <optional>

namespace position {

using Word = std::uint32_t;
constexpr Word failure = 0xffffffffu;
constexpr Word invalid_argument = 22;

struct Pair {
    Word low;
    Word high;
    bool operator==(const Pair&) const = default;
};

struct SaveResult {
    Word status;
    // The high half is still visible on a valid call. Argument failures
    // define only the status word.
    std::optional<Word> high;
    bool operator==(const SaveResult&) const = default;
};

struct Context {
    Word error = 0;
    std::uint8_t dirty = 0;
    bool operator==(const Context&) const = default;
};

// Ordinary returns only. A nonzero stream is a token passed to the supplied
// services. No host files, descriptors or locks are accessed.
template <class Services> class Positioning {
public:
    explicit Positioning(Services& services) : io(services) {}

    SaveResult save_position(Word stream, Pair* destination) {
        if (!stream || !destination) {
            io.primary() = invalid_argument;
            io.invalid();
            return {failure, std::nullopt};
        }

        const auto result = tell_stream(stream);
        destination->low = result.low;
        destination->high = result.high;
        // The entire pair is stored even when it represents the sentinel.
        const bool failed = result.low == failure && result.high == failure;
        return {failed ? failure : 0u, result.high};
    }

    Pair tell_stream(Word stream) {
        Context local{};
        io.init(local);
        const auto result = tell_locked(stream, local);
        io.finish(local);
        return result;
    }

    Pair tell_locked(Word stream, Context& context) {
        io.frame();
        if (!stream) {
            context.dirty = 1;
            context.error = invalid_argument;
            io.invalid_context(context);
            return {failure, failure};
        }

        io.acquire(stream);
        const Pair result = io.position(stream, context);
        tell_release(stream);
        return result;
    }

private:
    Services& io;

    void tell_release(Word stream) { io.release(stream); }
};

} // namespace position
