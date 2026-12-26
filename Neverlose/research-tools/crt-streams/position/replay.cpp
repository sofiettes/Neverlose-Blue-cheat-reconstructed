#include "position.hpp"

#include <iterator>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace position;

enum class Root { save_position, tell_stream, tell_locked };

struct Input {
    Root root;
    Word stream;
    bool destination;
    Pair reply;
    Word primary, secondary;
};

struct Guarded {
    Word before;
    Pair data;
    Word after;
    bool operator==(const Guarded&) const = default;
};

constexpr Guarded untouched{0xc0ffee01, {0x11223344, 0x55667788}, 0xc0ffee02};
constexpr Context borrowed{0x13572468, 0};

struct Outcome {
    SaveResult result;
    Guarded storage;
    Context context;
    Word primary, secondary;
    std::string trace;
    bool operator==(const Outcome&) const = default;
};

struct Case {
    const char* name;
    Input input;
    Outcome expected;
};

#include "fixtures/cases.inc"

void check(bool valid, const char* message) {
    if (!valid)
        throw std::runtime_error(message);
}

// This test runtime owns no host file. A borrowed context belongs to the
// direct locked caller. Only a locally initialized context reaches finish.
class Runtime {
public:
    explicit Runtime(const Input& input)
        : source(input), reply(input.reply), primary_error(input.primary),
          secondary_error(input.secondary) {}

    const Input& source;
    Pair reply;
    Word primary_error, secondary_error;
    Guarded storage = untouched;
    Context snapshot{};
    Context* active = nullptr;
    Word owner = 0;
    bool observed = false;
    std::string trace;

    Word& primary() {
        record("primary");
        return primary_error;
    }

    void invalid() {
        check(primary_error == 22 && !active && !owner, "Argument service before error");
        record("invalid");
    }

    void init(Context& context) {
        check(!active && !owner && context == Context{}, "Context creation");
        active = &context;
        record("init");
    }

    void finish(Context& context) {
        check(active == &context && !owner, "Finish before release");
        if (context.dirty)
            primary_error = context.error;
        snapshot = context;
        active = nullptr;
        record("finish");
    }

    void frame() {
        check(active && !owner, "Frame outside context");
        record("frame");
    }

    void invalid_context(Context& context) {
        check(!source.stream && !owner && &context == active, "Invalid stream context");
        check(context.error == 22 && context.dirty == 1, "Missing dirty error before callback");
        record("invalid_context");
    }

    void acquire(Word stream) {
        check(!owner && stream && stream == source.stream, "Wrong stream lock");
        owner = stream;
        record("acquire");
    }

    const Pair& position(Word stream, Context& context) {
        check(owner && owner == stream && &context == active && !observed, "Position service order");
        observed = true;
        record("position");
        return reply;
    }

    void release(Word stream) {
        check(owner && owner == stream && observed, "Release without position lookup");
        owner = 0;
        record("release");
        // Poison the service-owned reply so retaining a reference across
        // release cannot accidentally satisfy the return-value checks.
        reply.low ^= 0xffffffffu;
        reply.high ^= 0xffffffffu;
    }

private:
    void record(const char* item) {
        check(storage == untouched, "Destination changed before service sequence completed");
        if (!trace.empty())
            trace += ' ';
        trace += item;
    }
};

Outcome run(const Input& input) {
    Runtime io(input);
    Positioning api(io);
    SaveResult result{};
    if (input.root == Root::save_position) {
        result = api.save_position(input.stream, input.destination ? &io.storage.data : nullptr);
    } else {
        Pair value{};
        if (input.root == Root::tell_stream) {
            value = api.tell_stream(input.stream);
        } else {
            auto context = borrowed;
            io.active = &context;
            value = api.tell_locked(input.stream, context);
            io.snapshot = context;
            io.active = nullptr;
        }
        result = {value.low, value.high};
    }
    check(!io.active && !io.owner, "Context or lock still active");
    return {result, io.storage, io.snapshot, io.primary_error, io.secondary_error, io.trace};
}

