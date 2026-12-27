// Reuse only checked byte/phase utilities and the authored UCOMISD8 adapter.
// The included standalone Trace suite is not run by this Movement fixture.
#pragma push_macro("main")
#undef main
#define main unused_movement_trace_suite
#include "candidate_movement_trace_shared_native_tests.cpp"
#pragma pop_macro("main")
#include "fc/candidate_movement_shared_native.hpp"
#include "fc/candidate_angle_vectors_native.hpp"
#include "fc/candidate_entity_handle_native.hpp"
#include "fc/candidate_actor_resource_native.hpp"
#include "fc/candidate_entry_state.hpp"
#include "native_rsqrtss_fixture.hpp"
#include "native_scalar_min_max_fixture.hpp"
#include "native_ucomiss_memory_fixture.hpp"
#include <cmath>
#include <string>

namespace movement_fixture {
using U = std::uint32_t;
using W = std::uint64_t;
using R = fc::CandidateNativeRegister;
using Entry = fc::CandidateNativePrimitiveEntry;
using View = fc::CandidateNativeFpReadView;
using F = fc::CandidateNativeFpField;
using Key = fc::CandidateNativeFpFieldKey;
using Bytes = fc::CandidateNativeFpBytes;
using Op = fc::CandidateNativeFpOpcode;
using Request = fc::CandidateNativeFpInstruction;
using Failure = movement_trace_fixture::Failure;

struct Memory : movement_trace_fixture::Memory {
    std::span<const std::uint8_t> read_bytes(U a, U n) override {
        try {
            return movement_trace_fixture::Memory::read_bytes(a, n);
        } catch (const Failure& e) {
            const auto text =
                std::string(e.what()) + " at " + std::to_string(a) + " count " + std::to_string(n);
            throw Failure(text.c_str());
        }
    }
};

using Inputs = movement_trace_fixture::Inputs;
using Phase = movement_trace_fixture::Phase;
std::size_t checks{};
std::set<U> coverage;
U last_row{};

void check(bool b, const char* why) {
    ++checks;
    if (!b)
        throw Failure(why);
}

template <class Fn> void rejected(Fn fn, const char* why) {
    bool hit = false;
    try {
        fn();
    } catch (const Failure&) {
        hit = true;
    } catch (const fc::UnsupportedCandidateNativeAbiPath&) {
        hit = true;
    }
    check(hit, why);
}

auto bytes(U x) {
    return movement_trace_fixture::bytes(x);
}

U word(std::span<const std::uint8_t> b) {
    return movement_trace_fixture::word(b);
}

U bits(float f) {
    return std::bit_cast<U>(f);
}

float number(U x) {
    return std::bit_cast<float>(x);
}

const std::vector<Key>& keys() {
    static const std::vector<Key> all = [] {
        std::vector<Key> v{{F::X87ControlWord, 0}, {F::X87StatusWord, 0}, {F::X87TagWord, 0}};
        for (U i = 0; i < 8; ++i)
            v.push_back({F::X87PhysicalRegister, std::uint8_t(i)});
        for (U i = 0; i < 8; ++i)
            v.push_back({F::XmmRegister, std::uint8_t(i)});
        v.push_back({F::Mxcsr, 0});
        for (auto f : {F::X87Opcode, F::X87InstructionPointer, F::X87InstructionSelector,
                       F::X87DataPointer, F::X87DataSelector})
            v.push_back({f, 0});
        return v;
    }();
    return all;
}

U index(Key key) {
    const auto it = std::find(keys().begin(), keys().end(), key);
    if (it == keys().end())
        throw Failure{};
    return U(it - keys().begin());
}

U width(Key key) {
    if (key.field == F::X87PhysicalRegister)
        return 10;
    if (key.field == F::XmmRegister)
        return 16;
    if (key.field == F::Mxcsr || key.field == F::X87InstructionPointer ||
        key.field == F::X87DataPointer)
        return 4;
    return 2;
}

struct FpPhase {
    std::array<Bytes, 25> fields{};
};

void put(FpPhase& p, Key key, U value) {
    auto& b = p.fields[index(key)];
    b.size = std::uint8_t(width(key));
    if (b.size > 4)
        throw Failure{};
    for (U n = 0; n < b.size; ++n)
        b.bytes[n] = std::uint8_t(value >> (n * 8u));
}

U get(const FpPhase& p, Key key) {
    const auto& b = p.fields[index(key)];
    if (b.size > 4)
        throw Failure{};
    U value = 0;
    for (U n = 0; n < b.size; ++n)
        value |= U(b.bytes[n]) << (n * 8u);
    return value;
}

struct FpInputs final : fc::CandidateNativeFpInputs {
    FpPhase initial;
    std::map<W, FpPhase> phases;

    FpInputs() {
        for (auto k : keys())
            initial.fields[index(k)].size = std::uint8_t(width(k));
        put(initial, {F::X87ControlWord, 0}, 0x37F);
        put(initial, {F::X87TagWord, 0}, 0xFFFF);
        put(initial, {F::Mxcsr, 0}, 0x1F80);
    }

    std::span<const std::uint8_t> read(const FpPhase& p, Key k, U o, U n) {
        const auto& b = p.fields[index(k)];
        if (o + n > b.size)
            throw Failure{};
        return {b.bytes.data() + o, n};
    }

    std::span<const std::uint8_t> bytes_at_entry(Key k, U o, U n) override {
        return read(initial, k, o, n);
    }

    std::span<const std::uint8_t> bytes_after_call(fc::CandidateNativeCallPhase p, Key k, U o,
                                                   U n) override {
        if (!phases.contains(p.ordinal))
            throw Failure{};
        return read(phases.at(p.ordinal), k, o, n);
    }
};

// This builds the exact extended representation of an authored binary32 return.
// It is no implementation or observation of the original CRT math algorithm.
void return_float(FpPhase& p, U value) {
    const U sign = value >> 31, exponent = (value >> 23) & 255, frac = value & 0x7FFFFF;
    U tag = 0, biased = 0;
    W significand = 0;
    if (exponent == 255) {
        biased = 0x7FFF;
        significand = (W(1) << 63) | (W(frac) << 40);
        tag = 2;
    } else if (exponent) {
        biased = exponent - 127 + 16383;
        significand = W(0x800000 | frac) << 40;
    } else if (frac) {
        const U count = std::bit_width(frac);
        biased = U(int(count) - 150 + 16383);
        significand = W(frac) << (64 - count);
    } else
        tag = 1;
    const U sw = get(p, {F::X87StatusWord, 0}), top = (((sw >> 11) & 7) + 7) & 7;
    put(p, {F::X87StatusWord, 0}, (sw & ~0x3800u) | (top << 11));
    const U tw = get(p, {F::X87TagWord, 0});
    put(p, {F::X87TagWord, 0}, (tw & ~(3u << (top * 2))) | (tag << (top * 2)));
    auto& b = p.fields[index({F::X87PhysicalRegister, std::uint8_t(top)})];
    b.size = 10;
    for (U n = 0; n < 8; ++n)
        b.bytes[n] = std::uint8_t(significand >> (n * 8u));
    b.bytes[8] = std::uint8_t(biased);
    b.bytes[9] = std::uint8_t((biased >> 8) | (sign << 7));
}

struct Numeric final : fc::CandidateNativeFpInstructionBackend {
    movement_trace_fixture::Numeric base;
    NativeRsqrtssFixture reciprocal;
    NativeScalarMinMaxFixture clamps;
    fc::fixtures::UcomissMemoryFixtureFp memory_compare;
    std::vector<Request> requests;
    std::function<void(const Request&)> observer;

