#include "descriptor.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>

namespace {

using namespace descriptor;
using enum Action;

void require(bool ok, const char* message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

constexpr Event sentinel{write, invalid_descriptor};
constexpr Event set_error{error, 22};
constexpr Event rejected{invalid, 22};

Result exercise(const Request& request, Reply reply, bool accepted) {
    unsigned calls = 0;
    auto result = run(request, [&](const OpenInput& input) {
        require(accepted && calls == 0, "Unexpected service call");
        require(input.request == request, "Changed service inputs");
        require(input.initial_descriptor == invalid_descriptor, "Missing initial write");
        require(input.initial_acquired == 0, "Acquisition marker was not reset");
        ++calls;
        return reply;
    });
    require(calls == (accepted ? 1u : 0u), "Wrong service count");
    return result;
}

void validation_examples(Width width) {
    Request request{width, false, 1, 0x80000008u, 0x40, 0, 1};
    constexpr Reply reply{65, 2, 13, 0xdb};
    auto result = exercise(request, reply, false);
    require(!result.output && !result.flags_written && result.status == 22,
            "Absent output must stay absent");
    require(result.events == std::vector<Event>{set_error, rejected},
            "Unexpected side effect when output is absent");

    request.output_present = true;
    request.path_token = 0;
    result = exercise(request, reply, false);
    require(result.events == std::vector<Event>{sentinel, set_error, rejected},
            "Path rejection must follow the first write");

    request.path_token = 0xffffffffu;
    request.strict = 0x80000000u;
    request.permissions = 0x181;
    result = exercise(request, reply, false);
    require(result.output == invalid_descriptor && !result.flags_written &&
            result.events == std::vector<Event>{sentinel, set_error, rejected},
            "Strict permission rejection");
    request.strict = 0;
    result = exercise(request, reply, true);
    require(result.events == std::vector<Event>{sentinel, {service, 65}, {clear, 0xda, 1, 96},
                                                {release, 65}, sentinel},
            "Clear and release must precede the final write");
    require(result.output == invalid_descriptor && result.status == 13,
            "Failure must preserve status and reset output");
}

void cleanup_examples(Width width) {
    const Request q{width, true, 0xa5a5u, 3, 0x10, 0x180, 1};
    for (Word marker : {1u, 2u, 0x80000000u, 0xffffffffu}) {
        auto done = exercise(q, {0, marker, 0, 0xff}, true);
        require(done.events == std::vector<Event>{sentinel, {service, 0}, {release, 0}},
                "An acquired descriptor must be released on success");
        require(done.output == 0u && done.status == 0 && !done.flags_written,
                "Descriptor zero is valid and success leaves all flags alone");
    }
    const auto unowned = exercise(q, {64, 0, 5, 0xff}, true);
    require(unowned.events == std::vector<Event>{sentinel, {service, 64}, sentinel} &&
                !unowned.flags_written,
            "No release or flag write without acquisition");

    // Passing an existing callable must preserve its state across requests.
    struct Service {
        Word calls = 0;
        Reply operator()(const OpenInput&) { return {++calls, 0, 0, 0}; }
    };
    Service operation;
    const auto first = run(q, operation);
    const auto second = run(q, operation);
    require(first.output == 1u && second.output == 2u && operation.calls == 2,
            "The supplied service must keep its state");

    // Exercise both initial flag states on every row, including page boundaries.
    for (Word number = 0; number < 8192; ++number) {
        const auto page = static_cast<std::int32_t>(number / 64);
        const auto offset = 40 + (number % 64) * 56;
        for (Word bit : {0u, 1u}) {
            const Word expected = (number % 128) * 2;
            const auto flags = static_cast<std::uint8_t>(expected + bit);
            const auto failed = exercise(q, {number, 0x80000000u, 0xffffffffu, flags}, true);
            require(failed.flags_written == expected && failed.status == 0xffffffffu &&
                        failed.output == invalid_descriptor,
                    "Failure state changed");
            const std::vector<Event> events{
                sentinel,
                {service, number},
                {clear, expected, page, offset},
                {release, number},
                sentinel,
            };
            require(failed.events == events, "Wrong row, flag byte or release order");
        }
    }
}

// A text stream of inputs and ordered effects allows comparison on either ABI.
void print_case(const Request& q, const Reply& reply, const Result& result) {
    std::cout << (q.width == Width::byte ? 1 : 2) << ' ' << q.output_present << ' '
              << q.path_token << ' ' << q.strict << ' ' << q.permissions << ' '
              << reply.descriptor << ' ' << reply.acquired << ' ' << reply.status << ' '
              << +reply.flags << " | " << result.status << ' ';
    if (result.output) {
        std::cout << *result.output;
    } else {
        std::cout << '-';
    }
    std::cout << ' ' << +result.flags_written.value_or(reply.flags) << " |";
    for (const Event& e : result.events) {
        switch (e.action) {
        case write:   std::cout << " write=" << e.value; break;
        case error:   std::cout << " errno=" << e.value; break;
        case invalid: std::cout << " invalid=" << e.value; break;
        case service: std::cout << " service=" << e.value; break;
        case release: std::cout << " release=" << e.value; break;
        case clear:   std::cout << " clear=" << e.page << ',' << e.offset << ',' << e.value; break;
        }
    }
    std::cout << '\n';
}

void check_case(const Request& q, Reply reply, bool print) {
    const bool known_mask = q.permissions == 0 || q.permissions == 0x80 ||
                            q.permissions == 0x100 || q.permissions == 0x180;
    const bool accept = q.output_present && q.path_token && (!q.strict || known_mask);
    const auto result = exercise(q, reply, accept);
    const bool ok = accept && reply.status == 0;
    require(result.status == (accept ? reply.status : 22), "Return code mismatch");
    require(result.output.has_value() == q.output_present, "Output access mismatch");
    if (result.output) {
        require(*result.output == (ok ? reply.descriptor : invalid_descriptor), "Output mismatch");
    }
    const bool locked = accept && reply.acquired;
    require(result.flags_written.has_value() == (locked && !ok), "Unexpected flag access");
    std::vector<Event> expected;
    if (q.output_present) {
        expected.push_back(sentinel);
    }
    if (!accept) {
        expected.push_back(set_error);
        expected.push_back(rejected);
    } else {
        expected.push_back({service, reply.descriptor});
        if (locked && !ok) {
            const Word flags = reply.flags - reply.flags % 2u;
            require(result.flags_written == flags, "Unexpected flag value");
            expected.push_back({clear, flags, static_cast<std::int32_t>(reply.descriptor / 64),
                                40 + 56 * (reply.descriptor % 64)});
        }
        if (locked) {
            expected.push_back({release, reply.descriptor});
        }
        if (!ok) {
            expected.push_back(sentinel);
        }
    }
    require(result.events == expected, "Ordered effects differ");
    if (print) {
        print_case(q, reply, result);
    }
}

std::vector<Request> validation_inputs() {
    std::set<Word> masks{0, 0x80, 0x100, 0x180, 0x1ff, 0xffffffffu};
    for (unsigned bit = 0; bit < 32; ++bit) {
        masks.insert(Word{1} << bit);
    }
    std::vector<Request> requests;
    for (bool output : {false, true}) {
        for (Word path : {0u, 1u}) {
            for (Word strict : {0u, 1u, 0x80000000u}) {
                for (Word mask : masks)
                    requests.push_back({Width::byte, output, path, 0x80000008u, 0x40, mask, strict});
            }
        }
    }
    return requests;
}

void matrix(bool print) {
    constexpr std::array<Reply, 6> replies{{
        {65, 0, 9, 0xdb}, {0, 0, 0, 0x71}, {64, 1, 0, 0x81},
        {63, 1, 5, 0xff}, {65, 2, 13, 0x02}, {127, 1, 0xffffffffu, 0x01}
    }};
    unsigned cases = 0;
    for (auto request : validation_inputs()) {
        for (Reply reply : replies) {
            for (Width width : {Width::byte, Width::wide}) {
                request.width = width;
                check_case(request, reply, print);
                ++cases;
            }
        }
    }
    require(cases == 5184, "Fixture count changed");
}

} // namespace

int main(int argc, char** argv) {
    const bool print = argc == 2 && std::string_view(argv[1]) == "--matrix";
    if (argc != 1 && !print) {
        return EXIT_FAILURE;
    }
    try {
        for (auto width : {descriptor::Width::byte, descriptor::Width::wide}) {
            validation_examples(width);
            cleanup_examples(width);
        }
        matrix(print);
        if (!print) {
            std::cout << "Passed 5184 fixtures and 32768 page and row checks.\n";
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
