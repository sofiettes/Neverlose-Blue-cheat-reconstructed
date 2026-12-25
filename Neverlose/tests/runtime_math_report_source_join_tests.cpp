#include "fc/runtime_math_report_native.hpp"
#include "fc/runtime_math_frame_report_native.hpp"
#include "fc/runtime_math_record_report_native.hpp"
#include "native_fmod_x87_fixture.hpp"
#include "native_report_x87_fixture.hpp"
#include "native_fld32_fixture.hpp"
#include "runtime_math_report_original_rows.hpp"
#include "runtime_math_record_report_literal_tables.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>
namespace fc {
void report_runtime_math_42051423_observed(const CandidateNativeCallBoundary &,
                                           CandidateNativeAbiState &, CandidateNativeFpState &,
                                           CandidateNativeConditionState &,
                                           RuntimeMathReportFrameSourceNativeComponents &);
}
namespace join_test {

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
constexpr U Cookie = 0x42262700u, Encoded = 0x42528B00u, Checker = 0x42529000u;
constexpr U Handler = 0x73000000u, CheckerTarget = 0x7300F000u, All = 0x8D5u;
std::size_t checks{}, normal_cases{}, constructed_cases{}, numerical_arms{};
const char *stage = "initial";
bool constructed = false;
std::set<U> normal_rows, constructed_rows, call_sites, normal_call_sites;
std::array<std::size_t, 2> normal_modes{}, constructed_modes{};
std::function<void(U)> active_parent_trace, active_wrapper_trace, active_lower_trace;
void check(bool value, const char *why) {
    ++checks;
    if (!value)
        throw std::runtime_error(why);
}
template <class Fn> void rejected(Fn fn, const char *why) {
    bool hit = false;
    try {
        fn();
    } catch (const UnsupportedCandidateNativeAbiPath &) {
        hit = true;
    }
    check(hit, why);
}
B bits(W value, U count = 4) {
    B b{};
    b.size = std::uint8_t(count);
    for (U n = 0; n < count; ++n)
        b.bytes[n] = n < 8 ? std::uint8_t(value >> (n * 8)) : std::uint8_t{0};
    return b;
}
W number(const B &b) {
    W value = 0;
    for (U n = 0; n < b.size && n < 8; ++n)
        value |= W(b.bytes[n]) << (n * 8);
    return value;
}
std::span<const std::uint8_t> bytes(const B &b) {
    return {b.bytes.data(), b.size};
}
struct Flags {
    U known{}, value{};
    bool operator==(const Flags &) const = default;
};
Flags flag_bits(CandidateNativeConditionState &flags) {
    Flags out{};
    for (U bit : {1u, 4u, 0x10u, 0x40u, 0x80u, 0x800u})
        try {
            out.value |= flags.read(bit);
            out.known |= bit;
        } catch (const UnsupportedCandidateNativeAbiPath &) {
        }
    return out;
}
struct Event {
    U site, at, count;
    bool write;
    std::vector<std::uint8_t> value;
};
struct Memory final : CandidateStorageEffects {
    std::map<U, std::uint8_t> cells;
    std::vector<std::uint8_t> buffer;
    std::vector<Event> events;
    U site{};
    std::optional<U> failed_site, short_site;
    U prefix{};
    std::function<void(U, U)> before_read, after_write;
    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no unchecked mutable binding");
    }
    std::span<const std::uint8_t> read_bytes(U at, U count) override {
        auto action = before_read;
        if (action)
            action(at, count);
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("unavailable literal memory byte");
            buffer.push_back(cells.at(at + n));
        }
        events.push_back({site, at, count, false, buffer});
        return {buffer.data(), short_site == site && count ? count - 1 : count};
    }
    void write_bytes(U at, std::span<const std::uint8_t> value) override {
        events.push_back({site, at, U(value.size()), true, {value.begin(), value.end()}});
        for (U n = 0; n < value.size(); ++n) {
            if (failed_site == site && n == prefix)
                throw UnsupportedCandidateNativeAbiPath("authored checked publication failure");
            cells[at + n] = value[n];
        }
        auto action = after_write;
        if (action)
            action(at, U(value.size()));
    }
    void put(U at, W value, U count = 4) {
        const auto b = bits(value, count);
        for (U n = 0; n < count; ++n)
            cells[at + n] = b.bytes[n];
    }
    W peek(U at, U count = 4) const {
        W value = 0;
        for (U n = 0; n < count; ++n)
            value |= W(cells.at(at + n)) << (n * 8);
        return value;
    }
    U allocate_41da7b7c(U) override {
        throw UnsupportedCandidateNativeAbiPath("no allocation primitive");
    }
    void copy_4200c9a0(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no copy primitive");
    }
    void dispose_41da7be5(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no disposal primitive");
    }
    void dispose_aligned_41da7bf3(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no aligned disposal primitive");
    }
};
struct Phase {
    CandidateNativeCallPhase identity{};
    std::array<U, 8> gp{};
    std::map<U, std::uint8_t> memory;
    U control_word{}, status_word{}, tag_word{};
};
struct Inputs final : CandidateNativeAbiInputs, CandidateNativeFpInputs {
    std::map<W, Phase> phases;
    std::vector<std::uint8_t> buffer;
    U gp_queries{}, stack_queries{}, fp_queries{}, fs_queries{};
    std::vector<CandidateNativeCallPhase> query_phases;
    struct StackQuery {
        CandidateNativeCallPhase phase;
        U at, count;
    };
    std::vector<StackQuery> stack_reads;
    Phase &phase(CandidateNativeCallPhase p) {
        if (!phases.contains(p.ordinal) || phases.at(p.ordinal).identity != p)
            throw UnsupportedCandidateNativeAbiPath("missing exact authored phase");
        return phases.at(p.ordinal);
    }
    U register_after_call(CandidateNativeCallPhase p, R reg) override {
        ++gp_queries;
        query_phases.push_back(p);
        return phase(p).gp[U(reg)];
    }
    std::span<const std::uint8_t> stack_bytes_after_call(CandidateNativeCallPhase p, U at,
                                                         U count) override {
        ++stack_queries;
        query_phases.push_back(p);
        stack_reads.push_back({p, at, count});
        const auto &cells = phase(p).memory;
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing authored returned stack byte");
            buffer.push_back(cells.at(at + n));
        }
        return buffer;
    }
    U exception_chain_head_at_entry() override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("unavailable FS0");
    }
    U exception_chain_head_after_call(CandidateNativeCallPhase) override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("unavailable returned FS0");
    }
    std::span<const std::uint8_t> bytes_at_entry(K, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("unavailable unused FP input");
    }
    std::span<const std::uint8_t> bytes_after_call(CandidateNativeCallPhase p, K key, U at,
                                                   U count) override {
        const auto &packet = phase(p);
        ++fp_queries;
        query_phases.push_back(p);
        U value;
        if (key == cw)
            value = packet.control_word;
        else if (key == sw)
            value = packet.status_word;
        else if (key == tw)
            value = packet.tag_word;
        else
            throw UnsupportedCandidateNativeAbiPath("unused FP field outside literal returned packet");
        if (at + count > 2)
            throw UnsupportedCandidateNativeAbiPath("wrong returned FP extent");
        buffer.clear();
        for (U n = 0; n < count; ++n)
            buffer.push_back(std::uint8_t(value >> ((at + n) * 8)));
        return buffer;
    }
};
struct Origins final : RuntimeMathReportNativeOrigins,
                       RuntimeMathHandleNativeOrigins,
                       RuntimeMathErrorNativeOrigins {
    mutable std::vector<U> queries;
    std::optional<U> missing;
    CandidateNativeFpInstructionOrigin origin_for_x87_instruction(U site) const override {
        queries.push_back(site);
        if (missing == site)
            throw UnsupportedCandidateNativeAbiPath("missing reached computational mapping");
        U fop;
        if (site == 0x420514C1)
            fop = 0x546;
        else if (site == 0x420514CA || site == 0x420449C2)
            fop = 0x55D;
        else if (site == 0x420449C0)
            fop = 0x1EB;
        else
            throw std::runtime_error("unexpected computational origin outside this finite corpus");
        CandidateNativeFpInstructionOrigin o{};
        o.evidence_instruction = 0xBAD00000;
        o.memory_token = 0xBAD00004;
        o.virtual_instruction = 0x78000000 + (site & 0xFFFF) * 4;
        o.code_selector = std::uint16_t{0x33};
        o.x87_opcode = std::uint16_t(fop);
        if (site != 0x420449C0)
            o.data_selector = std::uint16_t(site == 0x420514C1 ? 0x2B : 0x53);
        return o;
    }
};
struct Numeric final : CandidateNativeFpInstructionBackend {
    NativeFmodX87Fixture fmod;
    NativeReportX87Fixture report;
    Memory &memory;
    std::vector<I> requests;
    std::function<void(const I &)> observe;
    explicit Numeric(Memory &memory) : memory(memory) {}
    E prepare_instruction(const I &i, const CandidateNativeFpReadView &before) override {
        requests.push_back(i);
        memory.site = i.origin.evidence_instruction;
        if (observe)
            observe(i);
        E effect{};
        if (i.opcode == O::Fldpi) {
            const U old = report.instructions;
            effect = report.prepare_instruction(i, before);
            if (report.instructions != old)
                check(report.last_host_restored, "individual PI fixture restores host FP state");
        } else {
            const U old = fmod.instructions;
            effect = fmod.prepare_instruction(i, before);
            if (fmod.instructions != old)
                check(fmod.last_host_restored, "individual fmod fixture restores host FP state");
        }
        return effect;
    }
};
struct Environment final : CandidateNativeEnvFpInstructionBackend {
    U requests{};
    CandidateNativeEnvFpEffects
    prepare_environment_instruction(const CandidateNativeEnvFpInstruction &,
                                    const CandidateNativeFpReadView &) override {
        ++requests;
        throw UnsupportedCandidateNativeAbiPath("unreached ENV instruction in bounded reporter corpus");
    }
};
struct ContextBindings final : RuntimeMathErrorContextComposedNativeUnresolvedCallBindings {
    U queries{};
    void unresolved_direct_call(U, const Context &) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no lower context outcome selected");
    }
    void unresolved_indirect_call(U, const Context &) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no lower context outcome selected");
    }
};

