#include "fc/runtime_math_sse_report_native.hpp"
#include "native_fmod_x87_fixture.hpp"
#include "native_pow_x87_fixture.hpp"
#include "runtime_math_sse_report_native_literals.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace fc {
void report_runtime_math_sse_420454d7_observed(const CandidateNativeCallBoundary&,
                                               CandidateNativeAbiState&, CandidateNativeFpState&,
                                               CandidateNativeConditionState&,
                                               RuntimeMathSseReportNativeComponents&);
}

namespace sse_test {
using namespace fc;
using U = std::uint32_t;
using W = std::uint64_t;
using R = CandidateNativeRegister;
using F = CandidateNativeFpField;
using K = CandidateNativeFpFieldKey;
using B = CandidateNativeFpBytes;
using I = CandidateNativeFpInstruction;
using E = CandidateNativeFpInstructionEffects;
using O = CandidateNativeFpOpcode;
using Context = CandidateNativeMathReporterContext;
constexpr K cw{F::X87ControlWord, 0}, sw{F::X87StatusWord, 0}, tw{F::X87TagWord, 0};
constexpr U S = 0x180000u, Frame = S - 4u, P = Frame - 0x20u, A = 0x200000u, A2 = 0x200020u,
            Result = 0x200040u, Result2 = 0x200060u, Q = 0x220000u, Q2 = 0x222000u, All = 0x8D5u;
std::size_t checks{};
const char* stage = "initial";
std::string active_id;
bool constructed = false;
std::array<std::size_t, 2> normal_modes{}, constructed_modes{};
std::set<U> normal_rows, constructed_rows, normal_numeric_sites;
std::set<std::pair<U, U>> normal_edges;
std::function<void(U)> parent_trace;
std::function<void(U)> child_trace;

void check(bool yes, const char* why) {
    ++checks;
    if (!yes)
        throw std::runtime_error(why);
}

template <class Fn> void rejected(Fn&& fn, const char* why) {
    bool hit = false;
    try {
        fn();
    } catch (const UnsupportedCandidateNativeAbiPath&) {
        hit = true;
    }
    check(hit, why);
}

B bits(W value, U count = 4) {
    B b{};
    b.size = std::uint8_t(count);
    for (U n = 0; n < count; ++n)
        b.bytes[n] = n < 8u ? std::uint8_t(value >> (8u * n)) : std::uint8_t{0};
    return b;
}

std::span<const std::uint8_t> bytes(const B& b) {
    return {b.bytes.data(), b.size};
}

W number(const B& b) {
    W v = 0;
    for (U n = 0; n < b.size && n < 8u; ++n)
        v |= W(b.bytes[n]) << (8u * n);
    return v;
}

bool same(const B& a, const B& b) {
    return a.size == b.size && std::equal(a.bytes.begin(), a.bytes.begin() + a.size, b.bytes.begin());
}

struct Flags {
    U known{}, value{};
    bool operator==(const Flags&) const = default;
};

Flags flag_bits(CandidateNativeConditionState& state) {
    Flags out{};
    for (U bit : {1u, 4u, 0x10u, 0x40u, 0x80u, 0x800u})
        try {
            out.value |= state.read(bit);
            out.known |= bit;
        } catch (const UnsupportedCandidateNativeAbiPath&) {
        }
    return out;
}

#include "runtime_math_sse_report_native_storage_inputs.inc"
#include "runtime_math_sse_report_native_numeric.inc"
#include "runtime_math_sse_report_native_case.inc"
#include "runtime_math_sse_report_native_packets.inc"
#include "runtime_math_sse_report_native_verify.inc"
#include "runtime_math_sse_report_native_failure_verify.inc"
#include "runtime_math_sse_report_native_suites.inc"
} // namespace

int main() {
    using namespace sse_test;
    try {
        stage = "literal normal profiles";
        normal_suite();
        stage = "constructed current input profiles";
        constructed_suite();
        stage = "finite source failure prefixes";
        failure_suite();
        stage = "scope and exact original coverage";
        coverage();
        std::cout << "PASS checks=" << checks << " source_invocations="
                  << normal_modes[0] + normal_modes[1] + constructed_modes[0] + constructed_modes[1]
                  << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL stage=" << stage << " profile=" << active_id << " checks=" << checks << ": "
                  << e.what() << '\n';
        return 1;
    }
}