void replay() {
    check(std::size(cases) == 32, "Fixture count");
    for (const auto& test : cases) {
        const auto actual = run(test.input);
        check(actual == test.expected, test.name);
    }
    std::cout << "Matched 32 projected calls, including both guards and service order.\n";
}

// An independent 64-bit comparison checks the model's two-word predicate.
void check_pair(Root root, std::uint64_t value) {
    const Pair pair{static_cast<Word>(value), static_cast<Word>(value >> 32)};
    const Input input{root, 1, true, pair, 0x88888888, 0x77777777};
    auto result = run(input);
    const bool save = root == Root::save_position;
    const Word status = value == UINT64_MAX ? 0xffffffffu : 0u;
    check(result.result == SaveResult{save ? status : pair.low, pair.high}, "Position half mismatch");
    auto expected = untouched;
    if (save)
        expected.data = pair;
    check(result.storage == expected, "Destination overwrite");
    check(result.context == (root == Root::tell_locked ? borrowed : Context{}),
          "Unexpected dirty context");
    check(result.primary == input.primary && result.secondary == input.secondary, "Error preservation");
    const char* expected_trace = root == Root::tell_locked
                                     ? "frame acquire position release"
                                     : "init frame acquire position release finish";
    check(result.trace == expected_trace, "Valid stream service order");
}

void sweep_pairs() {
    Word count = 0;
    for (unsigned index = 0; index < 8; ++index) {
        const unsigned shift = index * 8;
        const auto mask = std::uint64_t{255} << shift;
        for (std::uint64_t byte = 0; byte < 256; ++byte) {
            check_pair(Root::save_position, ~mask | (byte << shift));
            ++count;
        }
    }
    constexpr Word words[] = {0, 1, 0x100, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff};
    for (Root root : {Root::save_position, Root::tell_stream, Root::tell_locked}) {
        for (Word low : words) {
            for (Word high : words) {
                check_pair(root, (std::uint64_t{high} << 32) | low);
                ++count;
            }
        }
        for (unsigned i = 0; i < 64; ++i) {
            const auto one = std::uint64_t{1} << i;
            check_pair(root, one);
            check_pair(root, ~one);
            count += 2;
        }
    }
    check(count == 2579, "Position sweep count");
    std::cout << "Matched 2579 additional split-word, byte and bit cases.\n";
}

void sweep_errors() {
    Word count = 0;
    for (Word primary : {0u, 22u, 0x80000000u, 0xffffffffu}) {
        for (Word secondary : {0u, 5u, 0xffffffffu}) {
            for (Word flags : {0u, 1u, 2u}) {
                Input input{
                    Root::save_position, flags & 1u, bool(flags & 2u), {7, 9}, primary, secondary};
                const auto result = run(input);
                check(result.result == SaveResult{failure, std::nullopt}, "Invalid save result");
                check(result.primary == 22 && result.secondary == secondary, "Invalid save errors");
                check(result.storage == untouched && result.context == Context{},
                      "Unexpected save write");
                check(result.trace == "primary invalid", "Invalid save sequence");
                ++count;
            }
            for (Root root : {Root::tell_stream, Root::tell_locked}) {
                const auto result = run({root, 0, true, {7, 9}, primary, secondary});
                const bool direct = root == Root::tell_locked;
                check(result.result == SaveResult{failure, failure}, "Null tell result");
                check(result.storage == untouched && result.context == Context{22, 1}, "Context error");
                check(result.primary == (direct ? primary : 22u) && result.secondary == secondary,
                      "Context error publication");
                check(result.trace ==
                          (direct ? "frame invalid_context" : "init frame invalid_context finish"),
                      "Invalid tell sequence");
                ++count;
            }
        }
    }
    check(count == 60, "Error sweep count");
    std::cout << "Matched 60 additional argument and error publication cases.\n";
}
} // namespace

int main() {
    try {
        replay();
        sweep_pairs();
        sweep_errors();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
