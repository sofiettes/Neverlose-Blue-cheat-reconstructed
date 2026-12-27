#include "fc/runtime_math_exception_report_native.hpp"
#include "fc/runtime_math_trace.hpp"
#include "native_fmod_x87_fixture.hpp"
#include <json.hpp>
#include "runtime_math_exception_report_native_original_selection.hpp"
#include "runtime_math_exception_report_native_literal_packets.hpp"
#include "runtime_math_exception_report_native_profile_tables.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace fc {
void report_runtime_math_exception_42027529_observed(const CandidateNativeCallBoundary&,
                                                     CandidateNativeAbiState&, CandidateNativeFpState&,
                                                     CandidateNativeConditionState&,
                                                     RuntimeMathExceptionReportNativeComponents&);
}

namespace exception_test {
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
using Json = nlohmann::json;
using Profile = exception27529_lit::Profile;
constexpr K cw{F::X87ControlWord, 0}, sw{F::X87StatusWord, 0}, tw{F::X87TagWord, 0};
constexpr U All = 0x8D5u, Logical = 0x8C5u, InitialBp = 0x54000004u, InitialEsi = 0x51000001u,
            Q = 0x220000u;
std::size_t checks{};
std::string active_id;
const char* stage = "draft not run";
bool constructed = false;
std::array<U, 2> normal_modes{}, constructed_modes{};
std::set<U> normal_rows, constructed_rows, normal_call_sites, normal_numeric_sites, normal_ret_sites;
std::set<std::pair<U, U>> normal_edges;
std::function<void(U)> parent_trace, handler_trace, context_trace, control_trace;

struct AssertionFailure final : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct AuthoredLowerFailure final : std::exception {
    const char* what() const noexcept override { return "declared actual lower phase throws"; }
};

void check(bool yes, const char* why) {
    ++checks;
    if (!yes)
        throw AssertionFailure(why);
}

template <class Fn> void rejected(Fn&& fn, const char* why) {
    bool caught = false;
    try {
        fn();
    } catch (const UnsupportedCandidateNativeAbiPath&) {
        caught = true;
    }
    check(caught, why);
}

B bits(W value, U count = 4u) {
    B b{};
    b.size = std::uint8_t(count);
    for (U n = 0; n < count; ++n)
        b.bytes[n] = n < 8u ? std::uint8_t(value >> (8u * n)) : std::uint8_t{};
    return b;
}

std::span<const std::uint8_t> bytes(const B& b) {
    return {b.bytes.data(), b.size};
}

W number(const B& b) {
    W v{};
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

const std::array<K, 25>& fp_fields() {
    static const auto out = [] {
        std::array<K, 25> v{};
        U n = 0;
        v[n++] = cw;
        v[n++] = sw;
        v[n++] = tw;
        for (U i = 0; i < 8u; ++i)
            v[n++] = {F::X87PhysicalRegister, std::uint8_t(i)};
        for (U i = 0; i < 8u; ++i)
            v[n++] = {F::XmmRegister, std::uint8_t(i)};
        v[n++] = {F::Mxcsr, 0};
        for (F f : {F::X87Opcode, F::X87InstructionPointer, F::X87InstructionSelector,
                    F::X87DataPointer, F::X87DataSelector})
            v[n++] = {f, 0};
        return v;
    }();
    return out;
}

U fp_width(K key) {
    return key.field == F::X87PhysicalRegister ? 10u
           : key.field == F::XmmRegister       ? 16u
           : key.field == F::Mxcsr || key.field == F::X87InstructionPointer ||
                   key.field == F::X87DataPointer
               ? 4u
               : 2u;
}

#include "runtime_math_exception_report_native_storage_inputs.inc"
#include "runtime_math_exception_report_native_backend.inc"
#include "runtime_math_exception_report_native_case.inc"
#include "runtime_math_exception_report_native_packets.inc"
#include "runtime_math_exception_report_native_faults.inc"
#include "runtime_math_exception_report_native_verify.inc"
#include "runtime_math_exception_report_native_failure_verify.inc"
#include "runtime_math_exception_report_native_suites.inc"

void trace_parent(U pc, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                  CandidateNativeConditionState& flags) {
    (void)cpu;
    (void)fp;
    (void)flags;
    if (parent_trace)
        parent_trace(pc);
}

void trace_handler(U pc, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                   CandidateNativeConditionState& flags) {
    (void)cpu;
    (void)fp;
    (void)flags;
    if (handler_trace)
        handler_trace(pc);
}

void trace_context(U pc, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                   CandidateNativeConditionState& flags, const CandidateNativeCallBoundary& call) {
    (void)cpu;
    (void)fp;
    (void)flags;
    (void)call;
    if (context_trace)
        context_trace(pc);
}

void trace_control(U pc) {
    if (control_trace)
        control_trace(pc);
}
} // namespace exception_test

int main() {
    using namespace exception_test;
    try {
        stage = "normal original-derived profiles";
        normal_suite();
        stage = "constructed current input profiles";
        constructed_suite();
        stage = "finite failure prefixes";
        failure_suite();
        stage = "exact own coverage and operation gates";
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
