// Reuse the movement suite's authored actor, trace world and FP backend.
// Issue the lookup's generator call instead of the standalone movement call.
#define main unused_prediction_movement_main
#include "candidate_movement_shared_native_tests.cpp"
#undef main
#include "fc/candidate_history_generator_shared_native.hpp"
#include "fc/candidate_history_growth_shared_native.hpp"
#include "fc/candidate_history_lookup_shared_native.hpp"

namespace {
using namespace movement_fixture;

struct GeneratorEffects final : fc::CandidateHistoryGeneratorSharedNativeEffects,
                                fc::CandidateHistoryGrowthSharedNativeEffects {
    Case& c;

    explicit GeneratorEffects(Case& value) : c(value) {}

    void fill_4200cf20(const Entry& e, const View& view) override {
        c.effects.begin(e);
        const auto start = arg(e, 0), count = arg(e, 2);
        check(start == c.m.peek(Case::G + 0x260) && arg(e, 1) == 0 && start >= Case::B &&
                  std::uint64_t(start) + count <= Case::B + 16 * 0x38,
              "preallocated history vector uses bounded zero fill");
        const std::vector<std::uint8_t> zeroes(count);
        e.native().storage.write_bytes(start, zeroes);
        c.effects.finish(e, view, 0, start);
    }

    void movement_4146b2e0(const Entry&, const View&) override {
        throw Failure("unexpected external movement result");
    }

    void grow_history_4134e3e0(const Entry&, const View&) override {
        throw Failure("unexpected growth of preallocated vector");
    }

    void fmod_42031040(const Entry&, const View&) override {
        throw Failure("absolute yaw does not use fmod");
    }

    void allocate_41da7b7c(const Entry&, const View&) override { throw Failure("allocation"); }

    void copy_4200c9a0(const Entry&, const View&) override { throw Failure("copy"); }

    void dispose_41da7be5(const Entry&, const View&) override { throw Failure("dispose"); }

    void terminal_runtime_412a24c0(const Entry&, const View&) override { throw Failure("terminal"); }

    void terminal_runtime_412a3500(const Entry&, const View&) override { throw Failure("terminal"); }

    void terminal_runtime_42028cef(const Entry&, const View&) override { throw Failure("terminal"); }
};

void generate(Case& c) {
    GeneratorEffects effects(c);
    fc::CandidateHistoryGeneratorSharedNativeComponents components{
        effects, c.numeric, {}, &c.components};
    fc::generate_candidate_context_history_with_abi_ordinary(c.parent, c.cpu, c.fp, c.flags,
                                                             components);
    check(c.cpu.reg(R::Esp).read() == c.q + 4 && c.cpu.exception_chain_head() == Case::fs,
          "generator and movement balance their own stack and exception records");
}

struct Reader final : fc::CandidateHistoryLookupSharedNativeEffects, fc::WrapperInstructionOperands {
    Case& c;

    explicit Reader(Case& value) : c(value) {}

    U instruction_operand_word(U site) override {
        check(site == 0x4135F366, "lookup uses its own entity interface");
        return Case::ENTITY;
    }

    void entity_list_virtual0c_from_target(const Entry& e, const View& v, U t, U a) override {
        c.effects.entity_virtual0c_from_target(e, v, t, a);
    }

    void actor_virtual278_from_target(const Entry& e, const View& v, U t, U a) override {
        c.effects.actor_virtual278_from_target(e, v, t, a);
    }

    void actor_network_virtual28_from_target(const Entry& e, const View& v, U t, U a) override {
        c.effects.actor_index_virtual28_from_target(e, v, t, a);
    }

