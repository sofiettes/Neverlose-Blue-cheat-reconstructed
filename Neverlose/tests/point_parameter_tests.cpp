#include "fc/point_parameter.hpp"

#include <array>
#include <cfenv>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>
#include <xmmintrin.h>

namespace {
using U = std::uint32_t;
constexpr U identifier = 0x81000, parameters = 0x82000, receiver = 0x83000;
unsigned checks{};

void check(bool condition, const char* message) {
    ++checks;
    if (!condition)
        throw std::runtime_error(message);
}

// Each fixture supplies only the reads expected on its selected path.
// A missing fixture input is distinct from an unsupported native branch.
struct MissingInput final : std::runtime_error {
    MissingInput() : std::runtime_error("unexpected parameter read") {}
};

struct Inputs : fc::PointParameterInputs {
    struct Read {
        char kind;
        U token, offset, value;
    };

    std::vector<Read> reads;
    std::map<U, U> descriptor;
    std::size_t next{};

    void global(U address, U value) { reads.push_back({'g', address, 0, value}); }

    void word(U object, U offset, U value) {
        reads.push_back({'w', object, offset, value});
        if (object == parameters)
            descriptor[offset] = value;
    }

    void byte(U object, U offset, U value) { reads.push_back({'b', object, offset, value}); }

    void epoch(U address, U guard = 7, U thread = 7) {
        global(address, guard);
        reads.push_back({'t', 0, 0, thread});
    }

    void property(U value) {
        epoch(0x424FDD68, 0xFFFFFFFFu, 0);
        global(0x42500358, 0x98);
        word(identifier, 0x98, value);
    }

    void actor(U value, U cell = 0x91000) {
        global(0x424AFD68, cell);
        word(cell, 0, value);
    }

    void first_flags(bool set) {
        actor(0x40000);
        epoch(0x424B0408);
        global(0x424F6398, 0x60);
        byte(0x40000, 0x60, set ? 0xFF : 0xFE);
    }

    void flags(unsigned path) {
        first_flags(path != 0);
        if (path != 0) {
            // Both the actor and its flag offset change on the second load.
            actor(0xA0000, 0x92000);
            epoch(0x424B0408);
            global(0x424F6398, 0x68);
            byte(0xA0000, 0x68, path == 1 ? 0xFC : 0xFE);
        }
    }

    void code(U value) {
        epoch(0x424B03B4);
        global(0x424B0028, 0x124);
        byte(identifier, 0x124, value & 0xFF);
        byte(identifier, 0x125, value >> 8);
    }

    void operands(U column, U base, U factor) {
        epoch(0x42501004);
        word(parameters, 0x150 + column, base);
        word(parameters, 0x160 + column, factor);
        global(0x42500FF0, receiver);
    }

    U take(char kind, U token, U offset) {
        if (next == reads.size())
            throw MissingInput();
        const auto& read = reads[next++];
        check(read.kind == kind && read.token == token && read.offset == offset,
              "parameter input order, token or width differs");
        return read.value;
    }

    U global_word(U address) override { return take('g', address, 0); }

    U thread_epoch() override { return take('t', 0, 0); }

    U read_word(U object, U offset) override {
        const auto value = take('w', object, offset);
        return object == parameters ? descriptor.at(offset) : value;
    }

    std::uint8_t read_byte(U object, U offset) override {
        return static_cast<std::uint8_t>(take('b', object, offset));
    }

    void exhausted() const { check(next == reads.size(), "parameter path skipped a read"); }

    U run(U option = 0) {
        const auto bits = fc::calculate_point_parameter_ordinary(identifier, parameters, option, *this);
        exhausted();
        return bits;
    }

    void unsupported() {
        try {
            run();
        } catch (const fc::UnsupportedPointParameterPath&) {
            exhausted();
            return;
        }
        throw std::runtime_error("unsupported parameter path returned a value");
    }
};

struct VirtualInputs final : Inputs {
    U result = 0x3F000000;
    unsigned calls{};

