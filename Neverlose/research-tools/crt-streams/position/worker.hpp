#pragma once

#include "buffered.hpp"

namespace position {

inline Offset invalid_position(Context& context) {
    context.dirty = 1;
    context.error = invalid_argument;
    return error_position;
}

struct BufferHelpers {
    Offset read(const Stream& stream, Device& device, Offset position, Offset offset) const {
        return read_position(stream, device, position, offset);
    }
    Offset text(const Stream& stream, Device& device, Offset position) const {
        return text_position(stream, device, position);
    }
};

// The optional helper type lets the worker tests isolate the two delegate
// returns. The normal caller uses both buffer routines above.
template <class Helpers = BufferHelpers>
Offset worker(Stream* stream, Device& device, Context& context, Helpers delegates = {}) {
    auto& trace = device.worker;
    if (!stream) {
        trace.add("invalid_context");
        return invalid_position(context);
    }

    trace.add("descriptor");
    if (stream->count & 0x80000000u)
        stream->count = 0;
    trace.add("current");
    const auto position = device.current();
    if (position & sign_bit)
        return error_position;
    if (!stream->has_buffer())
        return position - stream->count;

    Offset offset = stream->prefix.size();
    if (stream->reading() || stream->writing()) {
        if (stream->needs_text_scan()) {
            trace.add("text_position");
            return delegates.text(*stream, device, position);
        }
        if (stream->translated()) {
            trace.add("prefix_newlines");
            offset += newline_bytes(stream->prefix, stream->wide());
        }
    } else if (!stream->update_mode()) {
        return invalid_position(context);
    }

    if (!position)
        return offset;
    if (stream->reading()) {
        trace.add("read_position");
        return delegates.read(*stream, device, position, offset);
    }
    if (stream->encoding == 1) {
        trace.add("half_offset");
        offset = scale(offset, stream->encoding);
    }
    return position + offset;
}

template <class Helpers = BufferHelpers>
Word narrow_position(Stream* stream, Device& device, Context& context, Helpers delegates = {}) {
    device.worker.add("narrow");
    const auto value = worker(stream, device, context, delegates);
    // Only positive overflow is rejected. Negative results retain their
    // low 32 bits even when the full value is below the signed 32-bit range.
    constexpr Offset max_signed_position32 = 0x7fffffffu;
    if (value > max_signed_position32 && value < sign_bit) {
        invalid_position(context);
        return failure;
    }
    return static_cast<Word>(value);
}

inline Pair split(Offset offset) {
    return {static_cast<Word>(offset), static_cast<Word>(offset >> 32)};
}

// Supply the service interface used by position.hpp. Each instance models
// one stream. Context publication belongs to finish, after lock release.
template <class Helpers = BufferHelpers> class Session {
public:
    Session(Stream& input, Device& device, Helpers delegates = {})
        : input_(input), device_(device), helpers_(delegates) {}

    Context last_context{};
    Trace trace;
    Word primary_error = 0x21436587;
    Word secondary_error = 0x10203040;

    bool idle() const { return owner_ == 0 && active_ == nullptr; }

    Word& primary() {
        trace.add("primary");
        return primary_error;
    }

    void invalid() { trace.add("invalid"); }
    void frame() { trace.add("frame"); }
    void invalid_context(Context&) { trace.add("invalid_context"); }

    void init(Context& context) {
        if (!idle())
            throw std::logic_error("Overlapping context");
        active_ = &context;
        trace.add("init");
    }

    void finish(Context& context) {
        if (owner_ || active_ != &context)
            throw std::logic_error("Context finished before release");
        trace.add("finish");
        last_context = context;
        if (context.dirty)
            primary_error = context.error;
        active_ = nullptr;
    }

    void acquire(Word stream) {
        if (owner_ || !stream)
            throw std::logic_error("Invalid stream lock");
        owner_ = stream;
        trace.add("acquire");
    }

    Pair position(Word stream, Context& context) {
        require_owner(stream, context);
        trace.add("position");
        return split(worker(&input_, device_, context, helpers_));
    }

    Word narrow(Word stream, Context& context) {
        require_owner(stream, context);
        trace.add("narrow");
        return narrow_position(&input_, device_, context, helpers_);
    }

    void release(Word stream) {
        if (!stream || stream != owner_)
            throw std::logic_error("Unpaired stream release");
        trace.add("release");
        owner_ = 0;
    }

private:
    void require_owner(Word stream, const Context& context) const {
        if (!stream || stream != owner_ || (active_ && active_ != &context))
            throw std::logic_error("Wrong stream or context");
    }

    Stream& input_;
    Device& device_;
    Helpers helpers_;
    Context* active_ = nullptr;
    Word owner_ = 0;
};

} // namespace position
