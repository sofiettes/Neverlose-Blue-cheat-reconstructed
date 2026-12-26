#include "worker.hpp"

#include <iostream>
#include <iterator>

namespace {
using namespace position;

struct BufferInput {
    Word count, flags, encoding, mode, extra, capacity;
    const char* prefix;
    const char* remainder;
};

struct WorkerCase {
    BufferInput input;
    bool narrow, present;
    Offset position, read_reply, text_reply, result;
    Word count, error;
    std::uint8_t dirty;
    const char* trace;
};

struct HelperCase {
    BufferInput input;
    bool text;
    Offset position, offset, base, start_reply, end_reply, restore_reply;
    bool ok;
    const char* data;
    Offset direct, joined;
    const char* helper_trace;
    const char* seeks;
    const char* worker_trace;
};

#include "fixtures/arithmetic.inc"

void check(bool valid, const char* message) {
    if (!valid)
        throw std::runtime_error(message);
}

unsigned nibble(char value) {
    if (value >= '0' && value <= '9')
        return static_cast<unsigned>(value - '0');
    if (value >= 'a' && value <= 'f')
        return static_cast<unsigned>(value - 'a') + 10;
    throw std::invalid_argument("Invalid fixture byte");
}

Bytes decode(std::string_view hex) {
    check(hex.size() % 2 == 0, "Odd hex length");
    Bytes result;
    for (std::size_t i = 0; i < hex.size(); i += 2)
        result.push_back(static_cast<std::uint8_t>(16 * nibble(hex[i]) + nibble(hex[i + 1])));
    return result;
}

Stream make_stream(const BufferInput& input) {
    return {input.count, input.flags,    input.encoding,       input.mode,
            input.extra, input.capacity, decode(input.prefix), decode(input.remainder)};
}

Device make_device(const HelperCase& test) {
    Device device;
    device.position = test.position;
    device.base = test.base;
    device.start_reply = test.start_reply;
    device.end_reply = test.end_reply;
    device.restore_reply = test.restore_reply;
    device.ok = test.ok;
    device.data = decode(test.data);
    device.lengths[0xc3] = 1;
    device.lengths[0xe2] = 2;
    device.lengths[0xf0] = 3;
    return device;
}

std::string seek_signature(const Device& device) {
    std::string result;
    for (const auto& seek : device.seeks) {
        if (!result.empty())
            result += ' ';
        result += std::to_string(static_cast<Word>(seek.origin));
        result += ',';
        result += std::to_string(seek.offset);
    }
    return result;
}

// Only the isolated worker fixtures supply these two results. The integrated
// cases below always use BufferHelpers and its device-level replies.
struct Supplied {
    Offset read_reply;
    Offset text_reply;
    Offset read(const Stream&, Device&, Offset, Offset) const { return read_reply; }
    Offset text(const Stream&, Device&, Offset) const { return text_reply; }
};

struct Output {
    Word before = 0xc0ffee01;
    Pair pair{0x11223344, 0x55667788};
    Word after = 0xc0ffee02;
};

template <class Helpers> void check_save(Session<Helpers>& session, Offset value, bool dirty) {
    Output output;
    Positioning api(session);
    const auto saved = api.save_position(1, &output.pair);
    const Word status = value == UINT64_MAX ? 0xffffffffu : 0u;
    check(saved.status == status && saved.high == static_cast<Word>(value >> 32), "Save result");
    check(output.before == 0xc0ffee01 && output.after == 0xc0ffee02, "Destination guard");
    check(output.pair.low == static_cast<Word>(value) &&
              output.pair.high == static_cast<Word>(value >> 32),
          "Stored position");
    check(session.idle() && session.trace.calls == "init frame acquire position release finish",
          "Wrapper service sequence");
    check(session.last_context == (dirty ? Context{22, 1} : Context{}), "Wrapper context");
    check(session.primary_error == (dirty ? 22u : 0x21436587u) && session.secondary_error == 0x10203040,
          "Wrapper error publication");
}

void check_worker(const WorkerCase& test) {
    auto stream = make_stream(test.input);
    auto* pointer = test.present ? &stream : nullptr;
    Device device;
    device.position = test.position;
    Context context{0x13572468, 0};
    const Supplied replies{test.read_reply, test.text_reply};
    const auto actual = test.narrow ? narrow_position(pointer, device, context, replies)
                                    : worker(pointer, device, context, replies);
    check(actual == test.result && stream.count == test.count, "Worker arithmetic or count");
    check(context == Context{test.error, test.dirty}, "Worker error fields");
    check(device.worker.calls == test.trace && device.helper.calls.empty(), "Worker call sequence");
    check(seek_signature(device) == (test.present ? "1,0" : ""), "Worker seek request");

    // The full-width caller passes an existing stream after validation.
    // Include dirty contexts to distinguish publication from failure alone.
    if (!test.present || test.narrow)
        return;
    auto nested = make_stream(test.input);
    Device nested_device;
    nested_device.position = test.position;
    Session session(nested, nested_device, replies);
    check_save(session, test.result, test.dirty != 0);
    check(nested.count == test.count && nested_device.worker.calls == test.trace,
          "Nested worker state");
    check(seek_signature(nested_device) == "1,0" && nested_device.helper.calls.empty(), "Nested seek");
}

void check_helper(const HelperCase& test) {
    auto stream = make_stream(test.input);
    auto isolated = make_device(test);
    const auto value = test.text ? text_position(stream, isolated, test.position)
                                 : read_position(stream, isolated, test.position, test.offset);
    check(value == test.direct, "Direct helper result");
    check(isolated.helper.calls == test.helper_trace && isolated.worker.calls.empty(),
          "Direct helper calls");
    check(seek_signature(isolated) == test.seeks, "Direct helper seeks");

    // Start again from the unmodified input. The integrated worker computes
    // its own offset, which may differ from the direct fixture's offset.
    auto device = make_device(test);
    Session<> session(stream, device);
    check_save(session, test.joined, false);
    check(device.worker.calls == test.worker_trace && device.helper.calls == test.helper_trace,
          "Integrated worker and helper calls");
    const auto expected = std::string("1,0") + (*test.seeks ? " " : "") + test.seeks;
    check(seek_signature(device) == expected, "Integrated device seeks");
    const auto reads =
        std::string_view(test.helper_trace).find("read_bytes") == std::string_view::npos ? 0u : 1u;
    check(device.reads == reads && isolated.reads == reads, "Virtual read count");
    check(stream.count == test.input.count, "Unexpected count change");

    // Exercise both public tell routes without the save adapter, including
    // preservation of a borrowed context and the absence of finish there.
    for (bool borrowed : {false, true}) {
        auto other = make_device(test);
        auto input = make_stream(test.input);
        Session<> caller(input, other);
        Positioning api(caller);
        Context context{0x13572468, 0};
        const auto result = borrowed ? api.tell_locked(1, context) : api.tell_stream(1);
        check((Offset{result.high} << 32 | result.low) == test.joined, "Tell result");
        check(caller.idle() && context == Context{0x13572468, 0}, "Borrowed context");
        const char* trace =
            borrowed ? "frame acquire position release" : "init frame acquire position release finish";
        check(caller.trace.calls == trace, "Tell lock order");
        check(other.seeks == device.seeks && other.reads == device.reads, "Tell device operations");
        check(other.worker.calls == test.worker_trace && other.helper.calls == test.helper_trace,
              "Tell calls");
    }

    auto narrow_device = make_device(test);
    auto narrow_input = make_stream(test.input);
    Context context{0x13572468, 0};
    const auto narrow = narrow_position(&narrow_input, narrow_device, context);
    const auto signed_result = std::bit_cast<std::int64_t>(test.joined);
    const bool overflow = signed_result > INT32_MAX;
    check(narrow == (overflow ? 0xffffffffu : static_cast<Word>(test.joined)), "Narrow result");
    check(context == (overflow ? Context{22, 1} : Context{0x13572468, 0}), "Narrow overflow error");
    check(narrow_device.seeks == device.seeks && narrow_device.reads == device.reads,
          "Narrow device operations");
    check(narrow_device.worker.calls == std::string("narrow ") + test.worker_trace &&
              narrow_device.helper.calls == test.helper_trace,
          "Narrow helper order");
}

template <class T, std::size_t N, class Test>
void replay(const char* label, const T (&items)[N], Test test) {
    std::size_t index = 0;
    for (const auto& item : items) {
        ++index;
        try {
            test(item);
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string(label) + " case " + std::to_string(index) +
                                     " failed. " + e.what());
        }
    }
}

