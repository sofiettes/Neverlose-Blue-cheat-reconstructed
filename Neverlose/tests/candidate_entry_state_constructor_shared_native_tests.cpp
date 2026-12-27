#include "fc/candidate_entry_state_constructor_shared_native.hpp"
#include "fc/candidate_entry_state.hpp"
#include "fc/wrapper_instruction_operands.hpp"
#include <algorithm>
#include <bit>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace constructor_shared_fixture {
using U = std::uint32_t;
using W = std::uint64_t;
using R = fc::CandidateNativeRegister;
using Entry = fc::CandidateNativePrimitiveEntry;
using View = fc::CandidateNativeFpReadView;
using F = fc::CandidateNativeFpField;
using Key = fc::CandidateNativeFpFieldKey;
std::size_t checks{};
std::set<U> coverage;

void check(bool value, const char* why) {
    ++checks;
    if (!value)
        throw std::runtime_error(why);
}

struct Failure final : std::runtime_error {
    explicit Failure(const std::string& why = "authored shared constructor failure")
        : std::runtime_error(why) {}
};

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

std::array<std::uint8_t, 4> bytes(U value) {
    return {std::uint8_t(value), std::uint8_t(value >> 8), std::uint8_t(value >> 16),
            std::uint8_t(value >> 24)};
}

U word(std::span<const std::uint8_t> b) {
    if (b.size() != 4)
        throw Failure{};
    U value = 0;
    for (U n = 0; n < 4; ++n)
        value |= U(b[n]) << (n * 8);
    return value;
}

U bits(float value) {
    return std::bit_cast<U>(value);
}

struct Memory final : fc::CandidateStorageEffects {
    std::map<U, std::vector<std::uint8_t>> regions;
    std::map<U, U> reads, writes;
    std::vector<std::array<U, 2>> read_runs;
    std::optional<U> missing, short_at, failed;
    U prefix{};
    std::function<void(U, U)> before_read;

    void map(U a, U count, std::uint8_t value = 0) {
        if (!regions.emplace(a, std::vector<std::uint8_t>(count, value)).second)
            throw Failure{};
    }

    std::span<std::uint8_t> raw(U a, U n) {
        auto p = regions.upper_bound(a);
        if (p == regions.begin())
            throw Failure("unmapped constructor address " + std::to_string(a));
        --p;
        if (W(a) + n > W(p->first) + p->second.size())
            throw Failure("short constructor region at " + std::to_string(a));
        return std::span(p->second).subspan(a - p->first, n);
    }

    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw Failure("unexpected legacy mutable binding");
    }

    std::span<const std::uint8_t> read_bytes(U a, U n) override {
        ++reads[a];
        read_runs.push_back({a, n});
        if (before_read)
            before_read(a, n);
        if (missing && W(a) <= *missing && W(*missing) < W(a) + n)
            throw Failure{};
        const auto b = raw(a, n);
        return short_at == a ? b.first(n - 1) : b;
    }

    void write_bytes(U a, std::span<const std::uint8_t> b) override {
        ++writes[a];
        const auto dst = raw(a, U(b.size()));
        for (U n = 0; n < b.size(); ++n) {
            if (failed == a && n == prefix)
                throw Failure{};
            dst[n] = b[n];
        }
    }

    U allocate_41da7b7c(U) override { throw Failure{}; }

    void copy_4200c9a0(U, U, U) override { throw Failure{}; }

    void dispose_41da7be5(U, U) override { throw Failure{}; }

    void dispose_aligned_41da7bf3(U, U, U) override { throw Failure{}; }

    void put(U a, U value) {
        const auto b = bytes(value);
        std::memcpy(raw(a, 4).data(), b.data(), 4);
    }

    U peek(U a) { return word(raw(a, 4)); }
};

struct Phase {
    std::array<std::optional<U>, 8> gp;
    std::vector<std::uint8_t> stack;
    U fs{}, site{};
};

