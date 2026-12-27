#include "fc/candidate_entry_state_constructor_shared_native.hpp"
#include "fc/candidate_entry_collection.hpp"
#include "fc/candidate_entry_state.hpp"
#include "fc/candidate_property_lookup_native.hpp"
#include "fc/wrapper_instruction_operands.hpp"
#include <array>
#include <bit>
#ifndef FC_CONSTRUCTOR_SHARED_NATIVE_TRACE
#define FC_CONSTRUCTOR_SHARED_NATIVE_TRACE(va, cpu, fp, flags) ((void)0)
#endif
namespace fc {
namespace {
using U = std::uint32_t;
using W = std::uint64_t;
using R = CandidateNativeRegister;
using F = CandidateNativeFpField;
using O = CandidateNativeFpOpcode;
using B = CandidateNativeFpBytes;

class ConstructorSharedSource {
    CandidateNativeCallBoundary parent;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& flags;
    CandidateEntryStateConstructorSharedNativeComponents& c;

    U g(R r) { return cpu.reg(r).read(); }

    void set(R r, U value) { cpu.define_register(r, value); }

    B capture(U a, U count, bool stack = false) {
        const auto b = stack ? cpu.read_stack_bytes(a, count) : cpu.storage().read_bytes(a, count);
        if (b.size() != count)
            throw UnsupportedCandidateNativeAbiPath("constructor short current operand");
        B out{};
        out.size = std::uint8_t(count);
        for (U n = 0; n < count; ++n)
            out.bytes[n] = b[n];
        return out;
    }

    U load(U a, U count = 4, bool stack = false) {
        const auto b = capture(a, count, stack);
        U value = 0;
        for (U n = 0; n < count; ++n)
            value |= U(b.bytes[n]) << (n * 8);
        return value;
    }

    void put(U a, U value, U count = 4, bool stack = false) {
        std::array<std::uint8_t, 4> b{};
        for (U n = 0; n < count; ++n)
            b[n] = std::uint8_t(value >> (n * 8));
        if (stack)
            cpu.write_stack_bytes(a, {b.data(), count});
        else
            cpu.storage().write_bytes(a, {b.data(), count});
    }

    void arithmetic(U a, U b, U out, bool addition, U width = 32, U written = 0x8D5) {
        const U mask = width == 8 ? 0xFFu : 0xFFFFFFFFu, sign = width == 8 ? 0x80u : 0x80000000u;
        a &= mask;
        b &= mask;
        out &= mask;
        const bool cf = addition ? W(a) + b > mask : a < b,
                   of = addition ? ((~(a ^ b) & (a ^ out) & sign) != 0)
                                 : (((a ^ b) & (a ^ out) & sign) != 0);
        const U bits = (cf ? 1u : 0u) | (of ? 0x800u : 0u) | (out == 0 ? 0x40u : 0u) |
                       ((out & sign) ? 0x80u : 0u) | ((a ^ b ^ out) & 0x10u) |
                       ((std::popcount(out & 0xFFu) % 2 == 0) ? 4u : 0u);
        flags.apply({written, bits & written, 0});
    }

    void compare(U a, U b, U width = 32) { arithmetic(a, b, a - b, false, width); }

    void logical(U out, U width = 32) {
        out &= width == 8 ? 0xFFu : 0xFFFFFFFFu;
        const U sign = width == 8 ? 0x80u : 0x80000000u;
        flags.apply({0x8C5,
                     (out == 0 ? 0x40u : 0u) | ((out & sign) ? 0x80u : 0u) |
                         ((std::popcount(out & 0xFFu) % 2 == 0) ? 4u : 0u),
                     0x10});
    }

    void add(R r, U b) {
        const U a = g(r), out = a + b;
        set(r, out);
        arithmetic(a, b, out, true);
    }

    void sub(R r, U b) {
        const U a = g(r), out = a - b;
        set(r, out);
        arithmetic(a, b, out, false);
    }

    void add_memory(R r, U address) {
        const U a = g(r), b = load(address), out = a + b;
        set(r, out);
        arithmetic(a, b, out, true);
    }

    void logic_register(R r, U b, bool use_xor = false) {
        const U out = use_xor ? g(r) ^ b : g(r) & b;
        set(r, out);
        logical(out);
    }

    void and_byte(R r, U b) {
        const U out = cpu.reg(r).read_masked(0xFF) & b;
        cpu.reg(r).write_masked(0xFF, out);
        logical(out, 8);
    }

    bool equal() { return flags.read(0x40) != 0; }

    bool greater() {
        const U f = flags.read(0x8C0);
        return !(f & 0x40) && bool(f & 0x80) == bool(f & 0x800);
    }

    bool above() { return flags.read(0x41) == 0; }

    void rotate(R r, U count, bool left) {
        count &= 31u;
        if (count == 0)
            return;
        const U value = g(r), out = left ? std::rotl(value, int(count)) : std::rotr(value, int(count));
        set(r, out);
        const U cf = left ? out & 1u : out >> 31;
        const U of = left ? ((out >> 31) ^ cf) : ((out >> 31) ^ ((out >> 30) & 1u));
        flags.apply(
            {count == 1 ? 0x801u : 1u, cf | (count == 1 ? (of << 11) : 0u), count == 1 ? 0u : 0x800u});
    }

    static void aligned(U a) {
        if (a & 15u)
            throw UnsupportedCandidateNativeAbiPath(
                "constructor aligned vector operand is not16-byte aligned");
    }

    static CandidateNativeFpFieldKey xkey(U n) { return {F::XmmRegister, std::uint8_t(n)}; }

    void zero(U n) {
        std::array<std::uint8_t, 16> b{};
        fp.write_field(xkey(n), 0, b);
    }

    void mov_memory(U n, U a, U count, bool stack = false, bool require_alignment = false) {
        if (require_alignment)
            aligned(a);
        const auto b = capture(a, count, stack);
        std::array<std::uint8_t, 16> out{};
        for (U k = 0; k < count; ++k)
            out[k] = b.bytes[k];
        fp.write_field(xkey(n), 0, out);
    }

    void store_xmm(U a, U n, U count, bool stack = false, bool require_alignment = false) {
        if (require_alignment)
            aligned(a);
        const auto b = fp.read_field(xkey(n), 0, count);
        if (stack)
            cpu.write_stack_bytes(a, {b.bytes.data(), count});
        else
            cpu.storage().write_bytes(a, {b.bytes.data(), count});
    }

    void xor_memory(U to, U a) {
        aligned(a);
        const auto b = capture(a, 16, true), v = fp.read_field(xkey(to), 0, 16);
        std::array<std::uint8_t, 16> out{};
        for (U n = 0; n < 16; ++n)
            out[n] = std::uint8_t(v.bytes[n] ^ b.bytes[n]);
        fp.write_field(xkey(to), 0, out);
    }
    enum class Algorithm { Engine, Formatter, Header, Footer, Atexit, Property };

    void invoke(U site, Algorithm operation, U table = 0, U target = 0, U size = 5) {
        const auto call = cpu.begin_call(site, size);
        if (operation == Algorithm::Property) {
            lookup_property_41b89800_with_abi_ordinary(call, cpu, flags);
            return;
        }
        CandidateNativeOpaqueFpCall joint(call, cpu, fp, flags);
        CandidateNativePrimitiveEntry entry(call, cpu);
        const auto& before = joint.context().entry_fp;
        switch (operation) {
            case Algorithm::Engine:
                c.effects.engine_virtual174_from_target(entry, before, table, target);
                break;
            case Algorithm::Formatter:
                c.effects.formatter_41bc0660(entry, before);
                break;
            case Algorithm::Header:
                c.crt.thread_header_41da7c6a(entry, before);
                break;
            case Algorithm::Footer:
                c.crt.thread_footer_41da7ce4(entry, before);
                break;
            case Algorithm::Atexit:
                c.effects.register_atexit_41da7e9b(entry, before);
                break;
            case Algorithm::Property:
                break;
        }
        joint.complete();
    }

    bool argument_time{};

public:
    ConstructorSharedSource(const CandidateNativeCallBoundary& p, CandidateNativeAbiState& cpu,
                            CandidateNativeFpState& fp, CandidateNativeConditionState& flags,
                            CandidateEntryStateConstructorSharedNativeComponents& c)
        : parent(p), cpu(cpu), fp(fp), flags(flags), c(c) {
        (void)cpu.primitive_context(parent);
        if (g(R::Esp) != parent.entry_esp)
            throw UnsupportedCandidateNativeAbiPath("constructor entry ESP differs from issued CALL");
    }

