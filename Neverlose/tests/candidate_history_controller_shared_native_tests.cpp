// Reuse authored checked storage and captured CPU phases, without running the
// standalone History suite or any original target instructions.
#define main unused_controller_history_suite
#include "candidate_history_shared_native_tests.cpp"
#undef main
#include "fc/candidate_history_controller_shared_native.hpp"
#include "native_scalar_min_max_fixture.hpp"
#include "scalar_five_fixture_fp.hpp"
#include <cmath>

namespace controller_shared_fixture {
using namespace history_shared_fixture;
using Key = fc::CandidateNativeFpFieldKey;
using Request = fc::CandidateNativeFpInstruction;
using Op = fc::CandidateNativeFpOpcode;
using Bytes = fc::CandidateNativeFpBytes;
std::set<U> rows;

const std::vector<Key>& keys() {
    static const std::vector<Key> all = [] {
        std::vector<Key> v{{F::X87ControlWord, 0}, {F::X87StatusWord, 0}, {F::X87TagWord, 0}};
        for (U n = 0; n < 8; ++n)
            v.push_back({F::X87PhysicalRegister, std::uint8_t(n)});
        for (U n = 0; n < 8; ++n)
            v.push_back({F::XmmRegister, std::uint8_t(n)});
        v.push_back({F::Mxcsr, 0});
        for (auto f : {F::X87Opcode, F::X87InstructionPointer, F::X87InstructionSelector,
                       F::X87DataPointer, F::X87DataSelector})
            v.push_back({f, 0});
        return v;
    }();
    return all;
}

U index(Key key) {
    const auto i = std::find(keys().begin(), keys().end(), key);
    if (i == keys().end())
        throw Failure{};
    return U(i - keys().begin());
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

void fp_put(FpPhase& p, Key key, U value) {
    auto& b = p.fields[index(key)];
    b.size = std::uint8_t(width(key));
    if (b.size > 4)
        throw Failure{};
    for (U n = 0; n < b.size; ++n)
        b.bytes[n] = std::uint8_t(value >> (n * 8));
}

U fp_get(const FpPhase& p, Key key) {
    const auto& b = p.fields[index(key)];
    if (b.size > 4)
        throw Failure{};
    U v = 0;
    for (U n = 0; n < b.size; ++n)
        v |= U(b.bytes[n]) << (n * 8);
    return v;
}

struct FpInputs final : fc::CandidateNativeFpInputs {
    FpPhase initial;
    std::map<W, FpPhase> phases;
    std::vector<Key> reads;

    FpInputs() {
        for (auto key : keys())
            initial.fields[index(key)].size = std::uint8_t(width(key));
        fp_put(initial, {F::X87ControlWord, 0}, 0x37F);
        fp_put(initial, {F::X87TagWord, 0}, 0xFFFF);
        fp_put(initial, {F::Mxcsr, 0}, 0x1F80);
    }

    std::span<const std::uint8_t> read(const FpPhase& p, Key key, U offset, U count) {
        reads.push_back(key);
        const auto& b = p.fields[index(key)];
        if (offset + count > b.size)
            throw Failure{};
        return {b.bytes.data() + offset, count};
    }

    std::span<const std::uint8_t> bytes_at_entry(Key key, U offset, U count) override {
        return read(initial, key, offset, count);
    }

    std::span<const std::uint8_t> bytes_after_call(fc::CandidateNativeCallPhase p, Key key, U offset,
                                                   U count) override {
        return read(phases.at(p.ordinal), key, offset, count);
    }
};

// Exact authored binary32-to-raw80 representation, independent of the recovered
// tick arithmetic. It describes an actual virtual call's ST0 return phase.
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
    const U sw = fp_get(p, {F::X87StatusWord, 0}), top = (((sw >> 11) & 7) + 7) & 7;
    fp_put(p, {F::X87StatusWord, 0}, (sw & ~0x3800u) | (top << 11));
    const U tw = fp_get(p, {F::X87TagWord, 0});
    fp_put(p, {F::X87TagWord, 0}, (tw & ~(3u << (top * 2))) | (tag << (top * 2)));
    auto& b = p.fields[index({F::X87PhysicalRegister, std::uint8_t(top)})];
    b.size = 10;
    for (U n = 0; n < 8; ++n)
        b.bytes[n] = std::uint8_t(significand >> (n * 8));
    b.bytes[8] = std::uint8_t(biased);
    b.bytes[9] = std::uint8_t((biased >> 8) | (sign << 7));
}

struct Backend final : fc::CandidateNativeFpInstructionBackend {
    fc::RuntimeMathFixtureFp ordinary;
    fc::fixtures::ScalarFiveFixtureFp scalar;
    NativeScalarMinMaxFixture clamps;
    std::vector<Request> requests;
    std::function<void(const Request&)> observer;

