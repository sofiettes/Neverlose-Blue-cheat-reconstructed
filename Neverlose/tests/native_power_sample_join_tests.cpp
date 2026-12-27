#include "fc/point_sample_bank.hpp"
#include "native_power_parent_fixture.hpp"
#include <bit>
#include <iostream>
#include <map>
#include <span>

namespace {
namespace pp = power_parent_fixture;
using pp::F;
using pp::R;
using pp::U;
using pp::W;
using pp::require;
using Byte = std::uint8_t;
using Phase = fc::CandidateNativeCallPhase;

constexpr U bits(float x) {
    return std::bit_cast<U>(x);
}

constexpr U actor = 0x1234, index = 17;

// Only authored stack bytes and Power::seed literals are available. No
// opaque return, reporter or other source of completed power results.
struct Inputs final : fc::CandidateStorageEffects,
                      fc::CandidateNativeAbiInputs,
                      fc::CandidateNativeFpInputs {
    std::array<Byte, 0x2000> stack{};
    std::map<U, Byte> literals;
    std::array<Byte, 16> scratch{};

    [[noreturn]] static void missing() { throw std::runtime_error("unbound sample fixture input"); }

    void put(U address, U value) {
        for (U i = 0; i < 4; ++i)
            literals[address + i] = Byte(value >> (8 * i));
    }

    std::span<Byte> bind_bytes(U address, U size) override {
        if (address < 0x4000 || W(address) + size > 0x6000)
            missing();
        return {stack.data() + (address - 0x4000), size};
    }

    std::span<const Byte> read_bytes(U address, U size) override {
        if (address < 0x6000)
            return bind_bytes(address, size);
        if (size > scratch.size())
            missing();
        for (U i = 0; i < size; ++i)
            scratch[i] = literals.at(address + i);
        return {scratch.data(), size};
    }

    U allocate_41da7b7c(U) override { missing(); }

    void copy_4200c9a0(U, U, U) override { missing(); }

    void dispose_41da7be5(U, U) override { missing(); }

    void dispose_aligned_41da7bf3(U, U, U) override { missing(); }

    U register_after_call(Phase, R) override { missing(); }

    U exception_chain_head_at_entry() override { missing(); }

    U exception_chain_head_after_call(Phase) override { missing(); }

    std::span<const Byte> stack_bytes_after_call(Phase, U, U) override { missing(); }

    std::span<const Byte> bytes_at_entry(pp::K, U, U) override { missing(); }

    std::span<const Byte> bytes_after_call(Phase, pp::K, U, U) override { missing(); }
};

struct Site {
    U call, store, offset;
    W base;
    U exponent80, narrowed;
};

constexpr std::array<Site, 2> sites{
    {{0x41304420, 0x41304428, 0x30, 0x3FE0000000000000ULL, 0x3FFB, 0x3D800000},
     {0x41304459, 0x41304466, 0x34, 0x3FD0000000000000ULL, 0x3FF7, 0x3B800000}}};

// The sample calculation is the typed source. Its pow_return_bits adapter
// supplies the two call frames and DWORD stores, not a full native sample frame.
struct Sample final : fc::PointSampleValueEffects {
    Inputs inputs;
    fc::CandidateNativeAbiState cpu{
        inputs, {0x4000, 0x6000, "authored sample power stack"}, inputs, 17};
    fc::CandidateNativeFpState fp{inputs, 17};
    fc::CandidateNativeConditionState flags{17};
    pp::Power power;
    pp::ParentNumeric numeric{power.numeric};
    std::vector<pp::Entered> calls;
    fc::PointSampleRows rows{};
    const U bp;
    std::uint16_t tag = 0x1C;
    U property = bits(1), tag_reads{}, property_reads{}, e4_reads{}, stored{};
    bool mixed{};

    explicit Sample(U residue = 0) : bp(0x5800 + residue) {
        rows[index] = {bits(.5f), bits(.25f), bits(8), bits(8), bits(8), bits(8)};
        inputs.stack.fill(0xA5);
        power.seed(inputs); // finite x87 path, no external data tables
        for (U i = 0; i < 8; ++i)
            cpu.define_register(R(i), 0xA0000000 + i);
        cpu.define_register(R::Ebp, bp);
        cpu.define_register(R::Esp, bp - 0x34);
        cpu.define_register(R::Esi, index * 8);
        for (auto k : pp::keys()) {
            std::array<Byte, 16> value{};
            if (k.field == F::X87ControlWord)
                value = {0x7F, 0x03};
            if (k.field == F::X87TagWord)
                value = {0xFF, 0xFF};
            if (k.field == F::Mxcsr)
                value = {0x80, 0x1F};
            fp.write_field(k, 0, {value.data(), pp::width(k)});
        }
        pp::watch(power, cpu, calls);
        numeric.observe = [this](const pp::I& request, const pp::View& before) {
            const auto& site = sites.at(stored);
            pp::check_origin(request, site.store, 0x15D, bp - site.offset);
            pp::expect_raw(before, 0x8000000000000000ULL, site.exponent80);
            require(cpu.reg(R::Esp).read() == calls.at(stored).entry_esp + 20,
                    "caller cleans up both doubles before narrowing");
        };
    }