void check_totals() {
    Word narrow = 0, success = 0, failed = 0, published = 0;
    for (const auto& item : workers) {
        if (item.narrow)
            ++narrow;
        else if (item.present) {
            if (item.dirty)
                ++published;
            else if (item.result == UINT64_MAX)
                ++failed;
            else
                ++success;
        }
    }
    check(narrow == 957 && success == 665 && failed == 163 && published == 128, "Worker group sizes");
    Word text = 0, read = 0, failures = 0, distinct = 0;
    for (const auto& item : helpers) {
        item.text ? ++text : ++read;
        failures += Word(item.joined == UINT64_MAX);
        distinct += Word(item.direct != item.joined);
    }
    check(text == 263 && read == 363 && failures == 186 && distinct == 140, "Helper group sizes");
    std::cout << "Matched 1914 worker and adapter cases and 956 nested saves.\n";
    std::cout << "Matched 363 buffered reads, 263 translations and 626 complete save calls.\n";
    std::cout << "Checked both tell routes and the narrow adapter on all 626 device scripts.\n";
    std::cout << "Complete calls returned 440 successes and 186 failures. " << distinct
              << " results differed from the direct helper examples.\n";
}
} // namespace

int main() {
    try {
        static_assert(std::size(workers) == 1914 && std::size(helpers) == 626);
        replay("Worker", workers, check_worker);
        replay("Helper", helpers, check_helper);
        check_totals();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