    fc::CandidateNativeFpInstructionEffects prepare_instruction(const Request& r,
                                                                const View& v) override {
        requests.push_back(r);
        if (observer)
            observer(r);
        if (r.opcode == Op::Maxss || r.opcode == Op::Minss)
            return clamps.prepare_instruction(r, v);
        if (r.opcode == Op::Addss || r.opcode == Op::Divss)
            return scalar.prepare_instruction(r, v);
        return ordinary.prepare_instruction(r, v);
    }
};
struct ControllerCase;

struct Bindings final : fc::WrapperInstructionOperands {
    std::vector<U> sites;
    bool missing{};

    U instruction_operand_word(U site) override {
        sites.push_back(site);
        if (missing)
            throw Failure{};
        if (site == 0x41B6908C)
            return 0x860000;
        check(site == 0x414E232E || site == 0x414E2519,
              "tick requests one exact cvar interface operand");
        return 0x810000;
    }
};

struct Effects final : fc::CandidateHistoryControllerSharedNativeEffects,
                       fc::CandidateResourceCrtNativeEffects,
                       fc::CandidateActorResourceNativeEffects {
    ControllerCase& c;

    explicit Effects(ControllerCase& c) : c(c) {}

    void start(const Entry&);
    void finish(const Entry&, const View&, U, U = 0, bool = false);
    void float_virtual30_from_target(const Entry&, const View&, U, U) override;
    void cvar_virtual40_from_target(const Entry&, const View&, U, U) override;
    void resource_virtual08_from_target(const Entry&, const View&, U, U) override;
    void register_atexit_41da7e9b(const Entry&, const View&) override;
    void thread_header_41da7c6a(const Entry&, const View&) override;
    void thread_footer_41da7ce4(const Entry&, const View&) override;
};

void traced(unsigned, const fc::CandidateNativeCallBoundary&, fc::CandidateNativeAbiState&,
            fc::CandidateNativeFpState&, fc::CandidateNativeConditionState&,
            fc::CandidateHistoryControllerSharedNativeComponents&);

struct ControllerCase {
    static constexpr U config = 0x500000, network = 0x600000, model = 0x700000, engine = 0x800000;
    Case h;
    FpInputs fpin;
    fc::CandidateNativeFpState fp;
    Backend numeric;
    Bindings operands;
    Effects effects;
    fc::CandidateActorResourceNativeComponents resource;
    fc::CandidateHistoryControllerSharedNativeComponents components;
    fc::CandidateNativeCallBoundary call;
    U q, route, argument, auxiliary = bits(250), resource_result = model, throw_site{}, last_phase{},
                          property_baseline = 0x140, property_kind = 0x20, property_flag = 0x24;
    bool trace, skip_header{}, repopulate = true;
    std::vector<U> calls;
    std::vector<std::string> names;
    std::function<void(const Entry&, Phase&)> on_return;