    void generate_history_41343200(const Entry&, const View&) override {
        throw Failure("unexpected external generator result");
    }
};

void lookup() {
    Case c(false, 0x8000, 0);
    generate(c); // zero-length request leaves an empty, preallocated vector
    constexpr U context = Case::G - 0xCE0;
    c.m.map(context, 0xCE0);
    c.put(context + 4, 1);
    c.put(Case::G, 2);
    c.put(Case::G + 4, 4);
    c.put(Case::G + 0x2C, 2);
    c.put(Case::G + 0x38, 2);
    c.floor = true;
    c.fp32(Case::owner + 8, 0);
    c.fp32(Case::owner + 0x24, 120);
    c.fp32(Case::owner + 0x80, 250);
    c.fp32(Case::owner + 0x60, 80);
    c.fp32(Case::owner + 0x64, 4);
    c.fp32(Case::owner + 0x68, 5);
    c.fp32(Case::G + 0xBC, 120);
    c.fp32(Case::G + 0x240, 1);
    GeneratorEffects effects(c);
    fc::CandidateHistoryGrowthSharedNativeComponents growth{effects};
    fc::CandidateHistoryGeneratorSharedNativeComponents common{effects, c.numeric, {}, &c.components};
    fc::CandidateHistoryGeneratorSourceNativeComponents generator{common, growth};
    Reader reader(c);
    fc::CandidateHistoryLookupSharedNativeComponents base{c.common, reader, reader};
    fc::CandidateHistoryLookupSourceNativeComponents components{base, generator};
    const auto request = [&](U index, U row, U ticks) {
        c.cpu.define_register(R::Ecx, context);
        c.cpu.push_word(index);
        const auto call = c.cpu.begin_call(0x413F9615, 5);
        fc::find_candidate_history_with_abi_baseline_ordinary(call, c.cpu, c.fp, c.flags, components);
        check(c.cpu.reg(R::Esp).read() == c.q + 4, "lookup consumed the request");
        check(c.cpu.reg(R::Eax).read() == row, "lookup returned the last completed span");
        check(c.m.peek(Case::owner + 0x74) == ticks, "cache extends only on demand");
        check(c.m.peek(Case::G + 0x260) == Case::B + ticks * 0x38, "retained vector length");
    };
    request(1, 0, 0);
    request(5, Case::B + 0x38, 2);
    request(6, Case::B + 5 * 0x38, 6);
    request(5, Case::B + 0x38, 6);
    check(c.m.peek(Case::B + 0x38 + 4) == bits(3.75f), "second row x");
    check(c.m.peek(Case::B + 5 * 0x38 + 4) == bits(11.25f), "sixth row x");
}

void walking() {
    Case c(false, 0x8000, 5);
    c.floor = true;
    c.fp32(Case::owner + 8, 0);
    c.fp32(Case::G + 0x240, 2);
    c.fp32(Case::G + 0x244, 72);
    c.fp32(Case::G + 0x88, 30);
    c.fp32(Case::G + 0x3C, 45);
    generate(c);
    check(c.m.peek(Case::G + 0x260) == Case::B + 5 * 0x38, "five rows committed");
    check(c.m.peek(Case::owner + 0x74) == 5 && c.angle_calls == 30,
          "five visits to the movement and angle sources");
    for (U i = 1; i <= 5; ++i) {
        const auto row = Case::B + (i - 1) * 0x38;
        check(c.m.peek(row) == (i == 4 ? 0x101u : 1u), "only fourth tick ends a span");
        check(c.m.peek(row + 4) == bits(float(i) * .15625f), "integrated x");
        check(c.m.peek(row + 0x10) == bits(10), "horizontal velocity");
        check(c.m.peek(row + 0x1C) == bits(2 + float(i) / 64), "time since seed");
        check(c.m.peek(row + 0x20) == bits(72) && c.m.peek(row + 0x24) == bits(64),
              "hull and view heights stay separate");
        check(c.m.peek(row + 0x28) == bits(i <= 4 ? 30.f : 45.f), "yaw changes after boundary");
    }
}

void jumping() {
    Case c(false, 0x8000, 1);
    c.put(Case::G + 0xC8, 2);
    c.fp32(Case::owner + 0x48, 300);
    c.fp32(Case::owner + 0x7C, 6.25f);
    generate(c);
    check(c.m.peek(Case::B) == 0 && c.m.peek(Case::B + 0xC) == bits(10 + 287.5f / 64),
          "jump leaves the ground before the movement trace");
    check(c.m.peek(Case::B + 0x18) == bits(281.25f), "end gravity affects packed velocity");
    check(c.trace_parents == std::vector<U>{0x4146BF6B, 0x4146CA12},
          "air travel precedes support trace");
}

void early_exit() {
    Case c(false, 0x8000, 1);
    c.entity = 0;
    generate(c);
    check(c.angle_calls == 0 && c.traces == 0 && c.m.peek(Case::owner + 0x74) == 0,
          "missing actor leaves the movement counter alone");
    check(c.m.peek(Case::B + 0x1C) == bits(1.f / 64) && c.m.peek(Case::B + 4) == 0,
          "generator still advances row time on a normal early return");
}

void failed_child() {
    Case c(false, 0x8000, 1);
    c.throw_site = 0x4146B2C2;
    rejected([&] { generate(c); }, "trace exception crosses movement and generator");
    check(c.traces == 0 && c.m.peek(Case::G + 0x1F0) == 0x76543210,
          "reached dependency retains its prefix");
    check(c.m.peek(Case::G + 0x260) == Case::B + 0x38 && c.m.peek(Case::B + 0x10) == 0,
          "vector reserved before the interrupted row");
}
} // namespace

int main() {
    try {
        walking();
        lookup();
        jumping();
        early_exit();
        failed_child();
        std::cout << "Prediction join passed " << movement_fixture::checks << " checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Prediction join after " << movement_fixture::checks << " checks: " << e.what()
                  << '\n';
        return 1;
    }
}