    fc::CandidateNativeFpInstructionEffects prepare_instruction(const Request& i,
                                                                const View& v) override {
        requests.push_back(i);
        if (observer)
            observer(i);
        if (i.opcode == Op::Rsqrtss)
            return reciprocal.prepare_instruction(i, v);
        if (i.opcode == Op::Maxss || i.opcode == Op::Minss)
            return clamps.prepare_instruction(i, v);
        if (i.opcode == Op::Sqrtss || i.opcode == Op::Divss || i.opcode == Op::CmpLtSs)
            return base.scalar.prepare_instruction(i, v);
        if (i.opcode == Op::Ucomiss &&
            i.operand_kind == fc::CandidateNativeFpOperandKind::CapturedMemory)
            return memory_compare.prepare_instruction(i, v);
        return base.prepare_instruction(i, v);
    }
};
struct Case;

struct Common : fc::CandidateEntryCollectionEffects {
    fc::CandidateCollectionCallFrame frame_for_call(U, U, U) override {
        throw Failure("synthetic movement/child frame forbidden");
    }

    U thread_epoch(U) override { throw Failure("typed epoch forbidden"); }

    U peb_object() override { return 0x500000; }

    U actor_index_virtual28(U) override { throw Failure(); }

    U integer_virtual34(U) override { throw Failure(); }

    U float_virtual30_return_bits(U) override { throw Failure(); }

    U context_41343b20(U) override { throw Failure(); }

    U history_index_413341e0(U, U) override { throw Failure(); }

    U history_4135f0e0(U, U) override { throw Failure(); }

    U fallback_414f2d80_eax() override { throw Failure(); }

    void format_41bc0660(U, U, U, U) override { throw Failure(); }

    void fill_4200cf20(U, std::uint8_t, U) override { throw Failure(); }
};

struct Data : fc::CandidateEntryStateNativeData {
    std::vector<U> sites;

    U tls_array_word_for_fs2c_load(U site) override {
        sites.push_back(site);
        return 0x70000;
    }
};

struct Bindings : fc::WrapperInstructionOperands {
    std::vector<U> sites;
    std::optional<U> missing;

    U instruction_operand_word(U a) override {
        sites.push_back(a);
        if (missing == a)
            throw Failure("missing reached runtime operand");
        switch (a) {
            case 0x4146B591:
            case 0x41313165:
                return 0x600000;
            case 0x4146B288:
                return 0x604000;
            case 0x41B6908C:
                return 0x602000;
            case 0x4146C714:
            case 0x4146CA96:
                return 0x606000;
            default:
                throw Failure("unexpected wrapper operand");
        }
    }
};

struct Effects : fc::CandidateMovementSharedNativeEffects,
                 fc::CandidateMovementTraceSharedNativeEffects,
                 fc::CandidateEntityHandleNativeEffects,
                 fc::CandidateActorResourceNativeEffects,
                 fc::CandidateResourceCrtNativeEffects {
    Case& c;
    explicit Effects(Case& c) : c(c) {};
    void begin(const Entry&);
    void finish(const Entry&, const View&, U = 0, U = 0, std::optional<U> = {});
    void entity_virtual0c_from_target(const Entry&, const View&, U, U) override;
    void actor_virtual278_from_target(const Entry&, const View&, U, U) override;
    void actor_index_virtual28_from_target(const Entry&, const View&, U, U) override;
    void surface_virtual10_from_target(const Entry&, const View&, U, U) override;
    void register_atexit_41da7e9b(const Entry&, const View&) override;
    void engine_virtual14_from_target(const Entry&, const View&, U, U) override;
    void virtual10_from_target(const Entry&, const View&, U, U) override;
    void resource_virtual08_from_target(const Entry&, const View&, U, U) override;
    void thread_header_41da7c6a(const Entry&, const View&) override;
    void thread_footer_41da7ce4(const Entry&, const View&) override;
};

struct Angles : fc::CandidateAngleVectorsNativeEffects {
    Case& c;
    U which;

    Angles(Case& c, U which) : c(c), which(which) {}

    void call(const Entry&, const View&, bool);

    void sin_420338d0(const Entry& e, const View& v) override { call(e, v, false); }

    void cos_42030390(const Entry& e, const View& v) override { call(e, v, true); }
};

void traced(const fc::CandidateNativeCallBoundary&, fc::CandidateNativeAbiState&,
            fc::CandidateNativeFpState&, fc::CandidateNativeConditionState&,
            fc::CandidateMovementSharedNativeComponents&);

struct Case {
    static constexpr U G = 0x100000, B = 0x200000, S = 0x8000, PEB = 0x500000, TIME = 0x501000,
                       ENTITY = 0x600000, ET = 0x601000, RESOURCE = 0x602000, RT = 0x603000,
                       TRACE = 0x604000, TT = 0x605000, SURFACE = 0x606000, ST = 0x607000,
                       ACTOR = 0x608000, AT = 0x609000, MODEL = 0x60A000, owner = G + 0xFC,
                       fs = 0x12349876;
    Memory m;
    Inputs inputs;
    FpInputs fpin;
    fc::CandidateNativeAbiState cpu;
    fc::CandidateNativeFpState fp;
    fc::CandidateNativeConditionState flags;
    Common common;
    Data data;
    Bindings operands;
    Numeric numeric;
    Effects effects;
    Angles first, second;
    fc::CandidateMovementTraceSharedNativeComponents trace_components;
    fc::CandidateAngleVectorsNativeComponents first_components, second_components;
    fc::CandidateActorResourceNativeComponents resource_components;
    fc::CandidateMovementSharedNativeComponents components;
    fc::CandidateNativeCallBoundary parent;
    U q, bp, frame, entity = ACTOR, player = 0xABCD0001, index_result = 1, resource_result = MODEL,
                    handle_result = ACTOR, throw_site{}, last_phase{}, traces{}, surfaces{}, handles{},
                    resources{}, headers{}, footers{}, registrations{}, angle_calls{};
    bool trace, floor{}, skip_headers{}, repopulate{};
    std::optional<float> wall_x, wall_y, ceiling;
    std::vector<U> calls, trace_parents;
    std::function<void(const Entry&, Phase&, FpPhase&)> on_return;
    std::function<void(const Entry&, U)> on_trace;
    std::function<void(U, U, std::array<U, 21>&)> amend_trace;