    U parameter_virtual30_return_bits(U object) override {
        exhausted();
        check(object == receiver && ++calls == 1, "wrong or repeated virtual +30 call");
        descriptor.clear();
        return result;
    }
};

void six_results() {
    constexpr std::array<U, 3> constants{0x3D851EB8, 0x3BBF137C, 0x3B1F50E9};
    for (U column : {0u, 4u}) {
        for (unsigned path = 0; path != 3; ++path) {
            for (bool special : {false, true}) {
                VirtualInputs f;
                f.property(column ? 1u : 0x80000000u);
                f.flags(path);
                f.code(special ? 0x0040 : 0x0140);
                U expected = constants[path];
                if (!special && path == 0) {
                    f.operands(column, 0x3FC00000, 0x40000000);
                    expected = 0x40200000; // 1.5 + 2 * 0.5
                } else if (!special) {
                    expected = path == 1 ? 0x80000000u : 0x3F123456u;
                    f.word(parameters, (path == 1 ? 0x150u : 0x148u) + column, expected);
                }
                check(f.run(0x100) == expected, "wrong parameter result or selector");
                check(f.calls == (!special && path == 0 ? 1u : 0u), "unexpected virtual use");
            }
        }
    }
}

void selector_and_narrowing() {
    Inputs forced;
    forced.word(parameters, 0xC8, 5);
    forced.flags(2);
    forced.code(0x4000);
    forced.word(parameters, 0x14C, 0xFF801234u);
    check(forced.run(0x80000080u) == 0xFFC01234u, "forced selector or negative sNaN differs");

    Inputs normal;
    normal.word(parameters, 0xC8, 0x105);
    normal.property(0);
    normal.flags(1);
    normal.code(0);
    normal.word(parameters, 0x150, 0x7F801234);
    check(normal.run(1) == 0x7FC01234, "descriptor DWORD match or positive sNaN differs");

    VirtualInputs split;
    split.property(0);
    split.flags(0);
    split.code(1);
    split.operands(0, 0xBF800000, 0x3F800001);
    split.result = 0x3F7FFFFE;
    // (1 + 2^-23) * (1 - 2^-23) rounds to 1 before adding -1.
    // A fused operation would leave -2^-46.
    check(split.run() == 0 && split.calls == 1 && split.descriptor.empty(),
          "saved descriptor values or separate multiply and add differ");
}

void initialization_and_actor_boundaries() {
    Inputs property;
    property.epoch(0x424FDD68, 0, 0xFFFFFFFFu);
    property.unsupported();
    for (bool second : {false, true}) {
        for (U low : {1u, 0x3FFFFu}) {
            Inputs f;
            f.property(0);
            if (second)
                f.first_flags(true);
            f.actor(low);
            f.unsupported();
        }
        Inputs f;
        f.property(0);
        if (second)
            f.first_flags(true);
        f.actor(0x40000);
        f.epoch(0x424B0408, 8, 7);
        f.unsupported();
    }
    Inputs zero;
    zero.property(0);
    zero.actor(0);
    zero.epoch(0x424B0408);
    zero.global(0x424F6398, 0x60);
    zero.byte(0, 0x60, 0);
    zero.code(0x40);
    check(zero.run() == 0x3D851EB8, "zero actor skipped the ordinary flag read");
    for (unsigned path = 0; path != 3; ++path) {
        Inputs f;
        f.property(0);
        f.flags(path);
        f.epoch(0x424B03B4, 8, 7);
        f.unsupported();
    }
    Inputs cold;
    cold.property(0);
    cold.flags(0);
    cold.code(0);
    cold.epoch(0x42501004, 8, 7);
    cold.unsupported();
}

void missing_inputs() {
    Inputs unresolved;
    unresolved.property(0);
    unresolved.flags(0);
    unresolved.code(0);
    unresolved.operands(0, 0, 0);
    unresolved.unsupported();

    Inputs missing;
    missing.property(0);
    missing.flags(2);
    missing.code(0x140);
    try {
        missing.run();
    } catch (const MissingInput&) {
        missing.exhausted();
        return;
    }
    throw std::runtime_error("missing descriptor input was silently supplied");
}
} // namespace

int main() {
    try {
        std::fesetround(FE_TONEAREST);
        _mm_setcsr(0x1F80);
        six_results();
        selector_and_narrowing();
        initialization_and_actor_boundaries();
        missing_inputs();
        std::cout << checks << " point parameter checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