struct Inputs final : fc::CandidateNativeAbiInputs {
    std::map<W, Phase> phases;
    std::vector<std::array<U, 2>> reads;

    U register_after_call(fc::CandidateNativeCallPhase p, R r) override {
        reads.push_back({phases.at(p.ordinal).site, U(r)});
        if (!phases.at(p.ordinal).gp[U(r)])
            throw Failure("unavailable actual constructor GP");
        return *phases.at(p.ordinal).gp[U(r)];
    }

    std::span<const std::uint8_t> stack_bytes_after_call(fc::CandidateNativeCallPhase p, U a,
                                                         U n) override {
        if (a < 0x1000 || W(a) + n > 0x10000)
            throw Failure{};
        return std::span(phases.at(p.ordinal).stack).subspan(a - 0x1000, n);
    }

    U exception_chain_head_at_entry() override { throw Failure{}; }

    U exception_chain_head_after_call(fc::CandidateNativeCallPhase p) override {
        return phases.at(p.ordinal).fs;
    }
};

struct FpInputs final : fc::CandidateNativeFpInputs {
    std::array<std::uint8_t, 16> scratch{};
    std::map<W, U> phases;
    U acquisitions{};
    bool incoming_xmm_forbidden = true;

    std::span<const std::uint8_t> value(U phase, Key k, U o, U n) {
        ++acquisitions;
        U v = 0;
        if (k.field == F::Mxcsr)
            v = 0x1F80;
        else if (k.field == F::XmmRegister)
            v = 0xD0000000u + phase;
        else
            throw Failure("constructor acquired unused x87 field");
        for (U j = 0; j < 16; ++j)
            scratch[j] = std::uint8_t(v >> ((j % 4) * 8));
        if (o + n > 16)
            throw Failure{};
        return {scratch.data() + o, n};
    }

    std::span<const std::uint8_t> bytes_at_entry(Key k, U o, U n) override {
        if (incoming_xmm_forbidden && k.field == F::XmmRegister)
            throw Failure("source acquired unused incoming XMM");
        return value(0, k, o, n);
    }

    std::span<const std::uint8_t> bytes_after_call(fc::CandidateNativeCallPhase p, Key k, U o,
                                                   U n) override {
        return value(phases.at(p.ordinal), k, o, n);
    }
};

struct Common final : fc::CandidateEntryCollectionEffects {
    U count{};

    fc::CandidateCollectionCallFrame frame_for_call(U, U, U) override { throw Failure{}; }

    U thread_epoch(U) override { throw Failure{}; }

    U peb_object() override {
        ++count;
        return 0x20000;
    }

    U actor_index_virtual28(U) override { throw Failure{}; }

    U integer_virtual34(U) override { throw Failure{}; }

    U float_virtual30_return_bits(U) override { throw Failure{}; }

    U context_41343b20(U) override { throw Failure{}; }

    U history_index_413341e0(U, U) override { throw Failure{}; }

    U history_4135f0e0(U, U) override { throw Failure{}; }

    U fallback_414f2d80_eax() override { throw Failure{}; }

    void format_41bc0660(U, U, U, U) override { throw Failure{}; }

    void fill_4200cf20(U, std::uint8_t, U) override { throw Failure{}; }
};

struct Data final : fc::CandidateEntryStateNativeData {
    std::vector<U> sites;

    U tls_array_word_for_fs2c_load(U a) override {
        sites.push_back(a);
        return 0x44000;
    }
};

struct Operands final : fc::WrapperInstructionOperands {
    bool missing{};
    std::vector<U> sites;

    U instruction_operand_word(U a) override {
        sites.push_back(a);
        if (a != 0x41B664BC || missing)
            throw Failure{};
        return 0x50000;
    }
};
struct Case;

