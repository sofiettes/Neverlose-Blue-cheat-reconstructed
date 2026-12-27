#define main unused_parent_scalar_standalone
#include "point_scalar_connected_source_join_tests.cpp"
#undef main
#include "native_power_parent_fixture.hpp"
namespace pp = power_parent_fixture;

namespace power_scalar_join {
using namespace scalar_connected_fixture;

struct ScalarEffects final : fc::PointScalarNativeEffects {
    Primitives& old;

    explicit ScalarEffects(Primitives& old) : old(old) {}

    void trace_primary_4136ffa0(const Entry&, const View&) override {
        throw Failure("completed Primary forbidden");
    }

    void trace_without_target_4136f1d0(const Entry&, const View&) override {
        throw Failure("completed Without forbidden");
    }

    void target_gate_413724b0(const Entry&, const View&) override {
        throw Failure("completed Gate forbidden");
    }

    void factor_41370710(const Entry&, const View&) override {
        throw Failure("completed Factor forbidden");
    }

    void loss_41371d00(const Entry&, const View&) override {
        throw Failure("completed Loss forbidden");
    }

    void pow_42032780(const Entry&, const View&) override {
        throw Failure("completed Scalar power forbidden");
    }

    void diagnostic_formatter_41bc0660(const Entry& e, const View& v) override {
        old.diagnostic_formatter_41bc0660(e, v);
    }

    void register_atexit_41da7e9b(const Entry& e, const View& v) override {
        old.register_atexit_41da7e9b(e, v);
    }

    void actor_virtual28_from_target(const Entry& e, const View& v, U t, U f) override {
        old.actor_virtual28_from_target(e, v, t, f);
    }

    void surface_virtual14_from_target(const Entry& e, const View& v, U t, U f) override {
        old.surface_virtual14_from_target(e, v, t, f);
    }

    void trace_virtual0c_from_target(const Entry& e, const View& v, U t, U f) override {
        old.trace_virtual0c_from_target(e, v, t, f);
    }
};

struct RejectGate final : fc::PointScalarTargetGateSharedNativeEffects {
    void pow_42032780(const Entry&, const View&) override {
        throw Failure("completed Gate power forbidden");
    }
};

struct Joined {
    Connected s;
    pp::Power& power;
    pp::ParentNumeric numeric;
    ScalarEffects effects;
    RejectGate reject;
    fc::PointScalarNativeComponents common;
    fc::PointScalarSourceNativeComponents primary;
    fc::PointScalarTraceNativeComponents trace;
    fc::PointScalarTargetGateSharedNativeComponents gate;
    fc::PointScalarConnectedNativeComponents connected;
    std::vector<pp::Entered> calls;

    Joined(pp::Power& p, U top = 0x6000)
        : s(top), power(p), numeric(s.numeric), effects(s.primitives),
          common{s.scalar.common, s.scalar.data, s.scalar.crt, effects,
                 s.scalar.armor,  s.bindings,    numeric},
          primary{common, s.primary}, trace{primary, s.without}, gate{reject, numeric, {}},
          connected{trace,         gate,
                    s.factor,      s.components.factor_origins,
                    s.loss_source, s.components.loss_origins} {
        auto& c = s.j.c;
        power.seed(c.m);
        gate.origins.result_store = pp::parent_origin(0x413725F6, 0x15C);
        c.origins.memory_instructions[0] = pp::parent_origin(0x4136E1CC, 0x19E);
        c.origins.memory_instructions[1] = pp::parent_origin(0x4136F03C, 0x19E);
        pp::watch(power, c.cpu, calls);
    }

    void warm() {
        s.prepare_loss(false);
        auto& c = s.j.c;
        c.m.byte(Case::context + 0x1B, 0);
        c.m.put(Case::context + 0x14, 7);
    }

    void cold() {
        s.primary_hit = Case::actor;
        auto& c = s.j.c;
        c.m.put(Case::context + 4, Case::actor);
        c.m.byte(Case::context + 0x1A, 0);
    }

