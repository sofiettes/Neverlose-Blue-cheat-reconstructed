#pragma once
#include "fc/native_power_shared_native.hpp"
#include "native_double_sse_fixture.hpp"
#include "native_fmod_x87_fixture.hpp"
#include "native_pow_x87_fixture.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <stdexcept>
#include <vector>

// Data and individual-instruction adapters only. No completed power result or
// original code is executed by this reusable caller fixture.
namespace power_parent_fixture {
using U = std::uint32_t;
using W = std::uint64_t;
using F = fc::CandidateNativeFpField;
using K = fc::CandidateNativeFpFieldKey;
using B = fc::CandidateNativeFpBytes;
using I = fc::CandidateNativeFpInstruction;
using E = fc::CandidateNativeFpInstructionEffects;
using Op = fc::CandidateNativeFpOpcode;
using View = fc::CandidateNativeFpReadView;
using R = fc::CandidateNativeRegister;
inline std::size_t checks{};

inline void require(bool ok, const char* why) {
    ++checks;
    if (!ok)
        throw std::runtime_error(why);
}

template <class Fn> void rejected(Fn fn, const char* why) {
    bool caught = false;
    try {
        fn();
    } catch (const std::exception&) {
        caught = true;
    }
    require(caught, why);
}

inline W word(const B& b) {
    W v = 0;
    for (U n = 0; n < std::min<U>(b.size, 8); ++n)
        v |= W(b.bytes[n]) << (8 * n);
    return v;
}

inline std::vector<K> keys() {
    std::vector<K> out{{F::X87ControlWord, 0}, {F::X87StatusWord, 0}, {F::X87TagWord, 0}};
    for (U n = 0; n < 8; ++n)
        out.push_back({F::X87PhysicalRegister, std::uint8_t(n)});
    for (U n = 0; n < 8; ++n)
        out.push_back({F::XmmRegister, std::uint8_t(n)});
    out.push_back({F::Mxcsr, 0});
    for (F f : {F::X87Opcode, F::X87InstructionPointer, F::X87InstructionSelector, F::X87DataPointer,
                F::X87DataSelector})
        out.push_back({f, 0});
    return out;
}

inline U width(K k) {
    return k.field == F::X87PhysicalRegister ? 10u
           : k.field == F::XmmRegister       ? 16u
           : k.field == F::Mxcsr || k.field == F::X87InstructionPointer || k.field == F::X87DataPointer
               ? 4u
               : 2u;
}

inline std::vector<B> snapshot(fc::CandidateNativeFpState& fp) {
    std::vector<B> out;
    for (K k : keys())
        out.push_back(fp.read_field(k, 0, width(k)));
    return out;
}

inline bool same(const std::vector<B>& a, const std::vector<B>& b) {
    if (a.size() != b.size())
        return false;
    for (U k = 0; k < a.size(); ++k)
        if (a[k].size != b[k].size ||
            !std::equal(a[k].bytes.begin(), a[k].bytes.begin() + a[k].size, b[k].bytes.begin()))
            return false;
    return true;
}

struct OriginRecord {
    U site, fop;
    int base;
    U displacement, input, output;
};

inline constexpr std::array<OriginRecord, 144> origin_records{{
    {0x420461BAu, 0x1F1u, -2, 0x00000000u, 0, 0},  {0x420461C6u, 0x1E0u, -2, 0x00000000u, 0, 0},
    {0x4204620Du, 0x1E8u, -2, 0x00000000u, 0, 0},  {0x4204620Fu, 0x7E9u, -2, 0x00000000u, 0, 0},
    {0x42046218u, 0x1C9u, -2, 0x00000000u, 0, 0},  {0x4204621Au, 0x1E5u, -2, 0x00000000u, 0, 0},
    {0x42046223u, 0x5D8u, -2, 0x00000000u, 0, 0},  {0x42046225u, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x42046227u, 0x1E8u, -2, 0x00000000u, 0, 0},  {0x4204622Bu, 0x6C1u, -2, 0x00000000u, 0, 0},
    {0x42046274u, 0x51Cu, 4, 0x00000000u, 0, 8},   {0x42046277u, 0x55Cu, 4, 0x00000008u, 0, 8},
    {0x4204628Bu, 0x501u, 6, 0x00000000u, 8, 0},   {0x420462B5u, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x420462DCu, 0x32Du, -1, 0x4216C010u, 10, 0}, {0x420462E6u, 0x1E0u, -2, 0x00000000u, 0, 0},
    {0x420462F2u, 0x1EEu, -2, 0x00000000u, 0, 0},  {0x420462FCu, 0x1E0u, -2, 0x00000000u, 0, 0},
    {0x42046303u, 0x5D8u, -2, 0x00000000u, 0, 0},  {0x42046305u, 0x1E8u, -2, 0x00000000u, 0, 0},
    {0x4204630Cu, 0x1C1u, -2, 0x00000000u, 0, 0},  {0x42046313u, 0x1E0u, -2, 0x00000000u, 0, 0},
    {0x4204631Du, 0x5D8u, -2, 0x00000000u, 0, 0},  {0x4204631Fu, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x42046321u, 0x32Du, -1, 0x4216BF80u, 10, 0}, {0x42046331u, 0x1C0u, -2, 0x00000000u, 0, 0},
    {0x42046333u, 0x1FCu, -2, 0x00000000u, 0, 0},  {0x42046335u, 0x0D9u, -2, 0x00000000u, 0, 0},
    {0x4204633Fu, 0x40Du, -1, 0x42166984u, 8, 0},  {0x42046347u, 0x1C0u, -2, 0x00000000u, 0, 0},
    {0x42046349u, 0x1FCu, -2, 0x00000000u, 0, 0},  {0x4204634Bu, 0x6D9u, -2, 0x00000000u, 0, 0},
    {0x42046356u, 0x5D8u, -2, 0x00000000u, 0, 0},  {0x42049F69u, 0x545u, 3, 0x00000008u, 8, 0},
    {0x42049F6Eu, 0x51Cu, 4, 0x00000000u, 0, 8},   {0x42049FC8u, 0x545u, 3, 0x00000008u, 8, 0},
    {0x42049FCBu, 0x1EEu, -2, 0x00000000u, 0, 0},  {0x42049FCDu, 0x2E9u, -2, 0x00000000u, 0, 0},
    {0x4204A96Fu, 0x544u, 4, 0x00000004u, 8, 0},   {0x4204ABA5u, 0x1EEu, -2, 0x00000000u, 0, 0},
    {0x4204AC49u, 0x505u, -1, 0x4216AB10u, 8, 0},  {0x4204AC50u, 0x505u, -1, 0x4216AB08u, 8, 0},
    {0x4204AC70u, 0x1EEu, -2, 0x00000000u, 0, 0},  {0x4204AC8Cu, 0x1EEu, -2, 0x00000000u, 0, 0},
    {0x4204AD1Au, 0x1E8u, -2, 0x00000000u, 0, 0},  {0x4204AD78u, 0x1EEu, -2, 0x00000000u, 0, 0},
    {0x4204AD8Cu, 0x1EEu, -2, 0x00000000u, 0, 0},  {0x4204AD8Fu, 0x505u, -1, 0x4216AB00u, 8, 0},
    {0x4204ADF3u, 0x544u, 4, 0x00000004u, 8, 0},   {0x4204ADFBu, 0x1E8u, -2, 0x00000000u, 0, 0},
    {0x4204AE26u, 0x544u, 4, 0x00000010u, 8, 0},   {0x4204B005u, 0x544u, 4, 0x00000004u, 8, 0},
    {0x4204B04Fu, 0x544u, 4, 0x00000004u, 8, 0},   {0x4204B0F6u, 0x544u, 4, 0x00000004u, 8, 0},
    {0x42050930u, 0x55Du, 3, 0xFFFFFFF8u, 0, 8},   {0x42050953u, 0x545u, 3, 0xFFFFFFF8u, 8, 0},
    {0x42050970u, 0x1C0u, -2, 0x00000000u, 0, 0},  {0x42050972u, 0x1FCu, -2, 0x00000000u, 0, 0},
    {0x42050974u, 0x4E1u, -2, 0x00000000u, 0, 0},  {0x42050976u, 0x1C9u, -2, 0x00000000u, 0, 0},
    {0x42050978u, 0x1E0u, -2, 0x00000000u, 0, 0},  {0x4205097Au, 0x1F0u, -2, 0x00000000u, 0, 0},
    {0x4205097Cu, 0x1E8u, -2, 0x00000000u, 0, 0},  {0x4205097Eu, 0x6C1u, -2, 0x00000000u, 0, 0},
    {0x42050980u, 0x1FDu, -2, 0x00000000u, 0, 0},  {0x42050982u, 0x5D9u, -2, 0x00000000u, 0, 0},
    {0x420509C4u, 0x502u, 7, 0x00000000u, 8, 0},   {0x420509E9u, 0x32Cu, 4, 0x00000000u, 10, 0},
    {0x42050A5Cu, 0x514u, 4, 0x00000000u, 0, 8},   {0x42050AAAu, 0x505u, -1, 0x4216BFECu, 8, 0},
    {0x42050AB0u, 0x1C9u, -2, 0x00000000u, 0, 0},  {0x42050AB2u, 0x1FDu, -2, 0x00000000u, 0, 0},
    {0x42050AB4u, 0x5D9u, -2, 0x00000000u, 0, 0},  {0x42050AB6u, 0x1C0u, -2, 0x00000000u, 0, 0},
    {0x42050AB8u, 0x1E1u, -2, 0x00000000u, 0, 0},  {0x42050ABAu, 0x41Du, -1, 0x4216BFDCu, 8, 0},
    {0x42050ACBu, 0x40Du, -1, 0x4216BFFCu, 8, 0},  {0x42050AD3u, 0x505u, -1, 0x4216BFE4u, 8, 0},
    {0x42050AD9u, 0x1C9u, -2, 0x00000000u, 0, 0},  {0x42050ADBu, 0x1FDu, -2, 0x00000000u, 0, 0},
    {0x42050ADDu, 0x5D9u, -2, 0x00000000u, 0, 0},  {0x42050ADFu, 0x1C0u, -2, 0x00000000u, 0, 0},
    {0x42050AE1u, 0x1E1u, -2, 0x00000000u, 0, 0},  {0x42050AE3u, 0x41Du, -1, 0x4216BFD4u, 8, 0},
    {0x42050AF4u, 0x40Du, -1, 0x4216BFF4u, 8, 0},  {0x42050E4Du, 0x545u, 3, 0x00000008u, 8, 0},
    {0x42050E52u, 0x51Cu, 4, 0x00000000u, 0, 8},   {0x42050E60u, 0x545u, 3, 0x00000008u, 8, 0},
    {0x42050E65u, 0x51Cu, 4, 0x00000000u, 0, 8},   {0x42050E6Du, 0x545u, 3, 0x00000008u, 8, 0},
    {0x42050E70u, 0x5E1u, -2, 0x00000000u, 0, 0},  {0x42050E76u, 0x5D9u, -2, 0x00000000u, 0, 0},
    {0x42050E7Du, 0x40Du, -1, 0x420FD0B0u, 8, 0},  {0x42050E85u, 0x555u, 3, 0xFFFFFFF8u, 0, 8},
    {0x42050E88u, 0x51Cu, 4, 0x00000000u, 0, 8},   {0x42050E90u, 0x545u, 3, 0xFFFFFFF8u, 8, 0},
    {0x42050E93u, 0x2E9u, -2, 0x00000000u, 0, 0},  {0x42050EA8u, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x42050EB3u, 0x545u, 3, 0x00000008u, 8, 0},   {0x42050EBBu, 0x1E1u, -2, 0x00000000u, 0, 0},
    {0x42050ECDu, 0x1E8u, -2, 0x00000000u, 0, 0},  {0x42050ECFu, 0x0D1u, -2, 0x00000000u, 0, 0},
    {0x42050ED8u, 0x5D9u, -2, 0x00000000u, 0, 0},  {0x42050EDAu, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x42050EDCu, 0x505u, -1, 0x42166050u, 8, 0},  {0x42050EE7u, 0x0D1u, -2, 0x00000000u, 0, 0},
    {0x42050EEBu, 0x5D9u, -2, 0x00000000u, 0, 0},  {0x42050EF9u, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x42050EFBu, 0x1EEu, -2, 0x00000000u, 0, 0},  {0x42050F0Du, 0x1E8u, -2, 0x00000000u, 0, 0},
    {0x42050F0Fu, 0x0D1u, -2, 0x00000000u, 0, 0},  {0x42050F18u, 0x5D9u, -2, 0x00000000u, 0, 0},
    {0x42050F1Au, 0x5D8u, -2, 0x00000000u, 0, 0},  {0x42050F1Cu, 0x1EEu, -2, 0x00000000u, 0, 0},
    {0x42050F23u, 0x0D1u, -2, 0x00000000u, 0, 0},  {0x42050F27u, 0x5D9u, -2, 0x00000000u, 0, 0},
    {0x42050F35u, 0x5D8u, -2, 0x00000000u, 0, 0},  {0x42050F37u, 0x505u, -1, 0x42166050u, 8, 0},
    {0x42050F42u, 0x5D8u, -2, 0x00000000u, 0, 0},  {0x42050F53u, 0x1EEu, -2, 0x00000000u, 0, 0},
    {0x42050F55u, 0x545u, 3, 0x00000010u, 8, 0},   {0x42050F58u, 0x0D1u, -2, 0x00000000u, 0, 0},
    {0x42050F65u, 0x0D9u, -2, 0x00000000u, 0, 0},  {0x42050F71u, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x42050F73u, 0x1E8u, -2, 0x00000000u, 0, 0},  {0x42050F82u, 0x545u, 3, 0x00000010u, 8, 0},
    {0x42050F87u, 0x51Cu, 4, 0x00000000u, 0, 8},   {0x42050F8Fu, 0x1EEu, -2, 0x00000000u, 0, 0},
    {0x42050F91u, 0x545u, 3, 0x00000010u, 8, 0},   {0x42050F96u, 0x0D1u, -2, 0x00000000u, 0, 0},
    {0x42050FA1u, 0x5D9u, -2, 0x00000000u, 0, 0},  {0x42050FA3u, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x42050FA5u, 0x505u, -1, 0x42166050u, 8, 0},  {0x42050FB0u, 0x1E0u, -2, 0x00000000u, 0, 0},
    {0x42050FB4u, 0x0D9u, -2, 0x00000000u, 0, 0},  {0x42050FC2u, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x42050FC4u, 0x505u, -1, 0x42166060u, 8, 0},  {0x42050FCCu, 0x5D8u, -2, 0x00000000u, 0, 0},
    {0x42050FCEu, 0x1E8u, -2, 0x00000000u, 0, 0},  {0x42050FD3u, 0x518u, 5, 0x00000000u, 0, 8},
    {0x4205153Au, 0x545u, 3, 0x00000008u, 8, 0},   {0x4205153Du, 0x1FCu, -2, 0x00000000u, 0, 0},
    {0x4205153Fu, 0x55Du, 3, 0xFFFFFFF8u, 0, 8},   {0x42051542u, 0x545u, 3, 0xFFFFFFF8u, 8, 0},
}};

struct Origins final : fc::NativePowerSharedNativeOrigins {
    mutable std::vector<U> queries;
    std::optional<U> missing;
    std::function<void(U)> observe;