    void run() {
#define ROW(va) FC_CONSTRUCTOR_SHARED_NATIVE_TRACE(va, cpu, fp, flags)
        ROW(0x41B65AC0u);
        cpu.push_word(g(R::Ebp));
        ROW(0x41B65AC1u);
        cpu.reg(R::Ebp) = cpu.reg(R::Esp);
        ROW(0x41B65AC3u);
        cpu.push_word(g(R::Ebx));
        ROW(0x41B65AC4u);
        cpu.push_word(g(R::Edi));
        ROW(0x41B65AC5u);
        cpu.push_word(g(R::Esi));
        ROW(0x41B65AC6u);
        logic_register(R::Esp, 0xfffffff0);
        ROW(0x41B65AC9u);
        sub(R::Esp, 0xb0);
        ROW(0x41B65ACFu);
        cpu.reg(R::Esi) = cpu.reg(R::Esp);
        ROW(0x41B65AD1u);
        put(g(R::Esi) + 0x98, g(R::Ebp), 4, true);
        ROW(0x41B65AD7u);
        cpu.reg(R::Ebx) = cpu.reg(R::Ecx);
        ROW(0x41B65AD9u);
        put(g(R::Esi) + 0x9c, g(R::Esp), 4, true);
        ROW(0x41B65ADFu);
        put(g(R::Esi) + 0xa8, 0xffffffff, 4, true);
        ROW(0x41B65AE9u);
        set(R::Eax, g(R::Esi) + 0xa0);
        ROW(0x41B65AEFu);
        put(g(R::Esi) + 0xa4, 0x41b73950, 4, true);
        ROW(0x41B65AF9u);
        set(R::Ecx, cpu.exception_chain_head());
        ROW(0x41B65B00u);
        put(g(R::Esi) + 0xa0, g(R::Ecx), 4, true);
        ROW(0x41B65B06u);
        cpu.define_exception_chain_head(g(R::Eax));
        ROW(0x41B65B0Cu);
        put(g(R::Ebx), 0, 1, false);
        ROW(0x41B65B0Fu);
        zero(0);
        ROW(0x41B65B12u);
        store_xmm(g(R::Ebx) + 4, 0, 16, false, false);
        ROW(0x41B65B16u);
        store_xmm(g(R::Ebx) + 0x14, 0, 16, false, false);
        ROW(0x41B65B1Au);
        store_xmm(g(R::Ebx) + 0x20, 0, 16, false, false);
        ROW(0x41B65B1Eu);
        set(R::Eax, load(0x424b0408, 4, false));
        ROW(0x41B65B23u);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B65B29u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B65B29));
        ROW(0x41B65B30u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B65B33u);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 8, 4, false);
            compare(left, right, 32);
        }
        ROW(0x41B65B39u);
        if (greater())
            goto L41B66783;
    L41B65B3F:
        ROW(0x41B65B3Fu);
        set(R::Eax, g(R::Ebp) + 0xc);
        ROW(0x41B65B42u);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B65B45u);
        set(R::Ecx, load(0x424f6398, 4, false));
        ROW(0x41B65B4Bu);
        set(R::Ecx, load(g(R::Ecx) + g(R::Edi), 1, false));
        ROW(0x41B65B4Fu);
        and_byte(R::Ecx, 1);
        ROW(0x41B65B52u);
        put(g(R::Ebx), cpu.reg(R::Ecx).read_masked(0xFF), 1, false);
        ROW(0x41B65B54u);
        set(R::Ecx, load(0x4223ca04, 4, false));
        ROW(0x41B65B5Au);
        add(R::Ecx, 0x10);
        ROW(0x41B65B5Du);
        {
            const U left = load(g(R::Eax) + 4, 1, false), right = 0;
            compare(left, right, 8);
        }
        ROW(0x41B65B61u);
        argument_time = !equal();
        if (argument_time)
            cpu.reg(R::Ecx) = cpu.reg(R::Eax);
        ROW(0x41B65B64u);
        mov_memory(0, g(R::Ecx), 4, argument_time, false);
        ROW(0x41B65B68u);
        store_xmm(g(R::Ebx) + 4, 0, 4, false, false);
        ROW(0x41B65B6Du);
        set(R::Eax, load(0x42518540, 4, false));
        ROW(0x41B65B72u);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x41B65B72));
        ROW(0x41B65B79u);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x41B65B7Cu);
        set(R::Eax, load(g(R::Eax) + 8, 4, false));
        ROW(0x41B65B82u);
        {
            const U left = load(0x424b03c0, 4, false), right = g(R::Eax);
            compare(left, right, 32);
        }
        ROW(0x41B65B88u);
        if (greater())
            goto L41B6681E;
    L41B65B8E:
        ROW(0x41B65B8Eu);
        set(R::Ecx, load(0x424b03d0, 4, false));
        ROW(0x41B65B94u);
        mov_memory(0, g(R::Ecx) + g(R::Edi) + 8, 4, false, false);
        ROW(0x41B65B9Au);
        store_xmm(g(R::Ebx) + 8, 0, 4, false, false);
        ROW(0x41B65B9Fu);
        {
            const U left = load(0x425006fc, 4, false), right = g(R::Eax);
            compare(left, right, 32);
        }
        ROW(0x41B65BA5u);
        if (greater())
            goto L41B66858;
    L41B65BAB:
        ROW(0x41B65BABu);
        set(R::Eax, load(0x42500658, 4, false));
        ROW(0x41B65BB0u);
        {
            const U left = g(R::Eax), right = g(R::Eax);
            logical(left & right, 32);
        }
        ROW(0x41B65BB2u);
        if (!equal())
            goto L41B65E56;
        ROW(0x41B65BB8u);
        put(g(R::Esi) + 4, 0xa045d7fb, 4, true);
        ROW(0x41B65BBFu);
        put(g(R::Esi), 0x55f0ac0a, 4, true);
        ROW(0x41B65BC5u);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B65BC7u);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65BCAu);
        put(g(R::Esi) + 0x64, g(R::Ecx), 4, true);
        ROW(0x41B65BCDu);
        put(g(R::Esi) + 0x60, g(R::Eax), 4, true);
        ROW(0x41B65BD0u);
        put(g(R::Esi) + 4, 0xca35df9d, 4, true);
        ROW(0x41B65BD7u);
        put(g(R::Esi), 0x8c5239a0, 4, true);
        ROW(0x41B65BDDu);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B65BDFu);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65BE2u);
        put(g(R::Esi) + 0x6c, g(R::Ecx), 4, true);
        ROW(0x41B65BE5u);
        put(g(R::Esi) + 0x68, g(R::Eax), 4, true);
        ROW(0x41B65BE8u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B65BEFu);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B65BF5u);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B65BF7u);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65BFAu);
        put(g(R::Esi) + 4, g(R::Ecx), 4, true);
        ROW(0x41B65BFDu);
        put(g(R::Esi), g(R::Eax), 4, true);
        ROW(0x41B65BFFu);
        put(g(R::Esi) + 0x74, 0xca35df9d, 4, true);
        ROW(0x41B65C06u);
        put(g(R::Esi) + 0x70, 0x8c365cd0, 4, true);
        ROW(0x41B65C0Du);
        set(R::Eax, load(g(R::Esi) + 0x70, 4, true));
        ROW(0x41B65C10u);
        set(R::Ecx, load(g(R::Esi) + 0x74, 4, true));
        ROW(0x41B65C13u);
        put(g(R::Esi) + 0xc, g(R::Ecx), 4, true);
        ROW(0x41B65C16u);
        put(g(R::Esi) + 8, g(R::Eax), 4, true);
        ROW(0x41B65C19u);
        cpu.reg(R::Eax) = cpu.reg(R::Esi);
        ROW(0x41B65C1Bu);
        put(g(R::Esi) + 0x70, g(R::Eax), 4, true);
        ROW(0x41B65C1Eu);
        put(g(R::Esi) + 0x74, 0, 4, true);
        ROW(0x41B65C25u);
        set(R::Ecx, load(g(R::Esi) + 0x70, 4, true));
        ROW(0x41B65C28u);
        set(R::Edx, load(g(R::Esi) + 0x74, 4, true));
        ROW(0x41B65C2Bu);
        mov_memory(0, g(R::Esi) + 0x60, 16, true, true);
        ROW(0x41B65C2Fu);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B65C32u);
        store_xmm(g(R::Esi) + 0x60, 0, 16, true, true);
        ROW(0x41B65C36u);
        put(g(R::Esi) + 4, 0xae4ad4db, 4, true);
        ROW(0x41B65C3Du);
        put(g(R::Esi), 0x5fcda723, 4, true);
        ROW(0x41B65C43u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65C45u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65C48u);
        put(g(R::Esi) + 0x54, g(R::Edx), 4, true);
        ROW(0x41B65C4Bu);
        put(g(R::Esi) + 0x50, g(R::Ecx), 4, true);
        ROW(0x41B65C4Eu);
        put(g(R::Esi) + 4, 0xca35df9d, 4, true);
        ROW(0x41B65C55u);
        put(g(R::Esi), 0x8c4439a9, 4, true);
        ROW(0x41B65C5Bu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65C5Du);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65C60u);
        put(g(R::Esi) + 0x5c, g(R::Edx), 4, true);
        ROW(0x41B65C63u);
        put(g(R::Esi) + 0x58, g(R::Ecx), 4, true);
        ROW(0x41B65C66u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B65C6Du);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B65C73u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65C75u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65C78u);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B65C7Bu);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B65C7Du);
        put(g(R::Esi) + 0x74, 0xca35df9d, 4, true);
        ROW(0x41B65C84u);
        put(g(R::Esi) + 0x70, 0x8c365cd0, 4, true);
        ROW(0x41B65C8Bu);
        set(R::Ecx, load(g(R::Esi) + 0x70, 4, true));
        ROW(0x41B65C8Eu);
        set(R::Edx, load(g(R::Esi) + 0x74, 4, true));
        ROW(0x41B65C91u);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B65C94u);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B65C97u);
        put(g(R::Esi) + 0x70, g(R::Eax), 4, true);
        ROW(0x41B65C9Au);
        put(g(R::Esi) + 0x74, 0, 4, true);
        ROW(0x41B65CA1u);
        set(R::Ecx, load(g(R::Esi) + 0x70, 4, true));
        ROW(0x41B65CA4u);
        set(R::Edx, load(g(R::Esi) + 0x74, 4, true));
        ROW(0x41B65CA7u);
        mov_memory(0, g(R::Esi) + 0x50, 16, true, true);
        ROW(0x41B65CABu);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B65CAEu);
        store_xmm(g(R::Esi) + 0x50, 0, 16, true, true);
        ROW(0x41B65CB2u);
        put(g(R::Esi) + 4, 0xa34aebcb, 4, true);
        ROW(0x41B65CB9u);
        put(g(R::Esi), 0x70f4ac0a, 4, true);
        ROW(0x41B65CBFu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65CC1u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65CC4u);
        put(g(R::Esi) + 0x74, g(R::Edx), 4, true);
        ROW(0x41B65CC7u);
        put(g(R::Esi) + 0x70, g(R::Ecx), 4, true);
        ROW(0x41B65CCAu);
        put(g(R::Esi) + 4, 0xab5d9cf3, 4, true);
        ROW(0x41B65CD1u);
        put(g(R::Esi), 0xe35f2fb9, 4, true);
        ROW(0x41B65CD7u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65CD9u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65CDCu);
        put(g(R::Esi) + 0x7c, g(R::Edx), 4, true);
        ROW(0x41B65CDFu);
        put(g(R::Esi) + 0x78, g(R::Ecx), 4, true);
        ROW(0x41B65CE2u);
        put(g(R::Esi) + 4, 0x10090390, 4, true);
        ROW(0x41B65CE9u);
        put(g(R::Esi), 0x81168dd7, 4, true);
        ROW(0x41B65CEFu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65CF1u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65CF4u);
        put(g(R::Esi) + 0x84, g(R::Edx), 4, true);
        ROW(0x41B65CFAu);
        put(g(R::Esi) + 0x80, g(R::Ecx), 4, true);
        ROW(0x41B65D00u);
        put(g(R::Esi) + 4, 0xf61ceb27, 4, true);
        ROW(0x41B65D07u);
        put(g(R::Esi), 0xc07ad0ec, 4, true);
        ROW(0x41B65D0Du);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65D0Fu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65D12u);
        put(g(R::Esi) + 0x8c, g(R::Edx), 4, true);
        ROW(0x41B65D18u);
        put(g(R::Esi) + 0x88, g(R::Ecx), 4, true);
        ROW(0x41B65D1Eu);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B65D25u);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B65D2Bu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65D2Du);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65D30u);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B65D33u);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B65D35u);
        put(g(R::Esi) + 0x34, 0xca35df9d, 4, true);
        ROW(0x41B65D3Cu);
        put(g(R::Esi) + 0x30, 0x8c365cd0, 4, true);
        ROW(0x41B65D43u);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B65D46u);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B65D49u);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B65D4Cu);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B65D4Fu);
        put(g(R::Esi) + 0x34, 0x796e6ae2, 4, true);
        ROW(0x41B65D56u);
        put(g(R::Esi) + 0x30, 0xce73eab9, 4, true);
        ROW(0x41B65D5Du);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B65D60u);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B65D63u);
        put(g(R::Esi) + 0x14, g(R::Edx), 4, true);
        ROW(0x41B65D66u);
        put(g(R::Esi) + 0x10, g(R::Ecx), 4, true);
        ROW(0x41B65D69u);
        put(g(R::Esi) + 0x34, 0xf61ceb27, 4, true);
        ROW(0x41B65D70u);
        put(g(R::Esi) + 0x30, 0xc07ad082, 4, true);
        ROW(0x41B65D77u);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B65D7Au);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B65D7Du);
        put(g(R::Esi) + 0x1c, g(R::Edx), 4, true);
        ROW(0x41B65D80u);
        put(g(R::Esi) + 0x18, g(R::Ecx), 4, true);
        ROW(0x41B65D83u);
        put(g(R::Esi) + 0x30, g(R::Eax), 4, true);
        ROW(0x41B65D86u);
        put(g(R::Esi) + 0x34, 0, 4, true);
        ROW(0x41B65D8Du);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B65D90u);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B65D93u);
        mov_memory(0, g(R::Esi) + 0x70, 16, true, true);
        ROW(0x41B65D97u);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B65D9Au);
        store_xmm(g(R::Esi) + 0x70, 0, 16, true, true);
        ROW(0x41B65D9Eu);
        mov_memory(0, g(R::Esi) + 0x80, 16, true, true);
        ROW(0x41B65DA5u);
        xor_memory(0, g(R::Ecx) + 0x10);
        ROW(0x41B65DA9u);
        store_xmm(g(R::Esi) + 0x80, 0, 16, true, true);
        ROW(0x41B65DB0u);
        put(g(R::Esi) + 4, 0xbc03a4fb, 4, true);
        ROW(0x41B65DB7u);
        put(g(R::Esi), 0x39b28042, 4, true);
        ROW(0x41B65DBDu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65DBFu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65DC2u);
        put(g(R::Esi) + 0x34, g(R::Edx), 4, true);
        ROW(0x41B65DC5u);
        put(g(R::Esi) + 0x30, g(R::Ecx), 4, true);
        ROW(0x41B65DC8u);
        put(g(R::Esi) + 4, 0xca35d5ad, 4, true);
        ROW(0x41B65DCFu);
        put(g(R::Esi), 0xac4535f0, 4, true);
        ROW(0x41B65DD5u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65DD7u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65DDAu);
        put(g(R::Esi) + 0x3c, g(R::Edx), 4, true);
        ROW(0x41B65DDDu);
        put(g(R::Esi) + 0x38, g(R::Ecx), 4, true);
        ROW(0x41B65DE0u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B65DE7u);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B65DEDu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65DEFu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65DF2u);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B65DF5u);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B65DF7u);
        put(g(R::Esi) + 0x4c, 0xca35df9d, 4, true);
        ROW(0x41B65DFEu);
        put(g(R::Esi) + 0x48, 0x8c365cd0, 4, true);
        ROW(0x41B65E05u);
        set(R::Ecx, load(g(R::Esi) + 0x48, 4, true));
        ROW(0x41B65E08u);
        set(R::Edx, load(g(R::Esi) + 0x4c, 4, true));
        ROW(0x41B65E0Bu);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B65E0Eu);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B65E11u);
        put(g(R::Esi) + 0x48, g(R::Eax), 4, true);
        ROW(0x41B65E14u);
        put(g(R::Esi) + 0x4c, 0, 4, true);
        ROW(0x41B65E1Bu);
        set(R::Eax, load(g(R::Esi) + 0x48, 4, true));
        ROW(0x41B65E1Eu);
        set(R::Ecx, load(g(R::Esi) + 0x4c, 4, true));
        ROW(0x41B65E21u);
        mov_memory(0, g(R::Esi) + 0x30, 16, true, true);
        ROW(0x41B65E25u);
        xor_memory(0, g(R::Eax));
        ROW(0x41B65E28u);
        store_xmm(g(R::Esi) + 0x30, 0, 16, true, true);
        ROW(0x41B65E2Cu);
        put(g(R::Esi) + 0xa8, 0xffffffff, 4, true);
        ROW(0x41B65E36u);
        set(R::Eax, g(R::Esi) + 0x60);
        ROW(0x41B65E39u);
        set(R::Ecx, g(R::Esi) + 0x50);
        ROW(0x41B65E3Cu);
        set(R::Edx, g(R::Esi) + 0x70);
        ROW(0x41B65E3Fu);
        set(R::Edi, g(R::Esi) + 0x30);
        ROW(0x41B65E42u);
        cpu.push_word(g(R::Eax));
        ROW(0x41B65E43u);
        cpu.push_word(g(R::Ecx));
        ROW(0x41B65E44u);
        cpu.push_word(g(R::Edx));
        ROW(0x41B65E45u);
        cpu.push_word(g(R::Edi));
        ROW(0x41B65E46u);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B65E49u);
        invoke(0x41B65E49, Algorithm::Formatter);
        ROW(0x41B65E4Eu);
        add(R::Esp, 0x10);
        ROW(0x41B65E51u);
        set(R::Eax, load(0x42500658, 4, false));
    L41B65E56:
        ROW(0x41B65E56u);
        mov_memory(0, g(R::Eax) + g(R::Edi), 4, false, false);
        ROW(0x41B65E5Bu);
        store_xmm(g(R::Ebx) + 0xc, 0, 4, false, false);
        ROW(0x41B65E60u);
        set(R::Eax, load(0x42518540, 4, false));
        ROW(0x41B65E65u);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x41B65E65));
        ROW(0x41B65E6Cu);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x41B65E6Fu);
        set(R::Ecx, load(0x4250070c, 4, false));
        ROW(0x41B65E75u);
        {
            const U left = g(R::Ecx), right = load(g(R::Eax) + 8, 4, false);
            compare(left, right, 32);
        }
        ROW(0x41B65E7Bu);
        if (greater())
            goto L41B66909;
    L41B65E81:
        ROW(0x41B65E81u);
        set(R::Eax, load(0x425008d0, 4, false));
        ROW(0x41B65E86u);
        {
            const U left = g(R::Eax), right = g(R::Eax);
            logical(left & right, 32);
        }
        ROW(0x41B65E88u);
        if (!equal())
            goto L41B6612C;
        ROW(0x41B65E8Eu);
        put(g(R::Esi) + 4, 0xa045d7fb, 4, true);
        ROW(0x41B65E95u);
        put(g(R::Esi), 0x55f0ac0a, 4, true);
        ROW(0x41B65E9Bu);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B65E9Du);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65EA0u);
        put(g(R::Esi) + 0x64, g(R::Ecx), 4, true);
        ROW(0x41B65EA3u);
        put(g(R::Esi) + 0x60, g(R::Eax), 4, true);
        ROW(0x41B65EA6u);
        put(g(R::Esi) + 4, 0xca35df9d, 4, true);
        ROW(0x41B65EADu);
        put(g(R::Esi), 0x8c5239a0, 4, true);
        ROW(0x41B65EB3u);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B65EB5u);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65EB8u);
        put(g(R::Esi) + 0x6c, g(R::Ecx), 4, true);
        ROW(0x41B65EBBu);
        put(g(R::Esi) + 0x68, g(R::Eax), 4, true);
        ROW(0x41B65EBEu);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B65EC5u);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B65ECBu);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B65ECDu);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65ED0u);
        put(g(R::Esi) + 4, g(R::Ecx), 4, true);
        ROW(0x41B65ED3u);
        put(g(R::Esi), g(R::Eax), 4, true);
        ROW(0x41B65ED5u);
        put(g(R::Esi) + 0x74, 0xca35df9d, 4, true);
        ROW(0x41B65EDCu);
        put(g(R::Esi) + 0x70, 0x8c365cd0, 4, true);
        ROW(0x41B65EE3u);
        set(R::Eax, load(g(R::Esi) + 0x70, 4, true));
        ROW(0x41B65EE6u);
        set(R::Ecx, load(g(R::Esi) + 0x74, 4, true));
        ROW(0x41B65EE9u);
        put(g(R::Esi) + 0xc, g(R::Ecx), 4, true);
        ROW(0x41B65EECu);
        put(g(R::Esi) + 8, g(R::Eax), 4, true);
        ROW(0x41B65EEFu);
        cpu.reg(R::Eax) = cpu.reg(R::Esi);
        ROW(0x41B65EF1u);
        put(g(R::Esi) + 0x70, g(R::Eax), 4, true);
        ROW(0x41B65EF4u);
        put(g(R::Esi) + 0x74, 0, 4, true);
        ROW(0x41B65EFBu);
        set(R::Ecx, load(g(R::Esi) + 0x70, 4, true));
        ROW(0x41B65EFEu);
        set(R::Edx, load(g(R::Esi) + 0x74, 4, true));
        ROW(0x41B65F01u);
        mov_memory(0, g(R::Esi) + 0x60, 16, true, true);
        ROW(0x41B65F05u);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B65F08u);
        store_xmm(g(R::Esi) + 0x60, 0, 16, true, true);
        ROW(0x41B65F0Cu);
        put(g(R::Esi) + 4, 0xae4ad4db, 4, true);
        ROW(0x41B65F13u);
        put(g(R::Esi), 0x5fcda723, 4, true);
        ROW(0x41B65F19u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65F1Bu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65F1Eu);
        put(g(R::Esi) + 0x54, g(R::Edx), 4, true);
        ROW(0x41B65F21u);
        put(g(R::Esi) + 0x50, g(R::Ecx), 4, true);
        ROW(0x41B65F24u);
        put(g(R::Esi) + 4, 0xca35df9d, 4, true);
        ROW(0x41B65F2Bu);
        put(g(R::Esi), 0x8c4439a9, 4, true);
        ROW(0x41B65F31u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65F33u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65F36u);
        put(g(R::Esi) + 0x5c, g(R::Edx), 4, true);
        ROW(0x41B65F39u);
        put(g(R::Esi) + 0x58, g(R::Ecx), 4, true);
        ROW(0x41B65F3Cu);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B65F43u);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B65F49u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65F4Bu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65F4Eu);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B65F51u);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B65F53u);
        put(g(R::Esi) + 0x74, 0xca35df9d, 4, true);
        ROW(0x41B65F5Au);
        put(g(R::Esi) + 0x70, 0x8c365cd0, 4, true);
        ROW(0x41B65F61u);
        set(R::Ecx, load(g(R::Esi) + 0x70, 4, true));
        ROW(0x41B65F64u);
        set(R::Edx, load(g(R::Esi) + 0x74, 4, true));
        ROW(0x41B65F67u);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B65F6Au);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B65F6Du);
        put(g(R::Esi) + 0x70, g(R::Eax), 4, true);
        ROW(0x41B65F70u);
        put(g(R::Esi) + 0x74, 0, 4, true);
        ROW(0x41B65F77u);
        set(R::Ecx, load(g(R::Esi) + 0x70, 4, true));
        ROW(0x41B65F7Au);
        set(R::Edx, load(g(R::Esi) + 0x74, 4, true));
        ROW(0x41B65F7Du);
        mov_memory(0, g(R::Esi) + 0x50, 16, true, true);
        ROW(0x41B65F81u);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B65F84u);
        store_xmm(g(R::Esi) + 0x50, 0, 16, true, true);
        ROW(0x41B65F88u);
        put(g(R::Esi) + 4, 0xa34aebcb, 4, true);
        ROW(0x41B65F8Fu);
        put(g(R::Esi), 0x70f4ac0a, 4, true);
        ROW(0x41B65F95u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65F97u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65F9Au);
        put(g(R::Esi) + 0x74, g(R::Edx), 4, true);
        ROW(0x41B65F9Du);
        put(g(R::Esi) + 0x70, g(R::Ecx), 4, true);
        ROW(0x41B65FA0u);
        put(g(R::Esi) + 4, 0xab5d9cf3, 4, true);
        ROW(0x41B65FA7u);
        put(g(R::Esi), 0xe35f2fb9, 4, true);
        ROW(0x41B65FADu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65FAFu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65FB2u);
        put(g(R::Esi) + 0x7c, g(R::Edx), 4, true);
        ROW(0x41B65FB5u);
        put(g(R::Esi) + 0x78, g(R::Ecx), 4, true);
        ROW(0x41B65FB8u);
        put(g(R::Esi) + 4, 0x790b078b, 4, true);
        ROW(0x41B65FBFu);
        put(g(R::Esi), 0x9a168dd7, 4, true);
        ROW(0x41B65FC5u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65FC7u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65FCAu);
        put(g(R::Esi) + 0x84, g(R::Edx), 4, true);
        ROW(0x41B65FD0u);
        put(g(R::Esi) + 0x80, g(R::Ecx), 4, true);
        ROW(0x41B65FD6u);
        put(g(R::Esi) + 4, 0xf61ceb27, 4, true);
        ROW(0x41B65FDDu);
        put(g(R::Esi), 0xc07ad082, 4, true);
        ROW(0x41B65FE3u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B65FE5u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B65FE8u);
        put(g(R::Esi) + 0x8c, g(R::Edx), 4, true);
        ROW(0x41B65FEEu);
        put(g(R::Esi) + 0x88, g(R::Ecx), 4, true);
        ROW(0x41B65FF4u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B65FFBu);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B66001u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B66003u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B66006u);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B66009u);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B6600Bu);
        put(g(R::Esi) + 0x34, 0xca35df9d, 4, true);
        ROW(0x41B66012u);
        put(g(R::Esi) + 0x30, 0x8c365cd0, 4, true);
        ROW(0x41B66019u);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B6601Cu);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B6601Fu);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B66022u);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B66025u);
        put(g(R::Esi) + 0x34, 0x796e6ae2, 4, true);
        ROW(0x41B6602Cu);
        put(g(R::Esi) + 0x30, 0xce73eab9, 4, true);
        ROW(0x41B66033u);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B66036u);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B66039u);
        put(g(R::Esi) + 0x14, g(R::Edx), 4, true);
        ROW(0x41B6603Cu);
        put(g(R::Esi) + 0x10, g(R::Ecx), 4, true);
        ROW(0x41B6603Fu);
        put(g(R::Esi) + 0x34, 0xf61ceb27, 4, true);
        ROW(0x41B66046u);
        put(g(R::Esi) + 0x30, 0xc07ad082, 4, true);
        ROW(0x41B6604Du);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B66050u);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B66053u);
        put(g(R::Esi) + 0x1c, g(R::Edx), 4, true);
        ROW(0x41B66056u);
        put(g(R::Esi) + 0x18, g(R::Ecx), 4, true);
        ROW(0x41B66059u);
        put(g(R::Esi) + 0x30, g(R::Eax), 4, true);
        ROW(0x41B6605Cu);
        put(g(R::Esi) + 0x34, 0, 4, true);
        ROW(0x41B66063u);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B66066u);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B66069u);
        mov_memory(0, g(R::Esi) + 0x70, 16, true, true);
        ROW(0x41B6606Du);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B66070u);
        store_xmm(g(R::Esi) + 0x70, 0, 16, true, true);
        ROW(0x41B66074u);
        mov_memory(0, g(R::Esi) + 0x80, 16, true, true);
        ROW(0x41B6607Bu);
        xor_memory(0, g(R::Ecx) + 0x10);
        ROW(0x41B6607Fu);
        store_xmm(g(R::Esi) + 0x80, 0, 16, true, true);
        ROW(0x41B66086u);
        put(g(R::Esi) + 4, 0xbc03a4fb, 4, true);
        ROW(0x41B6608Du);
        put(g(R::Esi), 0x39b28042, 4, true);
        ROW(0x41B66093u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B66095u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B66098u);
        put(g(R::Esi) + 0x34, g(R::Edx), 4, true);
        ROW(0x41B6609Bu);
        put(g(R::Esi) + 0x30, g(R::Ecx), 4, true);
        ROW(0x41B6609Eu);
        put(g(R::Esi) + 4, 0xca35d5ad, 4, true);
        ROW(0x41B660A5u);
        put(g(R::Esi), 0xac4535f0, 4, true);
        ROW(0x41B660ABu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B660ADu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B660B0u);
        put(g(R::Esi) + 0x3c, g(R::Edx), 4, true);
        ROW(0x41B660B3u);
        put(g(R::Esi) + 0x38, g(R::Ecx), 4, true);
        ROW(0x41B660B6u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B660BDu);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B660C3u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B660C5u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B660C8u);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B660CBu);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B660CDu);
        put(g(R::Esi) + 0x4c, 0xca35df9d, 4, true);
        ROW(0x41B660D4u);
        put(g(R::Esi) + 0x48, 0x8c365cd0, 4, true);
        ROW(0x41B660DBu);
        set(R::Ecx, load(g(R::Esi) + 0x48, 4, true));
        ROW(0x41B660DEu);
        set(R::Edx, load(g(R::Esi) + 0x4c, 4, true));
        ROW(0x41B660E1u);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B660E4u);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B660E7u);
        put(g(R::Esi) + 0x48, g(R::Eax), 4, true);
        ROW(0x41B660EAu);
        put(g(R::Esi) + 0x4c, 0, 4, true);
        ROW(0x41B660F1u);
        set(R::Eax, load(g(R::Esi) + 0x48, 4, true));
        ROW(0x41B660F4u);
        set(R::Ecx, load(g(R::Esi) + 0x4c, 4, true));
        ROW(0x41B660F7u);
        mov_memory(0, g(R::Esi) + 0x30, 16, true, true);
        ROW(0x41B660FBu);
        xor_memory(0, g(R::Eax));
        ROW(0x41B660FEu);
        store_xmm(g(R::Esi) + 0x30, 0, 16, true, true);
        ROW(0x41B66102u);
        put(g(R::Esi) + 0xa8, 0xffffffff, 4, true);
        ROW(0x41B6610Cu);
        set(R::Eax, g(R::Esi) + 0x60);
        ROW(0x41B6610Fu);
        set(R::Ecx, g(R::Esi) + 0x50);
        ROW(0x41B66112u);
        set(R::Edx, g(R::Esi) + 0x70);
        ROW(0x41B66115u);
        set(R::Edi, g(R::Esi) + 0x30);
        ROW(0x41B66118u);
        cpu.push_word(g(R::Eax));
        ROW(0x41B66119u);
        cpu.push_word(g(R::Ecx));
        ROW(0x41B6611Au);
        cpu.push_word(g(R::Edx));
        ROW(0x41B6611Bu);
        cpu.push_word(g(R::Edi));
        ROW(0x41B6611Cu);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B6611Fu);
        invoke(0x41B6611F, Algorithm::Formatter);
        ROW(0x41B66124u);
        add(R::Esp, 0x10);
        ROW(0x41B66127u);
        set(R::Eax, load(0x425008d0, 4, false));
    L41B6612C:
        ROW(0x41B6612Cu);
        mov_memory(0, g(R::Eax) + g(R::Edi), 4, false, false);
        ROW(0x41B66131u);
        store_xmm(g(R::Ebx) + 0x10, 0, 4, false, false);
        ROW(0x41B66136u);
        set(R::Eax, load(0x42518540, 4, false));
        ROW(0x41B6613Bu);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x41B6613B));
        ROW(0x41B66142u);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x41B66145u);
        set(R::Eax, load(g(R::Eax) + 8, 4, false));
        ROW(0x41B6614Bu);
        {
            const U left = load(0x424fd7ac, 4, false), right = g(R::Eax);
            compare(left, right, 32);
        }
        ROW(0x41B66151u);
        if (greater())
            goto L41B669C3;
    L41B66157:
        ROW(0x41B66157u);
        set(R::Ecx, load(0x424f4b24, 4, false));
        ROW(0x41B6615Du);
        mov_memory(0, g(R::Ecx) + g(R::Edi), 4, false, false);
        ROW(0x41B66162u);
        store_xmm(g(R::Ebx) + 0x14, 0, 4, false, false);
        ROW(0x41B66167u);
        mov_memory(0, g(R::Ecx) + g(R::Edi) + 4, 4, false, false);
        ROW(0x41B6616Du);
        store_xmm(g(R::Ebx) + 0x18, 0, 4, false, false);
        ROW(0x41B66172u);
        mov_memory(0, g(R::Ecx) + g(R::Edi) + 8, 4, false, false);
        ROW(0x41B66178u);
        store_xmm(g(R::Ebx) + 0x1c, 0, 4, false, false);
        ROW(0x41B6617Du);
        {
            const U left = load(0x424fdda0, 4, false), right = g(R::Eax);
            compare(left, right, 32);
        }
        ROW(0x41B66183u);
        if (greater())
            goto L41B669FD;
    L41B66189:
        ROW(0x41B66189u);
        set(R::Eax, load(0x425006e8, 4, false));
        ROW(0x41B6618Eu);
        {
            const U left = g(R::Eax), right = g(R::Eax);
            logical(left & right, 32);
        }
        ROW(0x41B66190u);
        if (!equal())
            goto L41B663B2;
        ROW(0x41B66196u);
        put(g(R::Esi) + 4, 0xbc4fe8e4, 4, true);
        ROW(0x41B6619Du);
        put(g(R::Esi), 0x73d1ac0a, 4, true);
        ROW(0x41B661A3u);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B661A5u);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B661A8u);
        put(g(R::Esi) + 0x74, g(R::Ecx), 4, true);
        ROW(0x41B661ABu);
        put(g(R::Esi) + 0x70, g(R::Eax), 4, true);
        ROW(0x41B661AEu);
        put(g(R::Esi) + 4, 0xca35df9d, 4, true);
        ROW(0x41B661B5u);
        put(g(R::Esi), 0x8c5833b9, 4, true);
        ROW(0x41B661BBu);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B661BDu);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B661C0u);
        put(g(R::Esi) + 0x7c, g(R::Ecx), 4, true);
        ROW(0x41B661C3u);
        put(g(R::Esi) + 0x78, g(R::Eax), 4, true);
        ROW(0x41B661C6u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B661CDu);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B661D3u);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B661D5u);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B661D8u);
        put(g(R::Esi) + 4, g(R::Ecx), 4, true);
        ROW(0x41B661DBu);
        put(g(R::Esi), g(R::Eax), 4, true);
        ROW(0x41B661DDu);
        put(g(R::Esi) + 0x64, 0xca35df9d, 4, true);
        ROW(0x41B661E4u);
        put(g(R::Esi) + 0x60, 0x8c365cd0, 4, true);
        ROW(0x41B661EBu);
        set(R::Eax, load(g(R::Esi) + 0x60, 4, true));
        ROW(0x41B661EEu);
        set(R::Ecx, load(g(R::Esi) + 0x64, 4, true));
        ROW(0x41B661F1u);
        put(g(R::Esi) + 0xc, g(R::Ecx), 4, true);
        ROW(0x41B661F4u);
        put(g(R::Esi) + 8, g(R::Eax), 4, true);
        ROW(0x41B661F7u);
        cpu.reg(R::Eax) = cpu.reg(R::Esi);
        ROW(0x41B661F9u);
        put(g(R::Esi) + 0x60, g(R::Eax), 4, true);
        ROW(0x41B661FCu);
        put(g(R::Esi) + 0x64, 0, 4, true);
        ROW(0x41B66203u);
        set(R::Ecx, load(g(R::Esi) + 0x60, 4, true));
        ROW(0x41B66206u);
        set(R::Edx, load(g(R::Esi) + 0x64, 4, true));
        ROW(0x41B66209u);
        mov_memory(0, g(R::Esi) + 0x70, 16, true, true);
        ROW(0x41B6620Du);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B66210u);
        store_xmm(g(R::Esi) + 0x70, 0, 16, true, true);
        ROW(0x41B66214u);
        put(g(R::Esi) + 4, 0x8a43f7e9, 4, true);
        ROW(0x41B6621Bu);
        put(g(R::Esi), 0x5ecda723, 4, true);
        ROW(0x41B66221u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B66223u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B66226u);
        put(g(R::Esi) + 0x64, g(R::Edx), 4, true);
        ROW(0x41B66229u);
        put(g(R::Esi) + 0x60, g(R::Ecx), 4, true);
        ROW(0x41B6622Cu);
        put(g(R::Esi) + 4, 0xca35dfe4, 4, true);
        ROW(0x41B66233u);
        put(g(R::Esi), 0xf85f28be, 4, true);
        ROW(0x41B66239u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B6623Bu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B6623Eu);
        put(g(R::Esi) + 0x6c, g(R::Edx), 4, true);
        ROW(0x41B66241u);
        put(g(R::Esi) + 0x68, g(R::Ecx), 4, true);
        ROW(0x41B66244u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B6624Bu);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B66251u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B66253u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B66256u);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B66259u);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B6625Bu);
        put(g(R::Esi) + 0x54, 0xca35df9d, 4, true);
        ROW(0x41B66262u);
        put(g(R::Esi) + 0x50, 0x8c365cd0, 4, true);
        ROW(0x41B66269u);
        set(R::Ecx, load(g(R::Esi) + 0x50, 4, true));
        ROW(0x41B6626Cu);
        set(R::Edx, load(g(R::Esi) + 0x54, 4, true));
        ROW(0x41B6626Fu);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B66272u);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B66275u);
        put(g(R::Esi) + 0x50, g(R::Eax), 4, true);
        ROW(0x41B66278u);
        put(g(R::Esi) + 0x54, 0, 4, true);
        ROW(0x41B6627Fu);
        set(R::Ecx, load(g(R::Esi) + 0x50, 4, true));
        ROW(0x41B66282u);
        set(R::Edx, load(g(R::Esi) + 0x54, 4, true));
        ROW(0x41B66285u);
        mov_memory(0, g(R::Esi) + 0x60, 16, true, true);
        ROW(0x41B66289u);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B6628Cu);
        store_xmm(g(R::Esi) + 0x60, 0, 16, true, true);
        ROW(0x41B66290u);
        put(g(R::Esi) + 4, 0xbc4fe8e4, 4, true);
        ROW(0x41B66297u);
        put(g(R::Esi), 0x73d1ac0a, 4, true);
        ROW(0x41B6629Du);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B6629Fu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B662A2u);
        put(g(R::Esi) + 0x54, g(R::Edx), 4, true);
        ROW(0x41B662A5u);
        put(g(R::Esi) + 0x50, g(R::Ecx), 4, true);
        ROW(0x41B662A8u);
        put(g(R::Esi) + 4, 0xca35df9d, 4, true);
        ROW(0x41B662AFu);
        put(g(R::Esi), 0x8c5833b9, 4, true);
        ROW(0x41B662B5u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B662B7u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B662BAu);
        put(g(R::Esi) + 0x5c, g(R::Edx), 4, true);
        ROW(0x41B662BDu);
        put(g(R::Esi) + 0x58, g(R::Ecx), 4, true);
        ROW(0x41B662C0u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B662C7u);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B662CDu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B662CFu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B662D2u);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B662D5u);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B662D7u);
        put(g(R::Esi) + 0x34, 0xca35df9d, 4, true);
        ROW(0x41B662DEu);
        put(g(R::Esi) + 0x30, 0x8c365cd0, 4, true);
        ROW(0x41B662E5u);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B662E8u);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B662EBu);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B662EEu);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B662F1u);
        put(g(R::Esi) + 0x30, g(R::Eax), 4, true);
        ROW(0x41B662F4u);
        put(g(R::Esi) + 0x34, 0, 4, true);
        ROW(0x41B662FBu);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B662FEu);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B66301u);
        mov_memory(0, g(R::Esi) + 0x50, 16, true, true);
        ROW(0x41B66305u);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B66308u);
        store_xmm(g(R::Esi) + 0x50, 0, 16, true, true);
        ROW(0x41B6630Cu);
        put(g(R::Esi) + 4, 0xbc03a4fb, 4, true);
        ROW(0x41B66313u);
        put(g(R::Esi), 0x39b28042, 4, true);
        ROW(0x41B66319u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B6631Bu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B6631Eu);
        put(g(R::Esi) + 0x34, g(R::Edx), 4, true);
        ROW(0x41B66321u);
        put(g(R::Esi) + 0x30, g(R::Ecx), 4, true);
        ROW(0x41B66324u);
        put(g(R::Esi) + 4, 0xca35d5ad, 4, true);
        ROW(0x41B6632Bu);
        put(g(R::Esi), 0xac4535f0, 4, true);
        ROW(0x41B66331u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B66333u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B66336u);
        put(g(R::Esi) + 0x3c, g(R::Edx), 4, true);
        ROW(0x41B66339u);
        put(g(R::Esi) + 0x38, g(R::Ecx), 4, true);
        ROW(0x41B6633Cu);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B66343u);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B66349u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B6634Bu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B6634Eu);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B66351u);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B66353u);
        put(g(R::Esi) + 0x4c, 0xca35df9d, 4, true);
        ROW(0x41B6635Au);
        put(g(R::Esi) + 0x48, 0x8c365cd0, 4, true);
        ROW(0x41B66361u);
        set(R::Ecx, load(g(R::Esi) + 0x48, 4, true));
        ROW(0x41B66364u);
        set(R::Edx, load(g(R::Esi) + 0x4c, 4, true));
        ROW(0x41B66367u);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B6636Au);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B6636Du);
        put(g(R::Esi) + 0x48, g(R::Eax), 4, true);
        ROW(0x41B66370u);
        put(g(R::Esi) + 0x4c, 0, 4, true);
        ROW(0x41B66377u);
        set(R::Eax, load(g(R::Esi) + 0x48, 4, true));
        ROW(0x41B6637Au);
        set(R::Ecx, load(g(R::Esi) + 0x4c, 4, true));
        ROW(0x41B6637Du);
        mov_memory(0, g(R::Esi) + 0x30, 16, true, true);
        ROW(0x41B66381u);
        xor_memory(0, g(R::Eax));
        ROW(0x41B66384u);
        store_xmm(g(R::Esi) + 0x30, 0, 16, true, true);
        ROW(0x41B66388u);
        put(g(R::Esi) + 0xa8, 0xffffffff, 4, true);
        ROW(0x41B66392u);
        set(R::Eax, g(R::Esi) + 0x70);
        ROW(0x41B66395u);
        set(R::Ecx, g(R::Esi) + 0x60);
        ROW(0x41B66398u);
        set(R::Edx, g(R::Esi) + 0x50);
        ROW(0x41B6639Bu);
        set(R::Edi, g(R::Esi) + 0x30);
        ROW(0x41B6639Eu);
        cpu.push_word(g(R::Eax));
        ROW(0x41B6639Fu);
        cpu.push_word(g(R::Ecx));
        ROW(0x41B663A0u);
        cpu.push_word(g(R::Edx));
        ROW(0x41B663A1u);
        cpu.push_word(g(R::Edi));
        ROW(0x41B663A2u);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B663A5u);
        invoke(0x41B663A5, Algorithm::Formatter);
        ROW(0x41B663AAu);
        add(R::Esp, 0x10);
        ROW(0x41B663ADu);
        set(R::Eax, load(0x425006e8, 4, false));
    L41B663B2:
        ROW(0x41B663B2u);
        mov_memory(0, g(R::Eax) + g(R::Edi) + 0x1c, 4, false, false);
        ROW(0x41B663B8u);
        store_xmm(g(R::Ebx) + 0x20, 0, 4, false, false);
        ROW(0x41B663BDu);
        set(R::Eax, load(0x424afd68, 4, false));
        ROW(0x41B663C2u);
        set(R::Eax, load(g(R::Eax), 4, false));
        ROW(0x41B663C4u);
        {
            const U left = g(R::Eax), right = g(R::Eax);
            logical(left & right, 32);
        }
        ROW(0x41B663C6u);
        if (equal())
            goto L41B663F4;
        ROW(0x41B663C8u);
        {
            const U left = g(R::Eax), right = 0xfff;
            compare(left, right, 32);
        }
        ROW(0x41B663CDu);
        if (above())
            goto L41B663F4;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B663F4:
        ROW(0x41B663F4u);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B663FAu);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B663FA));
        ROW(0x41B66401u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B66404u);
        set(R::Ecx, load(g(R::Ecx) + 8, 4, false));
        ROW(0x41B6640Au);
        {
            const U left = g(R::Eax), right = g(R::Edi);
            compare(left, right, 32);
        }
        ROW(0x41B6640Cu);
        if (!equal())
            goto L41B66504;
        ROW(0x41B66412u);
        {
            const U left = load(0x42506c90, 4, false), right = g(R::Ecx);
            compare(left, right, 32);
        }
        ROW(0x41B66418u);
        if (greater())
            goto L41B66B48;
    L41B6641E:
        ROW(0x41B6641Eu);
        set(R::Eax, load(0x42506c8c, 4, false));
        ROW(0x41B66423u);
        {
            const U left = load(g(R::Eax) + g(R::Edi), 4, false), right = 0;
            compare(left, right, 32);
        }
        ROW(0x41B66427u);
        if (equal())
            goto L41B66443;
        ROW(0x41B66429u);
        set(R::Eax, load(0x42518540, 4, false));
        ROW(0x41B6642Eu);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x41B6642E));
        ROW(0x41B66435u);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x41B66438u);
        set(R::Ecx, load(g(R::Eax) + 8, 4, false));
        ROW(0x41B6643Eu);
        goto L41B66504;
    L41B66443:
        ROW(0x41B66443u);
        set(R::Eax, c.common.peb_object());
        ROW(0x41B66449u);
        set(R::Ecx, load(g(R::Eax) + 0xa8, 4, false));
        ROW(0x41B6644Fu);
        add_memory(R::Ecx, g(R::Eax) + 0xa4);
        ROW(0x41B66455u);
        add_memory(R::Ecx, g(R::Eax) + 0xb8);
        ROW(0x41B6645Bu);
        add_memory(R::Ecx, g(R::Eax) + 0xbc);
        ROW(0x41B66461u);
        add_memory(R::Ecx, g(R::Eax) + 0x64);
        ROW(0x41B66464u);
        set(R::Eax, 0xe3515513);
        ROW(0x41B66469u);
        rotate(R::Eax, 3, false);
        ROW(0x41B6646Cu);
        sub(R::Eax, 0x1cd5ba1e);
        ROW(0x41B66471u);
        rotate(R::Eax, 0x13, true);
        ROW(0x41B66474u);
        logic_register(R::Eax, 0x67805f96, true);
        ROW(0x41B66479u); /* masked zero-count rotate preserves deferred GP and conditions */
        ROW(0x41B6647Cu); /* masked zero-count rotate preserves deferred GP and conditions */
        ROW(0x41B6647Fu);
        add(R::Eax, 0x1c5d5ceb);
        ROW(0x41B66484u); /* architectural NOP */
        ROW(0x41B66485u); /* architectural NOP */
        ROW(0x41B66486u); /* architectural NOP */
        ROW(0x41B66487u);
        put(g(R::Esi), g(R::Eax), 4, true);
        ROW(0x41B66489u);
        put(g(R::Esi) + 0xa8, 0xffffffff, 4, true);
        ROW(0x41B66493u);
        {
            const U left = load(g(R::Esi), 4, true), right = g(R::Ecx);
            compare(left, right, 32);
        }
        ROW(0x41B66495u);
        if (equal())
            goto L41B664BB;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B664BB:
        ROW(0x41B664BBu);
        set(R::Eax, c.operands.instruction_operand_word(0x41B664BC));
        ROW(0x41B664C0u); /* architectural NOP */
        ROW(0x41B664C1u); /* architectural NOP */
        ROW(0x41B664C2u); /* architectural NOP */
        ROW(0x41B664C3u); /* architectural NOP */
        ROW(0x41B664C4u); /* architectural NOP */
        ROW(0x41B664C5u); /* architectural NOP */
        ROW(0x41B664C6u); /* architectural NOP */
        ROW(0x41B664C7u); /* architectural NOP */
        ROW(0x41B664C8u); /* architectural NOP */
        ROW(0x41B664C9u); /* architectural NOP */
        ROW(0x41B664CAu); /* architectural NOP */
        ROW(0x41B664CBu); /* architectural NOP */
        ROW(0x41B664CCu); /* architectural NOP */
        ROW(0x41B664CDu); /* architectural NOP */
        ROW(0x41B664CEu); /* architectural NOP */
        ROW(0x41B664CFu); /* architectural NOP */
        ROW(0x41B664D0u); /* architectural NOP */
        ROW(0x41B664D1u); /* architectural NOP */
        ROW(0x41B664D2u); /* architectural NOP */
        ROW(0x41B664D3u); /* architectural NOP */
        ROW(0x41B664D4u); /* architectural NOP */
        ROW(0x41B664D5u); /* architectural NOP */
        ROW(0x41B664D6u); /* masked zero-count rotate preserves deferred GP and conditions */
        ROW(0x41B664D9u); /* architectural NOP */
        ROW(0x41B664DAu); /* architectural NOP */
        ROW(0x41B664DBu); /* architectural NOP */
        ROW(0x41B664DCu);
        goto L41B664DE;
    L41B664DE:
        ROW(0x41B664DEu);
        put(g(R::Esi), g(R::Eax), 4, true);
        ROW(0x41B664E0u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B664E2u);
        set(R::Eax, load(g(R::Ecx), 4, false));
        ROW(0x41B664E4u);
        {
            const U table = g(R::Eax), target = load(table + 0x174);
            invoke(0x41B664E4, Algorithm::Engine, table, target, 6);
        }
        ROW(0x41B664EAu);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B664F0u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B664F0));
        ROW(0x41B664F7u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B664FAu);
        set(R::Ecx, load(g(R::Ecx) + 8, 4, false));
        ROW(0x41B66500u);
        {
            const U left = cpu.reg(R::Eax).read_masked(0xFF), right = cpu.reg(R::Eax).read_masked(0xFF);
            logical(left & right, 8);
        }
        ROW(0x41B66502u);
        if (equal())
            goto L41B6654D;
    L41B66504:
        ROW(0x41B66504u);
        {
            const U left = load(0x42500674, 4, false), right = g(R::Ecx);
            compare(left, right, 32);
        }
        ROW(0x41B6650Au);
        if (greater())
            goto L41B66AA9;
    L41B66510:
        ROW(0x41B66510u);
        set(R::Eax, load(0x42500650, 4, false));
    L41B66515:
        ROW(0x41B66515u);
        mov_memory(0, g(R::Eax) + g(R::Edi), 4, false, false);
        ROW(0x41B6651Au);
        store_xmm(g(R::Ebx) + 0x24, 0, 4, false, false);
        ROW(0x41B6651Fu);
        mov_memory(0, g(R::Eax) + g(R::Edi) + 4, 4, false, false);
        ROW(0x41B66525u);
        store_xmm(g(R::Ebx) + 0x28, 0, 4, false, false);
        ROW(0x41B6652Au);
        mov_memory(0, g(R::Eax) + g(R::Edi) + 8, 4, false, false);
        ROW(0x41B66530u);
        store_xmm(g(R::Ebx) + 0x2c, 0, 4, false, false);
        ROW(0x41B66535u);
        set(R::Eax, load(g(R::Esi) + 0xa0, 4, true));
        ROW(0x41B6653Bu);
        cpu.define_exception_chain_head(g(R::Eax));
        ROW(0x41B66541u);
        cpu.reg(R::Eax) = cpu.reg(R::Ebx);
        ROW(0x41B66543u);
        set(R::Esp, g(R::Ebp) - 0xc);
        ROW(0x41B66546u);
        set(R::Esi, cpu.pop_word());
        ROW(0x41B66547u);
        set(R::Edi, cpu.pop_word());
        ROW(0x41B66548u);
        set(R::Ebx, cpu.pop_word());
        ROW(0x41B66549u);
        set(R::Ebp, cpu.pop_word());
        ROW(0x41B6654Au);
        cpu.return_from_closed(parent.return_eip, 12);
        return;
    L41B6654D:
        ROW(0x41B6654Du);
        {
            const U left = load(0x425008c4, 4, false), right = g(R::Ecx);
            compare(left, right, 32);
        }
        ROW(0x41B66553u);
        if (greater())
            goto L41B66D0C;
    L41B66559:
        ROW(0x41B66559u);
        set(R::Eax, load(0x424fdd7c, 4, false));
        ROW(0x41B6655Eu);
        {
            const U left = g(R::Eax), right = g(R::Eax);
            logical(left & right, 32);
        }
        ROW(0x41B66560u);
        if (!equal())
            goto L41B66515;
        ROW(0x41B66562u);
        put(g(R::Esi) + 4, 0xa847e8ee, 4, true);
        ROW(0x41B66569u);
        put(g(R::Esi), 0x78f39603, 4, true);
        ROW(0x41B6656Fu);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B66571u);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B66574u);
        put(g(R::Esi) + 0x74, g(R::Ecx), 4, true);
        ROW(0x41B66577u);
        put(g(R::Esi) + 0x70, g(R::Eax), 4, true);
        ROW(0x41B6657Au);
        put(g(R::Esi) + 4, 0xca35df9d, 4, true);
        ROW(0x41B66581u);
        put(g(R::Esi), 0x8c365cd0, 4, true);
        ROW(0x41B66587u);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B66589u);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B6658Cu);
        put(g(R::Esi) + 0x7c, g(R::Ecx), 4, true);
        ROW(0x41B6658Fu);
        put(g(R::Esi) + 0x78, g(R::Eax), 4, true);
        ROW(0x41B66592u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B66599u);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B6659Fu);
        set(R::Eax, load(g(R::Esi), 4, true));
        ROW(0x41B665A1u);
        set(R::Ecx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B665A4u);
        put(g(R::Esi) + 4, g(R::Ecx), 4, true);
        ROW(0x41B665A7u);
        put(g(R::Esi), g(R::Eax), 4, true);
        ROW(0x41B665A9u);
        put(g(R::Esi) + 0x64, 0xca35df9d, 4, true);
        ROW(0x41B665B0u);
        put(g(R::Esi) + 0x60, 0x8c365cd0, 4, true);
        ROW(0x41B665B7u);
        set(R::Eax, load(g(R::Esi) + 0x60, 4, true));
        ROW(0x41B665BAu);
        set(R::Ecx, load(g(R::Esi) + 0x64, 4, true));
        ROW(0x41B665BDu);
        put(g(R::Esi) + 0xc, g(R::Ecx), 4, true);
        ROW(0x41B665C0u);
        put(g(R::Esi) + 8, g(R::Eax), 4, true);
        ROW(0x41B665C3u);
        cpu.reg(R::Eax) = cpu.reg(R::Esi);
        ROW(0x41B665C5u);
        put(g(R::Esi) + 0x60, g(R::Eax), 4, true);
        ROW(0x41B665C8u);
        put(g(R::Esi) + 0x64, 0, 4, true);
        ROW(0x41B665CFu);
        set(R::Ecx, load(g(R::Esi) + 0x60, 4, true));
        ROW(0x41B665D2u);
        set(R::Edx, load(g(R::Esi) + 0x64, 4, true));
        ROW(0x41B665D5u);
        mov_memory(0, g(R::Esi) + 0x70, 16, true, true);
        ROW(0x41B665D9u);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B665DCu);
        store_xmm(g(R::Esi) + 0x70, 0, 16, true, true);
        ROW(0x41B665E0u);
        put(g(R::Esi) + 4, 0x9f43f7e9, 4, true);
        ROW(0x41B665E7u);
        put(g(R::Esi), 0x5ecda723, 4, true);
        ROW(0x41B665EDu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B665EFu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B665F2u);
        put(g(R::Esi) + 0x64, g(R::Edx), 4, true);
        ROW(0x41B665F5u);
        put(g(R::Esi) + 0x60, g(R::Ecx), 4, true);
        ROW(0x41B665F8u);
        put(g(R::Esi) + 4, 0xca35dfef, 4, true);
        ROW(0x41B665FFu);
        put(g(R::Esi), 0xe94f3dbc, 4, true);
        ROW(0x41B66605u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B66607u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B6660Au);
        put(g(R::Esi) + 0x6c, g(R::Edx), 4, true);
        ROW(0x41B6660Du);
        put(g(R::Esi) + 0x68, g(R::Ecx), 4, true);
        ROW(0x41B66610u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B66617u);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B6661Du);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B6661Fu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B66622u);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B66625u);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B66627u);
        put(g(R::Esi) + 0x54, 0xca35df9d, 4, true);
        ROW(0x41B6662Eu);
        put(g(R::Esi) + 0x50, 0x8c365cd0, 4, true);
        ROW(0x41B66635u);
        set(R::Ecx, load(g(R::Esi) + 0x50, 4, true));
        ROW(0x41B66638u);
        set(R::Edx, load(g(R::Esi) + 0x54, 4, true));
        ROW(0x41B6663Bu);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B6663Eu);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B66641u);
        put(g(R::Esi) + 0x50, g(R::Eax), 4, true);
        ROW(0x41B66644u);
        put(g(R::Esi) + 0x54, 0, 4, true);
        ROW(0x41B6664Bu);
        set(R::Ecx, load(g(R::Esi) + 0x50, 4, true));
        ROW(0x41B6664Eu);
        set(R::Edx, load(g(R::Esi) + 0x54, 4, true));
        ROW(0x41B66651u);
        mov_memory(0, g(R::Esi) + 0x60, 16, true, true);
        ROW(0x41B66655u);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B66658u);
        store_xmm(g(R::Esi) + 0x60, 0, 16, true, true);
        ROW(0x41B6665Cu);
        put(g(R::Esi) + 4, 0xae53f7e1, 4, true);
        ROW(0x41B66663u);
        put(g(R::Esi), 0x4ae69620, 4, true);
        ROW(0x41B66669u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B6666Bu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B6666Eu);
        put(g(R::Esi) + 0x54, g(R::Edx), 4, true);
        ROW(0x41B66671u);
        put(g(R::Esi) + 0x50, g(R::Ecx), 4, true);
        ROW(0x41B66674u);
        put(g(R::Esi) + 4, 0xca46baf1, 4, true);
        ROW(0x41B6667Bu);
        put(g(R::Esi), 0xeb581dbc, 4, true);
        ROW(0x41B66681u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B66683u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B66686u);
        put(g(R::Esi) + 0x5c, g(R::Edx), 4, true);
        ROW(0x41B66689u);
        put(g(R::Esi) + 0x58, g(R::Ecx), 4, true);
        ROW(0x41B6668Cu);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B66693u);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B66699u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B6669Bu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B6669Eu);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B666A1u);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B666A3u);
        put(g(R::Esi) + 0x34, 0xca35df9d, 4, true);
        ROW(0x41B666AAu);
        put(g(R::Esi) + 0x30, 0x8c365cd0, 4, true);
        ROW(0x41B666B1u);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B666B4u);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B666B7u);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B666BAu);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B666BDu);
        put(g(R::Esi) + 0x30, g(R::Eax), 4, true);
        ROW(0x41B666C0u);
        put(g(R::Esi) + 0x34, 0, 4, true);
        ROW(0x41B666C7u);
        set(R::Ecx, load(g(R::Esi) + 0x30, 4, true));
        ROW(0x41B666CAu);
        set(R::Edx, load(g(R::Esi) + 0x34, 4, true));
        ROW(0x41B666CDu);
        mov_memory(0, g(R::Esi) + 0x50, 16, true, true);
        ROW(0x41B666D1u);
        xor_memory(0, g(R::Ecx));
        ROW(0x41B666D4u);
        store_xmm(g(R::Esi) + 0x50, 0, 16, true, true);
        ROW(0x41B666D8u);
        put(g(R::Esi) + 4, 0xbc03a4fb, 4, true);
        ROW(0x41B666DFu);
        put(g(R::Esi), 0x39b28042, 4, true);
        ROW(0x41B666E5u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B666E7u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B666EAu);
        put(g(R::Esi) + 0x34, g(R::Edx), 4, true);
        ROW(0x41B666EDu);
        put(g(R::Esi) + 0x30, g(R::Ecx), 4, true);
        ROW(0x41B666F0u);
        put(g(R::Esi) + 4, 0xca35d5ad, 4, true);
        ROW(0x41B666F7u);
        put(g(R::Esi), 0xac4535f0, 4, true);
        ROW(0x41B666FDu);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B666FFu);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B66702u);
        put(g(R::Esi) + 0x3c, g(R::Edx), 4, true);
        ROW(0x41B66705u);
        put(g(R::Esi) + 0x38, g(R::Ecx), 4, true);
        ROW(0x41B66708u);
        put(g(R::Esi) + 4, 0xcf268488, 4, true);
        ROW(0x41B6670Fu);
        put(g(R::Esi), 0x1c92f367, 4, true);
        ROW(0x41B66715u);
        set(R::Ecx, load(g(R::Esi), 4, true));
        ROW(0x41B66717u);
        set(R::Edx, load(g(R::Esi) + 4, 4, true));
        ROW(0x41B6671Au);
        put(g(R::Esi) + 4, g(R::Edx), 4, true);
        ROW(0x41B6671Du);
        put(g(R::Esi), g(R::Ecx), 4, true);
        ROW(0x41B6671Fu);
        put(g(R::Esi) + 0x4c, 0xca35df9d, 4, true);
        ROW(0x41B66726u);
        put(g(R::Esi) + 0x48, 0x8c365cd0, 4, true);
        ROW(0x41B6672Du);
        set(R::Ecx, load(g(R::Esi) + 0x48, 4, true));
        ROW(0x41B66730u);
        set(R::Edx, load(g(R::Esi) + 0x4c, 4, true));
        ROW(0x41B66733u);
        put(g(R::Esi) + 0xc, g(R::Edx), 4, true);
        ROW(0x41B66736u);
        put(g(R::Esi) + 8, g(R::Ecx), 4, true);
        ROW(0x41B66739u);
        put(g(R::Esi) + 0x48, g(R::Eax), 4, true);
        ROW(0x41B6673Cu);
        put(g(R::Esi) + 0x4c, 0, 4, true);
        ROW(0x41B66743u);
        set(R::Eax, load(g(R::Esi) + 0x48, 4, true));
        ROW(0x41B66746u);
        set(R::Ecx, load(g(R::Esi) + 0x4c, 4, true));
        ROW(0x41B66749u);
        mov_memory(0, g(R::Esi) + 0x30, 16, true, true);
        ROW(0x41B6674Du);
        xor_memory(0, g(R::Eax));
        ROW(0x41B66750u);
        store_xmm(g(R::Esi) + 0x30, 0, 16, true, true);
        ROW(0x41B66754u);
        put(g(R::Esi) + 0xa8, 0xffffffff, 4, true);
        ROW(0x41B6675Eu);
        set(R::Eax, g(R::Esi) + 0x70);
        ROW(0x41B66761u);
        set(R::Ecx, g(R::Esi) + 0x60);
        ROW(0x41B66764u);
        set(R::Edx, g(R::Esi) + 0x50);
        ROW(0x41B66767u);
        set(R::Edi, g(R::Esi) + 0x30);
        ROW(0x41B6676Au);
        cpu.push_word(g(R::Eax));
        ROW(0x41B6676Bu);
        cpu.push_word(g(R::Ecx));
        ROW(0x41B6676Cu);
        cpu.push_word(g(R::Edx));
        ROW(0x41B6676Du);
        cpu.push_word(g(R::Edi));
        ROW(0x41B6676Eu);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B66771u);
        invoke(0x41B66771, Algorithm::Formatter);
        ROW(0x41B66776u);
        add(R::Esp, 0x10);
        ROW(0x41B66779u);
        set(R::Eax, load(0x424fdd7c, 4, false));
        ROW(0x41B6677Eu);
        goto L41B66515;
    L41B66783:
        ROW(0x41B66783u);
        cpu.push_word(0x424b0408);
        ROW(0x41B66788u);
        invoke(0x41B66788, Algorithm::Header);
        ROW(0x41B6678Du);
        add(R::Esp, 4);
        ROW(0x41B66790u);
        {
            const U left = load(0x424b0408, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66797u);
        if (!equal())
            goto L41B65B3F;
        ROW(0x41B6679Du);
        put(g(R::Esi) + 0x2c, g(R::Ebx), 4, true);
        ROW(0x41B667A0u);
        set(R::Eax, load(0x424b1c50, 4, false));
        ROW(0x41B667A5u);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B667ABu);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B667AB));
        ROW(0x41B667B2u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B667B5u);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 8, 4, false);
            compare(left, right, 32);
        }
        ROW(0x41B667BBu);
        if (greater())
            goto L41B66DB0;
    L41B667C1:
        ROW(0x41B667C1u);
        put(g(R::Esi) + 0xa8, 0, 4, true);
        ROW(0x41B667CBu);
        set(R::Ecx, 0x424f4b04);
        ROW(0x41B667D0u);
        cpu.push_word(0);
        ROW(0x41B667D2u);
        cpu.push_word(0x97b54024);
        ROW(0x41B667D7u);
        cpu.push_word(0x801ee124);
        ROW(0x41B667DCu);
        invoke(0x41B667DC, Algorithm::Property);
        ROW(0x41B667E1u);
        set(R::Ecx, g(R::Eax) - 0x12001);
        ROW(0x41B667E7u);
        {
            const U left = g(R::Ecx), right = 0xfffedefe;
            compare(left, right, 32);
        }
        ROW(0x41B667EDu);
        if (above())
            goto L41B66804;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B66804:
        ROW(0x41B66804u);
        put(0x424f6398, g(R::Eax), 4, false);
        ROW(0x41B66809u);
        cpu.push_word(0x424b0408);
        ROW(0x41B6680Eu);
        invoke(0x41B6680E, Algorithm::Footer);
        ROW(0x41B66813u);
        add(R::Esp, 4);
        ROW(0x41B66816u);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B66819u);
        goto L41B65B3F;
    L41B6681E:
        ROW(0x41B6681Eu);
        put(g(R::Esi) + 0x2c, g(R::Ebx), 4, true);
        ROW(0x41B66821u);
        cpu.push_word(0x424b03c0);
        ROW(0x41B66826u);
        invoke(0x41B66826, Algorithm::Header);
        ROW(0x41B6682Bu);
        add(R::Esp, 4);
        ROW(0x41B6682Eu);
        {
            const U left = load(0x424b03c0, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66835u);
        set(R::Eax, load(0x42518540, 4, false));
        ROW(0x41B6683Au);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x41B6683A));
        ROW(0x41B66841u);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x41B66844u);
        set(R::Eax, load(g(R::Eax) + 8, 4, false));
        ROW(0x41B6684Au);
        if (equal())
            goto L41B66BFC;
        ROW(0x41B66850u);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B66853u);
        goto L41B65B8E;
    L41B66858:
        ROW(0x41B66858u);
        cpu.push_word(0x425006fc);
        ROW(0x41B6685Du);
        invoke(0x41B6685D, Algorithm::Header);
        ROW(0x41B66862u);
        add(R::Esp, 4);
        ROW(0x41B66865u);
        {
            const U left = load(0x425006fc, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B6686Cu);
        if (!equal())
            goto L41B65BAB;
        ROW(0x41B66872u);
        put(g(R::Esi) + 0x2c, g(R::Ebx), 4, true);
        ROW(0x41B66875u);
        set(R::Eax, load(0x424b1c50, 4, false));
        ROW(0x41B6687Au);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B66880u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B66880));
        ROW(0x41B66887u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B6688Au);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 8, 4, false);
            compare(left, right, 32);
        }
        ROW(0x41B66890u);
        if (greater())
            goto L41B66E07;
    L41B66896:
        ROW(0x41B66896u);
        put(g(R::Esi) + 0xa8, 2, 4, true);
        ROW(0x41B668A0u);
        set(R::Ecx, 0x424f4b04);
        ROW(0x41B668A5u);
        cpu.push_word(0);
        ROW(0x41B668A7u);
        cpu.push_word(0x877b7f0d);
        ROW(0x41B668ACu);
        cpu.push_word(0x72822e7f);
        ROW(0x41B668B1u);
        invoke(0x41B668B1, Algorithm::Property);
        ROW(0x41B668B6u);
        set(R::Ecx, g(R::Eax) - 0x12001);
        ROW(0x41B668BCu);
        {
            const U left = g(R::Ecx), right = 0xfffedefe;
            compare(left, right, 32);
        }
        ROW(0x41B668C2u);
        if (above())
            goto L41B668E9;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B668E9:
        ROW(0x41B668E9u);
        add(R::Eax, 0xFFFFFFACu);
        ROW(0x41B668ECu);
        put(0x42500658, g(R::Eax), 4, false);
        ROW(0x41B668F1u);
        cpu.push_word(0x425006fc);
        ROW(0x41B668F6u);
        invoke(0x41B668F6, Algorithm::Footer);
        ROW(0x41B668FBu);
        add(R::Esp, 4);
        ROW(0x41B668FEu);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B66901u);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B66904u);
        goto L41B65BAB;
    L41B66909:
        ROW(0x41B66909u);
        cpu.push_word(0x4250070c);
        ROW(0x41B6690Eu);
        invoke(0x41B6690E, Algorithm::Header);
        ROW(0x41B66913u);
        add(R::Esp, 4);
        ROW(0x41B66916u);
        {
            const U left = load(0x4250070c, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B6691Du);
        if (!equal())
            goto L41B65E81;
        ROW(0x41B66923u);
        put(g(R::Esi) + 0x2c, g(R::Ebx), 4, true);
        ROW(0x41B66926u);
        set(R::Eax, load(0x424b1c50, 4, false));
        ROW(0x41B6692Bu);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B66931u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B66931));
        ROW(0x41B66938u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B6693Bu);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 8, 4, false);
            compare(left, right, 32);
        }
        ROW(0x41B66941u);
        if (greater())
            goto L41B66E68;
    L41B66947:
        ROW(0x41B66947u);
        put(g(R::Esi) + 0xa8, 3, 4, true);
        ROW(0x41B66951u);
        set(R::Ecx, 0x424f4b04);
        ROW(0x41B66956u);
        cpu.push_word(0);
        ROW(0x41B66958u);
        cpu.push_word(0x877b7f0d);
        ROW(0x41B6695Du);
        cpu.push_word(0x72822e7f);
        ROW(0x41B66962u);
        invoke(0x41B66962, Algorithm::Property);
        ROW(0x41B66967u);
        set(R::Ecx, g(R::Eax) - 0x12001);
        ROW(0x41B6696Du);
        {
            const U left = g(R::Ecx), right = 0xfffedefe;
            compare(left, right, 32);
        }
        ROW(0x41B66973u);
        if (above())
            goto L41B669A3;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B669A3:
        ROW(0x41B669A3u);
        add(R::Eax, 0xFFFFFFB0u);
        ROW(0x41B669A6u);
        put(0x425008d0, g(R::Eax), 4, false);
        ROW(0x41B669ABu);
        cpu.push_word(0x4250070c);
        ROW(0x41B669B0u);
        invoke(0x41B669B0, Algorithm::Footer);
        ROW(0x41B669B5u);
        add(R::Esp, 4);
        ROW(0x41B669B8u);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B669BBu);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B669BEu);
        goto L41B65E81;
    L41B669C3:
        ROW(0x41B669C3u);
        put(g(R::Esi) + 0x2c, g(R::Ebx), 4, true);
        ROW(0x41B669C6u);
        cpu.push_word(0x424fd7ac);
        ROW(0x41B669CBu);
        invoke(0x41B669CB, Algorithm::Header);
        ROW(0x41B669D0u);
        add(R::Esp, 4);
        ROW(0x41B669D3u);
        {
            const U left = load(0x424fd7ac, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B669DAu);
        set(R::Eax, load(0x42518540, 4, false));
        ROW(0x41B669DFu);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x41B669DF));
        ROW(0x41B669E6u);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x41B669E9u);
        set(R::Eax, load(g(R::Eax) + 8, 4, false));
        ROW(0x41B669EFu);
        if (equal())
            goto L41B66C84;
        ROW(0x41B669F5u);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B669F8u);
        goto L41B66157;
    L41B669FD:
        ROW(0x41B669FDu);
        cpu.push_word(0x424fdda0);
        ROW(0x41B66A02u);
        invoke(0x41B66A02, Algorithm::Header);
        ROW(0x41B66A07u);
        add(R::Esp, 4);
        ROW(0x41B66A0Au);
        {
            const U left = load(0x424fdda0, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66A11u);
        if (!equal())
            goto L41B66189;
        ROW(0x41B66A17u);
        put(g(R::Esi) + 0x2c, g(R::Ebx), 4, true);
        ROW(0x41B66A1Au);
        set(R::Eax, load(0x424b1c50, 4, false));
        ROW(0x41B66A1Fu);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B66A25u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B66A25));
        ROW(0x41B66A2Cu);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B66A2Fu);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 8, 4, false);
            compare(left, right, 32);
        }
        ROW(0x41B66A35u);
        if (greater())
            goto L41B66EC9;
    L41B66A3B:
        ROW(0x41B66A3Bu);
        put(g(R::Esi) + 0xa8, 5, 4, true);
        ROW(0x41B66A45u);
        set(R::Ecx, 0x424f4b04);
        ROW(0x41B66A4Au);
        cpu.push_word(0);
        ROW(0x41B66A4Cu);
        cpu.push_word(0x9e175fdd);
        ROW(0x41B66A51u);
        cpu.push_word(0x66a47c54);
        ROW(0x41B66A56u);
        invoke(0x41B66A56, Algorithm::Property);
        ROW(0x41B66A5Bu);
        set(R::Ecx, g(R::Eax) - 0x12001);
        ROW(0x41B66A61u);
        {
            const U left = g(R::Ecx), right = 0xfffedefe;
            compare(left, right, 32);
        }
        ROW(0x41B66A67u);
        if (above())
            goto L41B66A8C;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B66A8C:
        ROW(0x41B66A8Cu);
        put(0x425006e8, g(R::Eax), 4, false);
        ROW(0x41B66A91u);
        cpu.push_word(0x424fdda0);
        ROW(0x41B66A96u);
        invoke(0x41B66A96, Algorithm::Footer);
        ROW(0x41B66A9Bu);
        add(R::Esp, 4);
        ROW(0x41B66A9Eu);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B66AA1u);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B66AA4u);
        goto L41B66189;
    L41B66AA9:
        ROW(0x41B66AA9u);
        cpu.push_word(0x42500674);
        ROW(0x41B66AAEu);
        invoke(0x41B66AAE, Algorithm::Header);
        ROW(0x41B66AB3u);
        add(R::Esp, 4);
        ROW(0x41B66AB6u);
        {
            const U left = load(0x42500674, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66ABDu);
        if (!equal())
            goto L41B66510;
        ROW(0x41B66AC3u);
        put(g(R::Esi) + 0x2c, g(R::Ebx), 4, true);
        ROW(0x41B66AC6u);
        set(R::Eax, load(0x424b1c50, 4, false));
        ROW(0x41B66ACBu);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B66AD1u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B66AD1));
        ROW(0x41B66AD8u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B66ADBu);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 8, 4, false);
            compare(left, right, 32);
        }
        ROW(0x41B66AE1u);
        if (greater())
            goto L41B66FEC;
    L41B66AE7:
        ROW(0x41B66AE7u);
        put(g(R::Esi) + 0xa8, 8, 4, true);
        ROW(0x41B66AF1u);
        set(R::Ecx, 0x424f4b04);
        ROW(0x41B66AF6u);
        cpu.push_word(0);
        ROW(0x41B66AF8u);
        cpu.push_word(0xaf16f14c);
        ROW(0x41B66AFDu);
        cpu.push_word(0x72822e7f);
        ROW(0x41B66B02u);
        invoke(0x41B66B02, Algorithm::Property);
        ROW(0x41B66B07u);
        set(R::Ecx, g(R::Eax) - 0x12001);
        ROW(0x41B66B0Du);
        {
            const U left = g(R::Ecx), right = 0xfffedefe;
            compare(left, right, 32);
        }
        ROW(0x41B66B13u);
        if (above())
            goto L41B66B2B;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B66B2B:
        ROW(0x41B66B2Bu);
        put(0x42500650, g(R::Eax), 4, false);
        ROW(0x41B66B30u);
        cpu.push_word(0x42500674);
        ROW(0x41B66B35u);
        invoke(0x41B66B35, Algorithm::Footer);
        ROW(0x41B66B3Au);
        add(R::Esp, 4);
        ROW(0x41B66B3Du);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B66B40u);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B66B43u);
        goto L41B66510;
    L41B66B48:
        ROW(0x41B66B48u);
        cpu.push_word(0x42506c90);
        ROW(0x41B66B4Du);
        invoke(0x41B66B4D, Algorithm::Header);
        ROW(0x41B66B52u);
        add(R::Esp, 4);
        ROW(0x41B66B55u);
        {
            const U left = load(0x42506c90, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66B5Cu);
        if (!equal())
            goto L41B6641E;
        ROW(0x41B66B62u);
        put(g(R::Esi) + 0x2c, g(R::Ebx), 4, true);
        ROW(0x41B66B65u);
        set(R::Eax, load(0x424b1c50, 4, false));
        ROW(0x41B66B6Au);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B66B70u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B66B70));
        ROW(0x41B66B77u);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B66B7Au);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 8, 4, false);
            compare(left, right, 32);
        }
        ROW(0x41B66B80u);
        if (greater())
            goto L41B6704D;
    L41B66B86:
        ROW(0x41B66B86u);
        put(g(R::Esi) + 0xa8, 6, 4, true);
        ROW(0x41B66B90u);
        set(R::Ecx, 0x424f4b04);
        ROW(0x41B66B95u);
        cpu.push_word(0);
        ROW(0x41B66B97u);
        cpu.push_word(0x3c4b0e07);
        ROW(0x41B66B9Cu);
        cpu.push_word(0x801ee124);
        ROW(0x41B66BA1u);
        invoke(0x41B66BA1, Algorithm::Property);
        ROW(0x41B66BA6u);
        set(R::Ecx, g(R::Eax) - 0x12001);
        ROW(0x41B66BACu);
        {
            const U left = g(R::Ecx), right = 0xfffedefe;
            compare(left, right, 32);
        }
        ROW(0x41B66BB2u);
        if (above())
            goto L41B66BDF;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B66BDF:
        ROW(0x41B66BDFu);
        put(0x42506c8c, g(R::Eax), 4, false);
        ROW(0x41B66BE4u);
        cpu.push_word(0x42506c90);
        ROW(0x41B66BE9u);
        invoke(0x41B66BE9, Algorithm::Footer);
        ROW(0x41B66BEEu);
        add(R::Esp, 4);
        ROW(0x41B66BF1u);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B66BF4u);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B66BF7u);
        goto L41B6641E;
    L41B66BFC:
        ROW(0x41B66BFCu);
        {
            const U left = load(0x424b1c50, 4, false), right = g(R::Eax);
            compare(left, right, 32);
        }
        ROW(0x41B66C02u);
        if (greater())
            goto L41B66F2A;
    L41B66C08:
        ROW(0x41B66C08u);
        put(g(R::Esi) + 0xa8, 1, 4, true);
        ROW(0x41B66C12u);
        set(R::Ecx, 0x424f4b04);
        ROW(0x41B66C17u);
        cpu.push_word(0);
        ROW(0x41B66C19u);
        cpu.push_word(0x42aa3499);
        ROW(0x41B66C1Eu);
        cpu.push_word(0x801ee124);
        ROW(0x41B66C23u);
        invoke(0x41B66C23, Algorithm::Property);
        ROW(0x41B66C28u);
        set(R::Ecx, g(R::Eax) - 0x12001);
        ROW(0x41B66C2Eu);
        {
            const U left = g(R::Ecx), right = 0xfffedefe;
            compare(left, right, 32);
        }
        ROW(0x41B66C34u);
        if (above())
            goto L41B66C52;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B66C52:
        ROW(0x41B66C52u);
        put(0x424b03d0, g(R::Eax), 4, false);
        ROW(0x41B66C57u);
        cpu.push_word(0x424b03c0);
        ROW(0x41B66C5Cu);
        invoke(0x41B66C5C, Algorithm::Footer);
        ROW(0x41B66C61u);
        add(R::Esp, 4);
        ROW(0x41B66C64u);
        set(R::Eax, load(0x42518540, 4, false));
        ROW(0x41B66C69u);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x41B66C69));
        ROW(0x41B66C70u);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x41B66C73u);
        set(R::Eax, load(g(R::Eax) + 8, 4, false));
        ROW(0x41B66C79u);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B66C7Cu);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B66C7Fu);
        goto L41B65B8E;
    L41B66C84:
        ROW(0x41B66C84u);
        {
            const U left = load(0x424b1c50, 4, false), right = g(R::Eax);
            compare(left, right, 32);
        }
        ROW(0x41B66C8Au);
        if (greater())
            goto L41B66F8B;
    L41B66C90:
        ROW(0x41B66C90u);
        put(g(R::Esi) + 0xa8, 4, 4, true);
        ROW(0x41B66C9Au);
        set(R::Ecx, 0x424f4b04);
        ROW(0x41B66C9Fu);
        cpu.push_word(0);
        ROW(0x41B66CA1u);
        cpu.push_word(0xa07b2cb7);
        ROW(0x41B66CA6u);
        cpu.push_word(0x66a47c54);
        ROW(0x41B66CABu);
        invoke(0x41B66CAB, Algorithm::Property);
        ROW(0x41B66CB0u);
        set(R::Ecx, g(R::Eax) - 0x12001);
        ROW(0x41B66CB6u);
        {
            const U left = g(R::Ecx), right = 0xfffedefe;
            compare(left, right, 32);
        }
        ROW(0x41B66CBCu);
        if (above())
            goto L41B66CDA;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B66CDA:
        ROW(0x41B66CDAu);
        put(0x424f4b24, g(R::Eax), 4, false);
        ROW(0x41B66CDFu);
        cpu.push_word(0x424fd7ac);
        ROW(0x41B66CE4u);
        invoke(0x41B66CE4, Algorithm::Footer);
        ROW(0x41B66CE9u);
        add(R::Esp, 4);
        ROW(0x41B66CECu);
        set(R::Eax, load(0x42518540, 4, false));
        ROW(0x41B66CF1u);
        set(R::Ecx, c.data.tls_array_word_for_fs2c_load(0x41B66CF1));
        ROW(0x41B66CF8u);
        set(R::Eax, load(g(R::Ecx) + g(R::Eax) * 4, 4, false));
        ROW(0x41B66CFBu);
        set(R::Eax, load(g(R::Eax) + 8, 4, false));
        ROW(0x41B66D01u);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B66D04u);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B66D07u);
        goto L41B66157;
    L41B66D0C:
        ROW(0x41B66D0Cu);
        cpu.push_word(0x425008c4);
        ROW(0x41B66D11u);
        invoke(0x41B66D11, Algorithm::Header);
        ROW(0x41B66D16u);
        add(R::Esp, 4);
        ROW(0x41B66D19u);
        {
            const U left = load(0x425008c4, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66D20u);
        if (!equal())
            goto L41B66559;
        ROW(0x41B66D26u);
        put(g(R::Esi) + 0x2c, g(R::Ebx), 4, true);
        ROW(0x41B66D29u);
        set(R::Eax, load(0x424b1c50, 4, false));
        ROW(0x41B66D2Eu);
        set(R::Ecx, load(0x42518540, 4, false));
        ROW(0x41B66D34u);
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x41B66D34));
        ROW(0x41B66D3Bu);
        set(R::Ecx, load(g(R::Edx) + g(R::Ecx) * 4, 4, false));
        ROW(0x41B66D3Eu);
        {
            const U left = g(R::Eax), right = load(g(R::Ecx) + 8, 4, false);
            compare(left, right, 32);
        }
        ROW(0x41B66D44u);
        if (greater())
            goto L41B670AE;
    L41B66D4A:
        ROW(0x41B66D4Au);
        put(g(R::Esi) + 0xa8, 7, 4, true);
        ROW(0x41B66D54u);
        set(R::Ecx, 0x424f4b04);
        ROW(0x41B66D59u);
        cpu.push_word(0);
        ROW(0x41B66D5Bu);
        cpu.push_word(0xdb4286d);
        ROW(0x41B66D60u);
        cpu.push_word(0x801ee124);
        ROW(0x41B66D65u);
        invoke(0x41B66D65, Algorithm::Property);
        ROW(0x41B66D6Au);
        set(R::Ecx, g(R::Eax) - 0x12001);
        ROW(0x41B66D70u);
        {
            const U left = g(R::Ecx), right = 0xfffedefe;
            compare(left, right, 32);
        }
        ROW(0x41B66D76u);
        if (above())
            goto L41B66D90;
        throw UnsupportedCandidateNativeAbiPath("constructor reached an opaque guard alternative");
    L41B66D90:
        ROW(0x41B66D90u);
        add(R::Eax, 4);
        ROW(0x41B66D93u);
        put(0x424fdd7c, g(R::Eax), 4, false);
        ROW(0x41B66D98u);
        cpu.push_word(0x425008c4);
        ROW(0x41B66D9Du);
        invoke(0x41B66D9D, Algorithm::Footer);
        ROW(0x41B66DA2u);
        add(R::Esp, 4);
        ROW(0x41B66DA5u);
        set(R::Ebx, load(g(R::Esi) + 0x2c, 4, true));
        ROW(0x41B66DA8u);
        set(R::Edi, load(g(R::Ebp) + 8, 4, true));
        ROW(0x41B66DABu);
        goto L41B66559;
    L41B66DB0:
        ROW(0x41B66DB0u);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66DB5u);
        invoke(0x41B66DB5, Algorithm::Header);
        ROW(0x41B66DBAu);
        add(R::Esp, 4);
        ROW(0x41B66DBDu);
        {
            const U left = load(0x424b1c50, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66DC4u);
        if (!equal())
            goto L41B667C1;
        ROW(0x41B66DCAu);
        put(0x424f4b04, 0, 4, false);
        ROW(0x41B66DD4u);
        put(0x424f4b08, 0, 4, false);
        ROW(0x41B66DDEu);
        put(0x424f4b0c, 0, 4, false);
        ROW(0x41B66DE8u);
        cpu.push_word(0x412e8b30);
        ROW(0x41B66DEDu);
        invoke(0x41B66DED, Algorithm::Atexit);
        ROW(0x41B66DF2u);
        add(R::Esp, 4);
        ROW(0x41B66DF5u);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66DFAu);
        invoke(0x41B66DFA, Algorithm::Footer);
        ROW(0x41B66DFFu);
        add(R::Esp, 4);
        ROW(0x41B66E02u);
        goto L41B667C1;
    L41B66E07:
        ROW(0x41B66E07u);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66E0Cu);
        invoke(0x41B66E0C, Algorithm::Header);
        ROW(0x41B66E11u);
        add(R::Esp, 4);
        ROW(0x41B66E14u);
        {
            const U left = load(0x424b1c50, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66E1Bu);
        if (!equal())
            goto L41B66896;
        ROW(0x41B66E21u);
        put(0x424f4b04, 0, 4, false);
        ROW(0x41B66E2Bu);
        put(0x424f4b08, 0, 4, false);
        ROW(0x41B66E35u);
        put(0x424f4b0c, 0, 4, false);
        ROW(0x41B66E3Fu);
        cpu.push_word(0x412e8b30);
        ROW(0x41B66E44u);
        invoke(0x41B66E44, Algorithm::Atexit);
        ROW(0x41B66E49u);
        add(R::Esp, 4);
        ROW(0x41B66E4Cu);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66E51u);
        invoke(0x41B66E51, Algorithm::Footer);
        ROW(0x41B66E56u);
        add(R::Esp, 4);
        ROW(0x41B66E59u);
        put(g(R::Esi) + 0xa8, 2, 4, true);
        ROW(0x41B66E63u);
        goto L41B66896;
    L41B66E68:
        ROW(0x41B66E68u);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66E6Du);
        invoke(0x41B66E6D, Algorithm::Header);
        ROW(0x41B66E72u);
        add(R::Esp, 4);
        ROW(0x41B66E75u);
        {
            const U left = load(0x424b1c50, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66E7Cu);
        if (!equal())
            goto L41B66947;
        ROW(0x41B66E82u);
        put(0x424f4b04, 0, 4, false);
        ROW(0x41B66E8Cu);
        put(0x424f4b08, 0, 4, false);
        ROW(0x41B66E96u);
        put(0x424f4b0c, 0, 4, false);
        ROW(0x41B66EA0u);
        cpu.push_word(0x412e8b30);
        ROW(0x41B66EA5u);
        invoke(0x41B66EA5, Algorithm::Atexit);
        ROW(0x41B66EAAu);
        add(R::Esp, 4);
        ROW(0x41B66EADu);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66EB2u);
        invoke(0x41B66EB2, Algorithm::Footer);
        ROW(0x41B66EB7u);
        add(R::Esp, 4);
        ROW(0x41B66EBAu);
        put(g(R::Esi) + 0xa8, 3, 4, true);
        ROW(0x41B66EC4u);
        goto L41B66947;
    L41B66EC9:
        ROW(0x41B66EC9u);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66ECEu);
        invoke(0x41B66ECE, Algorithm::Header);
        ROW(0x41B66ED3u);
        add(R::Esp, 4);
        ROW(0x41B66ED6u);
        {
            const U left = load(0x424b1c50, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66EDDu);
        if (!equal())
            goto L41B66A3B;
        ROW(0x41B66EE3u);
        put(0x424f4b04, 0, 4, false);
        ROW(0x41B66EEDu);
        put(0x424f4b08, 0, 4, false);
        ROW(0x41B66EF7u);
        put(0x424f4b0c, 0, 4, false);
        ROW(0x41B66F01u);
        cpu.push_word(0x412e8b30);
        ROW(0x41B66F06u);
        invoke(0x41B66F06, Algorithm::Atexit);
        ROW(0x41B66F0Bu);
        add(R::Esp, 4);
        ROW(0x41B66F0Eu);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66F13u);
        invoke(0x41B66F13, Algorithm::Footer);
        ROW(0x41B66F18u);
        add(R::Esp, 4);
        ROW(0x41B66F1Bu);
        put(g(R::Esi) + 0xa8, 5, 4, true);
        ROW(0x41B66F25u);
        goto L41B66A3B;
    L41B66F2A:
        ROW(0x41B66F2Au);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66F2Fu);
        invoke(0x41B66F2F, Algorithm::Header);
        ROW(0x41B66F34u);
        add(R::Esp, 4);
        ROW(0x41B66F37u);
        {
            const U left = load(0x424b1c50, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66F3Eu);
        if (!equal())
            goto L41B66C08;
        ROW(0x41B66F44u);
        put(0x424f4b04, 0, 4, false);
        ROW(0x41B66F4Eu);
        put(0x424f4b08, 0, 4, false);
        ROW(0x41B66F58u);
        put(0x424f4b0c, 0, 4, false);
        ROW(0x41B66F62u);
        cpu.push_word(0x412e8b30);
        ROW(0x41B66F67u);
        invoke(0x41B66F67, Algorithm::Atexit);
        ROW(0x41B66F6Cu);
        add(R::Esp, 4);
        ROW(0x41B66F6Fu);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66F74u);
        invoke(0x41B66F74, Algorithm::Footer);
        ROW(0x41B66F79u);
        add(R::Esp, 4);
        ROW(0x41B66F7Cu);
        put(g(R::Esi) + 0xa8, 1, 4, true);
        ROW(0x41B66F86u);
        goto L41B66C08;
    L41B66F8B:
        ROW(0x41B66F8Bu);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66F90u);
        invoke(0x41B66F90, Algorithm::Header);
        ROW(0x41B66F95u);
        add(R::Esp, 4);
        ROW(0x41B66F98u);
        {
            const U left = load(0x424b1c50, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B66F9Fu);
        if (!equal())
            goto L41B66C90;
        ROW(0x41B66FA5u);
        put(0x424f4b04, 0, 4, false);
        ROW(0x41B66FAFu);
        put(0x424f4b08, 0, 4, false);
        ROW(0x41B66FB9u);
        put(0x424f4b0c, 0, 4, false);
        ROW(0x41B66FC3u);
        cpu.push_word(0x412e8b30);
        ROW(0x41B66FC8u);
        invoke(0x41B66FC8, Algorithm::Atexit);
        ROW(0x41B66FCDu);
        add(R::Esp, 4);
        ROW(0x41B66FD0u);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66FD5u);
        invoke(0x41B66FD5, Algorithm::Footer);
        ROW(0x41B66FDAu);
        add(R::Esp, 4);
        ROW(0x41B66FDDu);
        put(g(R::Esi) + 0xa8, 4, 4, true);
        ROW(0x41B66FE7u);
        goto L41B66C90;
    L41B66FEC:
        ROW(0x41B66FECu);
        cpu.push_word(0x424b1c50);
        ROW(0x41B66FF1u);
        invoke(0x41B66FF1, Algorithm::Header);
        ROW(0x41B66FF6u);
        add(R::Esp, 4);
        ROW(0x41B66FF9u);
        {
            const U left = load(0x424b1c50, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B67000u);
        if (!equal())
            goto L41B66AE7;
        ROW(0x41B67006u);
        put(0x424f4b04, 0, 4, false);
        ROW(0x41B67010u);
        put(0x424f4b08, 0, 4, false);
        ROW(0x41B6701Au);
        put(0x424f4b0c, 0, 4, false);
        ROW(0x41B67024u);
        cpu.push_word(0x412e8b30);
        ROW(0x41B67029u);
        invoke(0x41B67029, Algorithm::Atexit);
        ROW(0x41B6702Eu);
        add(R::Esp, 4);
        ROW(0x41B67031u);
        cpu.push_word(0x424b1c50);
        ROW(0x41B67036u);
        invoke(0x41B67036, Algorithm::Footer);
        ROW(0x41B6703Bu);
        add(R::Esp, 4);
        ROW(0x41B6703Eu);
        put(g(R::Esi) + 0xa8, 8, 4, true);
        ROW(0x41B67048u);
        goto L41B66AE7;
    L41B6704D:
        ROW(0x41B6704Du);
        cpu.push_word(0x424b1c50);
        ROW(0x41B67052u);
        invoke(0x41B67052, Algorithm::Header);
        ROW(0x41B67057u);
        add(R::Esp, 4);
        ROW(0x41B6705Au);
        {
            const U left = load(0x424b1c50, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B67061u);
        if (!equal())
            goto L41B66B86;
        ROW(0x41B67067u);
        put(0x424f4b04, 0, 4, false);
        ROW(0x41B67071u);
        put(0x424f4b08, 0, 4, false);
        ROW(0x41B6707Bu);
        put(0x424f4b0c, 0, 4, false);
        ROW(0x41B67085u);
        cpu.push_word(0x412e8b30);
        ROW(0x41B6708Au);
        invoke(0x41B6708A, Algorithm::Atexit);
        ROW(0x41B6708Fu);
        add(R::Esp, 4);
        ROW(0x41B67092u);
        cpu.push_word(0x424b1c50);
        ROW(0x41B67097u);
        invoke(0x41B67097, Algorithm::Footer);
        ROW(0x41B6709Cu);
        add(R::Esp, 4);
        ROW(0x41B6709Fu);
        put(g(R::Esi) + 0xa8, 6, 4, true);
        ROW(0x41B670A9u);
        goto L41B66B86;
    L41B670AE:
        ROW(0x41B670AEu);
        cpu.push_word(0x424b1c50);
        ROW(0x41B670B3u);
        invoke(0x41B670B3, Algorithm::Header);
        ROW(0x41B670B8u);
        add(R::Esp, 4);
        ROW(0x41B670BBu);
        {
            const U left = load(0x424b1c50, 4, false), right = 0xFFFFFFFFu;
            compare(left, right, 32);
        }
        ROW(0x41B670C2u);
        if (!equal())
            goto L41B66D4A;
        ROW(0x41B670C8u);
        put(0x424f4b04, 0, 4, false);
        ROW(0x41B670D2u);
        put(0x424f4b08, 0, 4, false);
        ROW(0x41B670DCu);
        put(0x424f4b0c, 0, 4, false);
        ROW(0x41B670E6u);
        cpu.push_word(0x412e8b30);
        ROW(0x41B670EBu);
        invoke(0x41B670EB, Algorithm::Atexit);
        ROW(0x41B670F0u);
        add(R::Esp, 4);
        ROW(0x41B670F3u);
        cpu.push_word(0x424b1c50);
        ROW(0x41B670F8u);
        invoke(0x41B670F8, Algorithm::Footer);
        ROW(0x41B670FDu);
        add(R::Esp, 4);
        ROW(0x41B67100u);
        goto L41B66D4A;
        // FC_CONSTRUCTOR_SHARED_NATIVE_BODY
#undef ROW
    }
};
}

void construct_candidate_entry_state_with_abi_baseline_ordinary(
    const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
    CandidateNativeConditionState& flags, CandidateEntryStateConstructorSharedNativeComponents& c) {
    ConstructorSharedSource(call, cpu, fp, flags, c).run();
}
}
