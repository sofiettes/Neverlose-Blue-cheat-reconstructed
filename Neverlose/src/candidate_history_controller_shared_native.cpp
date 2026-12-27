#include "fc/candidate_history_controller_shared_native.hpp"
#include "fc/candidate_entry_collection.hpp"
#include "fc/candidate_entry_state.hpp"
#include "fc/candidate_property_lookup_native.hpp"
#include "fc/wrapper_instruction_operands.hpp"
#include <bit>
#ifndef FC_HISTORY_CONTROLLER_SHARED_NATIVE_TRACE
#define FC_HISTORY_CONTROLLER_SHARED_NATIVE_TRACE(va, cpu, fp, flags) ((void)0)
#endif
namespace fc {
namespace {
class HistoryControllerSource {
    using U = std::uint32_t;
    using W = std::uint64_t;
    using R = CandidateNativeRegister;
    using O = CandidateNativeFpOpcode;
    using F = CandidateNativeFpField;
    using B = CandidateNativeFpBytes;
    CandidateNativeCallBoundary parent;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& flags;
    CandidateHistoryControllerSharedNativeComponents& c;
    U virtual_table{};

    U g(R r) { return cpu.reg(r).read(); }

    void set(R r, U v) { cpu.define_register(r, v); }

    U low(R r) { return cpu.reg(r).read_masked(0xFF); }

    void set_low(R r, U v) { cpu.reg(r).write_masked(0xFF, v); }

    B capture(U a, U n, bool stack = false) {
        const auto b = stack ? cpu.read_stack_bytes(a, n) : cpu.storage().read_bytes(a, n);
        if (b.size() != n)
            throw UnsupportedCandidateNativeAbiPath("time controller short current operand");
        B out{};
        out.size = std::uint8_t(n);
        for (U k = 0; k < n; ++k)
            out.bytes[k] = b[k];
        return out;
    }

    static U decode(const B& b) {
        if (b.size != 4)
            throw UnsupportedCandidateNativeAbiPath("time controller expected DWORD result");
        U v = 0;
        for (U n = 0; n < 4; ++n)
            v |= U(b.bytes[n]) << (n * 8);
        return v;
    }

    U load(U a, U n = 4, bool stack = false) {
        const auto b = capture(a, n, stack);
        U v = 0;
        for (U k = 0; k < n; ++k)
            v |= U(b.bytes[k]) << (k * 8);
        return v;
    }

    void put(U a, U v, U n = 4, bool stack = false) {
        std::array<std::uint8_t, 4> b{};
        for (U k = 0; k < n; ++k)
            b[k] = std::uint8_t(v >> (k * 8));
        if (stack)
            cpu.write_stack_bytes(a, {b.data(), n});
        else
            cpu.storage().write_bytes(a, {b.data(), n});
    }

    void arithmetic(U a, U b, U out, bool addition, U width = 32, U written = 0x8D5, U carry = 0) {
        const U mask = width == 8 ? 0xFFu : 0xFFFFFFFFu, sign = width == 8 ? 0x80u : 0x80000000u;
        a &= mask;
        b &= mask;
        out &= mask;
        const bool cf = addition ? W(a) + b + carry > mask : W(a) < W(b) + carry,
                   of = addition ? ((~(a ^ b) & (a ^ out) & sign) != 0)
                                 : (((a ^ b) & (a ^ out) & sign) != 0);
        flags.apply({written,
                     ((cf ? 1u : 0u) | (of ? 0x800u : 0u) | (out == 0 ? 0x40u : 0u) |
                      ((out & sign) ? 0x80u : 0u) | ((a ^ b ^ out) & 0x10u) |
                      ((std::popcount(out & 0xFFu) % 2 == 0) ? 4u : 0u)) &
                         written,
                     0});
    }

    void logical(U v, U width = 32) {
        v &= width == 8 ? 0xFFu : 0xFFFFFFFFu;
        const U sign = width == 8 ? 0x80u : 0x80000000u;
        flags.apply({0x8C5,
                     (v == 0 ? 0x40u : 0u) | ((v & sign) ? 0x80u : 0u) |
                         ((std::popcount(v & 0xFFu) % 2 == 0) ? 4u : 0u),
                     0x10});
    }

    void adjust(R r, U b, bool addition = true, U written = 0x8D5) {
        const U a = g(r), out = addition ? a + b : a - b;
        set(r, out);
        arithmetic(a, b, out, addition, 32, written);
    }

    void rotate(R r, U count, bool left) {
        count &= 31;
        if (!count)
            return;
        const U v = g(r), out = left ? std::rotl(v, int(count)) : std::rotr(v, int(count));
        set(r, out);
        const U cf = left ? (out & 1u) : (out >> 31);
        if (count == 1) {
            const U of = left ? ((out >> 31) ^ cf) : ((out >> 31) ^ ((out >> 30) & 1));
            flags.apply({0x801, cf | (of << 11), 0});
        } else
            flags.apply({1, cf, 0x800});
    }

    void shift(R r, U count, bool arithmetic_right) {
        count &= 31;
        if (!count)
            return;
        const U a = g(r), out = arithmetic_right
                                    ? std::bit_cast<U>(std::bit_cast<std::int32_t>(a) >> count)
                                    : a >> count;
        set(r, out);
        const U bits = ((a >> (count - 1)) & 1) | (out == 0 ? 0x40u : 0u) |
                       ((out & 0x80000000u) ? 0x80u : 0u) |
                       ((std::popcount(out & 0xFFu) % 2 == 0) ? 4u : 0u);
        flags.apply({count == 1 ? 0x8C5u : 0xC5u,
                     bits | (count == 1 && !arithmetic_right ? (a >> 31) << 11 : 0u),
                     count == 1 ? 0x10u : 0x810u});
    }

    void multiply(R to, U a, U b, bool wide) {
        const auto product =
            std::int64_t(std::bit_cast<std::int32_t>(a)) * std::int64_t(std::bit_cast<std::int32_t>(b));
        const W raw = std::bit_cast<W>(product);
        set(to, U(raw));
        if (wide)
            set(R::Edx, U(raw >> 32));
        const bool overflow = product != std::int64_t(std::bit_cast<std::int32_t>(U(raw)));
        flags.apply({0x801, overflow ? 0x801u : 0u, 0xD4});
    }

    bool equal() { return flags.read(0x40) != 0; }

    bool above() { return flags.read(0x41) == 0; }

    bool less() {
        const U f = flags.read(0x880);
        return bool(f & 0x80) != bool(f & 0x800);
    }

    bool less_equal() {
        const U f = flags.read(0x8C0);
        return (f & 0x40) || bool(f & 0x80) != bool(f & 0x800);
    }

    bool greater() { return !less_equal(); }

    static void aligned(U a) {
        if (a & 15u)
            throw UnsupportedCandidateNativeAbiPath("time controller aligned vector address");
    }

    void zero(U n) {
        std::array<std::uint8_t, 16> b{};
        fp.write_field({F::XmmRegister, std::uint8_t(n)}, 0, b);
    }

    void vector_load(U n, U a, U width, bool stack, bool alignment) {
        if (alignment)
            aligned(a);
        const auto b = capture(a, width, stack);
        std::array<std::uint8_t, 16> out{};
        for (U k = 0; k < width; ++k)
            out[k] = b.bytes[k];
        fp.write_field({F::XmmRegister, std::uint8_t(n)}, 0, out);
    }

    void vector_store(U a, U n, U width, bool stack, bool alignment) {
        if (alignment)
            aligned(a);
        const auto b = fp.read_field({F::XmmRegister, std::uint8_t(n)}, 0, width);
        if (stack)
            cpu.write_stack_bytes(a, {b.bytes.data(), width});
        else
            cpu.storage().write_bytes(a, {b.bytes.data(), width});
    }

    void vector_xor(U n, U a, bool stack) {
        aligned(a);
        const auto memory = capture(a, 16, stack),
                   value = fp.read_field({F::XmmRegister, std::uint8_t(n)}, 0, 16);
        std::array<std::uint8_t, 16> out{};
        for (U k = 0; k < 16; ++k)
            out[k] = value.bytes[k] ^ memory.bytes[k];
        fp.write_field({F::XmmRegister, std::uint8_t(n)}, 0, out);
    }

    void numeric(U site, O opcode, U to, U source, bool memory = false, bool stack = false,
                 bool gp = false) {
        CandidateNativeFpInstruction r{};
        r.opcode = opcode;
        r.xmm_destination = gp ? 0 : std::uint8_t(to);
        r.origin.evidence_instruction = site;
        if (memory) {
            r.operand_kind = CandidateNativeFpOperandKind::CapturedMemory;
            r.origin.memory_token = source;
            r.captured_operand = capture(source, 4, stack);
        } else {
            r.operand_kind = CandidateNativeFpOperandKind::XmmRegister;
            r.xmm_source = std::uint8_t(source);
        }
        auto p = fp.prepare_instruction(r, c.numeric, flags);
        if (p.completion() == CandidateNativeFpCompletion::ExceptionDelivered) {
            fp.commit_instruction(p, flags);
            throw UnsupportedCandidateNativeAbiPath(
                "time controller FP exception delivered; OS continuation unavailable");
        }
        if (gp)
            set(R(to), decode(p.result_bytes()));
        fp.commit_instruction(p, flags);
    }

    void fstp(U site, U a, U index) {
        CandidateNativeFpInstruction r{};
        r.opcode = O::Fstp32;
        r.origin = c.result_stores[index];
        r.origin.evidence_instruction = site;
        r.origin.memory_token = a;
        auto p = fp.prepare_instruction(r, c.numeric, flags);
        if (p.completion() == CandidateNativeFpCompletion::ExceptionDelivered) {
            fp.commit_instruction(p, flags);
            throw UnsupportedCandidateNativeAbiPath(
                "time controller x87 exception delivered; OS continuation unavailable");
        }
        const auto b = p.result_bytes();
        if (b.size != 4)
            throw UnsupportedCandidateNativeAbiPath("time controller FSTP result extent");
        cpu.write_stack_bytes(a, {b.bytes.data(), 4});
        fp.commit_instruction(p, flags);
    }
    enum class Child { Resource, Property, Predicate, Tick, Header, Footer, Atexit, Float, Cvar };