    fc::CandidateNativeFpInstructionOrigin value(U pc) const {
        const auto p = std::find_if(origin_records.begin(), origin_records.end(),
                                    [&](const auto& r) { return r.site == pc; });
        if (p == origin_records.end())
            throw std::runtime_error("unrecognized power origin");
        fc::CandidateNativeFpInstructionOrigin o{};
        o.virtual_instruction = 0x79000000 + (pc & 0xFFFF) * 4;
        o.code_selector = std::uint16_t{0x33};
        o.x87_opcode = std::uint16_t(p->fop);
        if (p->base != -2)
            o.data_selector = std::uint16_t(p->base == 3 || p->base == 4 ? 0x53 : 0x2B);
        return o;
    }

    fc::CandidateNativeFpInstructionOrigin origin_for_x87_instruction(U pc) const override {
        queries.push_back(pc);
        if (observe)
            observe(pc);
        if (missing == pc)
            throw fc::UnsupportedCandidateNativeAbiPath("missing required child power origin");
        return value(pc);
    }
};

struct Numeric final : fc::CandidateNativeFpInstructionBackend {
    NativeDoubleSseFixture sse;
    NativeFmodX87Fixture transfer;
    NativePowX87Fixture power;
    std::vector<I> requests;
    std::function<void(const I&, const View&)> observe;