struct Effects final : fc::CandidateEntryStateConstructorSharedNativeEffects,
                       fc::CandidateResourceCrtNativeEffects {
    Case& c;
    explicit Effects(Case& v) : c(v) {};
    void finish(const Entry&, std::optional<U> = {});
    void start(const Entry&);
    void engine_virtual174_from_target(const Entry&, const View&, U, U) override;
    void formatter_41bc0660(const Entry&, const View&) override;
    void register_atexit_41da7e9b(const Entry&, const View&) override;
    void thread_header_41da7c6a(const Entry&, const View&) override;
    void thread_footer_41da7ce4(const Entry&, const View&) override;
};

void traced(const fc::CandidateNativeCallBoundary&, fc::CandidateNativeAbiState&,
            fc::CandidateNativeFpState&, fc::CandidateNativeConditionState&,
            fc::CandidateEntryStateConstructorSharedNativeComponents&);
constexpr std::array<U, 9> guards{0x424B0408, 0x424B03C0, 0x425006FC, 0x4250070C, 0x424FD7AC,
                                  0x424FDDA0, 0x42506C90, 0x42500674, 0x425008C4};

struct Case {
    static constexpr U actor = 0x200000, output = 0x100000, fs = 0x12349876;
    Memory m;
    Inputs inputs;
    FpInputs fpin;
    fc::CandidateNativeAbiState cpu;
    fc::CandidateNativeFpState fp;
    fc::CandidateNativeConditionState flags;
    Common common;
    Data data;
    Operands operands;
    Effects effects;
    fc::CandidateEntryStateConstructorSharedNativeComponents components;
    fc::CandidateNativeCallBoundary parent;
    U q, bp, frame, engine_al{}, throw_site{}, last_phase{}, override_hash{}, override_value{};
    bool trace, reinitialize_shared{}, skip_header{};
    std::set<U> skipped;
    std::vector<U> calls, headers, footers;
    std::vector<std::array<std::string, 4>> diagnostics;
    std::function<void(const Entry&, Phase&)> on_return;

    Case(bool t, U top = 0x6000)
        : cpu(m, {0x1000, 0x10000, "authored constructor and current redirected stack"}, inputs, 1206),
          fp(fpin, 1206), flags(1206), effects(*this),
          components{common, data, effects, effects, operands}, q(top), bp(top - 8),
          frame(((top - 0x14) & ~15u) - 0xB0), trace(t) {
        m.map(0x1000, 0xF000, 0xA5);
        m.map(0x20000, 0x1000);
        m.map(0x44000, 0x100);
        m.map(0x45000, 0x100);
        m.map(0x48000, 0x100);
        m.map(0x50000, 0x100);
        m.map(0x51000, 0x300);
        m.map(0x53000, 0x100);
        m.map(output, 0x100, 0xA5);
        m.map(actor, 0x1000);
        m.map(0x90000, 0x100);
        m.map(0x91000, 0x100);
        m.map(0x95000, 0x400);
        m.map(0x42230000, 0x300000);
        for (U n = 0; n < 8; ++n)
            cpu.define_register(R(n), 0x11111111u * (n + 1));
        cpu.define_register(R::Ecx, output);
        cpu.define_register(R::Esp, q);
        cpu.define_exception_chain_head(fs);
        m.put(q, actor);
        m.put(q + 4, bits(1));
        m.put(q + 8, 1);
        parent = cpu.begin_call(0x413F3EF2, 5);
        m.put(0x200A8, 0x20);
        m.put(0x42518540, 3);
        m.put(0x4400C, 0x45000);
        m.put(0x45008, 0);
        m.put(0x4223CA04, 0x48000);
        m.put(0x48010, bits(2));
        m.put(0x424F6398, 0x100);
        m.put(actor + 0x100, 0xFF);
        m.put(0x424B03D0, 0x104);
        m.put(actor + 0x10C, bits(3));
        m.put(0x42500658, 0x110);
        m.put(actor + 0x110, bits(4));
        m.put(0x425008D0, 0x114);
        m.put(actor + 0x114, bits(5));
        m.put(0x424F4B24, 0x120);
        m.put(0x425006E8, 0x130);
        m.put(actor + 0x14C, bits(9));
        m.put(0x42500650, 0x150);
        m.put(0x424FDD7C, 0x160);
        m.put(0x42506C8C, 0x170);
        m.put(actor + 0x170, 0);
        for (U n = 0; n < 3; ++n) {
            m.put(actor + 0x120 + n * 4, bits(float(6 + n)));
            m.put(actor + 0x150 + n * 4, bits(float(10 + n)));
            m.put(actor + 0x160 + n * 4, bits(float(13 + n)));
        }
        m.put(0x424AFD68, 0x53000);
        m.put(0x53000, actor);
        m.put(0x50000, 0x51000);
        m.put(0x51174, 0x12345678);
        seed();
        flags.apply({0x8D5, 0x895, 0});
        m.reads.clear();
        m.writes.clear();
    }