std::size_t numeric_arms{}, status_arms{}, fnclex_arms{};
constexpr std::array<U, 12> Sites{0x4202778Cu, 0x42027791u, 0x420277A7u, 0x420277A9u,
                                  0x420277C0u, 0x420277C5u, 0x420277E3u, 0x420277E5u,
                                  0x420278AAu, 0x420278ADu, 0x420278B1u, 0x420278B4u};
constexpr std::array<U, 12> Fops{0x100u, 0x158u, 0x103u, 0x158u, 0x500u, 0x558u,
                                 0x503u, 0x558u, 0x141u, 0x11Bu, 0x541u, 0x51Bu};
struct LowerOrigins final : RuntimeMathRecordReportNativeOrigins {
    mutable std::vector<U> requests;
    std::optional<U> missing;
    CandidateNativeFpInstructionOrigin origin_for_x87_instruction(U pc) const override {
        requests.push_back(pc);
        const auto at = std::find(Sites.begin(), Sites.end(), pc);
        check(at != Sites.end(), "only twelve own numeric origins");
        if (missing == pc)
            throw UnsupportedCandidateNativeAbiPath("missing declared computational origin");
        const U n = U(at - Sites.begin());
        return {pc, 0x7A000000u + 0x20u * n, std::uint16_t{0x33u},
                {}, std::uint16_t{0x2Bu},    std::uint16_t(Fops[n])};
    }
};
struct LowerNumeric final : CandidateNativeFpInstructionBackend {
    Memory &memory;
    NativeFld32Fixture fld32;
    NativeFmodX87Fixture other;
    std::vector<I> requests;
    std::function<void(const I &, const CandidateNativeFpReadView &)> action;
    explicit LowerNumeric(Memory &m) : memory(m) {}
    E prepare_instruction(const I &i, const CandidateNativeFpReadView &before) override {
        requests.push_back(i);
        memory.site = i.origin.evidence_instruction;
        check(i.opcode == O::Fld32 || i.opcode == O::Fld64 || i.opcode == O::Fstp32 ||
                  i.opcode == O::Fstp64,
              "numeric backend accepts only reached individual scalar instructions");
        check(i.origin.virtual_instruction &&
                  *i.origin.virtual_instruction != i.origin.evidence_instruction &&
                  i.origin.code_selector == 0x33 && i.origin.data_selector == 0x2B &&
                  i.origin.memory_token,
              "own runtime metadata is authored separately from evidence");
        check(number(before.read_field(cw, 0, 2)) == 0x037Fu,
              "explicit canonical masked CW is consumed at the declared pre/post phase");
        if (action)
            action(i, before);
        E e{};
        if (i.opcode == O::Fld32) {
            const auto old = fld32.executions;
            e = fld32.prepare_instruction(i, before);
            check(fld32.executions == old + 1 && fld32.last_host_restored,
                  "one Fld32 host arm restored host state");
        } else {
            const auto old = other.instructions;
            e = other.prepare_instruction(i, before);
            check(other.instructions == old + 1 && other.last_host_restored,
                  "one scalar x87 host arm restored host state");
        }
        ++numeric_arms;
        return e;
    }
};
struct LowerStatus final : CandidateNativeFpInstructionBackend {
    Memory &memory;
    NativeFmodX87Fixture control;
    std::vector<I> requests;
    explicit LowerStatus(Memory &m) : memory(m) {}
    E prepare_instruction(const I &i, const CandidateNativeFpReadView &before) override {
        requests.push_back(i);
        memory.site = i.origin.evidence_instruction;
        const auto old = control.instructions;
        E e{};
        if (i.opcode == O::Fnclex) {
            check(i.origin.evidence_instruction == 0x4204492Du,
                  "source clear owns its own FNCLEX evidence");
            check((number(before.read_field(sw, 1, 1)) & 0x38u) == 0,
                  "bounded clear packet explicitly keeps TOP0");
            e.completion = CandidateNativeFpCompletion::Advanced;
            e.write_count = 1;
            e.writes[0] = {sw, 0, bits(0x4000u, 2)};
            e.detected_x87_causes = std::uint16_t{0};
            e.pending_x87_causes_after = std::uint16_t{0};
            ++fnclex_arms;
        } else {
            check(i.opcode == O::Wait || i.opcode == O::FnstswMemory16,
                  "status children use only WAIT or FNSTSW");
            if (i.opcode == O::Wait)
                check(i.origin.evidence_instruction == 0x42044965u &&
                          i.origin.virtual_instruction == 0x7B000100u,
                      "getter WAIT mapping is separate from all twelve numeric sites");
            else
                check(i.origin.evidence_instruction == 0x42044966u ||
                          i.origin.evidence_instruction == 0x4204492Au,
                      "real getter/clear stores are distinct source requests");
            e = control.prepare_instruction(i, before);
            ++status_arms;
        }
        check(control.instructions == old,
              "software status requests never arm native numerical fixture");
        return e;
    }
};

#include "runtime_math_report_source_join_case.inc"
#include "runtime_math_report_source_join_import.inc"
#include "runtime_math_report_source_join_handler_calls.inc"
#include "runtime_math_report_source_join_handler_suites.inc"
#include "runtime_math_report_source_join_suites.inc"