    E prepare_instruction(const I& i, const View& before) override {
        requests.push_back(i);
        if (observe)
            observe(i, before);
        switch (i.opcode) {
            case Op::Stmxcsr: {
                E e{};
                e.completion = fc::CandidateNativeFpCompletion::Advanced;
                e.writeback = fc::CandidateNativeFpWriteback::Produced;
                e.result_destination = fc::CandidateNativeFpResultDestination::MemoryOperand;
                e.result = before.read_field({F::Mxcsr, 0}, 0, 4);
                return e;
            }
            case Op::Addsd:
            case Op::Mulsd:
            case Op::Subsd:
            case Op::Divsd:
            case Op::Addpd:
            case Op::Mulpd:
            case Op::Cvtdq2pd:
            case Op::Cvtsd2si32:
                return sse.prepare_instruction(i, before);
            case Op::Fld1:
            case Op::FcomSt:
            case Op::FcompSt:
            case Op::Fcompp:
            case Op::Fucompp:
            case Op::FucomipSt:
            case Op::FsubrSt:
            case Op::F2xm1:
            case Op::Fyl2x:
            case Op::Frndint:
            case Op::FucomSt:
                return power.prepare_instruction(i, before);
            default:
                return transfer.prepare_instruction(i, before);
        }
    }
};

struct Report final : fc::NativePowerSharedNativeEffects {
    void report_42051423(const fc::CandidateNativePrimitiveEntry&, const View&) override {
        throw std::runtime_error("finite exact caller anchor reached unresolved x87 reporter");
    }