    void seed(fc::CandidateStorageEffects* s = nullptr) {
        const auto put = [&](U a, U v) {
            if (s) {
                const auto b = bytes(v);
                s->write_bytes(a, b);
            } else
                m.put(a, v);
        };
        put(0x424F4B04, 0x90000);
        put(0x424F4B08, 0x90084);
        put(0x424F4B0C, 0x90084);
        constexpr std::array<U, 3> outer{0x801EE124, 0x72822E7F, 0x66A47C54};
        constexpr std::array<U, 4> starts{0, 4, 6, 8};
        constexpr std::array<U, 8> hashes{0x97B54024, 0x3C4B0E07, 0x42AA3499, 0x0DB4286D,
                                          0x877B7F0D, 0xAF16F14C, 0x9E175FDD, 0xA07B2CB7},
            offsets{0x100, 0x170, 0x104, 0x15C, 0x164, 0x150, 0x130, 0x120};
        for (U n = 0; n < 3; ++n) {
            const U a = 0x90000 + n * 44;
            put(a, outer[n]);
            put(a + 12, 0);
            put(a + 16, 0x91000 + starts[n] * 8);
            put(a + 20, 0x91000 + starts[n + 1] * 8);
            put(a + 28, 0);
            put(a + 32, 0);
        }
        for (U n = 0; n < 8; ++n) {
            put(0x91000 + n * 8, hashes[n]);
            put(0x91004 + n * 8, 0x95000 + n * 0x40);
            put(0x9502C + n * 0x40, override_hash == hashes[n] ? override_value : offsets[n]);
        }
    }

    void cold() {
        for (U a : guards)
            m.put(a, 1);
        m.put(0x424B1C50, 1);
        reinitialize_shared = true;
    }

    void run() {
        if (trace)
            traced(parent, cpu, fp, flags, components);
        else
            fc::construct_candidate_entry_state_with_abi_baseline_ordinary(parent, cpu, fp, flags,
                                                                           components);
    }

    void normal() {
        check(cpu.reg(R::Esp).read() == q + 12 && cpu.reg(R::Ebp).read() == 0x44444444 &&
                  cpu.reg(R::Ebx).read() == 0x11111111 && cpu.reg(R::Esi).read() == 0x22222222 &&
                  cpu.reg(R::Edi).read() == 0x33333333,
              "constructor physically restores four GP saves and RET12");
        check(cpu.reg(R::Eax).read() == output && cpu.exception_chain_head() == fs,
              "constructor returns actual output pointer and restores saved physical FS0");
        check(m.peek(output) == 0xA5A5A501,
              "constructor writes only output low byte and retains three supplied neighboring bytes");
    }
};

U arg(const Entry& e, U n) {
    return word(e.stack_bytes(e.native().call.entry_esp + 4 + n * 4, 4));
}

void put(const Entry& e, U a, U v) {
    const auto b = bytes(v);
    e.native().storage.write_bytes(a, b);
}