    void invoke(U site, Child which, U size = 5) {
        const auto call = cpu.begin_call(site, size);
        if (which == Child::Resource) {
            query_candidate_actor_resource_with_abi_baseline_ordinary(call, cpu, fp, flags, c.resource);
            return;
        }
        if (which == Child::Property) {
            lookup_property_41b89800_with_abi_ordinary(call, cpu, flags);
            return;
        }
        if (which == Child::Predicate) {
            HistoryControllerSource(call, cpu, fp, flags, c).predicate();
            return;
        }
        if (which == Child::Tick) {
            HistoryControllerSource(call, cpu, fp, flags, c).tick();
            return;
        }
        const U table = virtual_table,
                target = which == Child::Float || which == Child::Cvar ? g(R::Eax) : 0;
        CandidateNativeOpaqueFpCall joint(call, cpu, fp, flags);
        CandidateNativePrimitiveEntry entry(call, cpu);
        const auto& before = joint.context().entry_fp;
        switch (which) {
            case Child::Header:
                c.crt.thread_header_41da7c6a(entry, before);
                break;
            case Child::Footer:
                c.crt.thread_footer_41da7ce4(entry, before);
                break;
            case Child::Atexit:
                c.effects.register_atexit_41da7e9b(entry, before);
                break;
            case Child::Float:
                c.effects.float_virtual30_from_target(entry, before, table, target);
                break;
            case Child::Cvar:
                c.effects.cvar_virtual40_from_target(entry, before, table, target);
                break;
            case Child::Resource:
            case Child::Property:
            case Child::Predicate:
            case Child::Tick:
                break;
        }
        joint.complete();
    }

public:
    HistoryControllerSource(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                            CandidateNativeFpState& fp, CandidateNativeConditionState& flags,
                            CandidateHistoryControllerSharedNativeComponents& c)
        : parent(call), cpu(cpu), fp(fp), flags(flags), c(c) {
        (void)cpu.primitive_context(parent);
        if (g(R::Esp) != parent.entry_esp)
            throw UnsupportedCandidateNativeAbiPath(
                "time controller entry ESP differs from issued CALL");
    }

