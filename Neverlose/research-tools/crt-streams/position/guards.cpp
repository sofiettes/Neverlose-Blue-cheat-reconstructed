#include "worker.hpp"

#include <iostream>
#include <iterator>

namespace {
using namespace position;

struct Restore {
    Offset reply, text, buffered;
};

#include "fixtures/restores.inc"

constexpr Offset location = 0x100000005ull;
constexpr Offset base = 0x100000003ull;

void check(bool valid, const char* message) {
    if (!valid)
        throw std::runtime_error(message);
}

Device translated_device(Offset restore) {
    Device device;
    device.base = device.start_reply = base;
    device.restore_reply = restore;
    device.data = {'A'};
    device.lengths[0xc3] = 1;
    device.lengths[0xe2] = 2;
    device.lengths[0xf0] = 3;
    return device;
}

void restoration() {
    static_assert(std::size(restores) == 12);
    const Stream translated{2, 0x41, 1, 129, 2, 0, {'A', 0}, {}};
    const Stream buffered{2, 0x41, 0, 129, 0, 4096, {'A', 10}, {'A', 'B'}};
    Word text_failures = 0, read_failures = 0;
    for (const auto& test : restores) {
        auto first = translated_device(test.reply);
        const auto text = text_position(translated, first, location);
        check(text == test.text && first.reads == 1, "Translated restore reply");
        check(first.seeks ==
                  std::vector<Seek>{{Seek::Origin::begin, base}, {Seek::Origin::begin, location}},
              "Translated seek sequence");
        Device second;
        second.end_reply = 5;
        second.restore_reply = test.reply;
        const auto read = read_position(buffered, second, location, 3);
        check(read == test.buffered && !second.reads, "Buffered restore reply");
        check(second.seeks ==
                  std::vector<Seek>{{Seek::Origin::end, 0}, {Seek::Origin::begin, location}},
              "Buffered seek sequence");
        text_failures += Word(text == error_position);
        read_failures += Word(read == error_position);
    }
    check(text_failures == 5 && read_failures == 1, "Restore rejection totals");

    auto device = translated_device(location);
    device.ok = false;
    check(text_position(translated, device, location) == error_position, "Failed read status");
    check(device.reads == 1 && device.seeks == std::vector<Seek>{{Seek::Origin::begin, base}},
          "A failed device read must skip restoration");
    std::cout
        << "Matched 12 paired restores and one failed read. Rejections were 5 text and 1 buffered.\n";
}

// The entire raw read fits in the supplied device buffer. Each leading
// sequence represents a single translated character, including CRLF.
Word text_bounds() {
    Word cases = 0;
    const Bytes sequences[] = {{'A'}, {13, 10}, {0xc3, 0xa9}, {0xe2, 0x82, 0xac}};
    const Offset replies[] = {1, 0x7fffffff, 0xffffffff, 0x100000001ull, 0x7fffffffffffffffull};
    for (const auto& sequence : sequences) {
        for (auto reply : replies) {
            for (Word units : {0u, 1u, 2u, 8u, 15u}) {
                Stream stream;
                stream.count = 2;
                for (Word i = 0; i < units; ++i)
                    stream.prefix.insert(stream.prefix.end(), {'A', 0});
                auto device = translated_device(reply);
                device.data.resize(4096);
                for (std::size_t i = 0; i < device.data.size(); ++i)
                    device.data[i] = sequence[i % sequence.size()];
                const auto expected = base + Offset{units} * sequence.size();
                check(text_position(stream, device, reply) == expected, "Translated sequence length");
                check(device.reads == 1 && device.seeks.size() == 2, "Full-size seek count");
                ++cases;
            }
        }
    }
    return cases;
}

Word buffer_bounds() {
    Word cases = 0;
    for (Word encoding : {0u, 1u, 2u}) {
        for (Word size : {7u, 8u, 509u, 510u, 511u, 512u, 513u, 514u, 515u, 516u}) {
            if (encoding && size % 2)
                continue;
            for (Word mode : {129u, 133u}) {
                for (Word flags : {0x41u, 0x141u}) {
                    Stream stream{size - 2, flags, encoding, mode,
                                  0,        640,   {'x', 0}, Bytes(size - 2, 'A')};
                    Device device;
                    device.end_reply = base + 2;
                    device.restore_reply = base;
                    const Word offset = encoding == 1 ? 1u : 2u;
                    const Word capacity = size <= 512 && flags == 0x41 ? 512u : 640u;
                    const Word extra = mode == 133 ? (encoding ? 2u : 1u) : 0u;
                    const Word divisor = encoding == 1 ? 2u : 1u;
                    const Offset expected = base + offset / divisor - (capacity + extra) / divisor;
                    check(read_position(stream, device, base, offset) == expected,
                          "Read capacity boundary");
                    check(device.seeks.size() == 2 && !device.reads, "Read capacity seek count");
                    ++cases;
                }
            }
        }
    }
    return cases;
}

// Keep the same wide buffer and vary the two extra-unit flags independently.
// At the end, the unread LF expands the four buffered bytes to six.
void buffer_adjustments() {
    for (bool end_extra : {false, true}) {
        for (bool restore_extra : {false, true}) {
            const Word flags = 0x41u | (end_extra ? 0x20u : 0u);
            const Word mode = 0x81u | (restore_extra ? 0x04u : 0u);
            const Stream stream{2, flags, 2, mode, 0, 640, {'x', 0}, {10, 0}};

            Device at_end;
            at_end.end_reply = location;
            const Offset end_span = end_extra ? 8u : 6u;
            check(read_position(stream, at_end, location, 2) == location + 2 - end_span,
                  "End span depends on the stream flag");
            check(at_end.seeks.size() == 1, "End span needs no restoration");

            Device restored;
            restored.end_reply = location + 10;
            restored.restore_reply = location;
            const Offset restored_span = restore_extra ? 514u : 512u;
            check(read_position(stream, restored, location, 2) == location + 2 - restored_span,
                  "Restored span depends on the descriptor mode");
            check(restored.seeks.size() == 2, "Capacity span needs restoration");
        }
    }
}

Word position_bounds() {
    Word cases = 0;
    for (Word low : {0u, 1u, 0x7fffffffu, 0x80000000u, 0x80000001u, 0xfffffffeu, 0xffffffffu}) {
        for (Word high : {0u, 1u, 0x7fffffffu, 0x80000000u, 0xffffffffu}) {
            Stream stream{3, 0, 0, 1, 0, 0, {'a', 'b'}, {}};
            Device device;
            device.position = Offset{high} << 32 | low;
            Context context{0x13572468, 0};
            const auto expected = high > 0x7fffffff ? error_position : device.position - 3;
            check(worker(&stream, device, context) == expected, "High and low word boundary");
            check(!context.dirty && context.error == 0x13572468, "Seek failure changed context");
            ++cases;
        }
    }
    return cases;
}

template <class Action> void expect_invalid(Action action) {
    try {
        action();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("Invalid model input accepted");
}

void arithmetic_guards() {
    const std::int64_t limits[] = {INT32_MIN, INT32_MIN + 1, -2, -1, 0, 1, 2, INT32_MAX - 1, INT32_MAX};
    Word pairs = 0;
    for (auto left : limits) {
        check(scale(static_cast<Offset>(left), 1) == static_cast<Offset>(left / 2), "Signed division");
        for (auto right : limits) {
            const Offset low_sum = Offset{static_cast<Word>(left)} + static_cast<Word>(right);
            const Word high = Word(0u - Word(left < 0)) + Word(0u - Word(right < 0)) +
                              static_cast<Word>(low_sum >> 32);
            const Offset sum = Offset{high} << 32 | static_cast<Word>(low_sum);
            check(sum == static_cast<Offset>(left + right) && (high == 0 || high == 0xffffffff),
                  "Carry into signed high word");
            ++pairs;
        }
    }
    check(pairs == 81, "Signed sum count");
    auto device = translated_device(location);
    device.data.assign(4096, 'A');
    for (Word units = 1; units <= 4096; ++units)
        check(translated_span(device, units) == units, "Scan count");
    check(translated_span(device, 4097) == 4096, "Stop at the end of the read");
    device.data = {0xc3};
    check(translated_span(device, 1) == 2, "Final lead displacement");
    device.data = {13};
    check(translated_span(device, 1) == 1, "Final carriage return");

    // These are precondition checks in the portable model. They make no
    // assertions about how a native runtime handles invalid buffers.
    device.data.resize(4097);
    expect_invalid([&] { device.read(); });
    expect_invalid([] { newline_bytes(Bytes{10}, true); });
    Stream stream{2, 0x41, 1, 129, 2, 640, {'A'}, {}};
    expect_invalid([&] { text_position(stream, device, location); });
    device.end_reply = location;
    expect_invalid([&] { read_position(stream, device, location, 0); });
    std::cout << "Checked 81 signed sums, 4096 scan counts and four model input guards.\n";
}
} // namespace

int main() {
    try {
        restoration();
        buffer_adjustments();
        check(text_bounds() == 100 && buffer_bounds() == 80 && position_bounds() == 35,
              "Boundary totals");
        std::cout << "Checked 100 translated, 80 buffered and 35 worker boundary cases.\n";
        arithmetic_guards();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