void Effects::start(const Entry& e) {
    const auto call = e.native().call;
    check(word(e.stack_bytes(call.entry_esp, 4)) == call.return_eip,
          "constructor actual named boundary receives physical CALL continuation");
    c.calls.push_back(call.instruction);
    if (c.throw_site == call.instruction) {
        put(e, Case::output + 0x34, 0x76543210);
        throw Failure{};
    }
}

void Effects::finish(const Entry& e, std::optional<U> eax) {
    const auto call = e.native().call;
    Phase p;
    for (U n = 0; n < 8; ++n)
        p.gp[n] = e.reg(R(n)).read();
    p.gp[U(R::Esp)] = call.entry_esp + 4;
    p.gp[U(R::Eax)] = eax ? *eax : 0xD0000000u + U(call.phase.ordinal);
    p.site = call.instruction;
    p.fs = 0xF0000000u + U(call.phase.ordinal);
    if (c.on_return)
        c.on_return(e, p);
    p.stack = c.m.regions.at(0x1000);
    c.inputs.phases.emplace(call.phase.ordinal, std::move(p));
    c.last_phase = U(call.phase.ordinal);
    c.fpin.phases.emplace(call.phase.ordinal, c.last_phase);
}

void Effects::engine_virtual174_from_target(const Entry& e, const View& v, U table, U target) {
    start(e);
    check(e.reg(R::Ecx).read() == 0x50000 && table == 0x51000 && target == 0x12345678 &&
              e.native().call.return_eip == 0x41B664EA,
          "engine virtual174 preserves exact receiver/table/target and six-byte CALL");
    const auto b = v.read_field({F::XmmRegister, 0}, 0, 16);
    const U expected = c.headers.empty() ? bits(9) : 0xD0000000u + c.last_phase,
            upper = c.headers.empty() ? 0u : expected;
    check(word({b.bytes.data(), 4}) == expected && word({b.bytes.data() + 4, 4}) == upper &&
              word({b.bytes.data() + 8, 4}) == upper && word({b.bytes.data() + 12, 4}) == upper,
          "immutable incoming FP keeps latest source MOVSS or actual cold-child return phase");
    finish(e, 0xABCD0000u | c.engine_al);
}

void Effects::formatter_41bc0660(const Entry& e, const View&) {
    start(e);
    std::array<std::string, 4> text;
    for (U n = 0; n < 4; ++n) {
        for (U k = 0; k < 32; ++k) {
            const auto b = e.native().storage.read_bytes(arg(e, n) + k, 1);
            if (!b[0])
                break;
            text[n].push_back(char(b[0]));
        }
    }
    check(text[0] == "%s %s %s is 0\n", "constructor formatter receives literal decoded format");
    c.diagnostics.push_back(text);
    const U global = e.native().call.instruction == 0x41B65E49   ? 0x42500658u
                     : e.native().call.instruction == 0x41B6611F ? 0x425008D0u
                     : e.native().call.instruction == 0x41B663A5 ? 0x425006E8u
                                                                 : 0x424FDD7Cu;
    const U value = global == 0x42500658   ? 0x110u
                    : global == 0x425008D0 ? 0x114u
                    : global == 0x425006E8 ? 0x130u
                                           : 0x160u;
    put(e, global, value);
    finish(e);
}

void Effects::thread_header_41da7c6a(const Entry& e, const View&) {
    start(e);
    const U a = arg(e, 0);
    check(a == 0x424B1C50 || std::find(guards.begin(), guards.end(), a) != guards.end(),
          "cold header has actual shared or one of nine outer guard formals");
    c.headers.push_back(a);
    put(e, a, c.skip_header || c.skipped.contains(a) ? 0u : 0xFFFFFFFFu);
    if (a != 0x424B1C50 && c.reinitialize_shared)
        put(e, 0x424B1C50, 1);
    finish(e);
}