    void tick() {
#define ROW(va) FC_HISTORY_CONTROLLER_SHARED_NATIVE_TRACE(va, cpu, fp, flags)
        ROW(0x414e20f0u);
        cpu.push_word(g(R::Ebp));
        ROW(0x414e20f1u);
        cpu.reg(R::Ebp) = cpu.reg(R::Esp);
        ROW(0x414e20f3u);
        cpu.push_word(g(R::Ebx));
        ROW(0x414e20f4u);
        cpu.push_word(g(R::Edi));
        ROW(0x414e20f5u);
        cpu.push_word(g(R::Esi));
        ROW(0x414e20f6u);
        {
            const U left = g(R::Esp), right = 0xfffffff0u, out = left & right;
            set(R::Esp, out);
            logical(out, 32);
        }
        ROW(0x414e20f9u);
        {
            const U left = g(R::Esp), right = 0x90u, carry = 0u, out = left - right;
            set(R::Esp, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e20ffu);
        cpu.reg(R::Esi) = cpu.reg(R::Esp);
        ROW(0x414e2101u);
        put(g(R::Esi) + 0x78u, g(R::Ebp), 4, true);
        ROW(0x414e2104u);
        put(g(R::Esi) + 0x7cu, g(R::Esp), 4, true);
        ROW(0x414e2107u);
        put(g(R::Esi) + 0x88u, 0xffffffffu, 4, true);
        ROW(0x414e2111u);
        set(R::Eax, g(R::Esi) + 0x80u);
        ROW(0x414e2117u);
        put(g(R::Esi) + 0x84u, 0x414f2230u, 4, true);
        ROW(0x414e2121u);
        set(R::Ecx, cpu.exception_chain_head());
        ROW(0x414e2128u);
        put(g(R::Esi) + 0x80u, g(R::Ecx), 4, true);
        ROW(0x414e212eu);
        cpu.define_exception_chain_head(g(R::Eax));
        ROW(0x414e2134u);
        set(R::Edi, load(0x424b1c74u, 4, false));
        ROW(0x414e213au);
        {
            const U left = g(R::Edi), right = load(0x424f4b7cu, 4, false), carry = 0u,
                    out = left + right;
            set(R::Edi, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e2140u);
        set(R::Eax, load(0x4223f428u, 4, false));
        ROW(0x414e2145u);
        set(R::Ecx, load(g(R::Eax) + 0x4d2cu, 4, false));
        ROW(0x414e214bu);
        set(R::Edx, 0x1b4e81b5u);
        ROW(0x414e2150u);
        cpu.reg(R::Eax) = cpu.reg(R::Ecx);
        ROW(0x414e2152u);
        multiply(R::Eax, g(R::Eax), g(R::Edx), true);
        ROW(0x414e2154u);
        cpu.reg(R::Eax) = cpu.reg(R::Edx);
        ROW(0x414e2156u);
        shift(R::Eax, 31u, false);
        ROW(0x414e2159u);
        shift(R::Edx, 4u, true);
        ROW(0x414e215cu);
        {
            const U left = g(R::Edx), right = g(R::Eax), carry = 0u, out = left + right;
            set(R::Edx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e215eu);
        multiply(R::Eax, g(R::Edx), 0x96u, false);
        ROW(0x414e2164u);
        cpu.reg(R::Edx) = cpu.reg(R::Ecx);
        ROW(0x414e2166u);
        {
            const U left = g(R::Edx), right = g(R::Eax), carry = 0u, out = left - right;
            set(R::Edx, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e2168u);
        set(R::Ebx, load(g(R::Ebp) + 0x8u, 4, true));
        ROW(0x414e216bu);
        multiply(R::Eax, g(R::Edx), 0x98u, false);
        ROW(0x414e2171u);
        {
            const U left = load(g(R::Eax) + 0x424f7e98u, 4, false), right = g(R::Ecx), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e2177u);
        if (!equal())
            goto L414E220B;
        ROW(0x414e217du);
        set(R::Ebx, load(g(R::Eax) + 0x424f7e9cu, 4, false));
        ROW(0x414e2183u);
        set(R::Eax, load(0x425073e8u, 4, false));
        ROW(0x414e2188u);
        set(R::Ecx, load(0x42518540u, 4, false));
        ROW(0x414e218eu);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x414e218eu));
        ROW(0x414e2195u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x414e2198u);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 0x8u, 4, false), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e219eu);
        if (greater())
            goto L414E2292;
    L414E21A4:
        ROW(0x414e21a4u);
        set(R::Ecx, load(0x42506cc4u, 4, false));
        ROW(0x414e21aau);
        set(R::Eax, load(g(R::Ecx), 4, false));
        virtual_table = g(R::Eax);
        ROW(0x414e21acu);
        set(R::Eax, load(g(R::Eax) + 0x30u, 4, false));
        ROW(0x414e21afu);
        put(g(R::Esi) + 0x88u, 0xffffffffu, 4, true);
        ROW(0x414e21b9u);
        invoke(0x414e21b9u, Child::Float, 2);
        ROW(0x414e21bbu);
        fstp(0x414e21bbu, g(R::Esi) + 0x70u, 0);
        ROW(0x414e21beu);
        vector_load(0, g(R::Esi) + 0x70u, 4, true, false);
        ROW(0x414e21c3u);
        numeric(0x414e21c3u, O::Mulss, 0, 0x4205aa00u, true, false, false);
        ROW(0x414e21cbu);
        zero(1);
        ROW(0x414e21ceu);
        numeric(0x414e21ceu, O::Maxss, 1, 0, false, false, false);
        ROW(0x414e21d2u);
        numeric(0x414e21d2u, O::Minss, 1, 0x4205a554u, true, false, false);
        ROW(0x414e21dau);
        set(R::Eax, load(0x4223ca04u, 4, false));
        ROW(0x414e21dfu);
        numeric(0x414e21dfu, O::Divss, 1, g(R::Eax) + 0x20u, true, false, false);
        ROW(0x414e21e4u);
        numeric(0x414e21e4u, O::Addss, 1, 0x4205a518u, true, false, false);
        ROW(0x414e21ecu);
        numeric(0x414e21ecu, O::Cvttss2si, U(R::Ecx), 1, false, false, true);
        ROW(0x414e21f0u);
        set(R::Eax, g(R::Edi) + g(R::Ecx));
        ROW(0x414e21f3u);
        {
            const U left = g(R::Ecx), right = g(R::Eax), carry = 0u, out = left + right;
            set(R::Ecx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e21f5u);
        set(R::Edx, load(g(R::Ebp) + 0x8u, 4, true));
        ROW(0x414e21f8u);
        {
            const U left = g(R::Eax), right = g(R::Edx), carry = 0u, out = left - right;
            set(R::Eax, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e21fau);
        {
            const U left = g(R::Edx), right = g(R::Ebx), carry = 0u, out = left + right;
            set(R::Edx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e21fcu);
        adjust(R::Eax, 1u, true, 0x8D4);
        ROW(0x414e21fdu);
        {
            const U left = g(R::Edx), right = g(R::Ecx), carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e21ffu);
        if (greater())
            cpu.reg(R::Ebx) = cpu.reg(R::Eax);
        ROW(0x414e2202u);
        {
            const U left = g(R::Edx), right = g(R::Edi), carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e2204u);
        if (less())
            cpu.reg(R::Ebx) = cpu.reg(R::Eax);
        ROW(0x414e2207u);
        cpu.reg(R::Edi) = cpu.reg(R::Ebx);
        ROW(0x414e2209u);
        goto L414E227C;
    L414E220B:
        ROW(0x414e220bu);
        set(R::Eax, load(0x425073e8u, 4, false));
        ROW(0x414e2210u);
        set(R::Ecx, load(0x42518540u, 4, false));
        ROW(0x414e2216u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x414e2216u));
        ROW(0x414e221du);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x414e2220u);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 0x8u, 4, false), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e2226u);
        if (greater())
            goto L414E2482;
    L414E222C:
        ROW(0x414e222cu);
        set(R::Ecx, load(0x42506cc4u, 4, false));
        ROW(0x414e2232u);
        set(R::Eax, load(g(R::Ecx), 4, false));
        virtual_table = g(R::Eax);
        ROW(0x414e2234u);
        set(R::Eax, load(g(R::Eax) + 0x30u, 4, false));
        ROW(0x414e2237u);
        put(g(R::Esi) + 0x88u, 0xffffffffu, 4, true);
        ROW(0x414e2241u);
        invoke(0x414e2241u, Child::Float, 2);
        ROW(0x414e2243u);
        fstp(0x414e2243u, g(R::Esi) + 0x74u, 1);
        ROW(0x414e2246u);
        vector_load(0, g(R::Esi) + 0x74u, 4, true, false);
        ROW(0x414e224bu);
        numeric(0x414e224bu, O::Mulss, 0, 0x4205aa00u, true, false, false);
        ROW(0x414e2253u);
        zero(1);
        ROW(0x414e2256u);
        numeric(0x414e2256u, O::Maxss, 1, 0, false, false, false);
        ROW(0x414e225au);
        numeric(0x414e225au, O::Minss, 1, 0x4205a554u, true, false, false);
        ROW(0x414e2262u);
        set(R::Eax, load(0x4223ca04u, 4, false));
        ROW(0x414e2267u);
        numeric(0x414e2267u, O::Divss, 1, g(R::Eax) + 0x20u, true, false, false);
        ROW(0x414e226cu);
        numeric(0x414e226cu, O::Addss, 1, 0x4205a518u, true, false, false);
        ROW(0x414e2274u);
        numeric(0x414e2274u, O::Cvttss2si, U(R::Eax), 1, false, false, true);
        ROW(0x414e2278u);
        {
            const U left = g(R::Edi), right = g(R::Ebx), carry = 0u, out = left - right;
            set(R::Edi, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e227au);
        {
            const U left = g(R::Edi), right = g(R::Eax), carry = 0u, out = left + right;
            set(R::Edi, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
    L414E227C:
        ROW(0x414e227cu);
        set(R::Eax, load(g(R::Esi) + 0x80u, 4, true));
        ROW(0x414e2282u);
        cpu.define_exception_chain_head(g(R::Eax));
        ROW(0x414e2288u);
        cpu.reg(R::Eax) = cpu.reg(R::Edi);
        ROW(0x414e228au);
        set(R::Esp, g(R::Ebp) + 0xfffffff4u);
        ROW(0x414e228du);
        set(R::Esi, cpu.pop_word());
        ROW(0x414e228eu);
        set(R::Edi, cpu.pop_word());
        ROW(0x414e228fu);
        set(R::Ebx, cpu.pop_word());
        ROW(0x414e2290u);
        set(R::Ebp, cpu.pop_word());
        ROW(0x414e2291u);
        cpu.return_from_closed(parent.return_eip, 0);
        return;
    L414E2292:
        ROW(0x414e2292u);
        cpu.push_word(0x425073e8u);
        ROW(0x414e2297u);
        invoke(0x414e2297u, Child::Header, 5);
        ROW(0x414e229cu);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e229fu);
        {
            const U left = load(0x425073e8u, 4, false), right = 0xffffffffu, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e22a6u);
        if (!equal())
            goto L414E21A4;
        ROW(0x414e22acu);
        put(g(R::Esi) + 0x6cu, g(R::Ebx), 4, true);
        ROW(0x414e22afu);
        put(g(R::Esi) + 0x3cu, g(R::Edi), 4, true);
        ROW(0x414e22b2u);
        set(R::Eax, c.common.peb_object());
        ROW(0x414e22b8u);
        set(R::Ecx, load(g(R::Eax) + 0xa8u, 4, false));
        ROW(0x414e22beu);
        {
            const U left = g(R::Ecx), right = load(g(R::Eax) + 0xa4u, 4, false), carry = 0u,
                    out = left + right;
            set(R::Ecx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e22c4u);
        {
            const U left = g(R::Ecx), right = load(g(R::Eax) + 0xb8u, 4, false), carry = 0u,
                    out = left + right;
            set(R::Ecx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e22cau);
        {
            const U left = g(R::Ecx), right = load(g(R::Eax) + 0xbcu, 4, false), carry = 0u,
                    out = left + right;
            set(R::Ecx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e22d0u);
        {
            const U left = g(R::Ecx), right = load(g(R::Eax) + 0x64u, 4, false), carry = 0u,
                    out = left + right;
            set(R::Ecx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e22d3u);
        set(R::Eax, 0xd0d7b3f9u);
        ROW(0x414e22d8u);
        rotate(R::Eax, 3u, false);
        ROW(0x414e22dbu);
        rotate(R::Eax, 23u, false);
        ROW(0x414e22deu);
        {
            const U left = g(R::Eax), right = 0xc8b4429u, carry = 0u, out = left + right;
            set(R::Eax, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e22e3u);
        rotate(R::Eax, 24u, false);
        ROW(0x414e22e6u);
        {
            const U left = g(R::Eax), right = 0x60821cu, carry = 0u, out = left - right;
            set(R::Eax, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e22ebu);
        {
            const U left = g(R::Eax), right = 0x77e21926u, carry = 0u, out = left - right;
            set(R::Eax, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e22f0u);
        rotate(R::Eax, 4u, false);
        ROW(0x414e22f3u); /* architectural NOP */
        ROW(0x414e22f4u); /* architectural NOP */
        ROW(0x414e22f5u); /* architectural NOP */
        ROW(0x414e22f6u);
        put(g(R::Esi) + 0x10u, g(R::Eax), 4, true);
        ROW(0x414e22f9u);
        {
            const U left = load(g(R::Esi) + 0x10u, 4, true), right = g(R::Ecx), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e22fcu);
        if (equal())
            goto L414E232D;
        throw UnsupportedCandidateNativeAbiPath("time controller reached an opaque guard alternative");
    L414E232D:
        ROW(0x414e232du);
        set(R::Eax, c.operands.instruction_operand_word(0x414e232eu));
        ROW(0x414e2332u); /* architectural NOP */
        ROW(0x414e2333u); /* architectural NOP */
        ROW(0x414e2334u); /* architectural NOP */
        ROW(0x414e2335u); /* architectural NOP */
        ROW(0x414e2336u); /* architectural NOP */
        ROW(0x414e2337u); /* architectural NOP */
        ROW(0x414e2338u); /* architectural NOP */
        ROW(0x414e2339u); /* architectural NOP */
        ROW(0x414e233au); /* architectural NOP */
        ROW(0x414e233bu); /* architectural NOP */
        ROW(0x414e233cu); /* architectural NOP */
        ROW(0x414e233du); /* architectural NOP */
        ROW(0x414e233eu); /* architectural NOP */
        ROW(0x414e233fu); /* architectural NOP */
        ROW(0x414e2340u); /* architectural NOP */
        ROW(0x414e2341u); /* architectural NOP */
        ROW(0x414e2342u);
        rotate(R::Ebx, 32u, false);
        ROW(0x414e2345u); /* architectural NOP */
        ROW(0x414e2346u); /* architectural NOP */
        ROW(0x414e2347u); /* architectural NOP */
        ROW(0x414e2348u); /* architectural NOP */
        ROW(0x414e2349u); /* architectural NOP */
        ROW(0x414e234au); /* architectural NOP */
        ROW(0x414e234bu); /* architectural NOP */
        ROW(0x414e234cu); /* architectural NOP */
        ROW(0x414e234du); /* architectural NOP */
        ROW(0x414e234eu); /* architectural NOP */
        ROW(0x414e234fu); /* architectural NOP */
        ROW(0x414e2350u);
        put(g(R::Esi) + 0x10u, g(R::Eax), 4, true);
        ROW(0x414e2353u);
        set(R::Ecx, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e2356u);
        put(g(R::Esi) + 0x14u, 0x9836e84au, 4, true);
        ROW(0x414e235du);
        put(g(R::Esi) + 0x10u, 0x6742b04u, 4, true);
        ROW(0x414e2364u);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e2367u);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e236au);
        put(g(R::Esi) + 0x44u, g(R::Edx), 4, true);
        ROW(0x414e236du);
        put(g(R::Esi) + 0x40u, g(R::Eax), 4, true);
        ROW(0x414e2370u);
        put(g(R::Esi) + 0x14u, 0xf6aa5bb2u, 4, true);
        ROW(0x414e2377u);
        put(g(R::Esi) + 0x10u, 0x58267fb7u, 4, true);
        ROW(0x414e237eu);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e2381u);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e2384u);
        put(g(R::Esi) + 0x4cu, g(R::Edx), 4, true);
        ROW(0x414e2387u);
        put(g(R::Esi) + 0x48u, g(R::Eax), 4, true);
        ROW(0x414e238au);
        put(g(R::Esi) + 0x14u, 0x4498bd57u, 4, true);
        ROW(0x414e2391u);
        put(g(R::Esi) + 0x10u, 0xbeb400a6u, 4, true);
        ROW(0x414e2398u);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e239bu);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e239eu);
        put(g(R::Esi) + 0x54u, g(R::Edx), 4, true);
        ROW(0x414e23a1u);
        put(g(R::Esi) + 0x50u, g(R::Eax), 4, true);
        ROW(0x414e23a4u);
        put(g(R::Esi) + 0x14u, 0xe769d15u, 4, true);
        ROW(0x414e23abu);
        put(g(R::Esi) + 0x10u, 0x5b79ae16u, 4, true);
        ROW(0x414e23b2u);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e23b5u);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e23b8u);
        put(g(R::Esi) + 0x5cu, g(R::Edx), 4, true);
        ROW(0x414e23bbu);
        put(g(R::Esi) + 0x58u, g(R::Eax), 4, true);
        ROW(0x414e23beu);
        put(g(R::Esi) + 0x14u, 0xf3558726u, 4, true);
        ROW(0x414e23c5u);
        put(g(R::Esi) + 0x10u, 0x652b5d77u, 4, true);
        ROW(0x414e23ccu);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e23cfu);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e23d2u);
        put(g(R::Esi) + 0x14u, g(R::Edx), 4, true);
        ROW(0x414e23d5u);
        put(g(R::Esi) + 0x10u, g(R::Eax), 4, true);
        ROW(0x414e23d8u);
        put(g(R::Esi) + 0xcu, 0x9fde38d7u, 4, true);
        ROW(0x414e23dfu);
        put(g(R::Esi) + 0x8u, 0x2a5410d4u, 4, true);
        ROW(0x414e23e6u);
        set(R::Eax, load(g(R::Esi) + 0x8u, 4, true));
        ROW(0x414e23e9u);
        set(R::Edx, load(g(R::Esi) + 0xcu, 4, true));
        ROW(0x414e23ecu);
        put(g(R::Esi) + 0x1cu, g(R::Edx), 4, true);
        ROW(0x414e23efu);
        put(g(R::Esi) + 0x18u, g(R::Eax), 4, true);
        ROW(0x414e23f2u);
        put(g(R::Esi) + 0xcu, 0x37fbd824u, 4, true);
        ROW(0x414e23f9u);
        put(g(R::Esi) + 0x8u, 0xd3eb6ec9u, 4, true);
        ROW(0x414e2400u);
        set(R::Eax, load(g(R::Esi) + 0x8u, 4, true));
        ROW(0x414e2403u);
        set(R::Edx, load(g(R::Esi) + 0xcu, 4, true));
        ROW(0x414e2406u);
        put(g(R::Esi) + 0x24u, g(R::Edx), 4, true);
        ROW(0x414e2409u);
        put(g(R::Esi) + 0x20u, g(R::Eax), 4, true);
        ROW(0x414e240cu);
        put(g(R::Esi) + 0xcu, 0xe769d15u, 4, true);
        ROW(0x414e2413u);
        put(g(R::Esi) + 0x8u, 0x5b79ae16u, 4, true);
        ROW(0x414e241au);
        set(R::Eax, load(g(R::Esi) + 0x8u, 4, true));
        ROW(0x414e241du);
        set(R::Edx, load(g(R::Esi) + 0xcu, 4, true));
        ROW(0x414e2420u);
        put(g(R::Esi) + 0x2cu, g(R::Edx), 4, true);
        ROW(0x414e2423u);
        put(g(R::Esi) + 0x28u, g(R::Eax), 4, true);
        ROW(0x414e2426u);
        set(R::Eax, g(R::Esi) + 0x10u);
        ROW(0x414e2429u);
        put(g(R::Esi) + 0x8u, g(R::Eax), 4, true);
        ROW(0x414e242cu);
        put(g(R::Esi) + 0xcu, 0x0u, 4, true);
        ROW(0x414e2433u);
        set(R::Eax, load(g(R::Esi) + 0x8u, 4, true));
        ROW(0x414e2436u);
        set(R::Edx, load(g(R::Esi) + 0xcu, 4, true));
        ROW(0x414e2439u);
        vector_load(0, g(R::Esi) + 0x40u, 16, true, true);
        ROW(0x414e243du);
        vector_xor(0, g(R::Eax), false);
        ROW(0x414e2440u);
        vector_store(g(R::Esi) + 0x40u, 0, 16, true, true);
        ROW(0x414e2444u);
        vector_load(0, g(R::Esi) + 0x50u, 16, true, true);
        ROW(0x414e2448u);
        vector_xor(0, g(R::Eax) + 0x10u, false);
        ROW(0x414e244cu);
        vector_store(g(R::Esi) + 0x50u, 0, 16, true, true);
        ROW(0x414e2450u);
        set(R::Eax, load(g(R::Ecx), 4, false));
        virtual_table = g(R::Eax);
        ROW(0x414e2452u);
        set(R::Eax, load(g(R::Eax) + 0x40u, 4, false));
        ROW(0x414e2455u);
        put(g(R::Esi) + 0x88u, 0x1u, 4, true);
        ROW(0x414e245fu);
        set(R::Edx, g(R::Esi) + 0x40u);
        ROW(0x414e2462u);
        cpu.push_word(g(R::Edx));
        ROW(0x414e2463u);
        invoke(0x414e2463u, Child::Cvar, 2);
        ROW(0x414e2465u);
        put(0x42506cc4u, g(R::Eax), 4, false);
        ROW(0x414e246au);
        cpu.push_word(0x425073e8u);
        ROW(0x414e246fu);
        invoke(0x414e246fu, Child::Footer, 5);
        ROW(0x414e2474u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e2477u);
        set(R::Edi, load(g(R::Esi) + 0x3cu, 4, true));
        ROW(0x414e247au);
        set(R::Ebx, load(g(R::Esi) + 0x6cu, 4, true));
        ROW(0x414e247du);
        goto L414E21A4;
    L414E2482:
        ROW(0x414e2482u);
        cpu.push_word(0x425073e8u);
        ROW(0x414e2487u);
        invoke(0x414e2487u, Child::Header, 5);
        ROW(0x414e248cu);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e248fu);
        {
            const U left = load(0x425073e8u, 4, false), right = 0xffffffffu, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e2496u);
        if (!equal())
            goto L414E222C;
        ROW(0x414e249cu);
        put(g(R::Esi) + 0x3cu, g(R::Edi), 4, true);
        ROW(0x414e249fu);
        set(R::Eax, c.common.peb_object());
        ROW(0x414e24a5u);
        set(R::Ecx, load(g(R::Eax) + 0xa8u, 4, false));
        ROW(0x414e24abu);
        {
            const U left = g(R::Ecx), right = load(g(R::Eax) + 0xa4u, 4, false), carry = 0u,
                    out = left + right;
            set(R::Ecx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e24b1u);
        {
            const U left = g(R::Ecx), right = load(g(R::Eax) + 0xb8u, 4, false), carry = 0u,
                    out = left + right;
            set(R::Ecx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e24b7u);
        {
            const U left = g(R::Ecx), right = load(g(R::Eax) + 0xbcu, 4, false), carry = 0u,
                    out = left + right;
            set(R::Ecx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e24bdu);
        {
            const U left = g(R::Ecx), right = load(g(R::Eax) + 0x64u, 4, false), carry = 0u,
                    out = left + right;
            set(R::Ecx, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e24c0u);
        set(R::Eax, 0x5187a06au);
        ROW(0x414e24c5u);
        rotate(R::Ebx, 32u, false);
        ROW(0x414e24c8u);
        {
            const U left = g(R::Eax), right = 0x4eef8a6fu, carry = 0u, out = left + right;
            set(R::Eax, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e24cdu);
        rotate(R::Edx, 32u, false);
        ROW(0x414e24d0u);
        {
            const U left = g(R::Eax), right = 0x721ae2dbu, carry = 0u, out = left + right;
            set(R::Eax, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e24d5u);
        rotate(R::Ecx, 32u, false);
        ROW(0x414e24d8u);
        {
            const U left = g(R::Eax), right = 0x12920da4u, out = left ^ right;
            set(R::Eax, out);
            logical(out, 32);
        }
        ROW(0x414e24ddu);
        rotate(R::Eax, 1u, true);
        ROW(0x414e24e0u); /* architectural NOP */
        ROW(0x414e24e1u); /* architectural NOP */
        ROW(0x414e24e2u); /* architectural NOP */
        ROW(0x414e24e3u);
        put(g(R::Esi) + 0x10u, g(R::Eax), 4, true);
        ROW(0x414e24e6u);
        {
            const U left = load(g(R::Esi) + 0x10u, 4, true), right = g(R::Ecx), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414e24e9u);
        if (equal())
            goto L414E2518;
        throw UnsupportedCandidateNativeAbiPath("time controller reached an opaque guard alternative");
    L414E2518:
        ROW(0x414e2518u);
        set(R::Eax, c.operands.instruction_operand_word(0x414e2519u));
        ROW(0x414e251du); /* architectural NOP */
        ROW(0x414e251eu); /* architectural NOP */
        ROW(0x414e251fu); /* architectural NOP */
        ROW(0x414e2520u); /* architectural NOP */
        ROW(0x414e2521u); /* architectural NOP */
        ROW(0x414e2522u); /* architectural NOP */
        ROW(0x414e2523u); /* architectural NOP */
        ROW(0x414e2524u); /* architectural NOP */
        ROW(0x414e2525u); /* architectural NOP */
        ROW(0x414e2526u); /* architectural NOP */
        ROW(0x414e2527u); /* architectural NOP */
        ROW(0x414e2528u); /* architectural NOP */
        ROW(0x414e2529u); /* architectural NOP */
        ROW(0x414e252au); /* architectural NOP */
        ROW(0x414e252bu); /* architectural NOP */
        ROW(0x414e252cu); /* architectural NOP */
        ROW(0x414e252du); /* architectural NOP */
        ROW(0x414e252eu); /* architectural NOP */
        ROW(0x414e252fu); /* architectural NOP */
        ROW(0x414e2530u);
        rotate(R::Esi, 32u, false);
        ROW(0x414e2533u); /* architectural NOP */
        ROW(0x414e2534u); /* architectural NOP */
        ROW(0x414e2535u); /* architectural NOP */
        ROW(0x414e2536u); /* architectural NOP */
        ROW(0x414e2537u); /* architectural NOP */
        ROW(0x414e2538u); /* architectural NOP */
        ROW(0x414e2539u); /* architectural NOP */
        ROW(0x414e253au); /* architectural NOP */
        ROW(0x414e253bu);
        put(g(R::Esi) + 0x10u, g(R::Eax), 4, true);
        ROW(0x414e253eu);
        set(R::Ecx, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e2541u);
        put(g(R::Esi) + 0x14u, 0x9836e84au, 4, true);
        ROW(0x414e2548u);
        put(g(R::Esi) + 0x10u, 0x6742b04u, 4, true);
        ROW(0x414e254fu);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e2552u);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e2555u);
        put(g(R::Esi) + 0x44u, g(R::Edx), 4, true);
        ROW(0x414e2558u);
        put(g(R::Esi) + 0x40u, g(R::Eax), 4, true);
        ROW(0x414e255bu);
        put(g(R::Esi) + 0x14u, 0xf6aa5bb2u, 4, true);
        ROW(0x414e2562u);
        put(g(R::Esi) + 0x10u, 0x58267fb7u, 4, true);
        ROW(0x414e2569u);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e256cu);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e256fu);
        put(g(R::Esi) + 0x4cu, g(R::Edx), 4, true);
        ROW(0x414e2572u);
        put(g(R::Esi) + 0x48u, g(R::Eax), 4, true);
        ROW(0x414e2575u);
        put(g(R::Esi) + 0x14u, 0x4498bd57u, 4, true);
        ROW(0x414e257cu);
        put(g(R::Esi) + 0x10u, 0xbeb400a6u, 4, true);
        ROW(0x414e2583u);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e2586u);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e2589u);
        put(g(R::Esi) + 0x54u, g(R::Edx), 4, true);
        ROW(0x414e258cu);
        put(g(R::Esi) + 0x50u, g(R::Eax), 4, true);
        ROW(0x414e258fu);
        put(g(R::Esi) + 0x14u, 0xe769d15u, 4, true);
        ROW(0x414e2596u);
        put(g(R::Esi) + 0x10u, 0x5b79ae16u, 4, true);
        ROW(0x414e259du);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e25a0u);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e25a3u);
        put(g(R::Esi) + 0x5cu, g(R::Edx), 4, true);
        ROW(0x414e25a6u);
        put(g(R::Esi) + 0x58u, g(R::Eax), 4, true);
        ROW(0x414e25a9u);
        put(g(R::Esi) + 0x14u, 0xf3558726u, 4, true);
        ROW(0x414e25b0u);
        put(g(R::Esi) + 0x10u, 0x652b5d77u, 4, true);
        ROW(0x414e25b7u);
        set(R::Eax, load(g(R::Esi) + 0x10u, 4, true));
        ROW(0x414e25bau);
        set(R::Edx, load(g(R::Esi) + 0x14u, 4, true));
        ROW(0x414e25bdu);
        put(g(R::Esi) + 0x14u, g(R::Edx), 4, true);
        ROW(0x414e25c0u);
        put(g(R::Esi) + 0x10u, g(R::Eax), 4, true);
        ROW(0x414e25c3u);
        put(g(R::Esi) + 0xcu, 0x9fde38d7u, 4, true);
        ROW(0x414e25cau);
        put(g(R::Esi) + 0x8u, 0x2a5410d4u, 4, true);
        ROW(0x414e25d1u);
        set(R::Eax, load(g(R::Esi) + 0x8u, 4, true));
        ROW(0x414e25d4u);
        set(R::Edx, load(g(R::Esi) + 0xcu, 4, true));
        ROW(0x414e25d7u);
        put(g(R::Esi) + 0x1cu, g(R::Edx), 4, true);
        ROW(0x414e25dau);
        put(g(R::Esi) + 0x18u, g(R::Eax), 4, true);
        ROW(0x414e25ddu);
        put(g(R::Esi) + 0xcu, 0x37fbd824u, 4, true);
        ROW(0x414e25e4u);
        put(g(R::Esi) + 0x8u, 0xd3eb6ec9u, 4, true);
        ROW(0x414e25ebu);
        set(R::Eax, load(g(R::Esi) + 0x8u, 4, true));
        ROW(0x414e25eeu);
        set(R::Edx, load(g(R::Esi) + 0xcu, 4, true));
        ROW(0x414e25f1u);
        put(g(R::Esi) + 0x24u, g(R::Edx), 4, true);
        ROW(0x414e25f4u);
        put(g(R::Esi) + 0x20u, g(R::Eax), 4, true);
        ROW(0x414e25f7u);
        put(g(R::Esi) + 0xcu, 0xe769d15u, 4, true);
        ROW(0x414e25feu);
        put(g(R::Esi) + 0x8u, 0x5b79ae16u, 4, true);
        ROW(0x414e2605u);
        set(R::Eax, load(g(R::Esi) + 0x8u, 4, true));
        ROW(0x414e2608u);
        set(R::Edx, load(g(R::Esi) + 0xcu, 4, true));
        ROW(0x414e260bu);
        put(g(R::Esi) + 0x2cu, g(R::Edx), 4, true);
        ROW(0x414e260eu);
        put(g(R::Esi) + 0x28u, g(R::Eax), 4, true);
        ROW(0x414e2611u);
        set(R::Eax, g(R::Esi) + 0x10u);
        ROW(0x414e2614u);
        put(g(R::Esi) + 0x8u, g(R::Eax), 4, true);
        ROW(0x414e2617u);
        put(g(R::Esi) + 0xcu, 0x0u, 4, true);
        ROW(0x414e261eu);
        set(R::Eax, load(g(R::Esi) + 0x8u, 4, true));
        ROW(0x414e2621u);
        set(R::Edx, load(g(R::Esi) + 0xcu, 4, true));
        ROW(0x414e2624u);
        vector_load(0, g(R::Esi) + 0x40u, 16, true, true);
        ROW(0x414e2628u);
        vector_xor(0, g(R::Eax), false);
        ROW(0x414e262bu);
        vector_store(g(R::Esi) + 0x40u, 0, 16, true, true);
        ROW(0x414e262fu);
        vector_load(0, g(R::Esi) + 0x50u, 16, true, true);
        ROW(0x414e2633u);
        vector_xor(0, g(R::Eax) + 0x10u, false);
        ROW(0x414e2637u);
        vector_store(g(R::Esi) + 0x50u, 0, 16, true, true);
        ROW(0x414e263bu);
        set(R::Eax, load(g(R::Ecx), 4, false));
        virtual_table = g(R::Eax);
        ROW(0x414e263du);
        set(R::Eax, load(g(R::Eax) + 0x40u, 4, false));
        ROW(0x414e2640u);
        put(g(R::Esi) + 0x88u, 0x0u, 4, true);
        ROW(0x414e264au);
        set(R::Edx, g(R::Esi) + 0x40u);
        ROW(0x414e264du);
        cpu.push_word(g(R::Edx));
        ROW(0x414e264eu);
        invoke(0x414e264eu, Child::Cvar, 2);
        ROW(0x414e2650u);
        put(0x42506cc4u, g(R::Eax), 4, false);
        ROW(0x414e2655u);
        cpu.push_word(0x425073e8u);
        ROW(0x414e265au);
        invoke(0x414e265au, Child::Footer, 5);
        ROW(0x414e265fu);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414e2662u);
        set(R::Edi, load(g(R::Esi) + 0x3cu, 4, true));
        ROW(0x414e2665u);
        set(R::Ebx, load(g(R::Ebp) + 0x8u, 4, true));
        ROW(0x414e2668u);
        goto L414E222C;