    Case(bool trace, U q = 0x8000, std::optional<U> history_steps = {})
        : cpu(m, {0x1000, 0x10000, "authored movement/children full and redirected stack"}, inputs,
              2479),
          fp(fpin, 2479), flags(2479), effects(*this), first(*this, 0), second(*this, 1),
          trace_components{common, effects, operands, numeric}, first_components{first, numeric, {}},
          second_components{second, numeric, {}},
          resource_components{common, data, effects, effects, operands},
          components{common,
                     data,
                     effects,
                     effects,
                     operands,
                     numeric,
                     trace_components,
                     first_components,
                     second_components,
                     effects,
                     resource_components},
          q(q), bp(q - 8), frame(q - 0x194), trace(trace) {
        m.map(0x1000, 0xF000, 0xA5);
        auto region = [&](U a, U n, std::uint8_t v = 0) { m.map(a, n, v); };
        auto put = [&](U a, U x) { m.put(a, x); };
        auto seed_float = [&](U a, float v) { m.put(a, bits(v)); };
        auto byte = [&](U a, U x) { m.raw(a, 1)[0] = std::uint8_t(x); };
        region(G, 0x2000u);
        region(B, 0x10000u, 0xA5);
        region(PEB, 0x2000u);
        region(ENTITY, 0x10000u);
        region(0x42000000u, 0x530000u);
        region(0x7FFE0000u, 0x1000u);
        put(PEB + 0xA8u, 0x20u);
        put(0x4223CA04u, TIME);
        seed_float(TIME + 0x20u, 0.015625f);
        put(TIME + 0x18u, 64u);
        put(0x4223DC24u, 64u);
        put(0x42262700u, 0x12345678u);
        put(G + 0x25Cu, B);
        put(G + 0x260u, B);
        put(G + 0x264u, B + 16u * 0x38u);
        put(G, 4);
        put(G + 0x2Cu, 1);
        put(G + 0x38u, 4);
        put(G + 0x7Cu, 1);
        put(ENTITY, ET);
        put(ET + 0xCu, 0x100Cu);
        put(ET + 0x10u, 0x1010u);
        put(ACTOR, AT);
        put(ACTOR + 8u, AT);
        put(AT + 0x278u, 0x1278u);
        put(AT + 0x28u, 0x1028u);
        put(RESOURCE, RT);
        put(RT + 8u, 0x1008u);
        put(TRACE, TT);
        put(TT + 0x14u, 0x3014u);
        put(SURFACE, ST);
        put(ST + 0x10u, 0x2010u);
        put(0x424B0028u, 0x100u);
        put(0x424B0020u, 0x200u);
        put(0x42500358u, 0x204u);
        put(0x425007DCu, 0x208u);
        put(0x42500850u, 0x20Cu);
        put(0x424FDD60u, 0x210u);
        put(ACTOR + 0x200u, 0x123u);
        put(ACTOR + 0x210u, 0x456u);
        put(G + 0x208u, 1);
        seed_float(G + 0x108u, -1);
        seed_float(G + 0x10Cu, -1);
        seed_float(G + 0x110u, 0);
        seed_float(G + 0x114u, 1);
        seed_float(G + 0x118u, 1);
        seed_float(G + 0x11Cu, 2);
        seed_float(G + 0x104u, 10);
        seed_float(G + 0x120u, 10);
        seed_float(G + 0x128u, 0);
        put(G + 0x174u, 1);
        byte(G + 0x187u, 1);
        seed_float(G + 0x13Cu, 0.7f);
        seed_float(G + 0x148u, 18);
        seed_float(G + 0x158u, 100);
        seed_float(G + 0x15Cu, 0);
        seed_float(G + 0x160u, 0);
        seed_float(G + 0x164u, 0);
        seed_float(G + 0x168u, 0);
        seed_float(G + 0x16Cu, 100);
        seed_float(G + 0x17Cu, 100);
        seed_float(G + 0x188u, 1);
        seed_float(G + 0x194u, 64);
        seed_float(G + 0x19Cu, 1);
        const std::pair<U, std::vector<U>> literals[] = {
            {0x4205A518u, {0x3F000000u}},
            {0x4205A520u, {0x3F000000u, 0x3F000000u, 0, 0}},
            {0x4205A530u, {0xBF000000u}},
            {0x4205A534u, {0xC0400000u}},
            {0x4205A540u, {0x7FFFFFFFu, 0x7FFFFFFFu, 0x7FFFFFFFu, 0x7FFFFFFFu}},
            {0x4205A550u, {0x00800000u}},
            {0x4205A554u, {0x3F800000u}},
            {0x4205A560u, {0x80000000u, 0x80000000u, 0x80000000u, 0x80000000u}},
            {0x4205A584u, {0xC0000000u}},
            {0x4205A5CCu, {0x34000000u}},
            {0x4205A5D0u, {0x3F800000u, 0, 0, 0}},
            {0x4205A620u, {0x41F00000u}},
            {0x4205A628u, {0x3FC00000u}},
            {0x4205A9F8u, {0x40000000u}},
            {0x4205AC74u, {0x42800000u}},
            {0x4205AC80u, {0x437A0000u}},
            {0x4205AEB0u, {0x40400000u}},
            {0x4205AF44u, {0x41900000u}},
            {0x4206CDBCu, {0x3DCCCCCDu}},
            {0x4206CDC8u, {0, 0x40768000u}},
            {0x4206CDD0u, {0xC3B40000u}},
            {0x4206CDD4u, {0x43340000u}},
            {0x4206CDD8u, {0x43B40000u}},
            {0x4206CDDCu, {0xC3340000u}},
            {0x4206CDE4u, {0x3F8CCCCDu}},
            {0x4206CE04u, {0x3F051EB8u}},
            {0x4206CE08u, {0x42DC0000u}},
            {0x4206CE0Cu, {0x3B83126Fu}},
            {0x4206CE10u, {0x3EAE147Bu}},
            {0x4206CE14u, {0xC0A00000u}},
            {0x4206CE18u, {0xBE4CCCCDu}},
            {0x4206CF00u, {0x44536000u}},
            {0x4206CF04u, {0x42B40000u}},
            {0x4206CF08u, {0x43E10000u, 0xC3E10000u}},
            {0x4206CF10u, {0x42580000u, 0x42900000u}},
            {0x4206CFF8u, {0x41100000u}},
            {0x4206D000u, {0xC1100000u}},
            {0x4206D034u, {0x41000000u}},
            {0x4206D040u, {0x3C8EFA35u}},
            {0x4206D050u, {0xA0B5ED8Du, 0x3EB0C6F7u}},
            {0x4206D060u, {0xBF000000u, 0xBF000000u, 0, 0}},
            {0x4206DA30u, {0xBF28F5C2u}},
            {0x4206DB34u, {0x80000000u}},
            {0x4206DB58u, {0x3F400000u}},
            {0x4206DB5Cu, {0x3FA00000u}},
            {0x420709C4u, {0x3ECCCCCDu}},
            {0x420709CCu, {0xBC23D70Au}},
            {0x42072558u, {0x41C80000u}},
            {0x42076890u, {0x3D000000u}},
            {0x42076894u, {0xBD000000u}},
            {0x4207744Cu, {0x430C0000u}},
            {0x42077450u, {0x3EA3D70Bu, 0x3F4CCCCDu}},
            {0x42077460u, {0x3F800000u, 0x42380000u}},
            {0x42077470u, {0, 0x42800000u}},
            {0x42077480u, {0x3C800000u}}};
        for (const auto& [a, v] : literals)
            for (U n = 0; n < v.size(); ++n)
                put(a + 4u * n, v[n]);
        m.map(0x70000, 0x1000);
        m.map(0x71000, 0x100);
        m.map(0x90000, 0x10000);
        m.put(0x42518540, 3);
        m.put(0x7000C, 0x71000);
        m.put(0x71008, 0);
        m.put(0x425007FC, 0x130);
        m.put(ACTOR + 0x130, bits(250));
        seed();
        for (U n = 0; n < 8; ++n)
            cpu.define_register(R(n), 0x11111111u * (n + 1));
        cpu.define_register(R::Ecx, history_steps ? G : owner);
        cpu.define_register(R::Esp, q);
        cpu.define_exception_chain_head(fs);
        m.put(q, history_steps.value_or(G + 0x98));
        parent = cpu.begin_call(history_steps ? 0x4135F495 : 0x41343753, 5);
        for (U child = 0; child < 2; ++child) {
            auto& o = child ? second_components.origins : first_components.origins;
            for (U n = 0; n < 6; ++n) {
                o.result_stores[n].virtual_instruction = 0x79200000 + child * 0x100 + n * 16;
                o.result_stores[n].code_selector = std::uint16_t(0x31 + child);
                o.result_stores[n].data_selector = std::uint16_t(0x41 + child);
                o.result_stores[n].x87_opcode = std::uint16_t(0x150 + n + child * 8);
            }
        }
        numeric.observer = [this](const Request& i) {
            if (i.opcode != Op::Fstp32)
                return;
            constexpr std::array<U, 6> stores{0x415740B4, 0x415740D3, 0x41574103,
                                              0x41574122, 0x41574152, 0x41574171};
            const auto it = std::find(stores.begin(), stores.end(), i.origin.evidence_instruction);
            check(it != stores.end(), "angle child uses its actual FSTP source evidence");
            const U n = U(it - stores.begin()),
                    child = (*i.origin.virtual_instruction - 0x79200000) / 0x100;
            check(child < 2 && i.origin.virtual_instruction == 0x79200000u + child * 0x100 + n * 16 &&
                      i.origin.code_selector == std::uint16_t(0x31 + child) &&
                      i.origin.data_selector == std::uint16_t(0x41 + child) &&
                      i.origin.x87_opcode == std::uint16_t(0x150 + n + child * 8),
                  "each real Angle CALL retains independently supplied genuine execution metadata");
        };
        flags.apply({0x8D5, 0x895, 0});
        m.reads.clear();
        m.writes.clear();
    }