    void report_420454d7(const fc::CandidateNativePrimitiveEntry&, const View&) override {
        throw std::runtime_error("finite exact caller anchor reached unresolved SSE reporter");
    }
};

struct Power {
    Numeric numeric;
    Origins origins;
    Report effects;
    fc::RuntimeMathRoundNativeOrigins round{};
    fc::CandidateNativeLargeFpSourceJoinBackend large{
        fc::CandidateNativeLargeFpProcessorProfile::ObservedAmdProtected32SourceJoin};
    std::optional<fc::CandidateNativeX87ReservedEnvironment32> reserved;
    fc::NativePowerSharedNativeComponents components;

    Power()
        : components{effects,
                     numeric,
                     origins,
                     round,
                     large,
                     reserved,
                     fc::CandidateNativeFpX87CompareStatusProfile::IntelSdm093} {
        constexpr std::array<U, 4> rs{0x4205153A, 0x4205153D, 0x4205153F, 0x42051542};
        for (U n = 0; n < 4; ++n)
            round.instructions[n] = origins.value(rs[n]);
        fc::CandidateNativeX87ReservedEnvironment32 bits{};
        for (U n : {2u, 3u, 6u, 7u, 10u, 11u, 26u, 27u})
            bits.bits[n] = bits.known_mask[n] = 0xFF;
        bits.known_mask[19] = 0xF8;
        reserved = bits;
        if (numeric.power.profile.observed_fucomip_admitted)
            components.fucomip_profile = fc::CandidateNativeFpX87CompareStatusProfile::
                ObservedAmdFamily26Model68Stepping0MicrosoftHv;
    }

