#define main unused_parent_prescreen_standalone
#include "point_prescreen_native_tests.cpp"
#undef main
#include "native_power_parent_fixture.hpp"
namespace pp = power_parent_fixture;

namespace power_prescreen_join {
using namespace prescreen_fixture;

void configure(Case& c, pp::Power& power) {
    power.numeric.observe = {};
    power.numeric.observe = {};
    c.m.regions.push_back({0x420F0000, std::vector<std::uint8_t>(0x20000)});
    c.m.regions.push_back({0x42160000, std::vector<std::uint8_t>(0x10000)});
    power.seed(c.m);
    c.m.put(0x42077FB0, 0x3F000000); // distance5*.5+.5=3
    c.config.throw_pow = true;
    c.origins.pow_result_store = pp::parent_origin(0x414794EE, 0x15D);
}

void run(Case& c, pp::Power& power, pp::ParentNumeric& numeric) {
    fc::prescreen_point_414793d0_with_abi_ordinary(c.parent, c.cpu, c.fp, c.flags, c.data, c.effects,
                                                   c.effects, c.effects, c.operands, numeric,
                                                   power.components, c.origins);
}

void normal(Case& c) {
    pp::require(c.cpu.reg(R::Esp).read() == c.config.q + 4 && c.cpu.reg(R::Ebp).read() == 0x44444444 &&
                    c.cpu.reg(R::Esi).read() == 0x22222222,
                "real prescreen restores physical saves and RET4");
    pp::require(c.cpu.exception_chain_head() == Case::entry_fs && pp::result32(c.fp) == 0x41480000,
                "real prescreen consumes .5^3 and returns literal12.5 with FS0 restored");
}

void cases() {
    pp::Power power;
    for (U residue = 0; residue < 16; ++residue) {
        Config config;
        config.q += residue;
        Case c(false, config);
        configure(c, power);
        pp::ParentNumeric numeric(c.backend);
        std::vector<pp::Entered> calls;
        pp::watch(power, c.cpu, calls);
        U stores = 0;
        numeric.observe = [&](const pp::I& i, const View& v) {
            if (i.origin.evidence_instruction != 0x414794EE)
                return;
            ++stores;
            pp::check_origin(i, 0x414794EE, 0x15D, c.cpu.reg(R::Ebp).read() - 0x30);
            pp::expect_raw(v, 0x8000000000000000ULL, 0x3FFC);
            pp::require(c.cpu.reg(R::Esp).read() == calls.back().entry_esp + 20,
                        "prescreen executes actual16byte outgoing cleanup before FSTP");
        };
        run(c, power, numeric);
        normal(c);
        pp::require(stores == 1 && calls.size() == 1 && calls[0].continuation == 0x414794E6 &&
                        calls[0].x == 0x3FE0000000000000ULL && calls[0].y == 0x4008000000000000ULL,
                    "prescreen actualCALL carries independently widened .5 and3 doubles");
        pp::require(std::find(c.calls.begin(), c.calls.end(), 0x414794E1u) == c.calls.end() &&
                        power.requested(pp::Op::Fscale),
                    "required power source replaces the forbidden completed callback");
    }
    for (U prefix = 0; prefix < 4; ++prefix) {
        Case c(false);
        configure(c, power);
        pp::ParentNumeric numeric(c.backend);
        std::vector<pp::B> before;
        numeric.observe = [&](const pp::I& i, const View&) {
            if (i.origin.evidence_instruction == 0x414794EE)
                before = pp::snapshot(c.fp);
        };
        c.m.failed_address = c.bp - 0x30;
        c.m.write_prefix = prefix;
        pp::rejected([&] { run(c, power, numeric); },
                     "partial prescreen narrowing rejects before FP commit");
        pp::require(!before.empty() && pp::same(before, pp::snapshot(c.fp)),
                    "failed parent store retains full returned power value and environment");
        const auto b = c.m.bind_bytes(c.bp - 0x30, 4);
        for (U n = 0; n < 4; ++n)
            pp::require(b[n] == (n < prefix ? std::array<U, 4>{0, 0, 0, 0x3E}[n] : 0xA5),
                        "prescreen has only actual checked store prefix");
    }
    {
        Case c(false);
        configure(c, power);
        pp::ParentNumeric numeric(c.backend);
        power.origins.missing = 0x420509C4;
        pp::rejected([&] { run(c, power, numeric); },
                     "missing reached child origin escapes actual prescreen frame");
        pp::require(numeric.stores.empty() && c.cpu.reg(R::Ebp).read() == c.bp,
                    "missing child metadata cannot manufacture parent narrowing/RET");
        power.origins.missing.reset();
    }
}
}

std::size_t run_prescreen_power_joins() {
    const auto a = pp::checks, b = prescreen_fixture::checks;
    power_prescreen_join::cases();
    return pp::checks - a + prescreen_fixture::checks - b;
}