    ControllerCase(bool trace, unsigned route = 0, U argument = Case::actor, U q = 0x6000)
        : h(false), fp(fpin, 634), effects(*this),
          resource{h.common, h.data, effects, effects, operands},
          components{h.common, h.data, effects, resource, effects, operands, numeric, {}}, q(q),
          route(route), argument(argument), trace(trace) {
        h.m.map(0x42050000, 0x10000);
        for (auto a :
             {config, network, model, engine, 0x810000u, 0x840000u, 0x850000u, 0x860000u, 0x870000u})
            h.m.map(a, a == network ? 0x6000u : a == config ? 0x1000u : 0x300u);
        h.cpu.define_register(R::Esp, q - 4);
        h.m.put(q - 4, argument);
        h.cpu.define_exception_chain_head(Case::fs);
        call = h.cpu.begin_call(route == 0 ? 0x414F2E2A : route == 1 ? 0x414F2B4F : 0x414F2C0F, 5);
        h.m.put(0x424AFD68, 0x50000);
        h.m.put(0x50000, Case::actor);
        h.m.put(Case::actor + property_baseline, 321);
        h.m.put(0x424B03BC, 0);
        h.m.put(0x424B03D4, property_baseline);
        h.m.put(0x424B03B4, 0);
        h.m.put(0x424B0028, property_kind);
        h.m.put(0x42500A04, 0);
        h.m.put(0x425009A8, property_flag);
        h.m.put(Case::actor + property_kind, 3);
        h.m.put(Case::actor + property_flag, 0);
        h.m.put(model + 0xC8, 8);
        h.m.put(0x424F639C, config);
        h.m.put(0x4223F428, network);
        h.m.put(network + 0x4D2C, 10);
        h.m.put(network + 0x4D30, 2);
        h.m.put(0x425007F8, 10);
        h.m.put(0x4223FE28, 0xFFFFFFFF);
        h.m.put(0x425057F4, 3);
        h.m.put(0x4250580C, 0);
        h.m.put(0x42505808, 0);
        h.m.put(0x42500660, 5);
        h.m.put(config + 0xB48, model);
        h.m.put(model + 0x18C, 0);
        h.m.put(model + 0x184, 2);
        h.m.put(0x42500974, 0);
        h.m.put(0x424B1C9C, 0);
        h.m.put(0x425009DC, 0);
        h.m.put(0x4223F42C, 0);
        h.m.put(0x425073E8, 0);
        h.m.put(0x42506CC4, engine);
        h.m.put(engine, 0x840000);
        h.m.put(0x840030, 0x5030);
        h.m.put(0x810000, 0x850000);
        h.m.put(0x850040, 0x5040);
        h.m.put(0x860000, 0x870000);
        h.m.put(0x870008, 0x5008);
        h.m.put(0x4205AA00, 0x3A83126F);
        h.m.put(0x4205A554, bits(1));
        h.m.put(0x4205A518, bits(.5f));
        h.m.put(0x48020, bits(.015625f));
        h.m.put(0x424B1C74, 100);
        h.m.put(0x424F4B7C, 10);
        seed();
        for (U n = 0; n < 2; ++n) {
            auto& o = components.result_stores[n];
            o.virtual_instruction = 0x53000000 + n * 0x20;
            o.code_selector = std::uint16_t{0x33};
            o.data_selector = std::uint16_t{0x2B};
            o.x87_opcode = std::uint16_t{0x15D};
        }
    }

    void seed(const Entry* entry = nullptr) {
        const auto write = [&](U a, U v) {
            if (entry)
                put(*entry, a, v);
            else
                h.m.put(a, v);
        };
        write(0x424F4B04, 0x90000);
        write(0x424F4B08, 0x90084);
        write(0x424F4B0C, 0x90084);
        const std::array<U, 3> root{0x801EE124, 0xA6703EE9, 0xC28F4F37},
            leaf{0x4828F445, 0xE443550A, 0x97EF4D08},
            offset{property_baseline, property_kind, property_flag};
        for (U n = 0; n < 3; ++n) {
            const U node = 0x90000 + n * 0x2C, child = 0x91000 + n * 8, descriptor = 0x95000 + n * 0x40;
            write(node, root[n]);
            write(node + 0xC, 0);
            write(node + 0x10, child);
            write(node + 0x14, child + 8);
            write(node + 0x1C, 0);
            write(node + 0x20, 0);
            write(child, leaf[n]);
            write(child + 4, descriptor);
            write(descriptor + 0x2C, offset[n]);
        }
    }

    void byte(U a, U v) { h.m.raw(a, 1)[0] = std::uint8_t(v); }

    void enabled() { h.m.put(0x42500974, 1); }

    void hit(bool hit = true) {
        const auto counter = std::bit_cast<std::int32_t>(h.m.peek(network + 0x4D2C));
        const U slot = 0x424F7E98 + std::bit_cast<U>(counter % 150) * 0x98;
        h.m.put(slot, hit ? U(counter) : ~U(counter));
        h.m.put(slot + 4, 109);
    }

    void run() {
        if (trace)
            traced(route, call, h.cpu, fp, h.flags, components);
        else if (route == 0)
            fc::candidate_history_controller_with_abi_baseline_ordinary(call, h.cpu, fp, h.flags,
                                                                        components);
        else if (route == 1)
            fc::candidate_history_resource_predicate_with_abi_baseline_ordinary(call, h.cpu, fp,
                                                                                h.flags, components);
        else
            fc::candidate_history_tick_with_abi_baseline_ordinary(call, h.cpu, fp, h.flags, components);
    }

