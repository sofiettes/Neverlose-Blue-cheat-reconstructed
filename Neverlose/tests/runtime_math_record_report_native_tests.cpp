#include "fc/runtime_math_record_report_native.hpp"
#include "native_fld32_fixture.hpp"
#include "native_fmod_x87_fixture.hpp"
#include "runtime_math_record_report_literal_tables.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace fc {
void report_runtime_math_record_420275c9_observed(const CandidateNativeCallBoundary&,
                                                  CandidateNativeAbiState&, CandidateNativeFpState&,
                                                  CandidateNativeConditionState&,
                                                  RuntimeMathRecordReportNativeComponents&);
}

namespace record_test {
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
constexpr K cw{F::X87ControlWord, 0}, sw{F::X87StatusWord, 0}, tw{F::X87TagWord, 0};
constexpr U Import = 0x420277F6u, Ret = 0x420278B9u, All = 0x8D5u;
std::size_t checks{}, numeric_arms{}, status_arms{}, fnclex_arms{};
const char* stage = "initial";
bool constructed = false;
std::array<std::size_t, 2> normal_modes{}, constructed_modes{};
std::set<U> normal_rows, constructed_rows, normal_calls;
std::set<std::pair<U, U>> normal_edges, constructed_edges;
std::function<void(U)> active_trace;

void check(bool value, const char* why) {
    ++checks;
    if (!value)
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
        b.bytes[n] = n < 8 ? std::uint8_t(value >> (8u * n)) : std::uint8_t{0};
    return b;
}

std::span<const std::uint8_t> bytes(const B& b) {
    return {b.bytes.data(), b.size};
}

W number(const B& b) {
    W v = 0;
    for (U n = 0; n < b.size && n < 8; ++n)
        v |= W(b.bytes[n]) << (8u * n);
    return v;
}

bool same(const B& a, const B& b) {
    return a.size == b.size && std::equal(a.bytes.begin(), a.bytes.begin() + a.size, b.bytes.begin());
}

struct Event {
    U site, at, count;
    bool write;
};

struct Memory final : CandidateStorageEffects {
    std::map<U, std::uint8_t> cells;
    std::vector<std::uint8_t> buffer;
    std::vector<Event> events;
    U site{}, prefix{};
    std::optional<U> failed_site, short_site;
    std::function<void(U, U)> after_write;

    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no unchecked record alias");
    }

    std::span<const std::uint8_t> read_bytes(U at, U count) override {
        events.push_back({site, at, count, false});
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing current byte");
            buffer.push_back(cells.at(at + n));
        }
        if (short_site == site && !buffer.empty())
            buffer.pop_back();
        return buffer;
    }

    void write_bytes(U at, std::span<const std::uint8_t> value) override {
        events.push_back({site, at, U(value.size()), true});
        for (U n = 0; n < value.size(); ++n) {
            if (failed_site == site && n == prefix)
                throw UnsupportedCandidateNativeAbiPath("declared partial store");
            cells[at + n] = value[n];
        }
        auto action = after_write;
        if (action)
            action(at, U(value.size()));
    }

    void put(U at, W value, U count = 4) {
        auto b = bits(value, count);
        for (U n = 0; n < count; ++n)
            cells[at + n] = b.bytes[n];
    }

    W peek(U at, U count = 4) const {
        W v = 0;
        for (U n = 0; n < count; ++n)
            v |= W(cells.at(at + n)) << (8u * n);
        return v;
    }

    void erase(U at, U count = 4) {
        for (U n = 0; n < count; ++n)
            cells.erase(at + n);
    }

    U allocate_41da7b7c(U) override { throw UnsupportedCandidateNativeAbiPath("unused allocator"); }

    void copy_4200c9a0(U, U, U) override { throw UnsupportedCandidateNativeAbiPath("unused copy"); }

    void dispose_41da7be5(U, U) override { throw UnsupportedCandidateNativeAbiPath("unused disposal"); }

    void dispose_aligned_41da7bf3(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("unused aligned disposal");
    }
};

struct Packet {
    CandidateNativeCallPhase identity{};
    std::map<R, U> gp;
    std::map<U, std::uint8_t> stack;
    std::map<F, B> fp;
};