    template <class Memory> void seed(Memory& m) {
        auto put = [&](U a, W v) {
            m.put(a, U(v));
            m.put(a + 4, U(v >> 32));
        };
        m.put(0x42528B28, 0);
        m.put(0x42528B58, 1);
        put(0x42166984, 0x3FE0000000000000ULL);
        put(0x420FD0B0, 0x3FE0000000000000ULL);
        put(0x42166050, 0x7FF0000000000000ULL);
        put(0x42166060, 0x8000000000000000ULL);
        put(0x4216BF80, 0xC000000000000000ULL);
        m.put(0x4216BF88, 0xFFFF);
        put(0x4216C010, 0x8000000000000000ULL);
        m.put(0x4216C018, 0x7FFF);
        put(0x4216BFD4, 0x7FEFFFFFFFFFFFFFULL);
        put(0x4216BFDC, 0x0010000000000000ULL);
        put(0x4216BFE4, 0xC098000000000000ULL);
        put(0x4216BFEC, 0x4098000000000000ULL);
        put(0x4216BFF4, 0x7FF0000000000000ULL);
        put(0x4216BFFC, 0);
    }

    bool requested(Op op) const {
        return std::any_of(numeric.requests.begin(), numeric.requests.end(),
                           [&](const I& r) { return r.opcode == op; });
    }
};

struct ParentNumeric final : fc::CandidateNativeFpInstructionBackend {
    fc::CandidateNativeFpInstructionBackend& old;
    NativeFmodX87Fixture transfer;
    std::vector<I> stores;
    std::function<void(const I&, const View&)> observe;

