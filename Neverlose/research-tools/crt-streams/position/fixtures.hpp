#pragma once

#include "worker.hpp"

#include <iostream>
#include <iterator>

namespace {
using namespace position;

enum class Route { wide, narrow, text, read };
struct Buffer {
    const char* data;
    std::size_t size;

    Bytes bytes() const { return Bytes(data, data + size); }
};

struct Example {
    Route route;
    Word present, count, flags, capacity, mode, encoding, extra;
    Offset position, offset, base, first_seek, restore;
    Word ok;
    Buffer prefix, remaining, data;
    Offset result;
    Word final_count, error, dirty;
    const char* worker_trace;
    const char* helper_trace;
};

#include "fixtures/joined.inc"

void check(bool valid, const char* message) {
    if (!valid)
        throw std::runtime_error(message);
}

struct Fixture {
    Stream stream;
    Device device;
    Context context{0x13572468, 0};

    explicit Fixture(const Example& q)
        : stream{q.count, q.flags,    q.encoding,       q.mode,
                 q.extra, q.capacity, q.prefix.bytes(), q.remaining.bytes()} {
        device.position = q.position;
        device.base = q.base;
        device.start_reply = device.end_reply = q.first_seek;
        device.restore_reply = q.restore;
        device.ok = q.ok != 0;
        device.data = q.data.bytes();
        device.lengths[0xc3] = 1;
        device.lengths[0xe2] = 2;
        device.lengths[0xf0] = 3;
    }

    void verify(const Example& q) const {
        check(stream.count == q.final_count, "Final count");
        check(stream.prefix == q.prefix.bytes() && stream.remainder == q.remaining.bytes(),
              "Stream bytes changed");
        check(device.worker.calls == q.worker_trace && device.helper.calls == q.helper_trace,
              "Service order");
        const std::string_view outer = q.worker_trace, inner = q.helper_trace;
        std::vector<Seek> expected;
        if (outer.find("current") != outer.npos)
            expected.push_back({Seek::Origin::current, 0});
        if (inner.find("seek_end") != inner.npos)
            expected.push_back({Seek::Origin::end, 0});
        if (inner.find("seek_base") != inner.npos)
            expected.push_back({Seek::Origin::begin, q.base});
        if (inner.find("restore_") != inner.npos)
            expected.push_back({Seek::Origin::begin, q.position});
        check(device.seeks == expected, "Seek argument or order");
        check(device.reads == Word(inner.find("read_bytes") != inner.npos), "Read count");
    }
};

} // namespace