    void normal() {
        check(h.cpu.reg(R::Esp).read() == q - 4 && h.cpu.reg(R::Ebp).read() == 0x44444444 &&
                  h.cpu.reg(R::Ebx).read() == 0x11111111 && h.cpu.reg(R::Esi).read() == 0x22222222 &&
                  h.cpu.reg(R::Edi).read() == 0x33333333,
              "helper owns exact saved-register POPs and caller-cleaned plain RET");
        check(h.cpu.exception_chain_head() == Case::fs, "helper restores physical saved FS0");
    }
};

void Effects::start(const Entry& e) {
    const auto call = e.native().call;
    c.calls.push_back(call.instruction);
    check(word(e.stack_bytes(call.entry_esp, 4)) == call.return_eip,
          "time primitive receives actual physical continuation");
    if (c.throw_site == call.instruction) {
        put(e, Case::record + 0xB8, 0xBADF00D);
        throw Failure{};
    }
}

void Effects::finish(const Entry& e, const View& before, U eax, U cleanup, bool floating) {
    const auto call = e.native().call;
    Phase p;
    for (U n = 0; n < 8; ++n)
        p.gp[n] = e.reg(R(n)).read();
    p.gp[U(R::Esp)] = call.entry_esp + 4 + cleanup;
    p.gp[U(R::Eax)] = eax;
    p.fs = 0xF0000000u + U(call.phase.ordinal);
    p.site = call.instruction;
    FpPhase numeric;
    for (auto key : keys())
        numeric.fields[index(key)] = before.read_field(key, 0, width(key));
    if (floating)
        return_float(numeric, c.auxiliary);
    if (c.on_return)
        c.on_return(e, p);
    p.stack = c.h.m.regions.at(0x1000);
    c.h.inputs.phases.emplace(call.phase.ordinal, std::move(p));
    c.fpin.phases.emplace(call.phase.ordinal, std::move(numeric));
    c.last_phase = U(call.phase.ordinal);
}

void Effects::float_virtual30_from_target(const Entry& e, const View& before, U table, U target) {
    start(e);
    check((e.native().call.instruction == 0x414E21B9 || e.native().call.instruction == 0x414E2241) &&
              e.native().call.return_eip - e.native().call.instruction == 2 && table == 0x840000 &&
              target == 0x5030 && e.reg(R::Ecx).read() == ControllerCase::engine,
          "tick float call keeps explicit table/target and two-byte CALL-EAX");
    finish(e, before, 0xDEADBEEF, 0, true);
}

void Effects::cvar_virtual40_from_target(const Entry& e, const View& before, U table, U target) {
    start(e);
    check(table == 0x850000 && target == 0x5040 && e.reg(R::Ecx).read() == 0x810000,
          "tick cold cvar call keeps actual receiver and captured target");
    const auto b = e.native().storage.read_bytes(arg(e, 0), 40);
    const auto end = std::find(b.begin(), b.end(), std::uint8_t{});
    check(end != b.end(), "tick decodes bounded cvar name");
    c.names.emplace_back(reinterpret_cast<const char*>(b.data()), std::size_t(end - b.begin()));
    finish(e, before, ControllerCase::engine, 4);
}

void Effects::resource_virtual08_from_target(const Entry& e, const View& before, U table, U target) {
    start(e);
    check(e.native().call.instruction == 0x41B690E9 && table == 0x870000 && target == 0x5008 &&
              arg(e, 0) == 3,
          "predicate enters full resource source and passes signed live WORD");
    finish(e, before, c.resource_result, 4);
}

void Effects::thread_header_41da7c6a(const Entry& e, const View& before) {
    start(e);
    put(e, arg(e, 0), c.skip_header ? 0u : 0xFFFFFFFFu);
    finish(e, before, 0xAABB0000);
}

void Effects::thread_footer_41da7ce4(const Entry& e, const View& before) {
    start(e);
    const U guard = arg(e, 0);
    put(e, guard, 0);
    if (guard == 0x424B1C50 && c.repopulate)
        c.seed(&e);
    finish(e, before, 0xBBCC0000);
}

void Effects::register_atexit_41da7e9b(const Entry& e, const View& before) {
    start(e);
    check(arg(e, 0) == 0x412E8B30, "shared property registration passes exact physical destructor");
    finish(e, before, 0xA7E81700);
}
}

