#pragma once

#include "worker.hpp"

namespace position {

struct ThreadErrors {
    Word primary = 0;
    Word secondary = 0;
    bool operator==(const ThreadErrors&) const = default;
};

// The caller saves its return word before the release helper runs. Keep a
// snapshot for the tests so the order is visible even on error paths.
struct Release {
    Word saved_result;
    ThreadErrors errors;
    Context pending;
    bool operator==(const Release&) const = default;
};

struct Observation {
    Trace route;
    std::optional<Release> at_release;
    std::optional<Context> finished;
};

// One simulated thread. The two narrow entries share the same lock path.
// The wide entry passes the caller's context straight through to the worker.
class Tell32 {
public:
    Tell32(Device& device, ThreadErrors& errors) : device_(device), errors_(errors) {}

    const Observation& last() const { return last_; }
    bool idle() const { return owner_ == nullptr; }

    Word tell_stream(Stream* stream) {
        begin();
        last_.route.add("init");
        Context local{};
        const Word result = locked(stream, local, true);
        last_.route.add("finish");
        last_.finished = local;
        if (local.dirty) {
            // The owned invalid-argument path already obtained the error slot.
            last_.route.add(cached_ ? "publish_cached" : "publish");
            errors_.primary = local.error;
        }
        return result;
    }

    Word tell_locked(Stream* stream, Context& borrowed) {
        begin();
        return locked(stream, borrowed, false);
    }

    Offset forward_position(Stream* stream, Context& borrowed) {
        begin();
        last_.route.add("tail");
        return worker(stream, device_, borrowed);
    }

private:
    Device& device_;
    ThreadErrors& errors_;
    Observation last_;
    Stream* owner_ = nullptr;
    bool cached_ = false;

    void begin() {
        if (!idle())
            throw std::logic_error("Overlapping calls to a simulated thread");
        last_ = {};
        cached_ = false;
    }

    Word locked(Stream* stream, Context& context, bool owned) {
        last_.route.add("frame");
        if (!stream) {
            invalid_position(context);
            last_.route.add("invalid");
            if (owned) {
                last_.route.add("cache");
                cached_ = true;
            }
            return failure;
        }

        owner_ = stream;
        last_.route.add("acquire");
        last_.route.add("narrow");
        const Word result = narrow_position(stream, device_, context);
        last_.route.add("save");
        release(*stream, result, context);
        return result;
    }

    void release(Stream& stream, Word saved, const Context& pending) {
        last_.route.add("release_helper");
        if (&stream != owner_)
            throw std::logic_error("Release of a different stream");
        last_.at_release = Release{saved, errors_, pending};
        last_.route.add("release");
        owner_ = nullptr;
    }
};

} // namespace position