    void seed(fc::CandidateStorageEffects* storage = nullptr) {
        const auto put = [&](U a, U x) {
            if (storage) {
                const auto b = bytes(x);
                storage->write_bytes(a, b);
            } else
                m.put(a, x);
        };
        constexpr std::array<std::array<U, 3>, 7> props{{{0xBC62981A, 0x0DD6C43F, 0x200},
                                                         {0x801EE124, 0xC947893A, 0x130},
                                                         {0xC28F4F37, 0xC0F65740, 0x204},
                                                         {0x72822E7F, 0x358EC3AD, 0x20C},
                                                         {0x17A05561, 0x8C03480E, 0x208},
                                                         {0x72822E7F, 0x380D7A3E, 0x210},
                                                         {0xA6703EE9, 0xE443550A, 0x100}}};
        put(0x424F4B04, 0x90000);
        put(0x424F4B08, 0x90000 + 7 * 44);
        put(0x424F4B0C, 0x90000 + 7 * 44);
        for (U n = 0; n < props.size(); ++n) {
            const U root = 0x90000 + n * 44, leaf = 0x91000 + n * 8, node = 0x95000 + n * 64;
            put(root, props[n][0]);
            put(root + 0xC, 0);
            put(root + 0x10, leaf);
            put(root + 0x14, leaf + 8);
            put(root + 0x1C, 0);
            put(root + 0x20, 0);
            put(leaf, props[n][1]);
            put(leaf + 4, node);
            put(node + 0x2C, props[n][2]);
        }
    }

    void run() {
        if (trace)
            traced(parent, cpu, fp, flags, components);
        else
            fc::move_candidate_4146b2e0_with_abi_ordinary(parent, cpu, fp, flags, components);
    }

    void normal() {
        check(cpu.reg(R::Esp).read() == q + 4 && cpu.reg(R::Ebp).read() == 0x44444444 &&
                  cpu.reg(R::Ebx).read() == 0x11111111 && cpu.reg(R::Edi).read() == 0x33333333 &&
                  cpu.reg(R::Esi).read() == 0x22222222,
              "Movement restores four real saved GP words and physical RET4");
        check(cpu.reg(R::Eax).read() == fs && cpu.exception_chain_head() == fs,
              "Movement restores actual saved FS0 and residual EAX");
    }

    void put(U a, U v) { m.put(a, v); }

    void fp32(U a, float v) { m.put(a, bits(v)); }