struct Inputs final : CandidateNativeAbiInputs, CandidateNativeFpInputs {
    std::optional<Packet> packet;
    std::vector<std::uint8_t> buffer;
    U entry_queries{}, fs_queries{};
    std::vector<R> gp_queries;
    std::vector<std::pair<U, U>> stack_queries;
    std::vector<K> fp_queries;

    const Packet& get(CandidateNativeCallPhase id) {
        if (!packet || packet->identity != id)
            throw UnsupportedCandidateNativeAbiPath("missing exact import phase");
        return *packet;
    }

    U register_after_call(CandidateNativeCallPhase id, R reg) override {
        gp_queries.push_back(reg);
        const auto& p = get(id);
        if (!p.gp.contains(reg))
            throw UnsupportedCandidateNativeAbiPath("missing returned GP");
        return p.gp.at(reg);
    }

    std::span<const std::uint8_t> stack_bytes_after_call(CandidateNativeCallPhase id, U at,
                                                         U count) override {
        stack_queries.push_back({at, count});
        const auto& p = get(id);
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!p.stack.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing returned stack byte");
            buffer.push_back(p.stack.at(at + n));
        }
        return buffer;
    }

    U exception_chain_head_at_entry() override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("unused FS0");
    }

    U exception_chain_head_after_call(CandidateNativeCallPhase) override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("unused FS0");
    }

    std::span<const std::uint8_t> bytes_at_entry(K, U, U) override {
        ++entry_queries;
        throw UnsupportedCandidateNativeAbiPath("unavailable sparse entry FP");
    }

    std::span<const std::uint8_t> bytes_after_call(CandidateNativeCallPhase id, K key, U at,
                                                   U count) override {
        fp_queries.push_back(key);
        const auto& p = get(id);
        if (key.index || !p.fp.contains(key.field) || at + count > p.fp.at(key.field).size)
            throw UnsupportedCandidateNativeAbiPath("unavailable sparse returned FP");
        const auto& b = p.fp.at(key.field);
        return {b.bytes.data() + at, count};
    }
};

constexpr std::array<U, 12> Sites{0x4202778Cu, 0x42027791u, 0x420277A7u, 0x420277A9u,
                                  0x420277C0u, 0x420277C5u, 0x420277E3u, 0x420277E5u,
                                  0x420278AAu, 0x420278ADu, 0x420278B1u, 0x420278B4u};
constexpr std::array<U, 12> Fops{0x100u, 0x158u, 0x103u, 0x158u, 0x500u, 0x558u,
                                 0x503u, 0x558u, 0x141u, 0x11Bu, 0x541u, 0x51Bu};

struct Origins final : RuntimeMathRecordReportNativeOrigins {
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

struct Numeric final : CandidateNativeFpInstructionBackend {
    Memory& memory;
    NativeFld32Fixture fld32;
    NativeFmodX87Fixture other;
    std::vector<I> requests;
    std::function<void(const I&, const CandidateNativeFpReadView&)> action;

    explicit Numeric(Memory& m) : memory(m) {}

