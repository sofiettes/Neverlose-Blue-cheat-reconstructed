#include "names.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>

namespace {
using Word = std::uint32_t;
using Byte = std::uint8_t;
using Register = fc::CandidateNativeRegister;
using Phase = fc::CandidateNativeCallPhase;
using Field = fc::CandidateNativeFpFieldKey;
using Request = fc::CandidateNativeMathReporterContext;

constexpr Word base = 0x57210000;
constexpr Word stream = base + 64;
constexpr Word errors = base + 128;
constexpr Word buffer = base + 219; // Exercise an unaligned two-byte store.
constexpr Word stack = base + 512;
constexpr Word top = base + 1024;
using Memory = std::array<Byte, top - base>;

void put_word(Memory& memory, Word address, Word value) {
    for (Word i = 0; i < 4; ++i)
        memory.at(address - base + i) = static_cast<Byte>(value >> (8 * i));
}

// These paths must finish using only the supplied bytes and initialized registers.
// In particular, even the failing writes must never request a real file service.
class Sandbox final : public fc::CandidateStorageEffects,
                      public fc::CandidateNativeAbiInputs,
                      public fc::CandidateNativeFpInputs,
                      public fc::RuntimeMathErrorContextComposedNativeUnresolvedCallBindings {
public:
    Memory bytes{};

    std::span<Byte> bind_bytes(Word address, Word count) override {
        if (address < base || address > top || count > top - address)
            throw std::out_of_range("access outside synthetic memory");
        return std::span<Byte>(bytes).subspan(address - base, count);
    }

    Word allocate_41da7b7c(Word) override { unexpected(); }
    void copy_4200c9a0(Word, Word, Word) override { unexpected(); }
    void dispose_41da7be5(Word, Word) override { unexpected(); }
    void dispose_aligned_41da7bf3(Word, Word, Word) override { unexpected(); }
    std::span<const Byte> stack_bytes_after_call(Phase, Word, Word) override { unexpected(); }
    Word register_after_call(Phase, Register) override { unexpected(); }
    Word exception_chain_head_at_entry() override { unexpected(); }
    Word exception_chain_head_after_call(Phase) override { unexpected(); }
    std::span<const Byte> bytes_at_entry(Field, Word, Word) override { unexpected(); }
    std::span<const Byte> bytes_after_call(Phase, Field, Word, Word) override { unexpected(); }
    void unresolved_direct_call(Word, const Request&) override { unexpected(); }
    void unresolved_indirect_call(Word, const Request&) override { unexpected(); }

private:
    [[noreturn]] static void unexpected() {
        throw std::logic_error("stream output requested an external effect");
    }
};

struct Example {
    const char* name;
    Word width;
    Word before;
    Word after;
    Word mode;
    Word error;
};

// The count is in bytes. At the signed boundary the model tests the sign of
// the wrapped difference. Explicit expected counts keep this test independent
// of the implementation's arithmetic and flag helpers.
constexpr Example cases[] = {
    {"byte exact fit",       1, 1, 0, 2, 0},
    {"wide exact fit",       2, 2, 0, 2, 0},
    {"byte spare capacity",  1, 5, 4, 2, 0},
    {"wide spare capacity",  2, 5, 3, 2, 0},
    {"byte count wrap",      1, 0x80000000u, 0x7fffffffu, 2, 0},
    {"wide count wrap",      2, 0x80000000u, 0x7ffffffeu, 2, 0},
    {"byte unwritable",      1, 0, 0xffffffffu, 0x20, 9},
    {"wide unwritable",      2, 0, 0xfffffffeu, 0x20, 9},
    {"byte string full",     1, 0, 0xffffffffu, 0x1002, 34},
    {"wide string one left", 2, 1, 0xffffffffu, 0x1002, 34},
};

void check_output(const Example& example, std::uint64_t id) {
    constexpr Word argument = 0xb53127f1;
    constexpr Word saved_frame = 0x1234abcd;
    constexpr Word byte_entry = 0x420310a3;
    constexpr Word wide_entry = 0x42042f76;
    Sandbox sandbox;
    sandbox.bytes.fill(0xa6);
    put_word(sandbox.bytes, stream, buffer);
    put_word(sandbox.bytes, stream + 8, example.before);
    put_word(sandbox.bytes, stream + 12, example.mode);
    put_word(sandbox.bytes, stream + 16, 3);

    const bool wide = example.width == 2;
    Memory expected = sandbox.bytes;
    put_word(expected, stream + 8, example.after);
    Word result;
    if (example.error) {
        put_word(expected, stream + 12, example.mode | 0x10);
        put_word(expected, errors + 24, example.error);
        expected[errors + 28 - base] = 1;
        result = wide ? 0xffffu : 0xffffffffu;
    } else {
        put_word(expected, stream, buffer + example.width);
        expected[buffer - base] = 0xf1;
        if (wide) expected[buffer - base + 1] = 0x27;
        // The successful wide write replaces only the low half of the result.
        result = wide ? 0x572127f1u : 0xf1u;
    }

    fc::CandidateNativeAbiState cpu(sandbox, {stack, top, "synthetic output stack"}, sandbox, id);
    fc::CandidateNativeFpState fp(sandbox, id);
    fc::CandidateNativeConditionState conditions(id);
    const fc::text_detail::Components components{sandbox};
    cpu.define_register(Register::Esp, top);
    cpu.define_register(Register::Ebp, saved_frame);
    cpu.define_register(Register::Edi, 0);
    cpu.push_word(errors);
    cpu.push_word(stream);
    cpu.push_word(argument);
    const auto call = cpu.begin_call(0x7000, 5);
    fc::text_detail::run_names(wide ? wide_entry : byte_entry, call, cpu, fp, conditions, components);

    if (cpu.reg(Register::Eax).read() != result)
        throw std::runtime_error("wrong return value");
    if (cpu.reg(Register::Ebp).read() != saved_frame || cpu.reg(Register::Esp).read() != top - 12)
        throw std::runtime_error("caller frame was not restored");
    if (cpu.pop_word() != argument || cpu.pop_word() != stream || cpu.pop_word() != errors)
        throw std::runtime_error("caller arguments changed");
    // Compare the entire data area, including every byte around the output.
    if (!std::equal(expected.begin(), expected.begin() + (stack - base), sandbox.bytes.begin()))
        throw std::runtime_error("unexpected stream, buffer or error bytes");
}
} // namespace

int main() {
    std::uint64_t count = 0;
    for (const auto& example : cases) {
        try {
            check_output(example, ++count);
        } catch (const std::exception& error) {
            std::cerr << example.name << " failed: " << error.what() << '\n';
            return 1;
        }
    }
    std::cout << count << " synthetic stream output cases passed\n";
}