#define FC_HISTORY_CONTROLLER_SHARED_NATIVE_TRACE(va, cpu, fp, flags)                                  \
    (::controller_shared_fixture::rows.insert(va), (void)(cpu), (void)(fp), (void)(flags))
#define candidate_history_controller_with_abi_baseline_ordinary controller_shared_traced
#define candidate_history_resource_predicate_with_abi_baseline_ordinary predicate_shared_traced
#define candidate_history_tick_with_abi_baseline_ordinary tick_shared_traced
#include "../src/candidate_history_controller_shared_native.cpp"
#undef candidate_history_controller_with_abi_baseline_ordinary
#undef candidate_history_resource_predicate_with_abi_baseline_ordinary
#undef candidate_history_tick_with_abi_baseline_ordinary
#undef FC_HISTORY_CONTROLLER_SHARED_NATIVE_TRACE

namespace controller_shared_fixture {
void traced(unsigned route, const fc::CandidateNativeCallBoundary& call,
            fc::CandidateNativeAbiState& cpu, fc::CandidateNativeFpState& fp,
            fc::CandidateNativeConditionState& flags,
            fc::CandidateHistoryControllerSharedNativeComponents& c) {
    if (route == 0)
        fc::controller_shared_traced(call, cpu, fp, flags, c);
    else if (route == 1)
        fc::predicate_shared_traced(call, cpu, fp, flags, c);
    else
        fc::tick_shared_traced(call, cpu, fp, flags, c);
}

void initial_paths(bool trace) {
    {
        ControllerCase c(trace);
        c.run();
        c.normal();
        check(c.h.cpu.reg(R::Eax).read() == 321 && c.calls.empty(),
              "disabled controller returns actual property baseline without child");
    }
    for (bool hit : {false, true}) {
        ControllerCase c(trace, 2, 8);
        c.hit(hit);
        c.run();
        c.normal();
        check(c.h.cpu.reg(R::Eax).read() == (hit ? 109u : 118u),
              "tick literal quarter-second result composes signed cache and argument");
    }
    for (U value : {7u, 9u, 8u, 0x12340007u, 0xFFFFFFF0u}) {
        ControllerCase c(trace, 1);
        c.h.m.put(ControllerCase::model + 0xC8, value);
        c.run();
        c.normal();
        const U diff = value - 7;
        check(c.h.cpu.reg(R::Eax).read() == ((diff & 0xFFFFFF00u) | U((diff & 0xFFFFFFFDu) != 0)),
              "predicate SETNE modifies only AL after full wrapping subtraction");
    }
}

void cold_paths(bool trace) {
    for (bool hit : {false, true})
        for (bool skip : {false, true}) {
            ControllerCase c(trace, 2, 8);
            c.hit(hit);
            c.h.m.put(0x425073E8, 1);
            c.skip_header = skip;
            c.run();
            c.normal();
            check(c.h.cpu.reg(R::Eax).read() == (hit ? 109u : 118u),
                  "cold tick rejoins the same numeric and integer route");
            if (!skip) {
                check(c.names.size() == 1, "cold tick issues exactly one decoded cvar lookup");
                check(c.operands.sites == std::vector<U>{hit ? 0x414E232Eu : 0x414E2519u},
                      "each cold tick corridor binds its own surviving interface operand");
            }
        }
    for (bool shared : {false, true})
        for (bool skip : {false, true}) {
            ControllerCase c(trace);
            c.h.m.put(0x424B03BC, 1);
            c.h.m.put(0x424B1C50, shared ? 1u : 0u);
            c.skip_header = skip;
            c.run();
            c.normal();
            check(c.h.cpu.reg(R::Eax).read() == 321,
                  "cold controller directly uses recovered property source");
        }
    for (U guard : {0x424B03B4u, 0x42500A04u})
        for (bool shared : {false, true})
            for (bool skip : {false, true}) {
                ControllerCase c(trace, 1);
                c.h.m.put(guard, 1);
                c.h.m.put(0x424B1C50, shared ? 1u : 0u);
                c.skip_header = skip;
                c.run();
                c.normal();
                check(c.h.cpu.reg(R::Eax).read() == 1,
                      "both cold predicate properties compose with real resource source");
            }
}

void policy_paths(bool trace) {
    for (U gate = 0; gate < 5; ++gate) {
        ControllerCase c(trace);
        c.enabled();
        switch (gate) {
            case 0:
                c.h.m.put(0x42500974, 0);
                break;
            case 1:
                c.h.m.put(0x424B1C9C, 1);
                break;
            case 2:
                c.h.m.put(0x42500660, 0);
                break;
            case 3:
                c.h.m.put(0x42500660, 0xFFFFFFFF);
                break;
            case 4:
                c.h.m.put(0x425009DC, 1);
                break;
        }
        c.run();
        c.normal();
        check(c.h.cpu.reg(R::Eax).read() == 321 && c.calls.empty(),
              "each settings gate exits before nested source calls");
    }
    for (bool selected : {false, true})
        for (bool hit : {false, true}) {
            ControllerCase c(trace);
            c.enabled();
            c.byte(ControllerCase::config + 0xC7E, selected);
            c.byte(ControllerCase::config + (selected ? 0xC7D : 0xC7C), 1);
            c.hit(hit);
            c.run();
            c.normal();
            check(c.h.cpu.reg(R::Eax).read() == (hit ? 111u : 120u),
                  (std::string("controller composition actual ") +
                   std::to_string(c.h.cpu.reg(R::Eax).read()) + " selected " +
                   std::to_string(selected) + " hit " + std::to_string(hit))
                      .c_str());
        }
    for (bool selected : {false, true})
        for (bool forced : {false, true}) {
            ControllerCase c(trace);
            c.enabled();
            c.byte(ControllerCase::config + 0xB8E, selected);
            c.byte(ControllerCase::config + (selected ? 0xB8D : 0xB8C), 1);
            c.h.m.put(0x4223F42C, forced);
            c.hit(false);
            c.run();
            c.normal();
            check(c.h.cpu.reg(R::Eax).read() == 120,
                  "nested model selection routes to the same checked tick calculation");
        }
    for (U value : {0u, 1u, 2u, 9u, 0xFFFFFFFFu}) {
        ControllerCase c(trace);
        c.enabled();
        c.byte(ControllerCase::config + 0xC7C, 1);
        c.h.m.put(0x4250580C, 1);
        c.h.m.put(0x42505808, 1);
        c.h.m.put(0x42505810, value);
        c.hit(false);
        c.run();
        c.normal();
        const U cap = value > 0 && value < 5 ? value : 5;
        check(c.h.cpu.reg(R::Eax).read() == 125 - cap,
              "signed positive ring limit clips only the selected controller maximum");
    }
    for (U kind : {4u, 10u}) {
        ControllerCase c(trace, 1);
        c.h.m.put(Case::actor + 0x20, kind);
        c.h.m.put(Case::actor + 0x24, 1);
        c.run();
        c.normal();
        check(c.h.cpu.reg(R::Eax).read() == 0 && c.calls.empty(),
              "flagged excluded kind returns false before resource");
    }
    {
        ControllerCase c(trace, 1, 0);
        c.run();
        c.normal();
        check(c.h.cpu.reg(R::Eax).read() == 0 && c.calls.empty(),
              "null predicate formal returns zero without resource");
    }
    {
        ControllerCase c(trace, 1);
        c.resource_result = 0;
        c.run();
        c.normal();
        check(c.h.cpu.reg(R::Eax).read() == 0, "actual null resource result returns false");
    }
    {
        ControllerCase c(trace);
        c.enabled();
        c.byte(ControllerCase::config + 0xC7C, 1);
        c.h.m.put(0x425007F8, 9);
        c.h.m.put(0x4223FE28, 10);
        c.run();
        c.normal();
        check(c.h.cpu.reg(R::Eax).read() == 321 && c.calls.empty(),
              "counter guard returns baseline before predicate");
    }
}
}

int main() {
    using namespace controller_shared_fixture;
    try {
        for (bool trace : {false, true}) {
            initial_paths(trace);
            cold_paths(trace);
            policy_paths(trace);
        }
        std::ofstream out("controller-shared-native-coverage.txt");
        for (U a : rows)
            out << std::hex << a << '\n';
        std::cout << "shared controller native: " << checks << " checks passed; " << rows.size()
                  << " rows\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "shared controller after " << checks << ": " << e.what() << '\n';
        return 1;
    }
}