    explicit ParentNumeric(fc::CandidateNativeFpInstructionBackend& backend) : old(backend) {}

    E prepare_instruction(const I& r, const View& before) override {
        if (r.opcode != Op::Fstp32)
            return old.prepare_instruction(r, before);
        stores.push_back(r);
        if (observe)
            observe(r, before);
        return transfer.prepare_instruction(r, before);
    }
};

inline fc::CandidateNativeFpInstructionOrigin parent_origin(U pc, U fop, U selector = 0x6B) {
    fc::CandidateNativeFpInstructionOrigin o{};
    o.virtual_instruction = 0x7B000000 + (pc & 0xFFFF);
    o.code_selector = std::uint16_t{0x63};
    o.data_selector = std::uint16_t(selector);
    o.x87_opcode = std::uint16_t(fop);
    return o;
}

inline void expect_raw(const View& before, W significand, U exponent) {
    const U top = U(word(before.read_field({F::X87StatusWord, 0}, 0, 2))) >> 11 & 7;
    const B b = before.read_field({F::X87PhysicalRegister, std::uint8_t(top)}, 0, 10);
    require(word(b) == significand && (U(b.bytes[8]) | (U(b.bytes[9]) << 8)) == exponent,
            "parent consumes actual finite raw80 power return");
}
} // namespace power_parent_fixture

namespace power_parent_fixture {
inline W load(fc::CandidateNativeAbiState& cpu, U at, U n) {
    const auto b = cpu.read_stack_bytes(at, n);
    W v = 0;
    for (U k = 0; k < n; ++k)
        v |= W(b[k]) << (8 * k);
    return v;
}

struct Entered {
    U continuation, entry_esp, ebp, esi;
    W x, y;
};

inline void watch(Power& p, fc::CandidateNativeAbiState& cpu, std::vector<Entered>& calls) {
    p.numeric.observe = [&cpu, &calls](const I& i, const View&) {
        if (i.origin.evidence_instruction != 0x420509C4 && i.origin.evidence_instruction != 0x420509E9)
            return;
        const U sp = cpu.reg(R::Esp).read() + (i.origin.evidence_instruction == 0x420509E9 ? 10u : 0u);
        if (load(cpu, sp, 4) != 0x4204616D)
            return;
        calls.push_back({U(load(cpu, sp + 4, 4)), sp + 4, cpu.reg(R::Ebp).read(),
                         cpu.reg(R::Esi).read(), load(cpu, sp + 8, 8), load(cpu, sp + 16, 8)});
    };
}

inline U result32(fc::CandidateNativeFpState& fp) {
    const U t = U(word(fp.read_field({F::X87StatusWord, 0}, 0, 2))) >> 11 & 7;
    const auto b = fp.read_field({F::X87PhysicalRegister, std::uint8_t(t)}, 0, 10);
    const U e = U(b.bytes[8]) | ((U(b.bytes[9]) & 127) << 8);
    return (U(b.bytes[9] & 128) << 24) |
           (e ? ((e - 16383 + 127) << 23) | U((word(b) >> 40) & 0x7FFFFF) : 0);
}

inline void check_origin(const I& i, U site, U fop, U token) {
    const auto o = parent_origin(site, fop);
    require(i.origin.evidence_instruction == site && i.origin.memory_token == token,
            "parent result uses exact reached site and current address");
    require(i.origin.virtual_instruction == o.virtual_instruction &&
                i.origin.code_selector == o.code_selector &&
                i.origin.data_selector == o.data_selector && i.origin.x87_opcode == o.x87_opcode,
            "parent narrowing preserves independent genuine FOP/IP/selectors");
}
} // namespace power_parent_fixture
