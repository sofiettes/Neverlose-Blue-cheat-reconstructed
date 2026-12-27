#pragma once

#include "device.hpp"

#include <bit>

namespace position {

// Narrow LF contributes one extra byte. Wide LF must occupy an aligned
// little-endian unit and contributes two bytes.
inline Offset newline_bytes(View data, bool wide) {
    const std::size_t stride = wide ? 2 : 1;
    if (data.size() % stride)
        throw std::invalid_argument("Incomplete wide character");
    Offset extra = 0;
    for (std::size_t i = 0; i < data.size(); i += stride) {
        if (data[i] == 10 && (!wide || data[i + 1] == 0))
            extra += stride;
    }
    return extra;
}

inline Offset scale(Offset value, Word encoding) {
    if (encoding != 1)
        return value;
    // Division of signed integers rounds toward zero, including negative
    // capacities. Addition and subtraction use unsigned 64-bit wraparound.
    return static_cast<Offset>(std::bit_cast<std::int64_t>(value) / 2);
}

namespace detail {

// At the end of the device, count newlines in the entire buffer, including
// the bytes that the caller has yet to consume.
inline Offset span_at_end(const Stream& stream, Offset buffered) {
    if (stream.remainder.size() != stream.count)
        throw std::invalid_argument("Incomplete buffered read");
    Bytes full = stream.prefix;
    full.insert(full.end(), stream.remainder.begin(), stream.remainder.end());
    return buffered + newline_bytes(full, stream.wide()) + stream.extra_bytes_at_end();
}

// After a successful restore, use the capacity and the descriptor mode.
// The stored capacity is a signed 32-bit value extended to the offset width.
inline Offset span_after_restore(const Stream& stream, Offset buffered) {
    constexpr Offset default_capacity = 512;
    const Offset capacity = buffered <= default_capacity && stream.uses_default_capacity()
                                ? default_capacity
                                : static_cast<Offset>(std::bit_cast<std::int32_t>(stream.capacity));
    return capacity + stream.extra_bytes_after_restore();
}

} // namespace detail

inline Offset read_position(const Stream& stream, Device& device, Offset position, Offset offset) {
    auto& trace = device.helper;
    trace.add("read_descriptor");
    if (stream.count == 0)
        return position;

    Offset span = stream.prefix.size() + Offset{stream.count};
    if (!stream.translated()) {
        trace.add("binary_span");
    } else {
        trace.add("seek_end");
        if (device.end() == position) {
            trace.add("buffer_newlines");
            span = detail::span_at_end(stream, span);
        } else {
            trace.add("restore_read");
            if (device.restore(position) == error_position)
                return error_position;
            span = detail::span_after_restore(stream, span);
        }
        trace.add("text_span");
    }

    const Offset scaled_span = scale(span, stream.encoding);
    trace.add("scale_offset");
    return position + scale(offset, stream.encoding) - scaled_span;
}

// Count translated units in the supplied device bytes. CR treats an
// immediately following LF as part of one unit. Other bytes consult the
// signed extension table. A final lead can advance beyond the last byte.
inline Offset translated_span(const Device& device, std::size_t units) {
    std::int64_t cursor = 0;
    const auto end = static_cast<std::int64_t>(device.data.size());
    for (std::size_t unit = 0; unit < units && cursor < end; ++unit) {
        if (cursor < 0)
            throw std::invalid_argument("Lead table stepped before the buffer");
        const auto lead = device.data[static_cast<std::size_t>(cursor++)];
        if (lead == 13) {
            if (cursor < end && device.data[static_cast<std::size_t>(cursor)] == 10)
                ++cursor;
        } else {
            cursor += std::bit_cast<std::int8_t>(device.lengths[lead]);
        }
    }
    return static_cast<Offset>(cursor);
}

inline Offset text_position(const Stream& stream, Device& device, Offset position) {
    auto& trace = device.helper;
    trace.add("reserve");
    trace.add("text_descriptor");
    const auto finish = [&](Offset result) {
        trace.add("epilogue");
        return result;
    };
    if (!stream.count)
        return finish(position);

    if (stream.prefix.size() % 2)
        throw std::invalid_argument("Incomplete translated prefix");
    trace.add("split_units");
    const auto units = stream.prefix.size() / 2;
    trace.add("seek_base");
    const auto start = device.start();
    if (start != device.base)
        return finish(error_position);

    trace.add("read_bytes");
    if (!device.read())
        return finish(error_position);

    // Restoration precedes the length check. Any nonnegative reply passes.
    trace.add("restore_text");
    if ((device.restore(position) & sign_bit) || units > device.data.size())
        return finish(error_position);
    return finish(start + translated_span(device, units));
}

} // namespace position