    E prepare_instruction(const I& i, const CandidateNativeFpReadView& before) override {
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
        check(number(before.read_field(cw, 0, 2)) ==
                  (i.origin.evidence_instruction >= 0x420278AAu ? 0x027Fu : 0x037Fu),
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

struct Status final : CandidateNativeFpInstructionBackend {
    Memory& memory;
    NativeFmodX87Fixture control;
    std::vector<I> requests;

    explicit Status(Memory& m) : memory(m) {}

    E prepare_instruction(const I& i, const CandidateNativeFpReadView& before) override {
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
struct Case;

struct Imported final : RuntimeMathRecordReportNativeUnresolvedCallBindings {
    Case& c;

    explicit Imported(Case& a) : c(a) {}

    void call_420277f6(U, const CandidateNativeMathReporterContext&) override;
};

struct Case {
    Memory memory;
    Inputs inputs;
    CandidateNativeAbiState cpu;
    CandidateNativeFpState fp;
    CandidateNativeConditionState flags;
    Numeric numeric;
    Origins origins;
    Status status;
    RuntimeMathStatusNativeComponents status_components;
    Imported imported;
    RuntimeMathRecordReportNativeComponents components;
    U pre = 0x100000u, bp = pre - 8u, P = 0x200000u, Wp = 0x210000u, A = 0x220000u, Bp = 0x230000u;
    U mode{}, Fflags = 0x1Fu, old_sw{}, old_w = 0xA500037Fu, expected_p0 = 0xA5A44680u,
              expected_p4 = 0x1Fu, expected_p8{}, expected_p12{}, expected_code = 0xC0000090u;
    U postP = P, postW = Wp, postB = Bp, postBP = bp, postSP = pre - 20u, post_mode{}, postp0 = 0xCu,
      postp8{}, postw = 0xB6000102u, expected_w = 0xB6000102u;
    W expected_a{}, expected_b{}, post_value{}, expected_output{};
    U final_bp = 0x6789ABCDu;
    U import_calls{}, last_pc{};
    CandidateNativeCallBoundary call{}, import_call{};
    std::optional<U> previous_pc;
    std::function<void(U)> on_row;
    bool patch_value = true, alias = false, alias_w = false, throw_import = false, wrong_ret = false,
         omit_p = false, omit_mode = false, mutate_iat = false;
    std::optional<R> omit_gp;
    std::optional<F> omit_fp;
    std::function<void(const CandidateNativeMathReporterContext&)> on_import;

    explicit Case(U scalar_mode = 0, bool initial_cw = true)
        : cpu(memory,
              {0xE0000u, 0x1C0000u,
               "authored original and relocated SS frames; DS records remain outside SS"},
              inputs, 0x275C9u),
          fp(inputs, 0x275C9u), flags(0x275C9u), numeric(memory), status(memory),
          status_components{status,
                            CandidateNativeFpInstructionOrigin{
                                0x42044965u, 0x7B000100u, std::uint16_t{0x33u}, {}, {}, {}}},
          imported(*this), components{numeric, origins, status_components, imported}, mode(scalar_mode),
          post_mode(scalar_mode) {
        cpu.define_register(R::Esp, pre);
        cpu.define_register(R::Ebp, 0xABC12345u);
        cpu.define_register(R::Ebx, 0x11223344u);
        cpu.define_register(R::Edi, 0x22334455u);
        cpu.define_register(R::Esi, 0x33445566u);
        cpu.define_register(R::Ecx, 0x44556677u);
        flags.apply({All, 0x895u, 0});
        expected_a = mode ? 0x40000000u : 0x4000000000000000ull;
        expected_b = mode ? 0x40400000u : 0x4008000000000000ull;
        post_value = expected_output = mode ? 0x40800000u : 0x4010000000000000ull;
        for (U at = pre - 128u; at < pre + 32u; ++at)
            memory.cells[at] = 0xA5;
        for (U n = 0; n < 0x64u; ++n)
            memory.cells[P + n] = 0xCC;
        memory.put(P, 0xA5A5121Du);
        memory.put(P + 0x20u, 0x1122001Cu);
        memory.put(P + 0x60u, 0x3344001Cu);
        memory.put(P + 0x14u, 0x3FF00000u);
        memory.put(P + 0x54u, 0x3FF00000u);
        memory.put(A, expected_a, mode ? 4u : 8u);
        memory.put(Bp, expected_b, mode ? 4u : 8u);
        memory.put(0x421B8F14u, 0x73000000u);
        if (initial_cw)
            set(cw, 0x037Fu);
        set(sw, 0);
        set(tw, 0xFFFFu);
    }

    void set(K key, U value) {
        auto b = bits(value, 2);
        fp.write_field(key, 0, bytes(b));
    }

    void enter() {
        memory.put(Wp, old_w);
        memory.put(pre, P);
        memory.put(pre + 4u, Wp);
        memory.put(pre + 8u, Fflags);
        memory.put(pre + 12u, 0x1234u);
        memory.put(pre + 16u, A);
        memory.put(pre + 20u, Bp);
        memory.put(pre + 24u, mode);
        set(sw, old_sw);
        call = cpu.begin_call(0x4202751Fu, 5);
        memory.events.clear();
        if (mutate_iat)
            memory.after_write = [&](U at, U count) {
                if (at == pre - 40u && count == 4u && memory.peek(at) == 0x420277FCu)
                    memory.put(0x421B8F14u, 0x7300DEADu);
            };
    }

    void run(bool observed) {
        ++(constructed ? constructed_modes : normal_modes)[observed ? 1u : 0u];
        previous_pc.reset();
        active_trace = [&](U pc) {
            last_pc = memory.site = pc;
            if (previous_pc)
                (constructed ? constructed_edges : normal_edges).insert({*previous_pc, pc});
            previous_pc = pc;
            if (!constructed && (pc == Import || pc == 0x420276A3u || pc == 0x420277E8u))
                normal_calls.insert(pc);
            if (on_row)
                on_row(pc);
        };
        try {
            if (observed)
                report_runtime_math_record_420275c9_observed(call, cpu, fp, flags, components);
            else
                report_runtime_math_record_420275c9_ordinary(call, cpu, fp, flags, components);
        } catch (...) {
            active_trace = {};
            throw;
        }
        active_trace = {};
    }

    void verify() {
        check(import_calls == 1, "exactly one imported call");
        check(memory.peek(postW) == expected_w,
              "literal clear-only and FFFFF3FF precision quirk result");
        check(memory.peek(postB, post_mode ? 4u : 8u) == expected_output,
              "current returned B receives the independently declared record scalar");
        check(cpu.reg(R::Esp).read() == postSP + 20u && cpu.reg(R::Ebp).read() == final_bp,
              "actual returned ESP directs five current POP/RET words");
        check(cpu.reg(R::Esi).read() == 0x87654321u && cpu.reg(R::Edi).read() == 0x76543210u &&
                  cpu.reg(R::Ebx).read() == 0x6543210Fu,
              "post-import POPs load declared current words, not entry callee-saved values");
        check(number(fp.read_field(cw, 0, 2)) == 0x027Fu && number(fp.read_field(tw, 0, 2)) == 0xFFFFu,
              "actual import CW and balanced final stack are retained");
        check(flags.read(All) == (post_mode ? 0u : 0x44u),
              "literal final CMP mode conditions survive POPs and scalar copy");
        check(numeric.requests.size() == 6 && status.requests.size() == 4,
              "six own scalar instructions and four actual source-status requests");
        check(inputs.entry_queries == 0 && inputs.fs_queries == 0,
              "unused entry FP and FS inputs remain sparse");
        check(std::all_of(inputs.fp_queries.begin(), inputs.fp_queries.end(),
                          [](K k) { return k == cw || k == sw || k == tw; }),
              "only declared returned FP fields are acquired");
        check(std::all_of(inputs.gp_queries.begin(), inputs.gp_queries.end(),
                          [](R r) { return r == R::Ebp || r == R::Esi || r == R::Ebx || r == R::Esp; }),
              "no blanket imported GP preservation or irrelevant returned query");
    }
};

void Imported::call_420277f6(U target, const CandidateNativeMathReporterContext& ctx) {
    ++c.import_calls;
    c.import_call = ctx.native.call;
    check(target == 0x73000000u, "captured current IAT DWORD is data and survives later slot mutation");
    check(ctx.native.call.instruction == Import && ctx.native.call.return_eip == 0x420277FCu &&
              ctx.native.call.pre_call_esp == c.pre - 36u && ctx.native.call.entry_esp == c.pre - 40u,
          "one actual CALL6 owns its physical stack/continuation");
    check(ctx.entry_gp.read_register(R::Esp) == c.pre - 40u &&
              ctx.entry_gp.read_register(R::Ebp) == c.bp,
          "joint entry snapshots contain actual import frame");
    const std::array<U, 4> args{c.expected_code, 0u, 1u, c.pre};
    for (U n = 0; n < args.size(); ++n) {
        auto b = ctx.native.storage.read_bytes(ctx.native.call.entry_esp + 4u + 4u * n, 4);
        check(b.size() == 4, "exact import formal DWORD extent");
        U value{};
        for (U k = 0; k < 4; ++k)
            value |= U(b[k]) << (8u * k);
        check(value == args[n],
              "import code, zero, one and address of current P formal are in literal order");
    }
    check(c.memory.peek(c.pre) == c.P, "fourth formal addresses the P-pointer cell, not the record");
    check(c.memory.peek(c.P) == c.expected_p0 && c.memory.peek(c.P + 4u) == c.expected_p4 &&
              c.memory.peek(c.P + 8u) == c.expected_p8 && c.memory.peek(c.P + 12u) == c.expected_p12,
          "pre-import record encoding uses literal PC/RC/status/priority vectors");
    check(c.memory.peek(c.P + 0x10u, c.mode ? 4u : 8u) == c.expected_a &&
              c.memory.peek(c.P + 0x50u, c.mode ? 4u : 8u) == c.expected_b,
          "source captures A then current B with actual scalar widths/aliases");
    check(c.memory.peek(c.P + 0x20u) == (c.mode ? 0x11220001u : 0x11220003u) &&
              c.memory.peek(c.P + 0x60u) == (c.mode ? 0x33440001u : 0x33440003u),
          "genuine supplied format words are RMW, not default record initialization");
    if (c.mode)
        check(c.memory.peek(c.P + 0x14u) == 0x3FF00000u && c.memory.peek(c.P + 0x54u) == 0x3FF00000u,
              "m32 source stores leave genuine upper holes untouched");
    check(number(ctx.entry_fp.read_field(sw, 0, 2)) == 0x4000u,
          "actual source clear commits its explicit undefined-C outcome before import");
    check(c.origins.requests.size() == 4 && c.numeric.requests.size() == 4 &&
              c.status.requests.size() == 4,
          "four scalar operations and actual getter+clear children precede import");
    if (c.on_import)
        c.on_import(ctx);
    if (c.throw_import) {
        const auto b = bits(0x39A7u, 2);
        ctx.native.storage.write_bytes(0x600000u, bytes(b));
        throw UnsupportedCandidateNativeAbiPath("declared import failure");
    }
    auto store = [&](U at, W value, U count = 4) {
        const auto b = bits(value, count);
        ctx.native.storage.write_bytes(at, bytes(b));
    };
    store(c.postP, c.postp0);
    store(c.postP + 8u, c.postp8);
    if (!c.alias_w)
        store(c.postW, c.postw);
    if (c.patch_value)
        store(c.postP + 0x50u, c.post_value, c.post_mode ? 4u : 8u);
    Packet p{};
    p.identity = ctx.native.call.phase;
    p.gp = {{R::Ebp, c.postBP}, {R::Esi, c.postW}, {R::Ebx, c.postB}, {R::Esp, c.postSP}};
    if (c.omit_gp)
        p.gp.erase(*c.omit_gp);
    auto word = [&](U at, U value) {
        for (U n = 0; n < 4; ++n)
            p.stack[at + n] = std::uint8_t(value >> (8u * n));
    };
    if (!c.omit_p)
        word(c.postBP + 8u, c.postP);
    if (!c.omit_mode)
        word(c.postBP + 0x20u, c.post_mode);
    word(c.postSP, 0x87654321u);
    word(c.postSP + 4u, 0x76543210u);
    word(c.postSP + 8u, 0x6543210Fu);
    word(c.postSP + 12u, c.final_bp);
    word(c.postSP + 16u, c.wrong_ret ? 0xBAD0BAD0u : c.call.return_eip);
    p.fp = {{F::X87ControlWord, bits(0x027Fu, 2)},
            {F::X87StatusWord, bits(0, 2)},
            {F::X87TagWord, bits(0xFFFFu, 2)}};
    if (c.omit_fp)
        p.fp.erase(*c.omit_fp);
    c.inputs.packet = std::move(p);
}

void trace(U pc, CandidateNativeAbiState&, CandidateNativeFpState&, CandidateNativeConditionState&) {
    (constructed ? constructed_rows : normal_rows).insert(pc);
    if (active_trace)
        active_trace(pc);
}

void anchors() {
    for (U n = 0; n < Pre.size(); ++n)
        for (bool observed : {false, true}) {
            Case c(n & 1u);
            auto a = Pre[n];
            c.old_w = a.w;
            c.expected_p0 = a.p0;
            c.expected_p8 = a.p8;
            c.enter();
            c.run(observed);
            c.verify();
        }
    for (U n = 0; n < FlagsTable.size(); ++n)
        for (bool observed : {false, true}) {
            Case c(n & 1u);
            auto a = FlagsTable[n];
            c.Fflags = a.f;
            c.expected_p4 = a.p4;
            c.expected_code = a.code;
            c.enter();
            c.run(observed);
            c.verify();
        }
    for (U n = 0; n < StatusTable.size(); ++n)
        for (bool observed : {false, true}) {
            Case c(n & 1u);
            auto a = StatusTable[n];
            c.old_sw = a.sw;
            c.expected_p12 = a.p12;
            c.enter();
            c.run(observed);
            c.verify();
        }
    for (const auto& group : {Decode, Masks})
        for (U n = 0; n < group.size(); ++n)
            for (bool observed : {false, true}) {
                Case c(n & 1u);
                auto a = group[n];
                c.postp0 = a.p0;
                c.postp8 = a.p8;
                c.postw = a.w;
                c.expected_w = a.after;
                c.enter();
                c.run(observed);
                c.verify();
            }
    for (bool observed : {false, true}) {
        Case c;
        c.mutate_iat = true;
        c.enter();
        c.run(observed);
        c.verify();
        check(c.memory.peek(0x421B8F14u) == 0x7300DEADu,
              "IAT mutation after captured target cannot redirect the call");
    }
    // The five finite alias/current-mode packets were declared before fixture code.
    for (bool observed : {false, true}) {
        {
            Case c;
            c.postP = 0x240000u;
            c.postW = 0x250000u;
            c.postB = 0x260000u;
            c.postBP = 0x180000u;
            c.postSP = 0x170000u;
            c.post_mode = 1;
            c.post_value = c.expected_output = 0x40800000u;
            c.memory.put(c.postB, 0xCCCCCCCCCCCCCCCCull, 8);
            c.enter();
            c.run(observed);
            c.verify();
            check(c.memory.peek(c.Bp, 8) == 0x4008000000000000ull,
                  "changed all current pointers leaves original B unchanged");
        }
        {
            Case c;
            c.post_mode = 1;
            c.postB = 0x260000u;
            c.patch_value = false;
            c.expected_output = 0;
            c.memory.put(c.postB, 0xCCCCCCCCCCCCCCCCull, 8);
            c.enter();
            c.run(observed);
            c.verify();
            check(c.memory.peek(c.postB + 4u) == 0xCCCCCCCCu,
                  "late qword-to-dword mode consumes low raw bits and leaves destination upper DWORD");
        }
        {
            Case c(1);
            c.post_mode = 0;
            c.postB = 0x260000u;
            c.patch_value = false;
            c.expected_output = 0x3FF0000040400000ull;
            c.memory.put(c.postB, 0xCCCCCCCCCCCCCCCCull, 8);
            c.enter();
            c.run(observed);
            c.verify();
        }
        {
            Case c;
            c.A = c.P + 0x50u;
            c.Bp = c.P + 0x10u;
            c.postB = c.Bp;
            c.expected_a = c.expected_b = 0x4010000000000000ull;
            c.memory.put(c.A, 0x4010000000000000ull, 8);
            c.memory.put(c.Bp, 0x4000000000000000ull, 8);
            c.enter();
            c.run(observed);
            c.verify();
        }
        {
            Case c;
            c.Wp = c.P + 8u;
            c.postW = c.Wp;
            c.alias_w = true;
            c.expected_p0 = 0xA5A44688u;
            c.expected_p8 = 0x19u;
            c.postp8 = 0x19u;
            c.expected_w = 0x18u;
            c.enter();
            c.run(observed);
            c.verify();
            check(c.memory.peek(c.P + 8u) == 0x18u,
                  "W=P08 repeated current alias remains visible through tail");
        }
    }
}

void failures() {
    constructed = true;
    for (U prefix : {0u, 1u, 3u}) {
        Case c;
        c.memory.failed_site = 0x420275D7u;
        c.memory.prefix = prefix;
        c.enter();
        rejected([&] { c.run(true); }, "initial P04 store can fail with an exact prefix");
        check(c.numeric.requests.empty() && c.status.requests.empty() && c.import_calls == 0,
              "initial record failure has no lower effects");
        for (U n = 0; n < 4; ++n)
            check(c.memory.cells.at(c.P + 4u + n) == (n < prefix ? 0u : 0xCCu),
                  "only completed zeroing prefix persists");
    }

    struct Store {
        U pc, mode, offset, width;
        W value;
    };

    constexpr std::array<Store, 6> stores{{{0x42027791u, 1, 0x10u, 4, 0x40000000u},
                                           {0x420277A9u, 1, 0x50u, 4, 0x40400000u},
                                           {0x420277C5u, 0, 0x10u, 8, 0x4000000000000000ull},
                                           {0x420277E5u, 0, 0x50u, 8, 0x4008000000000000ull},
                                           {0x420278ADu, 1, 0, 4, 0x40800000u},
                                           {0x420278B4u, 0, 0, 8, 0x4010000000000000ull}}};
    for (auto a : stores)
        for (U prefix : {0u, a.width - 1u}) {
            Case c(a.mode);
            B saved_sw{}, saved_tw{}, saved_raw{};
            std::vector<std::uint8_t> old;
            U target{};
            c.numeric.action = [&](const I& i, const CandidateNativeFpReadView& before) {
                if (i.origin.evidence_instruction != a.pc)
                    return;
                target = *i.origin.memory_token;
                old.clear();
                for (U n = 0; n < a.width; ++n)
                    old.push_back(c.memory.cells.at(target + n));
                saved_sw = before.read_field(sw, 0, 2);
                saved_tw = before.read_field(tw, 0, 2);
                const U top = U(number(saved_sw) >> 11) & 7u;
                saved_raw = before.read_field({F::X87PhysicalRegister, std::uint8_t(top)}, 0, 10);
            };
            c.memory.failed_site = a.pc;
            c.memory.prefix = prefix;
            c.enter();
            rejected([&] { c.run(true); },
                     "selected scalar store prefix fails before FP ticket commit/pop");
            check(target != 0 && same(c.fp.read_field(sw, 0, 2), saved_sw) &&
                      same(c.fp.read_field(tw, 0, 2), saved_tw),
                  "failed checked publication retains live pre-store status and tag");
            const U top = U(number(saved_sw) >> 11) & 7u;
            check(same(c.fp.read_field({F::X87PhysicalRegister, std::uint8_t(top)}, 0, 10), saved_raw),
                  "failed checked publication retains loaded raw80 without popping");
            for (U n = 0; n < a.width; ++n)
                check(c.memory.cells.at(target + n) ==
                          (n < prefix ? std::uint8_t(a.value >> (8u * n)) : old[n]),
                      "scalar store exposes exactly its declared completed byte prefix");
            check(c.import_calls == (a.pc >= 0x420278AAu ? 1u : 0u),
                  "store failure retains precise import prefix");
        }
    for (bool missing_origin : {false, true}) {
        Case c(1);
        if (missing_origin)
            c.origins.missing = 0x4202778Cu;
        else
            c.memory.short_site = 0x4202778Cu;
        c.enter();
        rejected([&] { c.run(true); },
                 "missing origin or short captured operand stops first numeric load");
        check(c.numeric.requests.empty() && c.import_calls == 0 && c.status.requests.size() == 2,
              "source/metadata failure never invokes scalar backend");
    }
    {
        Case c;
        c.old_sw = 0x8081u;
        c.set(cw, 0x037Eu);
        c.enter();
        rejected([&] { c.run(false); },
                 "real getter WAIT delivers pending input before source numeric work");
        check(c.numeric.requests.empty() && c.status.requests.size() == 1 && c.import_calls == 0,
              "pending getter never stores, clears or imports");
        check(number(c.fp.read_field(sw, 0, 2)) == 0x8081u,
              "pending status remains actual pre-delivery image");
    }
    {
        Case c(0, false);
        c.enter();
        rejected([&] { c.run(true); }, "missing entry CW is not invented for first numeric request");
        check(c.numeric.requests.size() == 1 && c.status.requests.size() == 2 && c.import_calls == 0,
              "getter without pending bits does not need CW, numeric profile does");
    }
    {
        Case c;
        c.memory.erase(0x421B8F14u);
        c.enter();
        rejected([&] { c.run(true); }, "current missing IAT data rejects before actual import CALL");
        check(c.import_calls == 0 && c.cpu.reg(R::Esp).read() == c.pre - 36u &&
                  number(c.fp.read_field(sw, 0, 2)) == 0x4000u,
              "IAT failure retains all four args and source clear");
    }
    for (U prefix : {0u, 1u, 3u}) {
        Case c;
        c.memory.failed_site = Import;
        c.memory.prefix = prefix;
        c.enter();
        rejected([&] { c.run(true); }, "CALL6 return publication failure cannot execute import");
        check(c.import_calls == 0 && c.cpu.reg(R::Esp).read() == c.pre - 36u &&
                  number(c.fp.read_field(sw, 0, 2)) == 0x4000u,
              "failed CALL retains pre-call stack and already committed clear");
    }
    {
        Case c;
        c.throw_import = true;
        c.enter();
        rejected([&] { c.run(false); }, "lower throw escapes joint boundary");
        check(c.import_calls == 1 && c.memory.peek(0x600000u, 2) == 0x39A7u &&
                  c.numeric.requests.size() == 4,
              "lower throw keeps completed backing prefix and no tail");
        rejected([&] { (void)c.cpu.reg(R::Ebp).read(); }, "joint failure poisons unreturned GP");
        rejected([&] { (void)c.fp.read_field(sw, 0, 2); }, "joint failure poisons unreturned FP");
        rejected([&] { (void)c.flags.read(1); }, "joint failure poisons integer conditions");
    }
    for (R r : {R::Ebp, R::Esi, R::Ebx, R::Esp}) {
        Case c;
        c.omit_gp = r;
        c.enter();
        rejected([&] { c.run(true); }, "missing reached returned GP never falls back to entry ABI");
        check(c.import_calls == 1, "required returned GP failure occurs after actual import");
    }
    for (F f : {F::X87ControlWord, F::X87StatusWord, F::X87TagWord}) {
        Case c;
        c.omit_fp = f;
        c.enter();
        rejected([&] { c.run(true); }, "missing reached returned FP input cannot use pre-import data");
        check(c.import_calls == 1, "required returned FP failure is phase-local after import");
    }
    for (U kind : {0u, 1u, 2u}) {
        Case c;
        c.omit_p = kind == 0;
        c.omit_mode = kind == 1;
        c.wrong_ret = kind == 2;
        c.enter();
        rejected([&] { c.run(true); },
                 "missing current formal or bad RET is not filled from stale stack backing");
        check(c.import_calls == 1, "postphase failure retains import prefix");
        if (kind == 2)
            check(c.memory.peek(c.Bp, 8) == 0x4010000000000000ull &&
                      c.cpu.reg(R::Esp).read() == c.postSP + 16u,
                  "wrong RET keeps completed W/output/POP prefix");
    }
    constructed = false;
}

void coverage() {
    const std::set<U> original(OriginalRows.begin(), OriginalRows.end());
    const std::set<std::pair<U, U>> edges(OriginalEdges.begin(), OriginalEdges.end());
    check(normal_rows == original, "normal reached PCs exactly equal the pinned269 original selection");
    check(std::includes(edges.begin(), edges.end(), normal_edges.begin(), normal_edges.end()),
          "normal observed edges belong to pinned original graph");
    check(normal_calls == std::set<U>{0x420276A3u, 0x420277E8u, Import},
          "all three exact parent CALL sites are reached normally");
    std::cout << "normal rows=" << normal_rows.size() << "/269 edges=" << normal_edges.size()
              << "/299 calls=" << normal_calls.size() << "/3 missing_rows=";
    for (U pc : original)
        if (!normal_rows.contains(pc))
            std::cout << std::hex << pc << ',';
    std::cout << " missing_edges=";
    for (const auto& edge : edges)
        if (!normal_edges.contains(edge))
            std::cout << std::hex << edge.first << "->" << edge.second << ',';
    std::cout << std::dec << '\n';
    std::cout << "normal ordinary=" << normal_modes[0] << " observed=" << normal_modes[1]
              << " constructed ordinary=" << constructed_modes[0]
              << " observed=" << constructed_modes[1] << '\n';
    std::cout << "individual_native_numeric=" << numeric_arms << " software_status=" << status_arms
              << " software_fnclex=" << fnclex_arms << " original_or_import_execution=0\n";
}
} // namespace

int main() {
    using namespace record_test;
    try {
        stage = "anchors";
        anchors();
        stage = "failures";
        failures();
        stage = "coverage";
        coverage();
        std::cout << "PASS checks=" << checks << " source_invocations="
                  << normal_modes[0] + normal_modes[1] + constructed_modes[0] + constructed_modes[1]
                  << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL stage=" << stage << " checks=" << checks << ": " << e.what() << '\n';
        return 1;
    }
}