void Effects::thread_footer_41da7ce4(const Entry& e, const View&) {
    start(e);
    const U a = arg(e, 0);
    c.footers.push_back(a);
    put(e, a, 0);
    if (a == 0x424B1C50)
        c.seed(&e.native().storage);
    finish(e);
}

void Effects::register_atexit_41da7e9b(const Entry& e, const View&) {
    start(e);
    check(arg(e, 0) == 0x412E8B30,
          "constructor actual shared initializer registers physical destructor");
    finish(e);
}
}

#define FC_CONSTRUCTOR_SHARED_NATIVE_TRACE(va, cpu, fp, flags)                                         \
    (::constructor_shared_fixture::coverage.insert(va), (void)(cpu), (void)(fp), (void)(flags))
#define construct_candidate_entry_state_with_abi_baseline_ordinary constructor_shared_native_traced
#include "../src/candidate_entry_state_constructor_shared_native.cpp"
#undef construct_candidate_entry_state_with_abi_baseline_ordinary
#undef FC_CONSTRUCTOR_SHARED_NATIVE_TRACE

namespace constructor_shared_fixture {
void traced(const fc::CandidateNativeCallBoundary& call, fc::CandidateNativeAbiState& cpu,
            fc::CandidateNativeFpState& fp, fc::CandidateNativeConditionState& flags,
            fc::CandidateEntryStateConstructorSharedNativeComponents& c) {
    fc::constructor_shared_native_traced(call, cpu, fp, flags, c);
}

void fields(Case& c, bool primary) {
    constexpr std::array<float, 8> common{1, 3, 4, 5, 6, 7, 8, 9};
    for (U n = 0; n < 8; ++n)
        check(c.m.peek(Case::output + 4 + n * 4) == bits(common[n]),
              "literal constructor fields consume actual actor properties and parent raw time");
    for (U n = 0; n < 3; ++n)
        check(c.m.peek(Case::output + 0x24 + n * 4) == bits(float((primary ? 10 : 13) + n)),
              "actual player/engine condition selects one of two literal final vector triplets");
}

void ordinary(bool trace) {
    for (bool primary : {false, true}) {
        Case c(trace);
        c.engine_al = primary ? 1u : 0u;
        c.run();
        c.normal();
        fields(c, primary);
        check(c.calls == std::vector<U>{0x41B664E4} && c.operands.sites == std::vector<U>{0x41B664BC},
              "warm source has one actual virtual and one surviving operand binding");
        check(c.fpin.acquisitions == 0,
              "pure source bit operations never acquire incoming numerical FP fields");
    }
    for (bool primary : {false, true}) {
        Case c(trace);
        c.engine_al = primary ? 1u : 0u;
        c.cold();
        c.run();
        c.normal();
        fields(c, primary);
        check(
            c.headers.size() == 16 && c.footers.size() == 16,
            "eight selected outer properties each execute their actual shared header/footer corridor");
    }
    {
        Case c(trace);
        for (U global : {0x42500658u, 0x425008D0u, 0x425006E8u, 0x424FDD7Cu})
            c.m.put(global, 0);
        c.run();
        c.normal();
        fields(c, false);
        check(c.diagnostics.size() == 4 &&
                  c.calls ==
                      std::vector<U>({0x41B65E49, 0x41B6611F, 0x41B663A5, 0x41B664E4, 0x41B66771}),
              "all four full source diagnostic strings reach actual named formatter occurrences");
    }
}
}

int main() {
    using namespace constructor_shared_fixture;
    try {
        for (bool trace : {false, true})
            ordinary(trace);
        std::ofstream out("constructor-shared-native-coverage.txt");
        for (U va : coverage)
            out << std::hex << va << '\n';
        std::cout << "shared constructor native: " << checks << " checks passed; " << coverage.size()
                  << " rows\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "shared constructor after " << checks << ": " << e.what() << '\n';
        return 1;
    }
}
