#define main unused_parent_gate_standalone
#include "point_scalar_target_gate_shared_native_tests.cpp"
#undef main
#include "native_power_parent_fixture.hpp"
namespace pp = power_parent_fixture;

namespace power_gate_join {
using namespace target_gate_shared_fixture;

struct Reject final : fc::PointScalarTargetGateSharedNativeEffects {
    void pow_42032780(const Entry&, const View&) override {
        throw std::runtime_error("completed Gate power callback forbidden");
    }
};

void configure(Case& c, pp::Power& power) {
    power.numeric.observe = {};
    power.seed(c.m);
    c.m.put(c.q + 12, bits(3));
    c.m.put(c.q + 16, 0);
    c.m.put(0x4206DB50, bits(1));
}

void cases() {
    pp::Power power;
    Reject reject;
    for (U residue = 0; residue < 16; ++residue) {
        Case c(false, 0x6000 + residue);
        configure(c, power);
        pp::ParentNumeric numeric(c.backend);
        fc::PointScalarTargetGateSharedNativeComponents gate{reject, numeric, {}};
        gate.origins.result_store = pp::parent_origin(0x413725F6, 0x15C);
        std::vector<pp::Entered> calls;
        pp::watch(power, c.cpu, calls);
        numeric.observe = [&](const pp::I& i, const View& v) {
            pp::check_origin(i, 0x413725F6, 0x15C, c.cpu.reg(R::Esp).read() + 0x10);
            pp::expect_raw(v, 0x8000000000000000ULL, 0x3FFC);
            pp::require(c.cpu.reg(R::Esp).read() == calls.back().entry_esp + 4 &&
                            c.cpu.reg(R::Esp).read() == c.frame,
                        "Gate uses the same14h scratch with no invented16byte cleanup");
        };
        fc::apply_point_scalar_target_gate_413724b0_with_abi_ordinary(c.parent, c.cpu, c.fp, c.flags,
                                                                      gate, power.components);
        pp::require(c.pow_count == 0 && calls.size() == 1 && calls[0].continuation == 0x413725F6 &&
                        calls[0].x == 0x3FE0000000000000ULL && calls[0].y == 0x4008000000000000ULL,
                    "actual GateCALL separately widens .5 and3 and enters source");
        pp::require(c.m.peek(Case::context + 0x20) == bits(12.5f) &&
                        (c.cpu.reg(R::Eax).read_masked(255) & 255) == 1,
                    "Gate owns literal12.5 publication and actual partialAL");
        pp::require(c.cpu.reg(R::Esp).read() == c.q + 32 && c.cpu.reg(R::Esi).read() == 0x22222222 &&
                        c.cpu.exception_chain_head() == Case::entry_fs,
                    "Gate owns ADDESP14 POPESI RET32 without new phase");
    }
    for (U prefix = 0; prefix < 4; ++prefix) {
        Case c(false);
        configure(c, power);
        pp::ParentNumeric numeric(c.backend);
        fc::PointScalarTargetGateSharedNativeComponents gate{reject, numeric, {}};
        gate.origins.result_store = pp::parent_origin(0x413725F6, 0x15C);
        std::vector<pp::B> before;
        numeric.observe = [&](const pp::I&, const View&) { before = pp::snapshot(c.fp); };
        c.m.failed_address = c.frame + 0x10;
        c.m.prefix = prefix;
        pp::rejected(
            [&] {
                fc::apply_point_scalar_target_gate_413724b0_with_abi_ordinary(
                    c.parent, c.cpu, c.fp, c.flags, gate, power.components);
            },
            "Gate narrowing prefix rejects before continuation");
        pp::require(pp::same(before, pp::snapshot(c.fp)) && c.m.peek(Case::context + 0x20) == bits(100),
                    "Gate failed store preserves genuine power FP and old context value");
        for (U n = 0; n < prefix; ++n)
            pp::require(c.m.cells.at(c.frame + 0x10 + n) == std::array<U, 4>{0, 0, 0, 0x3E}[n],
                        "Gate publishes exact narrowing byte prefix");
    }
    {
        Case c(false);
        configure(c, power);
        c.fallback();
        pp::ParentNumeric numeric(c.backend);
        fc::PointScalarTargetGateSharedNativeComponents gate{reject, numeric, {}};
        const auto old = power.origins.queries.size();
        power.origins.missing = 0x420509C4;
        fc::apply_point_scalar_target_gate_413724b0_with_abi_ordinary(c.parent, c.cpu, c.fp, c.flags,
                                                                      gate, power.components);
        pp::require(power.origins.queries.size() == old && numeric.stores.empty(),
                    "Gate bypass does not acquire required power metadata");
        power.origins.missing.reset();
    }
}
}

std::size_t run_gate_power_joins() {
    const auto a = pp::checks, b = target_gate_shared_fixture::checks;
    power_gate_join::cases();
    return pp::checks - a + target_gate_shared_fixture::checks - b;
}