    void run() {
        auto& c = s.j.c;
        fc::calculate_point_scalar_4136df20_with_abi_baseline_ordinary(
            c.parent, c.cpu, c.fp, c.flags, connected, power.components, c.origins);
    }
};

void cases() {
    pp::Power power;
    for (bool cold : {false, true})
        for (U residue = 0; residue < 16; ++residue) {
            Joined j(power, 0x6000 + residue);
            auto& c = j.s.j.c;
            if (cold)
                j.cold();
            else
                j.warm();
            const U site = cold ? 0x4136F03Cu : 0x4136E1CCu, offset = cold ? 0x14Cu : 0x140u;
            U stores = 0;
            j.numeric.observe = [&](const pp::I& i, const View& v) {
                if (i.origin.evidence_instruction != site)
                    return;
                ++stores;
                pp::check_origin(i, site, 0x19E, c.cpu.reg(R::Esi).read() + offset);
                pp::expect_raw(v, 0x8000000000000000ULL, 0x3FFF);
                pp::require(c.cpu.reg(R::Esp).read() == j.calls.back().entry_esp + 20,
                            "Scalar cleans exactly16 outgoing bytes before its narrowing");
                if (!cold)
                    pp::require(
                        c.cpu.reg(R::Ecx).read() == 0 && c.cpu.reg(R::Edx).read() == 0 &&
                            c.cpu.reg(R::Eax).read() == 0,
                        "warm Scalar executes its signed IMUL/div5/remainder sequence while ST0 stays live");
            };
            j.run();
            c.normal();
            pp::require(stores == 1 && j.calls.size() == 1 &&
                            j.calls[0].continuation == (cold ? 0x4136F039u : 0x4136E1B0u) &&
                            j.calls[0].x == 0x3FF0000000000000ULL,
                        "both actual Scalar sites enter real source with separately widened base1");
            pp::require(c.m.peek(c.frame + offset) == bits(1) && j.s.outer_pow_count == 0 &&
                            j.s.gate_pow_count == 0,
                        "Scalar consumes real raw80 power and no complete pow callback");
            pp::require(c.result() == (cold ? bits(100) : bits(-1)),
                        "actual Scalar continuation owns literal100 or failed-Loss negative1 return");
        }
    for (bool cold : {false, true})
        for (U prefix = 0; prefix < 4; ++prefix) {
            Joined j(power);
            auto& c = j.s.j.c;
            if (cold)
                j.cold();
            else
                j.warm();
            const U site = cold ? 0x4136F03Cu : 0x4136E1CCu, offset = cold ? 0x14Cu : 0x140u;
            std::vector<pp::B> before;
            j.numeric.observe = [&](const pp::I& i, const View&) {
                if (i.origin.evidence_instruction == site)
                    before = pp::snapshot(c.fp);
            };
            c.m.failed_address = c.frame + offset;
            c.m.prefix = prefix;
            pp::rejected([&] { j.run(); }, "Scalar late narrowing prefix rejects before continuation");
            pp::require(!before.empty() && pp::same(before, pp::snapshot(c.fp)),
                        "failed delayed/immediate Scalar store preserves full real child FP result");
            for (U n = 0; n < prefix; ++n)
                pp::require(c.m.cells.at(c.frame + offset + n) == std::array<U, 4>{0, 0, 0x80, 0x3F}[n],
                            "Scalar writes exactly current binary32 one prefix");
        }
    {
        Joined j(power);
        auto& c = j.s.j.c;
        c.m.byte(Case::context + 0x1B, 1);
        U stores = 0;
        j.numeric.observe = [&](const pp::I& i, const View&) {
            if (i.origin.evidence_instruction == 0x413725F6)
                ++stores;
        };
        j.run();
        c.normal();
        pp::require(stores == 1 && j.calls.size() == 1 && j.calls[0].continuation == 0x413725F6 &&
                        c.result() == bits(100),
                    "Scalar required bundle forwards same power to actual GateCALL and consumes RET32");
        pp::require(j.s.gate_pow_count == 0 && j.s.outer_pow_count == 0,
                    "neither Scalar nor Gate whole power callback can complete the decision");
    }
    {
        Joined j(power);
        j.warm();
        power.origins.missing = 0x420509C4;
        pp::rejected([&] { j.run(); }, "reached Scalar child origin failure remains visible");
        pp::require(j.numeric.stores.empty(), "child origin failure cannot publish Scalar narrowing");
        power.origins.missing.reset();
    }
}
}

std::size_t run_scalar_power_joins() {
    const auto a = pp::checks, b = scalar_native_fixture::checks;
    power_scalar_join::cases();
    return pp::checks - a + scalar_native_fixture::checks - b;
}