#undef ROW
    }

    void predicate() {
#define ROW(va) FC_HISTORY_CONTROLLER_SHARED_NATIVE_TRACE(va, cpu, fp, flags)
        ROW(0x414f2760u);
        cpu.push_word(g(R::Ebp));
        ROW(0x414f2761u);
        cpu.reg(R::Ebp) = cpu.reg(R::Esp);
        ROW(0x414f2763u);
        cpu.push_word(g(R::Ebx));
        ROW(0x414f2764u);
        cpu.push_word(g(R::Edi));
        ROW(0x414f2765u);
        cpu.push_word(g(R::Esi));
        ROW(0x414f2766u);
        {
            const U left = g(R::Esp), right = 0x14u, carry = 0u, out = left - right;
            set(R::Esp, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2769u);
        set(R::Esi, load(g(R::Ebp) + 0x8u, 4, true));
        ROW(0x414f276cu);
        put(g(R::Ebp) + 0xffffffe4u, g(R::Esp), 4, true);
        ROW(0x414f276fu);
        put(g(R::Ebp) + 0xfffffff0u, 0xffffffffu, 4, true);
        ROW(0x414f2776u);
        set(R::Eax, g(R::Ebp) + 0xffffffe8u);
        ROW(0x414f2779u);
        put(g(R::Ebp) + 0xffffffecu, 0x414f2740u, 4, true);
        ROW(0x414f2780u);
        set(R::Ecx, cpu.exception_chain_head());
        ROW(0x414f2787u);
        put(g(R::Ebp) + 0xffffffe8u, g(R::Ecx), 4, true);
        ROW(0x414f278au);
        cpu.define_exception_chain_head(g(R::Eax));
        ROW(0x414f2790u);
        {
            const U left = g(R::Esi), right = g(R::Esi), out = left & right;
            logical(out, 32);
        }
        ROW(0x414f2792u);
        if (equal())
            goto L414F2803;
        ROW(0x414f2794u);
        set(R::Eax, load(0x42518540u, 4, false));
        ROW(0x414f2799u);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x414f2799u));
        ROW(0x414f27a0u);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x414f27a3u);
        set(R::Eax, load(g(R::Eax) + 0x8u, 4, false));
        ROW(0x414f27a9u);
        {
            const U left = load(0x424b03b4u, 4, false), right = g(R::Eax), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f27afu);
        if (greater())
            goto L414F2817;
    L414F27B1:
        ROW(0x414f27b1u);
        set(R::Ecx, load(0x424b0028u, 4, false));
        ROW(0x414f27b7u);
        set(R::Edi, load(g(R::Ecx) + g(R::Esi), 2, false));
        ROW(0x414f27bbu);
        {
            const U left = load(0x42500a04u, 4, false), right = g(R::Eax), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f27c1u);
        if (greater())
            goto L414F28BC;
    L414F27C7:
        ROW(0x414f27c7u);
        set(R::Eax, load(0x425009a8u, 4, false));
        ROW(0x414f27ccu);
        {
            const U left = load(g(R::Eax) + g(R::Esi), 1, false), right = 0x0u, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f27d0u);
        if (equal())
            goto L414F27DE;
        ROW(0x414f27d2u);
        set(R::Eax, 0);
        logical(0, 32);
        ROW(0x414f27d4u);
        {
            const U left = g(R::Edi), right = 0x4u, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f27d7u);
        if (equal())
            goto L414F2805;
        ROW(0x414f27d9u);
        {
            const U left = g(R::Edi), right = 0xau, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f27dcu);
        if (equal())
            goto L414F2805;
    L414F27DE:
        ROW(0x414f27deu);
        put(g(R::Ebp) + 0xfffffff0u, 0xffffffffu, 4, true);
        ROW(0x414f27e5u);
        cpu.reg(R::Ecx) = cpu.reg(R::Esi);
        ROW(0x414f27e7u);
        invoke(0x414f27e7u, Child::Resource, 5);
        ROW(0x414f27ecu);
        {
            const U left = g(R::Eax), right = g(R::Eax), out = left & right;
            logical(out, 32);
        }
        ROW(0x414f27eeu);
        if (equal())
            goto L414F2803;
        ROW(0x414f27f0u);
        set(R::Eax, load(g(R::Eax) + 0xc8u, 4, false));
        ROW(0x414f27f6u);
        {
            const U left = g(R::Eax), right = 0xfffffff9u, carry = 0u, out = left + right;
            set(R::Eax, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f27f9u);
        {
            const U left = g(R::Eax), right = 0xfffffffdu, out = left & right;
            logical(out, 32);
        }
        ROW(0x414f27feu);
        set_low(R::Eax, U(!equal()));
        ROW(0x414f2801u);
        goto L414F2805;
    L414F2803:
        ROW(0x414f2803u);
        set(R::Eax, 0);
        logical(0, 32);
    L414F2805:
        ROW(0x414f2805u);
        set(R::Ecx, load(g(R::Ebp) + 0xffffffe8u, 4, true));
        ROW(0x414f2808u);
        cpu.define_exception_chain_head(g(R::Ecx));
        ROW(0x414f280fu);
        {
            const U left = g(R::Esp), right = 0x14u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2812u);
        set(R::Esi, cpu.pop_word());
        ROW(0x414f2813u);
        set(R::Edi, cpu.pop_word());
        ROW(0x414f2814u);
        set(R::Ebx, cpu.pop_word());
        ROW(0x414f2815u);
        set(R::Ebp, cpu.pop_word());
        ROW(0x414f2816u);
        cpu.return_from_closed(parent.return_eip, 0);
        return;
    L414F2817:
        ROW(0x414f2817u);
        cpu.push_word(0x424b03b4u);
        ROW(0x414f281cu);
        invoke(0x414f281cu, Child::Header, 5);
        ROW(0x414f2821u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2824u);
        {
            const U left = load(0x424b03b4u, 4, false), right = 0xffffffffu, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f282bu);
        set(R::Eax, load(0x42518540u, 4, false));
        ROW(0x414f2830u);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x414f2830u));
        ROW(0x414f2837u);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x414f283au);
        set(R::Eax, load(g(R::Eax) + 0x8u, 4, false));
        ROW(0x414f2840u);
        if (!equal())
            goto L414F27B1;
        ROW(0x414f2846u);
        {
            const U left = load(0x424b1c50u, 4, false), right = g(R::Eax), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f284cu);
        if (greater())
            goto L414F2957;
    L414F2852:
        ROW(0x414f2852u);
        put(g(R::Ebp) + 0xfffffff0u, 0x0u, 4, true);
        ROW(0x414f2859u);
        set(R::Ecx, 0x424f4b04u);
        ROW(0x414f285eu);
        cpu.push_word(0x0u);
        ROW(0x414f2860u);
        cpu.push_word(0xe443550au);
        ROW(0x414f2865u);
        cpu.push_word(0xa6703ee9u);
        ROW(0x414f286au);
        invoke(0x414f286au, Child::Property, 5);
        ROW(0x414f286fu);
        set(R::Ecx, g(R::Eax) + 0xfffedfffu);
        ROW(0x414f2875u);
        {
            const U left = g(R::Ecx), right = 0xfffedefeu, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f287bu);
        if (above())
            goto L414F288D;
        throw UnsupportedCandidateNativeAbiPath("time controller reached an opaque guard alternative");
    L414F288D:
        ROW(0x414f288du);
        put(0x424b0028u, g(R::Eax), 4, false);
        ROW(0x414f2892u);
        cpu.push_word(0x424b03b4u);
        ROW(0x414f2897u);
        invoke(0x414f2897u, Child::Footer, 5);
        ROW(0x414f289cu);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f289fu);
        set(R::Eax, load(0x42518540u, 4, false));
        ROW(0x414f28a4u);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x414f28a4u));
        ROW(0x414f28abu);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x414f28aeu);
        set(R::Eax, load(g(R::Eax) + 0x8u, 4, false));
        ROW(0x414f28b4u);
        set(R::Esi, load(g(R::Ebp) + 0x8u, 4, true));
        ROW(0x414f28b7u);
        goto L414F27B1;
    L414F28BC:
        ROW(0x414f28bcu);
        cpu.push_word(0x42500a04u);
        ROW(0x414f28c1u);
        invoke(0x414f28c1u, Child::Header, 5);
        ROW(0x414f28c6u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f28c9u);
        {
            const U left = load(0x42500a04u, 4, false), right = 0xffffffffu, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f28d0u);
        if (!equal())
            goto L414F27C7;
        ROW(0x414f28d6u);
        put(g(R::Ebp) + 0xffffffe0u, g(R::Edi), 4, true);
        ROW(0x414f28d9u);
        set(R::Eax, load(0x424b1c50u, 4, false));
        ROW(0x414f28deu);
        set(R::Ecx, load(0x42518540u, 4, false));
        ROW(0x414f28e4u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x414f28e4u));
        ROW(0x414f28ebu);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x414f28eeu);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 0x8u, 4, false), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f28f4u);
        if (greater())
            goto L414F29AE;
    L414F28FA:
        ROW(0x414f28fau);
        put(g(R::Ebp) + 0xfffffff0u, 0x1u, 4, true);
        ROW(0x414f2901u);
        set(R::Ecx, 0x424f4b04u);
        ROW(0x414f2906u);
        cpu.push_word(0x0u);
        ROW(0x414f2908u);
        cpu.push_word(0x97ef4d08u);
        ROW(0x414f290du);
        cpu.push_word(0xc28f4f37u);
        ROW(0x414f2912u);
        invoke(0x414f2912u, Child::Property, 5);
        ROW(0x414f2917u);
        set(R::Ecx, g(R::Eax) + 0xfffedfffu);
        ROW(0x414f291du);
        {
            const U left = g(R::Ecx), right = 0xfffedefeu, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2923u);
        if (above())
            goto L414F293A;
        throw UnsupportedCandidateNativeAbiPath("time controller reached an opaque guard alternative");
    L414F293A:
        ROW(0x414f293au);
        put(0x425009a8u, g(R::Eax), 4, false);
        ROW(0x414f293fu);
        cpu.push_word(0x42500a04u);
        ROW(0x414f2944u);
        invoke(0x414f2944u, Child::Footer, 5);
        ROW(0x414f2949u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f294cu);
        set(R::Esi, load(g(R::Ebp) + 0x8u, 4, true));
        ROW(0x414f294fu);
        set(R::Edi, load(g(R::Ebp) + 0xffffffe0u, 4, true));
        ROW(0x414f2952u);
        goto L414F27C7;
    L414F2957:
        ROW(0x414f2957u);
        cpu.push_word(0x424b1c50u);
        ROW(0x414f295cu);
        invoke(0x414f295cu, Child::Header, 5);
        ROW(0x414f2961u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2964u);
        {
            const U left = load(0x424b1c50u, 4, false), right = 0xffffffffu, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f296bu);
        if (!equal())
            goto L414F2852;
        ROW(0x414f2971u);
        put(0x424f4b04u, 0x0u, 4, false);
        ROW(0x414f297bu);
        put(0x424f4b08u, 0x0u, 4, false);
        ROW(0x414f2985u);
        put(0x424f4b0cu, 0x0u, 4, false);
        ROW(0x414f298fu);
        cpu.push_word(0x412e8b30u);
        ROW(0x414f2994u);
        invoke(0x414f2994u, Child::Atexit, 5);
        ROW(0x414f2999u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f299cu);
        cpu.push_word(0x424b1c50u);
        ROW(0x414f29a1u);
        invoke(0x414f29a1u, Child::Footer, 5);
        ROW(0x414f29a6u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f29a9u);
        goto L414F2852;
    L414F29AE:
        ROW(0x414f29aeu);
        cpu.push_word(0x424b1c50u);
        ROW(0x414f29b3u);
        invoke(0x414f29b3u, Child::Header, 5);
        ROW(0x414f29b8u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f29bbu);
        {
            const U left = load(0x424b1c50u, 4, false), right = 0xffffffffu, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f29c2u);
        if (!equal())
            goto L414F28FA;
        ROW(0x414f29c8u);
        put(0x424f4b04u, 0x0u, 4, false);
        ROW(0x414f29d2u);
        put(0x424f4b08u, 0x0u, 4, false);
        ROW(0x414f29dcu);
        put(0x424f4b0cu, 0x0u, 4, false);
        ROW(0x414f29e6u);
        cpu.push_word(0x412e8b30u);
        ROW(0x414f29ebu);
        invoke(0x414f29ebu, Child::Atexit, 5);
        ROW(0x414f29f0u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f29f3u);
        cpu.push_word(0x424b1c50u);
        ROW(0x414f29f8u);
        invoke(0x414f29f8u, Child::Footer, 5);
        ROW(0x414f29fdu);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2a00u);
        put(g(R::Ebp) + 0xfffffff0u, 0x1u, 4, true);
        ROW(0x414f2a07u);
        goto L414F28FA;