    void byte(U a, U v) { m.raw(a, 1)[0] = std::uint8_t(v); }
};

U arg(const Entry& e, U n) {
    return word(e.stack_bytes(e.native().call.entry_esp + 4 + n * 4, 4));
}

void store(const Entry& e, U a, U v) {
    const auto b = bytes(v);
    e.native().storage.write_bytes(a, b);
}

void Effects::begin(const Entry& e) {
    const auto b = e.native().call;
    c.calls.push_back(b.instruction);
    check(word(e.stack_bytes(b.entry_esp, 4)) == b.return_eip,
          "actual child native primitive sees its own physical return word");
    if (c.throw_site == b.instruction) {
        store(e, Case::G + 0x1F0, 0x76543210);
        throw Failure("actual movement dependency failure");
    }
}

void Effects::finish(const Entry& e, const View& before, U cleanup, U eax, std::optional<U> st0) {
    const auto b = e.native().call;
    Phase p;
    for (U n = 0; n < 8; ++n)
        p.gp[n] = e.reg(R(n)).read();
    p.gp[U(R::Esp)] = b.entry_esp + 4 + cleanup;
    p.gp[U(R::Eax)] = eax;
    p.fs = c.cpu.exception_chain_head();
    p.site = b.instruction;
    FpPhase f = c.fpin.initial;
    for (auto k : keys())
        if (index(k) < 20)
            f.fields[index(k)] = before.read_field(k, 0, width(k));
    if (st0)
        return_float(f, *st0);
    if (c.on_return)
        c.on_return(e, p, f);
    p.stack = c.m.regions.at(0x1000);
    c.inputs.phases.emplace(b.phase.ordinal, std::move(p));
    c.fpin.phases.emplace(b.phase.ordinal, std::move(f));
    c.last_phase = U(b.phase.ordinal);
}

void Effects::entity_virtual0c_from_target(const Entry& e, const View& v, U table, U target) {
    begin(e);
    check(e.reg(R::Ecx).read() == Case::ENTITY && table == Case::ET && target == 0x100C &&
              arg(e, 0) == 1,
          "movement entity method receives captured table/target and real index formal");
    finish(e, v, 4, c.entity);
}

void Effects::actor_virtual278_from_target(const Entry& e, const View& v, U table, U target) {
    begin(e);
    check(e.reg(R::Ecx).read() == Case::ACTOR && table == Case::AT && target == 0x1278,
          "movement actor predicate keeps exact captured native call");
    finish(e, v, 0, c.player);
}

void Effects::actor_index_virtual28_from_target(const Entry& e, const View& v, U table, U target) {
    begin(e);
    check(e.reg(R::Ecx).read() == Case::ACTOR + 8 && table == Case::AT && target == 0x1028,
          "movement network index uses actual actor+8 receiver");
    finish(e, v, 0, c.index_result);
}

void Effects::virtual10_from_target(const Entry& e, const View& v, U table, U target) {
    begin(e);
    check(e.reg(R::Ecx).read() == Case::ENTITY && table == Case::ET && target == 0x1010,
          "real Entity76 source reaches exact handle virtual");
    ++c.handles;
    finish(e, v, 4, c.handle_result);
}

void Effects::resource_virtual08_from_target(const Entry& e, const View& v, U table, U target) {
    begin(e);
    check(e.reg(R::Ecx).read() == Case::RESOURCE && table == Case::RT && target == 0x1008,
          "real Resource133 source reaches exact native resource virtual");
    ++c.resources;
    finish(e, v, 4, c.resource_result);
}

void Effects::surface_virtual10_from_target(const Entry& e, const View& v, U table, U target) {
    begin(e);
    check(e.reg(R::Ecx).read() == Case::SURFACE && table == Case::ST && target == 0x2010 &&
              arg(e, 1) == 0 && arg(e, 2) == 0 && arg(e, 4) == 0,
          "surface native method receives exact five physical formals");
    ++c.surfaces;
    store(e, arg(e, 3), bits(.8f));
    finish(e, v, 20);
}

void Effects::register_atexit_41da7e9b(const Entry& e, const View& v) {
    begin(e);
    check(arg(e, 0) == 0x412E8B30, "native atexit receives actual shared-table destructor");
    ++c.registrations;
    finish(e, v);
}

void Effects::thread_header_41da7c6a(const Entry& e, const View& v) {
    begin(e);
    ++c.headers;
    store(e, arg(e, 0), c.skip_headers ? 0u : 0xFFFFFFFFu);
    finish(e, v);
}

void Effects::thread_footer_41da7ce4(const Entry& e, const View& v) {
    begin(e);
    ++c.footers;
    const U a = arg(e, 0);
    store(e, a, 0);
    if (a == 0x424B1C50 && c.repopulate)
        c.seed(&e.native().storage);
    finish(e, v);
}

void Angles::call(const Entry& e, const View& v, bool cosine) {
    c.effects.begin(e);
    ++c.angle_calls;
    const auto b = e.stack_bytes(e.native().call.entry_esp + 4, 8);
    W raw = 0;
    for (U n = 0; n < 8; ++n)
        raw |= W(b[n]) << (n * 8);
    const double input = std::bit_cast<double>(raw);
    const U returned = bits(static_cast<float>(cosine ? std::cos(input) : std::sin(input)));
    c.effects.finish(e, v, 0, 0xCA000000u | which, returned);
}

void Effects::engine_virtual14_from_target(const Entry& e, const View& v, U table, U target) {
    begin(e);
    check(e.reg(R::Ecx).read() == Case::TRACE && table == Case::TT && target == 0x3014 &&
              arg(e, 1) != 0 && arg(e, 2) == Case::owner + 0xF8,
          "required Trace132 source issues real engine algorithm with current native formals");
    ++c.traces;
    const U parent = word(e.stack_bytes(e.reg(R::Ebp).read() + 4, 4)) - 5;
    c.trace_parents.push_back(parent);
    const auto ray = e.stack_bytes(arg(e, 0), 72);
    std::array<U, 18> words{};
    for (U n = 0; n < 18; ++n)
        words[n] = word(ray.subspan(n * 4, 4));
    std::array<float, 3> start{}, delta{}, center{}, extent{};
    for (U n = 0; n < 3; ++n) {
        center[n] = number(words[n]);
        extent[n] = number(words[12 + n]);
        start[n] = center[n] + number(words[8 + n]);
        delta[n] = number(words[4 + n]);
    }
    float fraction = 1;
    std::array<U, 21> out{};
    if (c.ceiling && delta[2] > 0 && center[2] + delta[2] + extent[2] > *c.ceiling) {
        fraction = std::clamp((*c.ceiling - extent[2] - center[2]) / delta[2], 0.f, 1.f);
        out[8] = bits(-1);
    }
    if (c.floor && delta[2] < 0 && start[2] + delta[2] < 0) {
        fraction = std::clamp(-start[2] / delta[2], 0.f, 1.f);
        out[8] = bits(1);
    }
    for (U n = 0; n < 2; ++n) {
        const auto wall = n ? c.wall_y : c.wall_x;
        if (wall && delta[n] > 0 && center[n] + delta[n] + extent[n] > *wall) {
            const float f = std::clamp((*wall - extent[n] - center[n]) / delta[n], 0.f, 1.f);
            if (f < fraction) {
                fraction = f;
                out[6] = out[7] = out[8] = 0;
                out[6 + n] = bits(-1);
            }
        }
    }
    for (U n = 0; n < 3; ++n) {
        out[n] = bits(start[n]);
        out[3 + n] = bits(start[n] + delta[n] * fraction);
    }
    out[11] = bits(fraction);
    out[16] = 7;
    if (c.amend_trace) {
        c.amend_trace(parent, c.traces, out);
        for (U n = 0; n < 3; ++n)
            out[3 + n] = bits(start[n] + delta[n] * number(out[11]));
    }
    const auto b = std::bit_cast<std::array<std::uint8_t, 84>>(out);
    e.native().storage.write_bytes(arg(e, 3), b);
    if (c.on_trace)
        c.on_trace(e, parent);
    finish(e, v, 16);
}
}

