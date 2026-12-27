#include "fc/candidate_native_fp.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

// Software-only instruction packets derived from the declared FNCLEX contract.
// Undefined C bits are supplied raw outcomes, never predicted numerical results.
// No original code, inline assembly, host FPU changes or numerical fixture runs.
namespace {
using namespace fc;
using U = std::uint32_t;
using W = std::uint64_t;
using F = CandidateNativeFpField;
using K = CandidateNativeFpFieldKey;
using B = CandidateNativeFpBytes;
using I = CandidateNativeFpInstruction;
using E = CandidateNativeFpInstructionEffects;
using Op = CandidateNativeFpOpcode;
using View = CandidateNativeFpReadView;
constexpr K sw{F::X87StatusWord, 0}, cw{F::X87ControlWord, 0};
constexpr U All = 0x8D5u;
static_assert(U(Op::Fldpi) == 72 && U(Op::Fnclex) == 73);
std::size_t checks{};
const char* stage = "initial";

void check(bool yes, const char* why) {
    ++checks;
    if (!yes)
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

B bits(U value, U width = 2) {
    B b{};
    b.size = std::uint8_t(width);
    for (U n = 0; n < width; ++n)
        b.bytes[n] = std::uint8_t(value >> (n * 8u));
    return b;
}

std::span<const std::uint8_t> bytes(const B& b) {
    return {b.bytes.data(), b.size};
}

U number(const B& b) {
    U v = 0;
    for (U n = 0; n < b.size && n < 4; ++n)
        v |= U(b.bytes[n]) << (8u * n);
    return v;
}

bool same(const B& a, const B& b) {
    return a.size == b.size && std::equal(a.bytes.begin(), a.bytes.begin() + a.size, b.bytes.begin());
}

struct Read {
    K key;
    U offset, count;
    bool operator==(const Read&) const = default;
};

struct Inputs final : CandidateNativeFpInputs {
    std::optional<std::uint8_t> high = std::uint8_t{0x9F};
    std::optional<std::uint8_t> low;
    std::vector<Read> reads;
    std::array<std::uint8_t, 16> buffer{};
    std::function<void(K, U, U)> action;
    bool short_high = false;

    std::span<const std::uint8_t> bytes_at_entry(K key, U offset, U count) override {
        reads.push_back({key, offset, count});
        auto callback = action;
        if (callback)
            callback(key, offset, count);
        if (key != sw || offset + count > 2)
            throw UnsupportedCandidateNativeAbiPath("unavailable unrelated FNCLEX input");
        for (U n = 0; n < count; ++n) {
            const auto& value = offset + n == 0 ? low : high;
            if (!value)
                throw UnsupportedCandidateNativeAbiPath("unavailable status byte");
            buffer[n] = *value;
        }
        return {buffer.data(), short_high && offset == 1 && count == 1 ? 0u : count};
    }

    std::span<const std::uint8_t> bytes_after_call(CandidateNativeCallPhase, K, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no opaque phase in FNCLEX fixture");
    }
};

struct Backend final : CandidateNativeFpInstructionBackend {
    E outcome{};
    U calls{};
    std::function<void(const I&, const View&)> action;

    E prepare_instruction(const I& request, const View& before) override {
        ++calls;
        check(request.opcode == Op::Fnclex,
              "only the selected no-wait instruction reaches this backend");
        if (action)
            action(request, before);
        return outcome;
    }
};

I request() {
    I i{};
    i.opcode = Op::Fnclex;
    i.origin.evidence_instruction = 0x4204492Du;
    return i;
}

E clearing(U raw_status) {
    E e{};
    e.completion = CandidateNativeFpCompletion::Advanced;
    e.write_count = 1;
    e.writes[0] = {sw, 0, bits(raw_status)};
    e.detected_x87_causes = std::uint16_t{0};
    e.pending_x87_causes_after = std::uint16_t{0};
    return e;
}

struct Flags {
    U known{}, value{};
    bool operator==(const Flags&) const = default;
};

Flags flag_bits(CandidateNativeConditionState& flags) {
    Flags out{};
    for (U bit : {1u, 4u, 0x10u, 0x40u, 0x80u, 0x800u})
        try {
            out.value |= flags.read(bit);
            out.known |= bit;
        } catch (const UnsupportedCandidateNativeAbiPath&) {
        }
    return out;
}

const std::array<K, 25>& fields() {
    static const std::array<K, 25> list = [] {
        std::array<K, 25> out{};
        U n = 0;
        out[n++] = cw;
        out[n++] = sw;
        out[n++] = {F::X87TagWord, 0};
        for (U v = 0; v < 8; ++v)
            out[n++] = {F::X87PhysicalRegister, std::uint8_t(v)};
        for (U v = 0; v < 8; ++v)
            out[n++] = {F::XmmRegister, std::uint8_t(v)};
        out[n++] = {F::Mxcsr, 0};
        for (F f : {F::X87Opcode, F::X87InstructionPointer, F::X87InstructionSelector,
                    F::X87DataPointer, F::X87DataSelector})
            out[n++] = {f, 0};
        return out;
    }();
    return list;
}

U width(K key) {
    if (key.field == F::X87PhysicalRegister)
        return 10;
    if (key.field == F::XmmRegister)
        return 16;
    if (key.field == F::Mxcsr || key.field == F::X87InstructionPointer ||
        key.field == F::X87DataPointer)
        return 4;
    return 2;
}

struct Case {
    Inputs inputs;
    CandidateNativeFpState fp;
    CandidateNativeConditionState flags;
    Backend backend;

    explicit Case(W identity = 7301) : fp(inputs, identity), flags(identity) {
        flags.apply({0x41u, 0x40u, 0});
        backend.outcome = clearing(0x5A00u);
    }

    void set(K key, const B& value) { fp.write_field(key, 0, bytes(value)); }

    void seed_all(U status = 0x9FE1u) {
        for (K key : fields()) {
            B value{};
            value.size = std::uint8_t(width(key));
            for (U n = 0; n < value.size; ++n)
                value.bytes[n] = std::uint8_t(0x21u + U(key.field) * 3u + key.index + n);
            if (key == sw)
                value = bits(status);
            set(key, value);
        }
    }

    std::array<B, 25> snapshot() {
        std::array<B, 25> out{};
        for (U n = 0; n < out.size(); ++n)
            out[n] = fp.read_field(fields()[n], 0, width(fields()[n]));
        return out;
    }

    void unchanged(const std::array<B, 25>& before) {
        for (U n = 0; n < before.size(); ++n)
            check(same(fp.read_field(fields()[n], 0, width(fields()[n])), before[n]),
                  "rejected packet commits no partial FP field change");
    }

    void only_high() {
        check(
            inputs.reads == std::vector<Read>{{sw, 1, 1}},
            "only retained SW high byte is acquired; no low SW, CW, tag, raw, XMM or environment input");
    }

    void sparse_commit(U status, const I& instruction = request()) {
        backend.outcome = clearing(status);
        const auto flags_before = flag_bits(flags);
        auto ticket = fp.prepare_instruction(instruction, backend, flags);
        check(ticket.completion() == CandidateNativeFpCompletion::Advanced &&
                  ticket.writeback() == CandidateNativeFpWriteback::None &&
                  ticket.result_destination() == CandidateNativeFpResultDestination::None &&
                  !ticket.delivery(),
              "FNCLEX advances with no external result or exception delivery");
        only_high();
        fp.commit_instruction(ticket, flags);
        check(number(fp.read_field(sw, 0, 2)) == status,
              "one supplied admissible raw SW outcome commits exactly");
        check(flag_bits(flags) == flags_before,
              "all known and unknown integer-condition metadata is retained");
        check(backend.calls == 1, "one software instruction backend call");
    }
};

void admitted_outcomes() {
    // Independent literal field placements, not a reconstruction of a numerical backend.
    constexpr std::array<U, 8> tops{0x0000u, 0x0800u, 0x1000u, 0x1800u,
                                    0x2000u, 0x2800u, 0x3000u, 0x3800u};
    constexpr std::array<U, 16> conditions{0x0000u, 0x0100u, 0x0200u, 0x0300u, 0x0400u, 0x0500u,
                                           0x0600u, 0x0700u, 0x4000u, 0x4100u, 0x4200u, 0x4300u,
                                           0x4400u, 0x4500u, 0x4600u, 0x4700u};
    for (U top : tops)
        for (U pattern : conditions) {
            Case c;
            c.inputs.high = std::uint8_t(0x80u | (top >> 8) | ((pattern ^ 0x4700u) >> 8));
            c.sparse_commit(top | pattern);
        }
    for (U pattern : conditions) {
        Case c;
        c.inputs.high = std::uint8_t(0x80u | 0x38u | (pattern >> 8));
        c.sparse_commit(0x3800u | pattern);
    }
    // Every low flag combination, both B choices and no available masks. No waiting path is admissible.
    for (U low = 0; low < 256; ++low)
        for (U busy : {0u, 0x80u}) {
            Case c;
            c.inputs.low = std::uint8_t(low);
            c.inputs.high = std::uint8_t(0x1Bu | busy);
            c.sparse_commit(0x5A00u);
        }
    {
        Case c;
        c.flags.apply({All, 0x895u, 0});
        c.sparse_commit(0x5A00u);
    }
    {
        Case c(7302);
        CandidateNativeConditionState unknown(7302);
        Backend backend;
        backend.outcome = clearing(0x5A00u);
        auto prepared = c.fp.prepare_instruction(request(), backend, unknown);
        c.only_high();
        c.fp.commit_instruction(prepared, unknown);
        check(flag_bits(unknown) == Flags{},
              "instruction does not define previously unavailable integer conditions");
    }
    {
        Case c;
        I i = request();
        i.origin.virtual_instruction = 0x77001234u;
        i.origin.code_selector = std::uint16_t{0x33};
        i.origin.memory_token = 0x11223344u;
        i.origin.data_selector = std::uint16_t{0x53};
        i.origin.x87_opcode = std::uint16_t{0x3E2};
        c.sparse_commit(0x5A00u, i);
        for (K key : fields())
            if (key != sw)
                rejected(
                    [&] { (void)c.fp.read_field(key, 0, width(key)); },
                    "unrelated fields remain unavailable rather than receiving invented state or origin metadata");
    }
}

void preserved_fields() {
    Case c;
    c.seed_all();
    const auto before = c.snapshot();
    const auto old_flags = flag_bits(c.flags);
    auto prepared = c.fp.prepare_instruction(request(), c.backend, c.flags);
    check(c.inputs.reads.empty(), "known retained high-byte metadata needs no provider input");
    c.unchanged(before);
    c.fp.commit_instruction(prepared, c.flags);
    for (U n = 0; n < before.size(); ++n)
        check(
            same(c.fp.read_field(fields()[n], 0, width(fields()[n])),
                 fields()[n] == sw ? bits(0x5A00u) : before[n]),
            "only status changes; all24 other FP/control/tag/raw/XMM/MXCSR/environment fields retain exact raw bytes");
    check(flag_bits(c.flags) == old_flags,
          "condition knowledge/value unchanged with full retained FP state");
}

void invalid_requests() {
    std::vector<I> bad;
    {
        auto i = request();
        i.xmm_destination = 1;
        bad.push_back(i);
    }
    {
        auto i = request();
        i.xmm_source = 1;
        bad.push_back(i);
    }
    {
        auto i = request();
        i.logical_st_index = 1;
        bad.push_back(i);
    }
    for (auto kind :
         {CandidateNativeFpOperandKind::XmmRegister, CandidateNativeFpOperandKind::CapturedMemory,
          CandidateNativeFpOperandKind::CapturedSigned32}) {
        auto i = request();
        i.operand_kind = kind;
        bad.push_back(i);
    }
    {
        auto i = request();
        i.captured_operand = bits(0, 1);
        bad.push_back(i);
    }
    {
        auto i = request();
        i.x87_compare_status_profile =
            CandidateNativeFpX87CompareStatusProfile::ObservedAmdFamily26Model68Stepping0MicrosoftHv;
        bad.push_back(i);
    }
    for (const I& i : bad) {
        Case c;
        c.seed_all();
        const auto before = c.snapshot();
        const auto old_flags = flag_bits(c.flags);
        rejected([&] { (void)c.fp.prepare_instruction(i, c.backend, c.flags); },
                 "noncanonical FNCLEX request rejects before backend execution");
        check(c.backend.calls == 0 && c.inputs.reads.empty(),
              "bad request acquires no backend effect or FP input");
        c.unchanged(before);
        check(flag_bits(c.flags) == old_flags, "bad request changes no integer conditions");
    }
}

void reject_packet(const E& packet, const char* reason) {
    Case c;
    c.seed_all();
    const auto before = c.snapshot();
    const auto old_flags = flag_bits(c.flags);
    c.backend.outcome = packet;
    rejected([&] { (void)c.fp.prepare_instruction(request(), c.backend, c.flags); }, reason);
    check(c.backend.calls == 1 && c.inputs.reads.empty(),
          "bad packet changes no input acquisition beyond known retained state");
    c.unchanged(before);
    check(flag_bits(c.flags) == old_flags,
          "invalid instruction effect never partially commits condition metadata");
}

void malformed_effects() {
    for (U bit : {1u, 2u, 4u, 8u, 0x10u, 0x20u, 0x40u, 0x80u, 0x8000u})
        reject_packet(clearing(0x5A00u | bit),
                      "every architecturally cleared status bit must be clear");
    for (U bit : {0x0800u, 0x1000u, 0x2000u})
        reject_packet(clearing(0x5A00u ^ bit),
                      "each TOP bit must retain the supplied before-state value");
    for (auto completion :
         {CandidateNativeFpCompletion::Unspecified, CandidateNativeFpCompletion::ExceptionDelivered}) {
        auto e = clearing(0x5A00u);
        e.completion = completion;
        reject_packet(e, "FNCLEX does not wait or invent a delivered x87 exception");
    }
    for (auto writeback :
         {CandidateNativeFpWriteback::Produced, CandidateNativeFpWriteback::Suppressed}) {
        auto e = clearing(0x5A00u);
        e.writeback = writeback;
        if (writeback == CandidateNativeFpWriteback::Produced) {
            e.result_destination = CandidateNativeFpResultDestination::MemoryOperand;
            e.result = bits(0x5A00u);
        }
        reject_packet(e, "no external produced or suppressed result belongs to FNCLEX");
    }
    for (auto destination :
         {CandidateNativeFpResultDestination::MemoryOperand, CandidateNativeFpResultDestination::LowAx,
          CandidateNativeFpResultDestination::FullGp32}) {
        auto e = clearing(0x5A00u);
        e.result_destination = destination;
        reject_packet(e, "FNCLEX has no memory or GP result destination");
    }
    {
        auto e = clearing(0x5A00u);
        e.result = bits(0, 1);
        reject_packet(e, "no unused external result extent may be smuggled into the packet");
    }
    {
        auto e = clearing(0x5A00u);
        e.write_count = 0;
        reject_packet(e, "a complete SW write is required");
    }
    {
        auto e = clearing(0x5A00u);
        e.write_count = 2;
        e.writes[1] = e.writes[0];
        reject_packet(e, "duplicate status writes cannot replace the single exact delta");
    }
    for (U extent : {1u, 3u}) {
        auto e = clearing(0x5A00u);
        e.writes[0].captured = bits(0, extent);
        reject_packet(e, "status publication must have full2byte extent");
    }
    {
        auto e = clearing(0x5A00u);
        e.writes[0].offset = 1;
        reject_packet(e, "the status write starts at offset zero");
    }
    {
        auto e = clearing(0x5A00u);
        e.writes[0].field.index = 1;
        reject_packet(e, "status field index is exactly zero");
    }
    for (K key : fields())
        if (key != sw) {
            auto e = clearing(0x5A00u);
            e.write_count = 2;
            B value{};
            value.size = std::uint8_t(width(key));
            e.writes[1] = {key, 0, value};
            reject_packet(
                e,
                "no extra control/tag/raw/XMM/MXCSR/environment write belongs to this control instruction");
        }
    for (K key : std::array<K, 5>{{{F::X87Opcode, 0},
                                   {F::X87InstructionPointer, 0},
                                   {F::X87InstructionSelector, 0},
                                   {F::X87DataPointer, 0},
                                   {F::X87DataSelector, 0}}}) {
        auto e = clearing(0x5A00u);
        e.unbound_environment_count = 1;
        e.unbound_environment_fields[0] = key;
        reject_packet(e, "FNCLEX does not unbind any computational environment field");
    }
    for (CandidateNativeConditionWrites delta :
         std::array<CandidateNativeConditionWrites, 4>{{{1, 1, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}) {
        auto e = clearing(0x5A00u);
        e.conditions = delta;
        reject_packet(e, "integer condition masks and even an unmasked value field must all be zero");
    }
    {
        auto e = clearing(0x5A00u);
        e.detected_x87_causes.reset();
        reject_packet(e, "zero detected-cause audit is explicit");
    }
    {
        auto e = clearing(0x5A00u);
        e.pending_x87_causes_after.reset();
        reject_packet(e, "zero pending-cause audit is explicit");
    }
    for (U bit : {1u, 2u, 4u, 8u, 0x10u, 0x20u, 0x8000u})
        for (bool detected : {false, true}) {
            auto e = clearing(0x5A00u);
            if (detected)
                e.detected_x87_causes = std::uint16_t(bit);
            else
                e.pending_x87_causes_after = std::uint16_t(bit);
            reject_packet(e, "no new detected or residual pending cause is permitted");
        }
    for (U vector : {7u, 16u}) {
        auto e = clearing(0x5A00u);
        CandidateNativeFpDelivery delivery{};
        delivery.native_vector = vector;
        e.delivery = delivery;
        reject_packet(
            e, "neither abstract x87 delivery nor OSdevice faults are synthesized as FNCLEX effects");
    }
}

void missing_and_stale() {
    for (bool short_reply : {false, true}) {
        Case c;
        c.inputs.high.reset();
        if (short_reply) {
            c.inputs.high = std::uint8_t{0x9F};
            c.inputs.short_high = true;
        }
        rejected([&] { (void)c.fp.prepare_instruction(request(), c.backend, c.flags); },
                 "missing or short retained high status byte rejects at consumption");
        c.only_high();
        check(c.backend.calls == 1,
              "required TOP validation happens on the returned single-instruction packet");
        check(flag_bits(c.flags) == Flags{0x41u, 0x40u}, "input failure commits no conditions");
    }
    for (bool mutate_flags : {false, true}) {
        Case c;
        c.seed_all();
        const auto before = c.snapshot();
        auto ticket = c.fp.prepare_instruction(request(), c.backend, c.flags);
        if (mutate_flags)
            c.flags.apply({1, 1, 0});
        else
            c.set(cw, bits(0x0040u));
        rejected([&] { (void)ticket.completion(); },
                 "joint state mutation invalidates the prepared ticket accessors");
        rejected([&] { c.fp.commit_instruction(ticket, c.flags); },
                 "stale ticket cannot publish the clearing result");
        for (U n = 0; n < before.size(); ++n)
            check(same(c.fp.read_field(fields()[n], 0, width(fields()[n])),
                       !mutate_flags && fields()[n] == cw ? bits(0x0040u) : before[n]),
                  "stale rejection retains only the explicit current source mutation");
    }
    for (bool mutate_flags : {false, true}) {
        Case c;
        bool reached = false;
        c.inputs.action = [&](K key, U offset, U count) {
            check(key == sw && offset == 1 && count == 1,
                  "callback is only the actual sparse high-byte acquisition");
            if (!reached) {
                reached = true;
                if (mutate_flags)
                    c.flags.apply({1, 1, 0});
                else
                    c.set(cw, bits(0x1234u));
            }
        };
        rejected(
            [&] { (void)c.fp.prepare_instruction(request(), c.backend, c.flags); },
            "provider reentry during retained input cannot validate against a different generation");
        check(reached, "the declared reentrant input was actually acquired");
        c.only_high();
        c.inputs.action = {};
        rejected([&] { (void)c.fp.read_field(sw, 0, 1); },
                 "rejected sparse preparation does not fabricate the missing low status byte");
        if (!mutate_flags)
            check(number(c.fp.read_field(cw, 0, 2)) == 0x1234u,
                  "reentry rejection does not roll back an explicit current CW write");
        else
            check(c.flags.read(1) == 1,
                  "reentry rejection does not roll back explicit current integer flags");
    }
    {
        Case c;
        c.backend.action = [&](const I&, const View& before) {
            c.set(sw, bits(0xE0FFu));
            check(number(before.read_field(sw, 1, 1)) == 0x9Fu,
                  "backend retained view keeps original high status despite live source overwrite");
        };
        rejected(
            [&] { (void)c.fp.prepare_instruction(request(), c.backend, c.flags); },
            "backend mutation leaves the returned ticket stale rather than rebinding its before-state");
        check(number(c.fp.read_field(sw, 0, 2)) == 0xE0FFu,
              "only the explicit source overwrite survives backend rejection");
    }
}

void lifetime_and_foreign() {
    {
        Inputs input;
        CandidateNativeConditionState flags(7310);
        Backend backend;
        backend.outcome = clearing(0x5A00u);
        std::optional<CandidateNativePreparedFpInstruction> ticket;
        {
            CandidateNativeFpState owner(input, 7310);
            ticket.emplace(owner.prepare_instruction(request(), backend, flags));
        }
        rejected([&] { (void)ticket->writeback(); },
                 "prepared FNCLEX effects cannot outlive their FP owner");
    }
    {
        Inputs input;
        CandidateNativeFpState owner(input, 7311);
        Backend backend;
        backend.outcome = clearing(0x5A00u);
        std::optional<CandidateNativePreparedFpInstruction> ticket;
        {
            CandidateNativeConditionState flags(7311);
            ticket.emplace(owner.prepare_instruction(request(), backend, flags));
        }
        rejected([&] { (void)ticket->completion(); },
                 "prepared FNCLEX effects cannot outlive their condition owner");
    }
    {
        Case a(7312), b(7312);
        a.seed_all();
        b.seed_all();
        const auto before_a = a.snapshot(), before_b = b.snapshot();
        auto ticket = a.fp.prepare_instruction(request(), a.backend, a.flags);
        rejected([&] { b.fp.commit_instruction(ticket, b.flags); },
                 "a foreign FP owner cannot commit a valid FNCLEX ticket");
        rejected([&] { a.fp.commit_instruction(ticket, b.flags); },
                 "a foreign condition owner cannot commit a valid FNCLEX ticket");
        a.unchanged(before_a);
        b.unchanged(before_b);
        a.fp.commit_instruction(ticket, a.flags);
        check(number(a.fp.read_field(sw, 0, 2)) == 0x5A00u,
              "foreign attempts do not consume the valid original ticket");
        rejected([&] { a.fp.commit_instruction(ticket, a.flags); },
                 "one clearing instruction cannot commit twice");
    }
}
} // namespace

int main() {
    try {
        stage = "admissible raw outcomes and no-wait sparse inputs";
        admitted_outcomes();
        stage = "unrelated retained fields";
        preserved_fields();
        stage = "canonical request shapes";
        invalid_requests();
        stage = "defined bits and exact effect roles";
        malformed_effects();
        stage = "missing inputs and stale joint state";
        missing_and_stale();
        stage = "ticket lifetime and ownership";
        lifetime_and_foreign();
        std::cout << "FNCLEX software contract: " << checks
                  << " checks passed; all8TOP/16C choices; no native execution\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FNCLEX " << stage << " after " << checks << ": " << error.what() << '\n';
        return 1;
    }
}