#undef ROW
    }

    void controller() {
#define ROW(va) FC_HISTORY_CONTROLLER_SHARED_NATIVE_TRACE(va, cpu, fp, flags)
        ROW(0x414f2a50u);
        cpu.push_word(g(R::Ebp));
        ROW(0x414f2a51u);
        cpu.reg(R::Ebp) = cpu.reg(R::Esp);
        ROW(0x414f2a53u);
        cpu.push_word(g(R::Ebx));
        ROW(0x414f2a54u);
        cpu.push_word(g(R::Edi));
        ROW(0x414f2a55u);
        cpu.push_word(g(R::Esi));
        ROW(0x414f2a56u);
        {
            const U left = g(R::Esp), right = 0x14u, carry = 0u, out = left - right;
            set(R::Esp, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2a59u);
        put(g(R::Ebp) + 0xffffffe4u, g(R::Esp), 4, true);
        ROW(0x414f2a5cu);
        put(g(R::Ebp) + 0xfffffff0u, 0xffffffffu, 4, true);
        ROW(0x414f2a63u);
        set(R::Eax, g(R::Ebp) + 0xffffffe8u);
        ROW(0x414f2a66u);
        put(g(R::Ebp) + 0xffffffecu, 0x414f2750u, 4, true);
        ROW(0x414f2a6du);
        set(R::Ecx, cpu.exception_chain_head());
        ROW(0x414f2a74u);
        put(g(R::Ebp) + 0xffffffe8u, g(R::Ecx), 4, true);
        ROW(0x414f2a77u);
        cpu.define_exception_chain_head(g(R::Eax));
        ROW(0x414f2a7du);
        set(R::Eax, load(0x424afd68u, 4, false));
        ROW(0x414f2a82u);
        set(R::Esi, load(g(R::Eax), 4, false));
        ROW(0x414f2a84u);
        {
            const U left = g(R::Esi), right = g(R::Esi), out = left & right;
            logical(out, 32);
        }
        ROW(0x414f2a86u);
        if (equal())
            goto L414F2AAC;
        ROW(0x414f2a88u);
        {
            const U left = g(R::Esi), right = 0x3ffffu, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2a8eu);
        if (above())
            goto L414F2AAC;
        throw UnsupportedCandidateNativeAbiPath("time controller reached an opaque guard alternative");
    L414F2AAC:
        ROW(0x414f2aacu);
        set(R::Eax, load(0x424b03bcu, 4, false));
        ROW(0x414f2ab1u);
        set(R::Ecx, load(0x42518540u, 4, false));
        ROW(0x414f2ab7u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x414f2ab7u));
        ROW(0x414f2abeu);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x414f2ac1u);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 0x8u, 4, false), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2ac7u);
        if (greater())
            goto L414F2C58;
    L414F2ACD:
        ROW(0x414f2acdu);
        set(R::Eax, load(0x424b03d4u, 4, false));
        ROW(0x414f2ad2u);
        set(R::Esi, load(g(R::Eax) + g(R::Esi), 4, false));
        ROW(0x414f2ad5u);
        {
            const U left = load(0x42500974u, 1, false), right = 0x0u, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2adcu);
        if (equal())
            goto L414F2C24;
        ROW(0x414f2ae2u);
        {
            const U left = load(0x424b1c9cu, 1, false), right = 0x0u, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2ae9u);
        if (!equal())
            goto L414F2C24;
        ROW(0x414f2aefu);
        {
            const U left = load(0x42500660u, 4, false), right = 0x0u, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2af6u);
        if (less_equal())
            goto L414F2C24;
        ROW(0x414f2afcu);
        {
            const U left = load(0x425009dcu, 1, false), right = 0x0u, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2b03u);
        if (!equal())
            goto L414F2C24;
        ROW(0x414f2b09u);
        set(R::Eax, load(g(R::Ebp) + 0x8u, 4, true));
        ROW(0x414f2b0cu);
        set(R::Ecx, load(0x424f639cu, 4, false));
        ROW(0x414f2b12u);
        {
            const U left = load(g(R::Ecx) + 0xc7eu, 1, false), right = 0x1u, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2b19u);
        set(R::Edx, 0xc7du);
        ROW(0x414f2b1eu);
        {
            const U left = g(R::Edx), right = 0x0u, carry = flags.read(1), out = left - right - carry;
            set(R::Edx, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2b21u);
        {
            const U left = load(g(R::Ecx) + g(R::Edx), 1, false), right = 0x0u, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2b25u);
        if (equal())
            goto L414F2B59;
    L414F2B27:
        ROW(0x414f2b27u);
        set(R::Ecx, load(0x4223f428u, 4, false));
        ROW(0x414f2b2du);
        set(R::Ecx, load(g(R::Ecx) + 0x4d2cu, 4, false));
        ROW(0x414f2b33u);
        {
            const U left = load(0x425007f8u, 4, false), right = g(R::Ecx), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2b39u);
        if (equal())
            goto L414F2B47;
        ROW(0x414f2b3bu);
        {
            const U left = load(0x4223fe28u, 4, false), right = g(R::Ecx), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2b41u);
        if (!less())
            goto L414F2C24;
    L414F2B47:
        ROW(0x414f2b47u);
        put(g(R::Ebp) + 0xfffffff0u, 0xffffffffu, 4, true);
        ROW(0x414f2b4eu);
        cpu.push_word(g(R::Eax));
        ROW(0x414f2b4fu);
        invoke(0x414f2b4fu, Child::Predicate, 5);
        ROW(0x414f2b54u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2b57u);
        goto L414F2BD0;
    L414F2B59:
        ROW(0x414f2b59u);
        {
            const U left = load(0x4223f42cu, 1, false), right = 0x0u, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2b60u);
        if (!equal())
            goto L414F2B79;
        ROW(0x414f2b62u);
        set(R::Edx, load(g(R::Ecx) + 0xb48u, 4, false));
        ROW(0x414f2b68u);
        set(R::Edi, load(g(R::Edx) + 0x18cu, 1, false));
        ROW(0x414f2b6fu);
        {
            const U left = load(g(R::Edx) + g(R::Edi) * 4 + 0x184u, 4, false), right = 0x2u, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2b77u);
        if (!equal())
            goto L414F2BA5;
    L414F2B79:
        ROW(0x414f2b79u);
        {
            const U left = load(g(R::Ecx) + 0xb8eu, 1, false), right = 0x1u, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2b80u);
        set(R::Edx, 0xb8du);
        ROW(0x414f2b85u);
        {
            const U left = g(R::Edx), right = 0x0u, carry = flags.read(1), out = left - right - carry;
            set(R::Edx, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2b88u);
        {
            const U left = load(g(R::Ecx) + g(R::Edx), 1, false), right = 0x0u, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2b8cu);
        if (equal())
            goto L414F2BA5;
        ROW(0x414f2b8eu);
        set(R::Ecx, load(g(R::Ecx) + 0xb48u, 4, false));
        ROW(0x414f2b94u);
        set(R::Edx, load(g(R::Ecx) + 0x18cu, 1, false));
        ROW(0x414f2b9bu);
        {
            const U left = load(g(R::Ecx) + g(R::Edx) * 4 + 0x184u, 4, false), right = 0x2u, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2ba3u);
        if (equal())
            goto L414F2B27;
    L414F2BA5:
        ROW(0x414f2ba5u);
        put(g(R::Ebp) + 0xfffffff0u, 0xffffffffu, 4, true);
        ROW(0x414f2bacu);
        cpu.push_word(g(R::Eax));
        ROW(0x414f2badu);
        invoke(0x414f2badu, Child::Predicate, 5);
        ROW(0x414f2bb2u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2bb5u);
        set(R::Ecx, load(0x424f639cu, 4, false));
        ROW(0x414f2bbbu);
        {
            const U left = load(g(R::Ecx) + 0xc7eu, 1, false), right = 0x1u, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2bc2u);
        set(R::Edx, 0xc7du);
        ROW(0x414f2bc7u);
        {
            const U left = g(R::Edx), right = 0x0u, carry = flags.read(1), out = left - right - carry;
            set(R::Edx, out);
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2bcau);
        {
            const U left = load(g(R::Ecx) + g(R::Edx), 1, false), right = 0x0u, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 8, 0x8D5, carry);
        }
        ROW(0x414f2bceu);
        if (equal())
            goto L414F2C37;
    L414F2BD0:
        ROW(0x414f2bd0u);
        set(R::Eax, load(0x42500660u, 4, false));
        ROW(0x414f2bd5u);
        {
            const U left = load(0x4250580cu, 4, false), right = 0x0u, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2bdcu);
        if (equal())
            goto L414F2BFB;
        ROW(0x414f2bdeu);
        set(R::Ecx, load(0x42505808u, 4, false));
        ROW(0x414f2be4u);
        adjust(R::Ecx, 1u, false, 0x8D4);
        ROW(0x414f2be5u);
        {
            const U left = g(R::Ecx), right = 0xfu, out = left & right;
            set(R::Ecx, out);
            logical(out, 32);
        }
        ROW(0x414f2be8u);
        set(R::Ecx, load(g(R::Ecx) * 4 + 0x42505810u, 4, false));
        ROW(0x414f2befu);
        {
            const U left = g(R::Ecx), right = g(R::Ecx), out = left & right;
            logical(out, 32);
        }
        ROW(0x414f2bf1u);
        cpu.reg(R::Edx) = cpu.reg(R::Eax);
        ROW(0x414f2bf3u);
        if (greater())
            cpu.reg(R::Edx) = cpu.reg(R::Ecx);
        ROW(0x414f2bf6u);
        {
            const U left = g(R::Eax), right = g(R::Ecx), carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2bf8u);
        if (greater())
            cpu.reg(R::Eax) = cpu.reg(R::Edx);
    L414F2BFB:
        ROW(0x414f2bfbu);
        {
            const U left = g(R::Eax), right = g(R::Eax), out = left & right;
            logical(out, 32);
        }
        ROW(0x414f2bfdu);
        if (less_equal())
            goto L414F2C24;
    L414F2BFF:
        ROW(0x414f2bffu);
        set(R::Ecx, load(0x4223f428u, 4, false));
        ROW(0x414f2c05u);
        set(R::Ecx, load(g(R::Ecx) + 0x4d30u, 4, false));
        ROW(0x414f2c0bu);
        {
            const U left = g(R::Eax), right = g(R::Ecx), carry = 0u, out = left + right;
            set(R::Eax, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2c0du);
        adjust(R::Eax, 1u, true, 0x8D4);
        ROW(0x414f2c0eu);
        cpu.push_word(g(R::Eax));
        ROW(0x414f2c0fu);
        invoke(0x414f2c0fu, Child::Tick, 5);
        ROW(0x414f2c14u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2c17u);
        cpu.reg(R::Esi) = cpu.reg(R::Eax);
        ROW(0x414f2c19u);
        set(R::Eax, load(0x4223f428u, 4, false));
        ROW(0x414f2c1eu);
        {
            const U left = g(R::Esi), right = load(g(R::Eax) + 0x4d30u, 4, false), carry = 0u,
                    out = left + right;
            set(R::Esi, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
    L414F2C24:
        ROW(0x414f2c24u);
        set(R::Eax, load(g(R::Ebp) + 0xffffffe8u, 4, true));
        ROW(0x414f2c27u);
        cpu.define_exception_chain_head(g(R::Eax));
        ROW(0x414f2c2du);
        cpu.reg(R::Eax) = cpu.reg(R::Esi);
        ROW(0x414f2c2fu);
        {
            const U left = g(R::Esp), right = 0x14u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2c32u);
        set(R::Esi, cpu.pop_word());
        ROW(0x414f2c33u);
        set(R::Edi, cpu.pop_word());
        ROW(0x414f2c34u);
        set(R::Ebx, cpu.pop_word());
        ROW(0x414f2c35u);
        set(R::Ebp, cpu.pop_word());
        ROW(0x414f2c36u);
        cpu.return_from_closed(parent.return_eip, 0);
        return;
    L414F2C37:
        ROW(0x414f2c37u);
        set(R::Ecx, load(0x425057f4u, 4, false));
        ROW(0x414f2c3du);
        {
            const U left = g(R::Ecx), right = g(R::Ecx), out = left & right;
            logical(out, 32);
        }
        ROW(0x414f2c3fu);
        set_low(R::Edx, U(less_equal()));
        ROW(0x414f2c42u);
        {
            const U left = low(R::Eax), right = 0x1u, out = left ^ right;
            set_low(R::Eax, out);
            logical(out, 8);
        }
        ROW(0x414f2c44u);
        {
            const U left = low(R::Eax), right = low(R::Edx), out = left | right;
            set_low(R::Eax, out);
            logical(out, 8);
        }
        ROW(0x414f2c46u);
        if (!equal())
            goto L414F2C24;
        ROW(0x414f2c48u);
        set(R::Eax, load(0x42500660u, 4, false));
        ROW(0x414f2c4du);
        {
            const U left = g(R::Ecx), right = g(R::Eax), carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2c4fu);
        if (less())
            cpu.reg(R::Eax) = cpu.reg(R::Ecx);
        ROW(0x414f2c52u);
        {
            const U left = g(R::Eax), right = g(R::Eax), out = left & right;
            logical(out, 32);
        }
        ROW(0x414f2c54u);
        if (greater())
            goto L414F2BFF;
        ROW(0x414f2c56u);
        goto L414F2C24;
    L414F2C58:
        ROW(0x414f2c58u);
        cpu.push_word(0x424b03bcu);
        ROW(0x414f2c5du);
        invoke(0x414f2c5du, Child::Header, 5);
        ROW(0x414f2c62u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2c65u);
        {
            const U left = load(0x424b03bcu, 4, false), right = 0xffffffffu, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2c6cu);
        if (!equal())
            goto L414F2ACD;
        ROW(0x414f2c72u);
        put(g(R::Ebp) + 0xffffffe0u, g(R::Esi), 4, true);
        ROW(0x414f2c75u);
        set(R::Eax, load(0x424b1c50u, 4, false));
        ROW(0x414f2c7au);
        set(R::Ecx, load(0x42518540u, 4, false));
        ROW(0x414f2c80u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x414f2c80u));
        ROW(0x414f2c87u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x414f2c8au);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 0x8u, 4, false), carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2c90u);
        if (greater())
            goto L414F2CFD;
    L414F2C92:
        ROW(0x414f2c92u);
        put(g(R::Ebp) + 0xfffffff0u, 0x0u, 4, true);
        ROW(0x414f2c99u);
        set(R::Ecx, 0x424f4b04u);
        ROW(0x414f2c9eu);
        cpu.push_word(0x0u);
        ROW(0x414f2ca0u);
        cpu.push_word(0x4828f445u);
        ROW(0x414f2ca5u);
        cpu.push_word(0x801ee124u);
        ROW(0x414f2caau);
        invoke(0x414f2caau, Child::Property, 5);
        ROW(0x414f2cafu);
        set(R::Ecx, g(R::Eax) + 0xfffedfffu);
        ROW(0x414f2cb5u);
        {
            const U left = g(R::Ecx), right = 0xfffedefeu, carry = 0u, out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2cbbu);
        if (above())
            goto L414F2CE3;
        throw UnsupportedCandidateNativeAbiPath("time controller reached an opaque guard alternative");
    L414F2CE3:
        ROW(0x414f2ce3u);
        put(0x424b03d4u, g(R::Eax), 4, false);
        ROW(0x414f2ce8u);
        cpu.push_word(0x424b03bcu);
        ROW(0x414f2cedu);
        invoke(0x414f2cedu, Child::Footer, 5);
        ROW(0x414f2cf2u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2cf5u);
        set(R::Esi, load(g(R::Ebp) + 0xffffffe0u, 4, true));
        ROW(0x414f2cf8u);
        goto L414F2ACD;
    L414F2CFD:
        ROW(0x414f2cfdu);
        cpu.push_word(0x424b1c50u);
        ROW(0x414f2d02u);
        invoke(0x414f2d02u, Child::Header, 5);
        ROW(0x414f2d07u);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2d0au);
        {
            const U left = load(0x424b1c50u, 4, false), right = 0xffffffffu, carry = 0u,
                    out = left - right;
            arithmetic(left, right, out, false, 32, 0x8D5, carry);
        }
        ROW(0x414f2d11u);
        if (!equal())
            goto L414F2C92;
        ROW(0x414f2d17u);
        put(0x424f4b04u, 0x0u, 4, false);
        ROW(0x414f2d21u);
        put(0x424f4b08u, 0x0u, 4, false);
        ROW(0x414f2d2bu);
        put(0x424f4b0cu, 0x0u, 4, false);
        ROW(0x414f2d35u);
        cpu.push_word(0x412e8b30u);
        ROW(0x414f2d3au);
        invoke(0x414f2d3au, Child::Atexit, 5);
        ROW(0x414f2d3fu);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2d42u);
        cpu.push_word(0x424b1c50u);
        ROW(0x414f2d47u);
        invoke(0x414f2d47u, Child::Footer, 5);
        ROW(0x414f2d4cu);
        {
            const U left = g(R::Esp), right = 0x4u, carry = 0u, out = left + right;
            set(R::Esp, out);
            arithmetic(left, right, out, true, 32, 0x8D5, carry);
        }
        ROW(0x414f2d4fu);
        goto L414F2C92;
#undef ROW
    }
};
}

void candidate_history_controller_with_abi_baseline_ordinary(
    const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
    CandidateNativeConditionState& flags, CandidateHistoryControllerSharedNativeComponents& c) {
    HistoryControllerSource(call, cpu, fp, flags, c).controller();
}

void candidate_history_resource_predicate_with_abi_baseline_ordinary(
    const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
    CandidateNativeConditionState& flags, CandidateHistoryControllerSharedNativeComponents& c) {
    HistoryControllerSource(call, cpu, fp, flags, c).predicate();
}

void candidate_history_tick_with_abi_baseline_ordinary(
    const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
    CandidateNativeConditionState& flags, CandidateHistoryControllerSharedNativeComponents& c) {
    HistoryControllerSource(call, cpu, fp, flags, c).tick();
}
}