    std::uint16_t actor_tag(fc::PointScalarToken token) override {
        require(token == actor && ++tag_reads == 1, "sample reads the requested actor tag once");
        rows[index][0] = rows[index][1] = bits(8); // both bases must already be saved
        return tag;
    }

    U actor_scalar_bits(fc::PointScalarToken token) override {
        require(token == actor && tag_reads == 1 && ++property_reads == 1, "ordered property read");
        return property;
    }

    U current_parameter_e4_bits() override {
        require(tag_reads == 1 && ++e4_reads == 1, "single E4 read after actor lookup");
        // Change all four coefficients only while serving E4.
        auto& row = rows[index];
        row[2] = bits(mixed ? 2.f : 1.f);
        row[3] = bits(mixed ? -1.f : 0.f);
        row[4] = bits(mixed ? .5f : 0.f);
        row[5] = bits(mixed ? -2.f : 1.f);
        return bits(mixed ? 2.f : 1.f);
    }

    U pow_return_bits(double base, double exponent) override {
        require(property_reads == 1 && e4_reads == 0, "both powers precede E4");
        const auto& site = sites.at(stored);
        auto& esp = cpu.reg(R::Esp);
        esp -= 16;
        cpu.write_stack_bytes(esp.read(), std::bit_cast<std::array<Byte, 8>>(base));
        cpu.write_stack_bytes(esp.read() + 8, std::bit_cast<std::array<Byte, 8>>(exponent));
        const auto call = cpu.begin_call(site.call, 5);
        fc::evaluate_native_power_42032780_with_abi_ordinary(call, cpu, fp, flags, power.components);
        require(calls.size() == stored + 1, "one observed power entry for each saved base");
        const auto& entry = calls.at(stored);
        require(entry.continuation == site.call + 5 && entry.entry_esp == bp - 0x48 &&
                    entry.x == site.base && entry.y == 0x4010000000000000ULL,
                "power receives .5 then .25, each widened with squared exponent four");
        require(esp.read() == call.pre_call_esp && cpu.reg(R::Ebp).read() == bp,
                "power returns with both arguments still on the stack");
        esp += 16;

        const U slot = bp - site.offset;
        pp::I request{};
        request.opcode = pp::Op::Fstp32;
        request.origin = pp::parent_origin(site.store, 0x15D);
        request.origin.evidence_instruction = site.store;
        request.origin.memory_token = slot;
        auto prepared = fp.prepare_instruction(request, numeric, flags);
        require(prepared.completion() == fc::CandidateNativeFpCompletion::Advanced &&
                    prepared.writeback() == fc::CandidateNativeFpWriteback::Produced,
                "finite power narrows directly to memory");
        const auto bytes = prepared.result_bytes();
        require(bytes.size == 4, "power result is stored as a DWORD");
        cpu.write_stack_bytes(slot, {bytes.bytes.data(), bytes.size});
        fp.commit_instruction(prepared, flags);
        const U result = U(pp::load(cpu, slot, 4));
        require(result == site.narrowed && pp::word(fp.read_field({F::X87TagWord, 0}, 0, 2)) == 0xFFFF,
                "each exact store consumes the returned ST0");
        ++stored;
        return result;
    }

    fc::PointScalarBits2 run() {
        return fc::calculate_point_sample_ordinary(rows, actor, index, bits(mixed ? .5f : 1.f), *this);
    }
};

void cases() {
    for (U residue = 0; residue < 16; ++residue) {
        Sample sample(residue);
        sample.mixed = (residue & 1) != 0;
        const fc::PointScalarBits2 expected =
            sample.mixed ? fc::PointScalarBits2{bits(1.93359375f), bits(-4.453125f)}
                         : fc::PointScalarBits2{bits(.9375f), bits(.99609375f)};
        require(sample.run() == expected, "saved bases, narrowed powers, fresh E4 and four late cells");
        require(sample.stored == 2 && sample.e4_reads == 1 && sample.power.requested(pp::Op::Fscale),
                "both finite power calculations use the authored x87 path");
    }
    for (U property : {bits(1), bits(3), bits(4), 0x7FC01234u}) {
        Sample sample;
        if (property == bits(1))
            sample.tag = 0x011C;
        sample.property = property;
        require(sample.run() == fc::PointScalarBits2{bits(.5f), bits(.25f)},
                "different tag, equal, greater and unordered properties preserve both bases");
        require(sample.property_reads == (sample.tag == 0x1C ? 1u : 0u) && sample.e4_reads == 1 &&
                    sample.power.numeric.requests.empty() && sample.numeric.stores.empty(),
                "bypass reaches E4 without entering power or narrowing");
    }
}
} // namespace

int main() {
    try {
        cases();
        std::cout << "Sample power join passed " << pp::checks << " checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Sample power join failed after " << pp::checks << " checks, " << e.what() << '\n';
        return 1;
    }
}