#define FC_MOVEMENT_SHARED_NATIVE_TRACE(va, cpu, fp, flags)                                            \
    (::movement_fixture::coverage.insert(va), ::movement_fixture::last_row = va, (void)(cpu),          \
     (void)(fp), (void)(flags))
#define move_candidate_4146b2e0_with_abi_ordinary movement_shared_traced
#include "../src/candidate_movement_shared_native.cpp"
#undef move_candidate_4146b2e0_with_abi_ordinary
#undef FC_MOVEMENT_SHARED_NATIVE_TRACE

namespace movement_fixture {
void traced(const fc::CandidateNativeCallBoundary& b, fc::CandidateNativeAbiState& c,
            fc::CandidateNativeFpState& f, fc::CandidateNativeConditionState& flags,
            fc::CandidateMovementSharedNativeComponents& components) {
    fc::movement_shared_traced(b, c, f, flags, components);
}

void paths(bool trace) {
    for (U flag : {0u, 1u})
        for (U residue = 0; residue < 16; ++residue) {
            Case c(trace, 0x8000 + residue);
            c.put(Case::owner + 0x78, flag);
            c.run();
            c.normal();
            check(c.angle_calls == 6 && c.traces > 0,
                  "each native movement angle branch reaches one real Angle105 and Trace132 bodies");
            check(c.m.peek(Case::owner) == bits(.15625f) && c.m.peek(Case::owner + 4) == 0 &&
                      c.m.peek(Case::owner + 8) == bits(10),
                  "empty world exact independent constant-velocity endpoint");
            check(c.m.peek(Case::owner + 0x24) == bits(10) && c.m.peek(Case::owner + 0x28) == 0,
                  "empty world retains physical horizontal velocity");
        }
    {
        Case c(trace);
        c.entity = 0;
        c.run();
        c.normal();
        check(c.traces == 0 && c.angle_calls == 0 && c.m.peek(Case::owner + 0x108) == 0,
              "actual null entity clears cached actor before source epilogue");
    }
    {
        Case c(trace);
        c.player = 0xABCD0000;
        c.run();
        c.normal();
        check(c.traces == 0 && c.angle_calls == 0 && c.m.peek(Case::owner + 0x108) == 0,
              "native AL zero predicate ignores unrelated high24 bits");
    }
}

float test_add(float a, float b) {
    return _mm_cvtss_f32(_mm_add_ss(_mm_set_ss(a), _mm_set_ss(b)));
}

float test_mul(float a, float b) {
    return _mm_cvtss_f32(_mm_mul_ss(_mm_set_ss(a), _mm_set_ss(b)));
}

void numeric_policy(bool trace) {
    for (float dt : {.015625f, .1f})
        for (float vx : {-12.25f, 0.f, 10.f})
            for (float vy : {-3.f, 0.f, 7.5f}) {
                Case c(trace);
                c.fp32(Case::TIME + 0x20, dt);
                c.fp32(Case::owner + 0x24, vx);
                c.fp32(Case::owner + 0x28, vy);
                c.run();
                c.normal();
                check(c.m.peek(Case::owner) == bits(test_mul(vx, dt)) &&
                          c.m.peek(Case::owner + 4) == bits(test_mul(vy, dt)),
                      "independent disjoint-axis constant velocity recurrence");
            }
    for (float v : {-20.f, 20.f})
        for (float friction : {1.f, 4.f})
            for (float dt : {.015625f, .1f}) {
                Case c(trace);
                c.fp32(Case::owner + 0x24, v);
                c.fp32(Case::G + 0x160, friction);
                c.fp32(Case::TIME + 0x20, dt);
                c.run();
                c.normal();
                const float speed = std::fabs(v), drop = test_mul(test_mul(speed, friction), dt),
                            ratio = (speed - drop) / speed, expected = test_mul(v, ratio);
                check(c.m.peek(Case::owner + 0x24) == bits(expected) &&
                          c.m.peek(Case::owner) == bits(test_mul(expected, dt)),
                      "independent one-axis ground friction and resulting sweep endpoint");
            }
    {
        Case c(trace);
        c.fp32(Case::G + 0xBC, 100);
        c.fp32(Case::G + 0x164, 2);
        c.run();
        c.normal();
        check(c.m.peek(Case::owner + 0x24) == bits(17.8125f),
              "native wish speed floor250 and independent acceleration7.8125");
    }
    for (U flag : {0u, 1u}) {
        Case c(trace);
        c.put(Case::owner + 0x78, flag);
        c.fp32(Case::G + 0xBC, 100);
        c.fp32(Case::G + 0x164, 1);
        c.byte(Case::G + 0x139, 1);
        c.fp32(Case::MODEL + 0x134, 1);
        c.put(Case::MODEL + 0x1D0, 2);
        c.run();
        c.normal();
        if (flag)
            check(c.handles > 0 && c.resources > 0,
                  "movement enters actual Entity76 and Resource133 source children");
    }
    {
        Case c(trace);
        c.floor = true;
        c.fp32(Case::owner + 8, 0);
        c.put(Case::owner + 0x78, 0);
        c.run();
        c.normal();
        check((c.m.peek(Case::owner + 0x78) & 1) != 0 && c.surfaces == 1 &&
                  c.m.peek(Case::owner + 8) == 0 && c.m.peek(Case::owner + 0x2C) == 0,
              "real authored floor collision sets ground and enters native surface effect");
    }
    for (U axis : {0u, 1u}) {
        Case c(trace);
        c.put(Case::owner + 0x78, 0);
        c.fp32(Case::owner + 0x24, axis == 0 ? 10.f : 0.f);
        c.fp32(Case::owner + 0x28, axis == 1 ? 10.f : 0.f);
        if (axis)
            c.wall_y = 1.08f;
        else
            c.wall_x = 1.08f;
        c.run();
        c.normal();
        check(std::fabs(number(c.m.peek(Case::owner + axis * 4)) - .08f) < .000001f &&
                  c.m.peek(Case::owner + 0x24 + axis * 4) == 0 && c.traces >= 2,
              "authored wall plane clips literal inward velocity at analytic hull endpoint");
    }
    {
        Case c(trace);
        c.put(Case::G + 0xC8, 4);
        c.run();
        c.normal();
        const float speed = test_mul(.015625f, 3),
                    progress = test_mul(test_mul(number(0x3F4CCCCD), speed), .015625f),
                    shape = test_mul(test_mul(test_mul(progress, progress), 18),
                                     test_add(test_add(progress, progress), -3)),
                    height = test_add(shape, 64);
        check(c.m.peek(Case::G + 0x190) == bits(progress) &&
                  c.m.peek(Case::owner + 0x98) == bits(height),
              "independent rounded duck progress and grouped cubic height");
    }
}

void setup_resource(Case& c, U style) {
    c.fp32(Case::G + 0xBC, 100);
    c.fp32(Case::G + 0x164, 1);
    c.byte(Case::G + 0x139, style & 1);
    c.fp32(Case::MODEL + 0x134, 1);
    c.put(Case::MODEL + 0x1D0, (style & 2) ? 2u : 1u);
    c.put(Case::ACTOR + 0x204, (style & 4) ? 1u : 0u);
    c.put(Case::ACTOR + 0x208, (style & 8) ? 1u : 0u);
    c.byte(Case::ACTOR + 0x20C, (style & 16) ? 1u : 0u);
    c.put(Case::G + 0xC8, (style & 32) ? 4u : 0u);
}

void cold_paths(bool trace) {
    constexpr std::array<U, 6> guards{0x424FD7A8, 0x425006F4, 0x424FDD68,
                                      0x42500884, 0x424FDD70, 0x425007F4};
    for (U style = 0; style < 64; ++style) {
        Case c(trace);
        setup_resource(c, style);
        for (U a : guards)
            c.put(a, 1);
        c.run();
        c.normal();
        check(c.registrations == 0,
              "warm shared table stays live while actual individual property initialization runs");
    }
    for (U selected : guards)
        for (bool skip : {false, true})
            for (U style : {1u, 3u, 31u, 63u}) {
                Case c(trace);
                setup_resource(c, style);
                c.put(selected, 1);
                c.put(0x424B1C50, 1);
                c.skip_headers = skip;
                c.run();
                c.normal();
                check(c.headers >= c.registrations,
                      "source shared and individual CRT prefixes remain distinct native calls");
            }
}

void corridors(bool trace) {
    for (U flag : {0u, 1u})
        for (U cmd : {0u, 2u, 4u, 0x20000u, 0x20002u, 0x20004u}) {
            Case c(trace);
            c.put(Case::owner + 0x78, flag);
            c.byte(Case::owner + 0x8B, 0);
            c.put(Case::G + 0xC8, cmd);
            c.fp32(Case::G + 0xBC, 300);
            c.fp32(Case::G + 0xC0, -200);
            c.fp32(Case::G + 0xC4, 20);
            c.fp32(Case::G + 0x164, 1);
            c.run();
            c.normal();
            check(c.traces > 0, "initial-ground and command corridors execute actual trace source");
        }
    for (U flag : {0u, 1u})
        for (float pitch : {-45.f, 45.f})
            for (float roll : {0.f, 30.f}) {
                Case c(trace);
                c.put(Case::owner + 0x78, flag);
                c.fp32(Case::G + 0xA4, pitch);
                c.fp32(Case::G + 0xAC, roll);
                c.fp32(Case::G + 0xBC, 100);
                c.fp32(Case::G + 0x164, 1);
                c.run();
                c.normal();
                check(
                    c.angle_calls == 6,
                    "tilted command axes use all six native trigonometric phases before source projection");
            }
    for (U flags : {0u, 1u, 2u, 3u, 4u, 6u, 7u})
        for (U cmd : {0u, 4u})
            for (float progress : {0.f, .05f, .5f, 1.f, 1.5f}) {
                Case c(trace);
                c.put(Case::owner + 0x78, flags);
                c.put(Case::G + 0xC8, cmd);
                c.fp32(Case::owner + 0x94, progress);
                c.run();
                c.normal();
                check(c.m.peek(Case::owner + 0x74) == 1,
                      "duck/unduck branches preserve exactly one source update counter increment");
            }
    for (U style : {0u, 1u, 3u, 7u, 15u, 31u}) {
        Case c(trace);
        setup_resource(c, style);
        c.put(Case::G + 0xC8, 0x20000);
        c.run();
        c.normal();
        check(c.handles > 0, "native walk-mask policy reaches required handle source");
    }
    constexpr std::array<U, 3> walk_guards{0x42500884, 0x425007F4, 0x425006F4};
    for (U selected : walk_guards)
        for (bool shared : {false, true})
            for (U cmd : {2u, 0x20000u, 0x20002u}) {
                Case c(trace);
                setup_resource(c, 1);
                c.put(Case::G + 0xC8, cmd);
                c.put(selected, 1);
                c.put(0x424B1C50, U(shared));
                c.run();
                c.normal();
                check(c.traces > 0, "cold walk/jump offsets rejoin real movement source");
            }
    for (U flag : {0u, 1u})
        for (float wall : {1.08f, 1.2f, 3.f})
            for (float ceil : {10.5f, 12.f, 20.f}) {
                Case c(trace);
                c.put(Case::owner + 0x78, flag);
                c.wall_x = wall;
                c.wall_y = wall;
                c.ceiling = ceil;
                c.fp32(Case::owner + 0x28, 7.5f);
                c.run();
                c.normal();
                check(
                    c.traces > 0,
                    "bounded authored box collisions retain source control flow and physical completion");
            }
    for (U mode = 0; mode < 9; ++mode) {
        Case c(trace);
        c.wall_x = 1.08f;
        c.put(Case::owner + 0x78, 1);
        c.fp32(Case::owner + 0x28, 7.5f);
        c.amend_trace = [mode](U, U n, std::array<U, 21>& out) {
            out[11] = bits(mode % 3 == 0 ? 0.f : mode % 3 == 1 ? .25f : .75f);
            out[6] = bits(n % 3 == 0 ? -1.f : 0.f);
            out[7] = bits(n % 3 == 1 ? -1.f : 0.f);
            out[8] = bits(n % 3 == 2 ? 1.f : 0.f);
            if (mode == 7)
                out[13] = 0x00010000;
            if (mode == 8)
                out[13] = 0x01000000;
        };
        c.run();
        c.normal();
        check(c.traces > 0,
              "literal captured engine result corridors enter native slide/solid alternatives");
    }
}

void remaining_corridors(bool trace) {
    {
        Case c(trace);
        c.floor = true;
        c.byte(Case::owner + 0x8B, 0);
        c.fp32(Case::owner + 8, 0);
        c.run();
        c.normal();
        check(c.surfaces >= 1 && std::find(c.trace_parents.begin(), c.trace_parents.end(),
                                           0x4146B723u) != c.trace_parents.end(),
              "initial ground probe reaches first physical surface CALL");
    }
    for (U flag : {0u, 1u})
        for (float vz : {1.f, 140.f, 141.f}) {
            Case c(trace);
            c.put(Case::owner + 0x78, flag);
            c.byte(Case::owner + 0x8B, 0);
            c.fp32(Case::owner + 0x2C, vz);
            c.run();
            c.normal();
        }
    for (float rate : {-2.f, 0.f, 8.f, 9.f})
        for (float progress : {.001f, .5f, .99f})
            for (U cmd : {0u, 2u, 4u}) {
                Case c(trace);
                c.fp32(Case::owner + 0x90, rate);
                c.fp32(Case::owner + 0x94, progress);
                c.byte(Case::owner + 0x88, 1);
                c.put(Case::G + 0xC8, cmd);
                c.fp32(Case::owner + 0x9C, 1);
                c.run();
                c.normal();
            }
    for (U flag : {1u, 3u, 5u, 7u}) {
        Case c(trace);
        c.put(Case::owner + 0x78, flag);
        c.put(Case::G + 0xC8, 2);
        c.byte(Case::owner + 0x3C, 1);
        c.fp32(Case::owner + 0x9C, 1);
        c.run();
        c.normal();
    }
    for (U style : {0u, 1u, 3u}) {
        Case c(trace);
        setup_resource(c, style);
        c.handle_result = 0;
        c.put(Case::G + 0xC8, 0x20000);
        c.run();
        c.normal();
        check(c.handles > 0 && c.resources == 0,
              "real null handle phase skips resource without typed movement result");
    }
    {
        Case c(trace);
        c.fp32(Case::owner + 0x8C, -.1f);
        c.floor = true;
        c.fp32(Case::owner + 8, 0);
        c.run();
        c.normal();
        check(c.m.peek(Case::owner + 0x8C) == 0,
              "negative ground cooldown clamps by source arithmetic");
    }
    for (U mode = 0; mode < 16; ++mode) {
        Case c(trace);
        c.put(Case::owner + 0x78, mode & 1);
        c.fp32(Case::owner + 0x24, 10);
        c.fp32(Case::owner + 0x28, 7.5f);
        c.fp32(Case::owner + 0x2C, (mode & 2) ? -3.f : 3.f);
        c.amend_trace = [mode](U parent, U n, std::array<U, 21>& out) {
            out[11] = bits(mode % 3 == 0 ? .25f : .75f);
            const float a = (mode & 4) ? -.6f : -.57735026f, b = (mode & 4) ? -.8f : -.57735026f;
            out[6] = bits(n % 2 ? a : b);
            out[7] = bits(n % 2 ? b : a);
            out[8] = bits((mode & 8) ? .57735026f : .01f);
            if (parent == 0x4146D4F8 || parent == 0x4146D6B5) {
                out[6] = out[7] = 0;
                out[8] = bits(1);
            }
        };
        c.run();
        c.normal();
        check(
            c.traces > 1,
            "literal sloped native plane captures exercise repeated clip correction and step comparisons");
    }
    for (U mode = 0; mode < 4; ++mode) {
        Case c(trace);
        c.amend_trace = [mode](U parent, U, std::array<U, 21>& out) {
            out[11] = bits(.5f);
            out[6] = out[7] = 0;
            out[8] = bits(mode & 1 ? 1.f : .8f);
            if (parent == 0x4146CBAA)
                out[8] = 0;
        };
        c.fp32(Case::owner + 0x2C, 10);
        c.on_trace = [&](const Entry& e, U parent) {
            if (parent == (mode < 2 ? 0x4146D167u : 0x4146D075u)) {
                store(e, Case::owner + 0x24, 0);
                store(e, Case::owner + 0x28, 0);
                store(e, Case::owner + 0x2C, 0);
            }
        };
        c.run();
        c.normal();
    }
}

void last_corridors(bool trace) {
    {
        Case c(trace);
        c.fp32(Case::TIME + 0x20, -1);
        c.fp32(Case::owner + 0x94, .5f);
        c.run();
        c.normal();
        check(c.m.peek(Case::owner + 0x74) == 1,
              "raw negative interval retains native signed arithmetic and full completion");
    }
    {
        Case c(trace);
        c.put(Case::G + 0xC8, 4);
        c.put(Case::owner + 0x94, 0x7FC01234);
        c.run();
        c.normal();
        check((c.m.peek(Case::owner + 0x94) & 0x7F800000u) == 0x7F800000u,
              "raw unordered duck input follows native comparison flags without normalization");
    }
    {
        Case c(trace);
        c.amend_trace = [](U parent, U, std::array<U, 21>& out) {
            out[11] = bits(parent == 0x4146CBAA ? 1.f : .5f);
            out[6] = bits(-.6f);
            out[7] = 0;
            out[8] = bits(.5f);
        };
        c.run();
        c.normal();
    }
    for (U mode = 0; mode < 8; ++mode) {
        Case c(trace);
        bool changed{};
        c.put(Case::owner + 0x78, mode & 1);
        c.fp32(Case::owner + 0x28, 7.5f);
        c.fp32(Case::owner + 0x2C, 3);
        c.amend_trace = [mode](U parent, U n, std::array<U, 21>& out) {
            out[11] = bits(mode % 3 == 0 ? .25f : .75f);
            out[6] = bits(n % 2 ? -.6f : -.8f);
            out[7] = bits(n % 2 ? -.8f : -.6f);
            out[8] = bits(.01f);
            if (parent == 0x4146D4F8 || parent == 0x4146D6B5) {
                out[6] = out[7] = 0;
                out[8] = bits(1);
            }
        };
        c.on_trace = [&](const Entry& e, U parent) {
            if (parent == 0x4146D4F8) {
                changed = true;
                store(e, Case::owner + 0x40, bits(-1));
            }
        };
        c.run();
        c.normal();
        if (changed)
            check(c.m.peek(Case::owner + 0x40) == bits(-1),
                  "late native trace mutation controls both fresh step-slope comparisons");
    }
}

void final_step_alias(bool trace) {
    for (U mode = 0; mode < 9; ++mode) {
        Case c(trace);
        c.put(Case::owner + 0x78, 1);
        c.fp32(Case::owner + 0x28, 7.5f);
        c.amend_trace = [mode](U, U n, std::array<U, 21>& out) {
            out[11] = bits(mode % 3 == 0 ? 0.f : mode % 3 == 1 ? .25f : .75f);
            out[6] = bits(n % 3 == 0 ? -1.f : 0.f);
            out[7] = bits(n % 3 == 1 ? -1.f : 0.f);
            out[8] = bits(n % 3 == 2 ? 1.f : 0.f);
            if (mode == 7)
                out[13] = 0x00010000;
            if (mode == 8)
                out[13] = 0x01000000;
        };
        c.on_trace = [](const Entry& e, U parent) {
            if (parent == 0x4146D4F8)
                store(e, Case::owner + 0x40, bits(-1));
        };
        c.run();
        c.normal();
    }
}

}

int main() {
    using namespace movement_fixture;
    try {
        for (bool trace : {false, true}) {
            paths(trace);
            numeric_policy(trace);
            cold_paths(trace);
            corridors(trace);
            remaining_corridors(trace);
            last_corridors(trace);
            final_step_alias(trace);
        }
        std::ofstream out("movement-shared-native-coverage.txt");
        for (U a : coverage)
            out << std::hex << a << '\n';
        std::cout << "shared movement: " << checks << " checks passed; " << coverage.size()
                  << " of2479 rows\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "shared movement after " << checks << " row " << std::hex << last_row << ": "
                  << e.what() << '\n';
        return 1;
    }
}
