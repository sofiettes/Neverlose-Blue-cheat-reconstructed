#include "fc/candidate_movement_shared_native.hpp"
#include "fc/candidate_movement_trace_shared_native.hpp"
#include "fc/candidate_angle_vectors_native.hpp"
#include "fc/candidate_entity_handle_native.hpp"
#include "fc/candidate_actor_resource_native.hpp"
#include "fc/candidate_property_lookup_native.hpp"
#include "fc/candidate_entry_collection.hpp"
#include "fc/candidate_entry_state.hpp"
#include "fc/wrapper_instruction_operands.hpp"
#include <array>
#include <bit>
#ifndef FC_MOVEMENT_SHARED_NATIVE_TRACE
#define FC_MOVEMENT_SHARED_NATIVE_TRACE(va, cpu, fp, flags) ((void)0)
#endif
namespace fc {
namespace movement_source_detail {
namespace {
using U = std::uint32_t;
using W = std::uint64_t;
using R = CandidateNativeRegister;
using Field = CandidateNativeFpField;
using Key = CandidateNativeFpFieldKey;
using Op = CandidateNativeFpOpcode;
using Kind = CandidateNativeFpOperandKind;
constexpr U CF = 1, PF = 4, AF = 0x10, ZF = 0x40, SF = 0x80, OF = 0x800, All = 0x8D5;

[[noreturn]] void unsupported(const char* reason) {
    throw UnsupportedCandidateNativeAbiPath(reason);
}
enum class Algorithm { Entity, Player, Index, Surface, Header, Footer, Register };
enum class Child { Trace, AngleFirst, AngleSecond, EntityHandle, Resource, Property };

class MovementSource {
    CandidateNativeCallBoundary parent;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& flags;
    CandidateMovementSharedNativeComponents& c;

    U g(R r) { return cpu.reg(r).read(); }

    void set(R r, U value) { cpu.define_register(r, value); }

    U part(R r, U width, U shift) {
        const U mask = (width == 32 ? 0xFFFFFFFFu : (U(1) << width) - 1) << shift;
        return cpu.reg(r).read_masked(mask) >> shift;
    }

    void set_part(R r, U width, U shift, U value) {
        if (width == 32)
            set(r, value);
        else
            cpu.reg(r).write_masked(((U(1) << width) - 1) << shift, value << shift);
    }

    U load(U a, U n, bool stack) {
        const auto b = stack ? cpu.read_stack_bytes(a, n) : cpu.storage().read_bytes(a, n);
        if (b.size() != n)
            unsupported("movement short integer operand");
        U value = 0;
        for (U i = 0; i < n; ++i)
            value |= U(b[i]) << (i * 8);
        return value;
    }

    void store(U a, U value, U n, bool stack) {
        std::array<std::uint8_t, 4> b{};
        for (U i = 0; i < n; ++i)
            b[i] = std::uint8_t(value >> (i * 8));
        if (stack)
            cpu.write_stack_bytes(a, {b.data(), n});
        else
            cpu.storage().write_bytes(a, {b.data(), n});
    }

    void arithmetic(U a, U b, U result, bool addition, U width = 32, U written = All) {
        const U mask = width == 32 ? 0xFFFFFFFFu : (U(1) << width) - 1, sign = U(1) << (width - 1);
        a &= mask;
        b &= mask;
        result &= mask;
        const bool carry = addition ? W(a) + b > mask : a < b,
                   overflow = addition ? ((~(a ^ b) & (a ^ result) & sign) != 0)
                                       : (((a ^ b) & (a ^ result) & sign) != 0);
        flags.apply({written,
                     ((carry ? CF : 0) | (overflow ? OF : 0) | (result == 0 ? ZF : 0) |
                      ((result & sign) ? SF : 0) | ((a ^ b ^ result) & AF) |
                      ((std::popcount(result & 0xFFu) % 2 == 0) ? PF : 0)) &
                         written,
                     0});
    }

    void logical(U result, U width = 32) {
        result &= width == 32 ? 0xFFFFFFFFu : (U(1) << width) - 1;
        const U sign = U(1) << (width - 1);
        flags.apply({All & ~AF,
                     (result == 0 ? ZF : 0) | ((result & sign) ? SF : 0) |
                         ((std::popcount(result & 0xFFu) % 2 == 0) ? PF : 0),
                     AF});
    }

    void rotate(R r, U count, bool left) {
        count &= 31;
        if (!count)
            return;
        const U a = g(r), v = left ? std::rotl(a, int(count)) : std::rotr(a, int(count));
        set(r, v);
        flags.apply(
            {count == 1 ? CF | OF : CF,
             (left ? v & 1u : v >> 31) |
                 (count == 1 ? ((left ? ((v >> 31) ^ (v & 1u)) : ((v >> 31) ^ ((v >> 30) & 1u))) << 11)
                             : 0),
             count == 1 ? 0 : OF});
    }

    void shift_right(R r, U width, U offset, U count) {
        const U a = part(r, width, offset), v = a >> count;
        set_part(r, width, offset, v);
        const U sign = U(1) << (width - 1);
        flags.apply({CF | PF | ZF | SF | OF,
                     ((a >> (count - 1)) & 1u) | (v == 0 ? ZF : 0) | ((v & sign) ? SF : 0) |
                         ((std::popcount(v & 0xFFu) % 2 == 0) ? PF : 0) | ((a & sign) ? OF : 0),
                     AF});
    }

    bool equal() { return flags.read(ZF) != 0; }

    bool below() { return flags.read(CF) != 0; }

    bool above() { return flags.read(CF | ZF) == 0; }

    bool below_equal() { return flags.read(CF | ZF) != 0; }

    bool greater() {
        const U f = flags.read(ZF | SF | OF);
        return !(f & ZF) && bool(f & SF) == bool(f & OF);
    }

    bool less() {
        const U f = flags.read(SF | OF);
        return bool(f & SF) != bool(f & OF);
    }

    bool less_equal() {
        const U f = flags.read(ZF | SF | OF);
        return bool(f & ZF) || bool(f & SF) != bool(f & OF);
    }

    static Key xmm(U n) { return {Field::XmmRegister, std::uint8_t(n)}; }

    static void aligned(U a) {
        if (a & 15u)
            unsupported("movement legacy packed memory requires16-byte alignment");
    }

    CandidateNativeFpBytes capture(U a, U n, bool stack) {
        const auto b = stack ? cpu.read_stack_bytes(a, n) : cpu.storage().read_bytes(a, n);
        if (b.size() != n)
            unsupported("movement short FP operand");
        CandidateNativeFpBytes out{};
        out.size = std::uint8_t(n);
        for (U i = 0; i < n; ++i)
            out.bytes[i] = b[i];
        return out;
    }

    void xmm_load(U a, U to, U n, bool stack, bool packed) {
        if (packed)
            aligned(a);
        const auto b = capture(a, n, stack);
        std::array<std::uint8_t, 16> out{};
        for (U i = 0; i < n; ++i)
            out[i] = b.bytes[i];
        fp.write_field(xmm(to), 0, out);
    }

    void xmm_store(U a, U from, U n, bool stack, bool packed = false) {
        if (packed)
            aligned(a);
        const auto b = fp.read_field(xmm(from), 0, n);
        if (stack)
            cpu.write_stack_bytes(a, {b.bytes.data(), n});
        else
            cpu.storage().write_bytes(a, {b.bytes.data(), n});
    }

    void vector_word(U to, U value) {
        std::array<std::uint8_t, 16> out{};
        for (U n = 0; n < 4; ++n)
            out[n] = std::uint8_t(value >> (n * 8));
        fp.write_field(xmm(to), 0, out);
    }

    U low_word(U from) {
        const auto b = fp.read_field(xmm(from), 0, 4);
        U value = 0;
        for (U n = 0; n < 4; ++n)
            value |= U(b.bytes[n]) << (n * 8);
        return value;
    }

    void unpack(U to, U from, U width) {
        const auto a = fp.read_field(xmm(to), 0, 8), b = fp.read_field(xmm(from), 0, 8);
        std::array<std::uint8_t, 16> out{};
        for (U lane = 0; lane < 8 / width; ++lane)
            for (U n = 0; n < width; ++n) {
                out[lane * 2 * width + n] = a.bytes[lane * width + n];
                out[lane * 2 * width + width + n] = b.bytes[lane * width + n];
            }
        fp.write_field(xmm(to), 0, out);
    }

    void packed_add(U to, U from) {
        const auto a = fp.read_field(xmm(to), 0, 16), b = fp.read_field(xmm(from), 0, 16);
        std::array<std::uint8_t, 16> out{};
        for (U lane = 0; lane < 4; ++lane) {
            U av = 0, bv = 0;
            for (U n = 0; n < 4; ++n) {
                av |= U(a.bytes[lane * 4 + n]) << (n * 8);
                bv |= U(b.bytes[lane * 4 + n]) << (n * 8);
            }
            const U v = av + bv;
            for (U n = 0; n < 4; ++n)
                out[lane * 4 + n] = std::uint8_t(v >> (n * 8));
        }
        fp.write_field(xmm(to), 0, out);
    }

    void shuffle(U to, U from, U control, bool integer = false) {
        std::array<std::uint8_t, 16> out{};
        for (U lane = 0; lane < 4; ++lane) {
            const U selected = (control >> (lane * 2)) & 3u;
            const auto b = fp.read_field(xmm(integer || lane >= 2 ? from : to), selected * 4, 4);
            for (U n = 0; n < 4; ++n)
                out[lane * 4 + n] = b.bytes[n];
        }
        fp.write_field(xmm(to), 0, out);
    }
    enum class Bits { And, AndNot, Or, Xor };

    void bit_write(U to, const CandidateNativeFpBytes& a, const CandidateNativeFpBytes& b, Bits kind) {
        std::array<std::uint8_t, 16> out{};
        for (U n = 0; n < 16; ++n)
            out[n] = kind == Bits::And      ? std::uint8_t(a.bytes[n] & b.bytes[n])
                     : kind == Bits::AndNot ? std::uint8_t(std::uint8_t(~a.bytes[n]) & b.bytes[n])
                     : kind == Bits::Or     ? std::uint8_t(a.bytes[n] | b.bytes[n])
                                            : std::uint8_t(a.bytes[n] ^ b.bytes[n]);
        fp.write_field(xmm(to), 0, out);
    }

    void bit_register(U to, U from, Bits kind) {
        if (kind == Bits::Xor && to == from) {
            std::array<std::uint8_t, 16> zero{};
            fp.write_field(xmm(to), 0, zero);
            return;
        }
        const auto a = fp.read_field(xmm(to), 0, 16), b = fp.read_field(xmm(from), 0, 16);
        bit_write(to, a, b, kind);
    }

    void bit_memory(U to, U a, bool stack, Bits kind) {
        aligned(a);
        const auto b = capture(a, 16, stack), left = fp.read_field(xmm(to), 0, 16);
        bit_write(to, left, b, kind);
    }

    void numeric(U site, Op opcode, U to, U from, Kind kind, U token = 0, U width = 4,
                 bool stack = false) {
        CandidateNativeFpInstruction i{};
        i.opcode = opcode;
        i.origin.evidence_instruction = site;
        i.xmm_destination = std::uint8_t(to);
        i.xmm_source = std::uint8_t(from);
        i.operand_kind = kind;
        if (kind == Kind::CapturedMemory) {
            if (width == 16)
                aligned(token);
            i.origin.memory_token = token;
            i.captured_operand = capture(token, width, stack);
        }
        auto prepared = fp.prepare_instruction(i, c.numeric, flags);
        const auto completion = prepared.completion();
        fp.commit_instruction(prepared, flags);
        if (completion == CandidateNativeFpCompletion::ExceptionDelivered)
            unsupported("movement FP exception delivered; native OS continuation unavailable");
    }

    void primitive(Algorithm a, U site, U size = 5, U table = 0, U target = 0) {
        const auto call = cpu.begin_call(site, size);
        CandidateNativeOpaqueFpCall joint(call, cpu, fp, flags);
        CandidateNativePrimitiveEntry entry(call, cpu);
        const auto& before = joint.context().entry_fp;
        switch (a) {
            case Algorithm::Entity:
                c.effects.entity_virtual0c_from_target(entry, before, table, target);
                break;
            case Algorithm::Player:
                c.effects.actor_virtual278_from_target(entry, before, table, target);
                break;
            case Algorithm::Index:
                c.effects.actor_index_virtual28_from_target(entry, before, table, target);
                break;
            case Algorithm::Surface:
                c.effects.surface_virtual10_from_target(entry, before, table, target);
                break;
            case Algorithm::Header:
                c.crt.thread_header_41da7c6a(entry, before);
                break;
            case Algorithm::Footer:
                c.crt.thread_footer_41da7ce4(entry, before);
                break;
            case Algorithm::Register:
                c.effects.register_atexit_41da7e9b(entry, before);
                break;
        }
        joint.complete();
    }

    void child(Child kind, U site) {
        const auto call = cpu.begin_call(site, 5);
        switch (kind) {
            case Child::Trace:
                trace_candidate_movement_4146b100_with_abi_ordinary(call, cpu, fp, flags, c.trace);
                break;
            case Child::AngleFirst:
                candidate_entry_angle_vectors_with_native_entry_ordinary(call, cpu, fp, flags,
                                                                         c.angles_4146bd47);
                break;
            case Child::AngleSecond:
                candidate_entry_angle_vectors_with_native_entry_ordinary(call, cpu, fp, flags,
                                                                         c.angles_4146c3ca);
                break;
            case Child::EntityHandle:
                query_candidate_entity_handle_with_shared_fp_baseline_ordinary(
                    call, cpu, fp, flags, c.common, c.entity_handle, c.operands);
                break;
            case Child::Resource:
                query_candidate_actor_resource_with_abi_baseline_ordinary(call, cpu, fp, flags,
                                                                          c.resource);
                break;
            case Child::Property:
                lookup_property_41b89800_with_abi_ordinary(call, cpu, flags);
                break;
        }
    }

public:
    MovementSource(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                   CandidateNativeFpState& fp, CandidateNativeConditionState& flags,
                   CandidateMovementSharedNativeComponents& c)
        : parent(call), cpu(cpu), fp(fp), flags(flags), c(c) {
        (void)cpu.primitive_context(parent);
        if (g(R::Esp) != parent.entry_esp)
            unsupported("movement entry ESP differs from issued CALL");
    }

    void run() {
        goto L4146B2E0;
    L4146B2E0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2E0u, cpu, fp, flags); /* push ebp */
        cpu.push_word(g(R::Ebp));
        goto L4146B2E1;
    L4146B2E1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2E1u, cpu, fp, flags); /* mov ebp, esp */
        cpu.reg(R::Ebp) = cpu.reg(R::Esp);
        goto L4146B2E3;
    L4146B2E3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2E3u, cpu, fp, flags); /* push ebx */
        cpu.push_word(g(R::Ebx));
        goto L4146B2E4;
    L4146B2E4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2E4u, cpu, fp, flags); /* push edi */
        cpu.push_word(g(R::Edi));
        goto L4146B2E5;
    L4146B2E5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2E5u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146B2E6;
    L4146B2E6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2E6u, cpu, fp, flags); /* sub esp, 0x180 */
        {
            const U a = g(R::Esp), b = 0x180u, result = a - b;
            set(R::Esp, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146B2EC;
    L4146B2EC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2ECu, cpu, fp, flags); /* mov edi, ecx */
        cpu.reg(R::Edi) = cpu.reg(R::Ecx);
        goto L4146B2EE;
    L4146B2EE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2EEu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x1c], esp */
        store((g(R::Ebp) + 0xFFFFFFE4u), g(R::Esp), 4u, true);
        goto L4146B2F1;
    L4146B2F1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2F1u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 0xffffffff */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0xFFFFFFFFu, 4u, true);
        goto L4146B2F8;
    L4146B2F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2F8u, cpu, fp, flags); /* lea eax, [ebp - 0x18] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFFE8u));
        goto L4146B2FB;
    L4146B2FB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B2FBu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x14], 0x4146b0f0 */
        store((g(R::Ebp) + 0xFFFFFFECu), 0x4146B0F0u, 4u, true);
        goto L4146B302;
    L4146B302:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B302u, cpu, fp, flags); /* mov ecx, dword ptr fs:[0] */
        set(R::Ecx, cpu.exception_chain_head());
        goto L4146B309;
    L4146B309:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B309u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x18], ecx */
        store((g(R::Ebp) + 0xFFFFFFE8u), g(R::Ecx), 4u, true);
        goto L4146B30C;
    L4146B30C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B30Cu, cpu, fp, flags); /* mov dword ptr fs:[0], eax */
        cpu.define_exception_chain_head(g(R::Eax));
        goto L4146B312;
    L4146B312:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B312u, cpu, fp,
                                        flags); /* mov eax, dword ptr [edi + 0x78] */
        set(R::Eax, load((g(R::Edi) + 0x78u), 4u, false));
        goto L4146B315;
    L4146B315:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B315u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xf0], eax */
        store((g(R::Ebp) + 0xFFFFFF10u), g(R::Eax), 4u, true);
        goto L4146B31B;
    L4146B31B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B31Bu, cpu, fp,
                                        flags); /* mov esi, dword ptr [edi + 0x10c] */
        set(R::Esi, load((g(R::Edi) + 0x10Cu), 4u, false));
        goto L4146B321;
    L4146B321:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B321u, cpu, fp, flags); /* mov eax, 0xc83eda48 */
        set(R::Eax, 0xC83EDA48u);
        goto L4146B326;
    L4146B326:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B326u, cpu, fp, flags); /* ror eax, 0x11 */
        rotate(R::Eax, 0x11u, false);
        goto L4146B329;
    L4146B329:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B329u, cpu, fp, flags); /* xor eax, 0x3646b0e2 */
        {
            const U result = g(R::Eax) ^ 0x3646B0E2u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146B32E;
    L4146B32E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B32Eu, cpu, fp, flags); /* rol eax, 0x1b */
        rotate(R::Eax, 0x1Bu, true);
        goto L4146B331;
    L4146B331:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B331u, cpu, fp, flags); /* sub eax, 0x6add16a7 */
        {
            const U a = g(R::Eax), b = 0x6ADD16A7u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146B336;
    L4146B336:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B336u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B337;
    L4146B337:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B337u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B338;
    L4146B338:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B338u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B339;
    L4146B339:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B339u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B33A;
    L4146B33A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B33Au, cpu, fp,
                                        flags); /* mov ecx, dword ptr [eax + 0x270] */
        set(R::Ecx, load((g(R::Eax) + 0x270u), 4u, false));
        goto L4146B340;
    L4146B340:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B340u, cpu, fp,
                                        flags); /* add ecx, dword ptr [eax + 0x26c] */
        {
            const U a = g(R::Ecx), b = load((g(R::Eax) + 0x26Cu), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B346;
    L4146B346:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B346u, cpu, fp,
                                        flags); /* add ecx, dword ptr [eax + 0x30] */
        {
            const U a = g(R::Ecx), b = load((g(R::Eax) + 0x30u), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B349;
    L4146B349:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B349u, cpu, fp,
                                        flags); /* add ecx, dword ptr [eax + 0x2e8] */
        {
            const U a = g(R::Ecx), b = load((g(R::Eax) + 0x2E8u), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B34F;
    L4146B34F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B34Fu, cpu, fp,
                                        flags); /* add ecx, dword ptr [eax + 0x2bc] */
        {
            const U a = g(R::Ecx), b = load((g(R::Eax) + 0x2BCu), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B355;
    L4146B355:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B355u, cpu, fp,
                                        flags); /* add ecx, dword ptr [eax + 0x23c] */
        {
            const U a = g(R::Ecx), b = load((g(R::Eax) + 0x23Cu), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B35B;
    L4146B35B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B35Bu, cpu, fp, flags); /* movd xmm1, ecx */
        vector_word(1u, g(R::Ecx));
        goto L4146B35F;
    L4146B35F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B35Fu, cpu, fp, flags); /* pxor xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146B363;
    L4146B363:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B363u, cpu, fp,
                                        flags); /* movd xmm2, dword ptr [eax + 0x274] */
        vector_word(2u, load((g(R::Eax) + 0x274u), 4u, false));
        goto L4146B36B;
    L4146B36B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B36Bu, cpu, fp, flags); /* punpcklbw xmm2, xmm0 */
        unpack(2u, 0u, 1u);
        goto L4146B36F;
    L4146B36F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B36Fu, cpu, fp, flags); /* punpcklwd xmm2, xmm0 */
        unpack(2u, 0u, 2u);
        goto L4146B373;
    L4146B373:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B373u, cpu, fp,
                                        flags); /* movd xmm3, dword ptr [eax + 0x278] */
        vector_word(3u, load((g(R::Eax) + 0x278u), 4u, false));
        goto L4146B37B;
    L4146B37B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B37Bu, cpu, fp, flags); /* punpcklbw xmm3, xmm0 */
        unpack(3u, 0u, 1u);
        goto L4146B37F;
    L4146B37F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B37Fu, cpu, fp, flags); /* punpcklwd xmm3, xmm0 */
        unpack(3u, 0u, 2u);
        goto L4146B383;
    L4146B383:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B383u, cpu, fp, flags); /* paddd xmm3, xmm2 */
        packed_add(3u, 2u);
        goto L4146B387;
    L4146B387:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B387u, cpu, fp,
                                        flags); /* movd xmm4, dword ptr [eax + 0x27c] */
        vector_word(4u, load((g(R::Eax) + 0x27Cu), 4u, false));
        goto L4146B38F;
    L4146B38F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B38Fu, cpu, fp, flags); /* punpcklbw xmm4, xmm0 */
        unpack(4u, 0u, 1u);
        goto L4146B393;
    L4146B393:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B393u, cpu, fp, flags); /* punpcklwd xmm4, xmm0 */
        unpack(4u, 0u, 2u);
        goto L4146B397;
    L4146B397:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B397u, cpu, fp, flags); /* paddd xmm4, xmm3 */
        packed_add(4u, 3u);
        goto L4146B39B;
    L4146B39B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B39Bu, cpu, fp,
                                        flags); /* movd xmm2, dword ptr [eax + 0x280] */
        vector_word(2u, load((g(R::Eax) + 0x280u), 4u, false));
        goto L4146B3A3;
    L4146B3A3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3A3u, cpu, fp, flags); /* punpcklbw xmm2, xmm0 */
        unpack(2u, 0u, 1u);
        goto L4146B3A7;
    L4146B3A7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3A7u, cpu, fp, flags); /* punpcklwd xmm2, xmm0 */
        unpack(2u, 0u, 2u);
        goto L4146B3AB;
    L4146B3AB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3ABu, cpu, fp, flags); /* paddd xmm2, xmm4 */
        packed_add(2u, 4u);
        goto L4146B3AF;
    L4146B3AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3AFu, cpu, fp, flags); /* paddd xmm2, xmm1 */
        packed_add(2u, 1u);
        goto L4146B3B3;
    L4146B3B3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3B3u, cpu, fp,
                                        flags); /* movd xmm1, dword ptr [eax + 0x284] */
        vector_word(1u, load((g(R::Eax) + 0x284u), 4u, false));
        goto L4146B3BB;
    L4146B3BB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3BBu, cpu, fp, flags); /* punpcklbw xmm1, xmm0 */
        unpack(1u, 0u, 1u);
        goto L4146B3BF;
    L4146B3BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3BFu, cpu, fp, flags); /* punpcklwd xmm1, xmm0 */
        unpack(1u, 0u, 2u);
        goto L4146B3C3;
    L4146B3C3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3C3u, cpu, fp,
                                        flags); /* movd xmm3, dword ptr [eax + 0x288] */
        vector_word(3u, load((g(R::Eax) + 0x288u), 4u, false));
        goto L4146B3CB;
    L4146B3CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3CBu, cpu, fp, flags); /* punpcklbw xmm3, xmm0 */
        unpack(3u, 0u, 1u);
        goto L4146B3CF;
    L4146B3CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3CFu, cpu, fp, flags); /* punpcklwd xmm3, xmm0 */
        unpack(3u, 0u, 2u);
        goto L4146B3D3;
    L4146B3D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3D3u, cpu, fp, flags); /* paddd xmm3, xmm1 */
        packed_add(3u, 1u);
        goto L4146B3D7;
    L4146B3D7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3D7u, cpu, fp,
                                        flags); /* movd xmm1, dword ptr [eax + 0x28c] */
        vector_word(1u, load((g(R::Eax) + 0x28Cu), 4u, false));
        goto L4146B3DF;
    L4146B3DF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3DFu, cpu, fp, flags); /* punpcklbw xmm1, xmm0 */
        unpack(1u, 0u, 1u);
        goto L4146B3E3;
    L4146B3E3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3E3u, cpu, fp, flags); /* punpcklwd xmm1, xmm0 */
        unpack(1u, 0u, 2u);
        goto L4146B3E7;
    L4146B3E7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3E7u, cpu, fp, flags); /* paddd xmm1, xmm3 */
        packed_add(1u, 3u);
        goto L4146B3EB;
    L4146B3EB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3EBu, cpu, fp,
                                        flags); /* movd xmm3, dword ptr [eax + 0x290] */
        vector_word(3u, load((g(R::Eax) + 0x290u), 4u, false));
        goto L4146B3F3;
    L4146B3F3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3F3u, cpu, fp, flags); /* punpcklbw xmm3, xmm0 */
        unpack(3u, 0u, 1u);
        goto L4146B3F7;
    L4146B3F7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3F7u, cpu, fp, flags); /* punpcklwd xmm3, xmm0 */
        unpack(3u, 0u, 2u);
        goto L4146B3FB;
    L4146B3FB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3FBu, cpu, fp, flags); /* paddd xmm3, xmm1 */
        packed_add(3u, 1u);
        goto L4146B3FF;
    L4146B3FF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B3FFu, cpu, fp,
                                        flags); /* movd xmm1, dword ptr [eax + 0x294] */
        vector_word(1u, load((g(R::Eax) + 0x294u), 4u, false));
        goto L4146B407;
    L4146B407:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B407u, cpu, fp, flags); /* punpcklbw xmm1, xmm0 */
        unpack(1u, 0u, 1u);
        goto L4146B40B;
    L4146B40B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B40Bu, cpu, fp, flags); /* punpcklwd xmm1, xmm0 */
        unpack(1u, 0u, 2u);
        goto L4146B40F;
    L4146B40F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B40Fu, cpu, fp, flags); /* paddd xmm1, xmm3 */
        packed_add(1u, 3u);
        goto L4146B413;
    L4146B413:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B413u, cpu, fp, flags); /* paddd xmm1, xmm2 */
        packed_add(1u, 2u);
        goto L4146B417;
    L4146B417:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B417u, cpu, fp,
                                        flags); /* movd xmm2, dword ptr [eax + 0x298] */
        vector_word(2u, load((g(R::Eax) + 0x298u), 4u, false));
        goto L4146B41F;
    L4146B41F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B41Fu, cpu, fp, flags); /* punpcklbw xmm2, xmm0 */
        unpack(2u, 0u, 1u);
        goto L4146B423;
    L4146B423:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B423u, cpu, fp, flags); /* punpcklwd xmm2, xmm0 */
        unpack(2u, 0u, 2u);
        goto L4146B427;
    L4146B427:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B427u, cpu, fp,
                                        flags); /* movd xmm3, dword ptr [eax + 0x29c] */
        vector_word(3u, load((g(R::Eax) + 0x29Cu), 4u, false));
        goto L4146B42F;
    L4146B42F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B42Fu, cpu, fp, flags); /* punpcklbw xmm3, xmm0 */
        unpack(3u, 0u, 1u);
        goto L4146B433;
    L4146B433:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B433u, cpu, fp, flags); /* punpcklwd xmm3, xmm0 */
        unpack(3u, 0u, 2u);
        goto L4146B437;
    L4146B437:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B437u, cpu, fp, flags); /* paddd xmm3, xmm2 */
        packed_add(3u, 2u);
        goto L4146B43B;
    L4146B43B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B43Bu, cpu, fp,
                                        flags); /* movd xmm2, dword ptr [eax + 0x2a0] */
        vector_word(2u, load((g(R::Eax) + 0x2A0u), 4u, false));
        goto L4146B443;
    L4146B443:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B443u, cpu, fp, flags); /* punpcklbw xmm2, xmm0 */
        unpack(2u, 0u, 1u);
        goto L4146B447;
    L4146B447:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B447u, cpu, fp, flags); /* punpcklwd xmm2, xmm0 */
        unpack(2u, 0u, 2u);
        goto L4146B44B;
    L4146B44B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B44Bu, cpu, fp, flags); /* paddd xmm2, xmm3 */
        packed_add(2u, 3u);
        goto L4146B44F;
    L4146B44F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B44Fu, cpu, fp,
                                        flags); /* movd xmm3, dword ptr [eax + 0x2a4] */
        vector_word(3u, load((g(R::Eax) + 0x2A4u), 4u, false));
        goto L4146B457;
    L4146B457:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B457u, cpu, fp, flags); /* punpcklbw xmm3, xmm0 */
        unpack(3u, 0u, 1u);
        goto L4146B45B;
    L4146B45B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B45Bu, cpu, fp, flags); /* punpcklwd xmm3, xmm0 */
        unpack(3u, 0u, 2u);
        goto L4146B45F;
    L4146B45F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B45Fu, cpu, fp, flags); /* paddd xmm3, xmm2 */
        packed_add(3u, 2u);
        goto L4146B463;
    L4146B463:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B463u, cpu, fp,
                                        flags); /* movd xmm2, dword ptr [eax + 0x2a8] */
        vector_word(2u, load((g(R::Eax) + 0x2A8u), 4u, false));
        goto L4146B46B;
    L4146B46B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B46Bu, cpu, fp, flags); /* punpcklbw xmm2, xmm0 */
        unpack(2u, 0u, 1u);
        goto L4146B46F;
    L4146B46F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B46Fu, cpu, fp, flags); /* punpcklwd xmm2, xmm0 */
        unpack(2u, 0u, 2u);
        goto L4146B473;
    L4146B473:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B473u, cpu, fp, flags); /* paddd xmm2, xmm3 */
        packed_add(2u, 3u);
        goto L4146B477;
    L4146B477:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B477u, cpu, fp,
                                        flags); /* movd xmm3, dword ptr [eax + 0x2ac] */
        vector_word(3u, load((g(R::Eax) + 0x2ACu), 4u, false));
        goto L4146B47F;
    L4146B47F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B47Fu, cpu, fp, flags); /* punpcklbw xmm3, xmm0 */
        unpack(3u, 0u, 1u);
        goto L4146B483;
    L4146B483:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B483u, cpu, fp, flags); /* punpcklwd xmm3, xmm0 */
        unpack(3u, 0u, 2u);
        goto L4146B487;
    L4146B487:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B487u, cpu, fp, flags); /* paddd xmm3, xmm2 */
        packed_add(3u, 2u);
        goto L4146B48B;
    L4146B48B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B48Bu, cpu, fp, flags); /* paddd xmm3, xmm1 */
        packed_add(3u, 1u);
        goto L4146B48F;
    L4146B48F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B48Fu, cpu, fp,
                                        flags); /* movd xmm1, dword ptr [eax + 0x2b0] */
        vector_word(1u, load((g(R::Eax) + 0x2B0u), 4u, false));
        goto L4146B497;
    L4146B497:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B497u, cpu, fp, flags); /* punpcklbw xmm1, xmm0 */
        unpack(1u, 0u, 1u);
        goto L4146B49B;
    L4146B49B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B49Bu, cpu, fp, flags); /* punpcklwd xmm1, xmm0 */
        unpack(1u, 0u, 2u);
        goto L4146B49F;
    L4146B49F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B49Fu, cpu, fp, flags); /* paddd xmm1, xmm3 */
        packed_add(1u, 3u);
        goto L4146B4A3;
    L4146B4A3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4A3u, cpu, fp, flags); /* pshufd xmm0, xmm1, 0xee */
        shuffle(0u, 1u, 0xEEu, true);
        goto L4146B4A8;
    L4146B4A8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4A8u, cpu, fp, flags); /* paddd xmm0, xmm1 */
        packed_add(0u, 1u);
        goto L4146B4AC;
    L4146B4AC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4ACu, cpu, fp, flags); /* pshufd xmm1, xmm0, 0x55 */
        shuffle(1u, 0u, 0x55u, true);
        goto L4146B4B1;
    L4146B4B1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4B1u, cpu, fp, flags); /* paddd xmm1, xmm0 */
        packed_add(1u, 0u);
        goto L4146B4B5;
    L4146B4B5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4B5u, cpu, fp, flags); /* movd ecx, xmm1 */
        set(R::Ecx, low_word(1u));
        goto L4146B4B9;
    L4146B4B9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4B9u, cpu, fp, flags); /* mov eax, 0x79a719 */
        set(R::Eax, 0x79A719u);
        goto L4146B4BE;
    L4146B4BE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4BEu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4BF;
    L4146B4BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4BFu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C0;
    L4146B4C0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C0u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C1;
    L4146B4C1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C1u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C2;
    L4146B4C2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C2u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C3;
    L4146B4C3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C3u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C4;
    L4146B4C4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C4u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C5;
    L4146B4C5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C5u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C6;
    L4146B4C6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C6u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C7;
    L4146B4C7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C7u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C8;
    L4146B4C8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C8u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4C9;
    L4146B4C9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4C9u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4CA;
    L4146B4CA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4CAu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4CB;
    L4146B4CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4CBu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4CC;
    L4146B4CC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4CCu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4CD;
    L4146B4CD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4CDu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4CE;
    L4146B4CE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4CEu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4CF;
    L4146B4CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4CFu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4D0;
    L4146B4D0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4D0u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4D1;
    L4146B4D1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4D1u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4D2;
    L4146B4D2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4D2u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4D3;
    L4146B4D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4D3u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4D4;
    L4146B4D4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4D4u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4D5;
    L4146B4D5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4D5u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4D6;
    L4146B4D6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4D6u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B4D7;
    L4146B4D7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4D7u, cpu, fp, flags); /* ror ebx, 0x20 */
        rotate(R::Ebx, 0x20u, false);
        goto L4146B4DA;
    L4146B4DA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4DAu, cpu, fp, flags); /* jmp 0x4146b4dc */
        goto L4146B4DC;
    L4146B4DC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4DCu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xa0], eax */
        store((g(R::Ebp) + 0xFFFFFF60u), g(R::Eax), 4u, true);
        goto L4146B4E2;
    L4146B4E2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4E2u, cpu, fp,
                                        flags); /* cmp dword ptr [ebp - 0xa0], ecx */
        {
            const U a = load((g(R::Ebp) + 0xFFFFFF60u), 4u, true), b = g(R::Ecx);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146B4E8;
    L4146B4E8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B4E8u, cpu, fp, flags); /* jmp 0x4146b51a */
        goto L4146B51A;
    L4146B51A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B51Au, cpu, fp, flags); /* mov eax, dword ptr fs:[0x30] */
        set(R::Eax, c.common.peb_object());
        goto L4146B520;
    L4146B520:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B520u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [eax + 0xa8] */
        set(R::Ecx, load((g(R::Eax) + 0xA8u), 4u, false));
        goto L4146B526;
    L4146B526:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B526u, cpu, fp,
                                        flags); /* add ecx, dword ptr [eax + 0xa4] */
        {
            const U a = g(R::Ecx), b = load((g(R::Eax) + 0xA4u), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B52C;
    L4146B52C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B52Cu, cpu, fp,
                                        flags); /* add ecx, dword ptr [eax + 0xb8] */
        {
            const U a = g(R::Ecx), b = load((g(R::Eax) + 0xB8u), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B532;
    L4146B532:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B532u, cpu, fp,
                                        flags); /* add ecx, dword ptr [eax + 0xbc] */
        {
            const U a = g(R::Ecx), b = load((g(R::Eax) + 0xBCu), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B538;
    L4146B538:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B538u, cpu, fp,
                                        flags); /* add ecx, dword ptr [eax + 0x64] */
        {
            const U a = g(R::Ecx), b = load((g(R::Eax) + 0x64u), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B53B;
    L4146B53B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B53Bu, cpu, fp, flags); /* mov eax, 0x92bcc12d */
        set(R::Eax, 0x92BCC12Du);
        goto L4146B540;
    L4146B540:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B540u, cpu, fp, flags); /* ror esi, 0x20 */
        rotate(R::Esi, 0x20u, false);
        goto L4146B543;
    L4146B543:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B543u, cpu, fp, flags); /* rol eax, 0xe */
        rotate(R::Eax, 0xEu, true);
        goto L4146B546;
    L4146B546:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B546u, cpu, fp, flags); /* sub eax, 0x15f9bf08 */
        {
            const U a = g(R::Eax), b = 0x15F9BF08u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146B54B;
    L4146B54B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B54Bu, cpu, fp, flags); /* rol eax, 0x1a */
        rotate(R::Eax, 0x1Au, true);
        goto L4146B54E;
    L4146B54E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B54Eu, cpu, fp, flags); /* rol eax, 1 */
        rotate(R::Eax, 0x1u, true);
        goto L4146B551;
    L4146B551:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B551u, cpu, fp, flags); /* add eax, 0x24a356dc */
        {
            const U a = g(R::Eax), b = 0x24A356DCu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B556;
    L4146B556:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B556u, cpu, fp, flags); /* sub eax, 0x5d75e3e9 */
        {
            const U a = g(R::Eax), b = 0x5D75E3E9u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146B55B;
    L4146B55B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B55Bu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B55C;
    L4146B55C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B55Cu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B55D;
    L4146B55D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B55Du, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B55E;
    L4146B55E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B55Eu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xa0], eax */
        store((g(R::Ebp) + 0xFFFFFF60u), g(R::Eax), 4u, true);
        goto L4146B564;
    L4146B564:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B564u, cpu, fp,
                                        flags); /* cmp dword ptr [ebp - 0xa0], ecx */
        {
            const U a = load((g(R::Ebp) + 0xFFFFFF60u), 4u, true), b = g(R::Ecx);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146B56A;
    L4146B56A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B56Au, cpu, fp, flags); /* je 0x4146b590 */
        if (!(equal()))
            unsupported("movement native guard reached opaque alternative");
        goto L4146B590;
    L4146B590:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B590u, cpu, fp, flags); /* mov eax, 0x63a88814 */
        set(R::Eax, c.operands.instruction_operand_word(0x4146B591u));
        goto L4146B595;
    L4146B595:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B595u, cpu, fp, flags); /* ror ecx, 0x20 */
        rotate(R::Ecx, 0x20u, false);
        goto L4146B598;
    L4146B598:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B598u, cpu, fp, flags); /* ror esi, 0x20 */
        rotate(R::Esi, 0x20u, false);
        goto L4146B59B;
    L4146B59B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B59Bu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B59C;
    L4146B59C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B59Cu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B59D;
    L4146B59D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B59Du, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B59E;
    L4146B59E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B59Eu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B59F;
    L4146B59F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B59Fu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5A0;
    L4146B5A0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5A0u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5A1;
    L4146B5A1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5A1u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5A2;
    L4146B5A2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5A2u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5A3;
    L4146B5A3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5A3u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5A4;
    L4146B5A4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5A4u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5A5;
    L4146B5A5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5A5u, cpu, fp, flags); /* ror esi, 0x20 */
        rotate(R::Esi, 0x20u, false);
        goto L4146B5A8;
    L4146B5A8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5A8u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5A9;
    L4146B5A9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5A9u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5AA;
    L4146B5AA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5AAu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5AB;
    L4146B5AB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5ABu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5AC;
    L4146B5AC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5ACu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5AD;
    L4146B5AD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5ADu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5AE;
    L4146B5AE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5AEu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5AF;
    L4146B5AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5AFu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5B0;
    L4146B5B0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5B0u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5B1;
    L4146B5B1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5B1u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5B2;
    L4146B5B2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5B2u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B5B3;
    L4146B5B3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5B3u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xa0], eax */
        store((g(R::Ebp) + 0xFFFFFF60u), g(R::Eax), 4u, true);
        goto L4146B5B9;
    L4146B5B9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5B9u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [ebp - 0xa0] */
        set(R::Ecx, load((g(R::Ebp) + 0xFFFFFF60u), 4u, true));
        goto L4146B5BF;
    L4146B5BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5BFu, cpu, fp, flags); /* mov eax, dword ptr [ecx] */
        set(R::Eax, load((g(R::Ecx)), 4u, false));
        goto L4146B5C1;
    L4146B5C1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5C1u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146B5C2;
    L4146B5C2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5C2u, cpu, fp, flags); /* call dword ptr [eax + 0xc] */
        {
            const U table = g(R::Eax), target = load((g(R::Eax) + 0xCu), 4, false);
            primitive(Algorithm::Entity, 0x4146B5C2u, 3u, table, target);
        }
        goto L4146B5C5;
    L4146B5C5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5C5u, cpu, fp, flags); /* test eax, eax */
        logical(g(R::Eax) & g(R::Eax), 32u);
        goto L4146B5C7;
    L4146B5C7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5C7u, cpu, fp, flags); /* je 0x4146b6a1 */
        if (equal())
            goto L4146B6A1;
        goto L4146B5CD;
    L4146B5CD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5CDu, cpu, fp, flags); /* mov esi, eax */
        cpu.reg(R::Esi) = cpu.reg(R::Eax);
        goto L4146B5CF;
    L4146B5CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5CFu, cpu, fp, flags); /* mov eax, dword ptr [eax] */
        set(R::Eax, load((g(R::Eax)), 4u, false));
        goto L4146B5D1;
    L4146B5D1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5D1u, cpu, fp, flags); /* test eax, eax */
        logical(g(R::Eax) & g(R::Eax), 32u);
        goto L4146B5D3;
    L4146B5D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5D3u, cpu, fp, flags); /* jne 0x4146b5e8 */
        if (!(!equal()))
            unsupported("movement native guard reached opaque alternative");
        goto L4146B5E8;
    L4146B5E8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5E8u, cpu, fp, flags); /* mov ecx, esi */
        cpu.reg(R::Ecx) = cpu.reg(R::Esi);
        goto L4146B5EA;
    L4146B5EA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5EAu, cpu, fp, flags); /* call dword ptr [eax + 0x278] */
        {
            const U table = g(R::Eax), target = load((g(R::Eax) + 0x278u), 4, false);
            primitive(Algorithm::Player, 0x4146B5EAu, 6u, table, target);
        }
        goto L4146B5F0;
    L4146B5F0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5F0u, cpu, fp, flags); /* test al, al */
        logical(part(R::Eax, 8u, 0u) & part(R::Eax, 8u, 0u), 8u);
        goto L4146B5F2;
    L4146B5F2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5F2u, cpu, fp, flags); /* je 0x4146b6a1 */
        if (equal())
            goto L4146B6A1;
        goto L4146B5F8;
    L4146B5F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5F8u, cpu, fp, flags); /* mov ebx, dword ptr [ebp + 8] */
        set(R::Ebx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146B5FB;
    L4146B5FB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5FBu, cpu, fp, flags); /* mov ecx, esi */
        cpu.reg(R::Ecx) = cpu.reg(R::Esi);
        goto L4146B5FD;
    L4146B5FD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B5FDu, cpu, fp, flags); /* add ecx, 8 */
        {
            const U a = g(R::Ecx), b = 0x8u, result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B600;
    L4146B600:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B600u, cpu, fp, flags); /* mov eax, dword ptr [esi + 8] */
        set(R::Eax, load((g(R::Esi) + 0x8u), 4u, false));
        goto L4146B603;
    L4146B603:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B603u, cpu, fp, flags); /* call dword ptr [eax + 0x28] */
        {
            const U table = g(R::Eax), target = load((g(R::Eax) + 0x28u), 4, false);
            primitive(Algorithm::Index, 0x4146B603u, 3u, table, target);
        }
        goto L4146B606;
    L4146B606:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B606u, cpu, fp, flags); /* test eax, eax */
        logical(g(R::Eax) & g(R::Eax), 32u);
        goto L4146B608;
    L4146B608:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B608u, cpu, fp, flags); /* jle 0x4146b615 */
        if (less_equal())
            unsupported("movement native guard reached opaque alternative");
        goto L4146B60A;
    L4146B60A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B60Au, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x4223ca04] */
        set(R::Ecx, load((0x4223CA04u), 4u, false));
        goto L4146B610;
    L4146B610:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B610u, cpu, fp,
                                        flags); /* cmp eax, dword ptr [ecx + 0x18] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x18u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146B613;
    L4146B613:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B613u, cpu, fp, flags); /* jle 0x4146b635 */
        if (!(less_equal()))
            unsupported("movement native guard reached opaque alternative");
        goto L4146B635;
    L4146B635:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B635u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x108], esi */
        store((g(R::Edi) + 0x108u), g(R::Esi), 4u, false);
        goto L4146B63B;
    L4146B63B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B63Bu, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0xfc], esi */
        store((g(R::Edi) + 0xFCu), g(R::Esi), 4u, false);
        goto L4146B641;
    L4146B641:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B641u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebx + 0x2c] */
        xmm_load((g(R::Ebx) + 0x2Cu), 0u, 4u, false, false);
        goto L4146B646;
    L4146B646:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B646u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebx + 0x24] */
        xmm_load((g(R::Ebx) + 0x24u), 1u, 8u, false, false);
        goto L4146B64B;
    L4146B64B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B64Bu, cpu, fp,
                                        flags); /* movsd qword ptr [edi + 0x30], xmm1 */
        xmm_store((g(R::Edi) + 0x30u), 1u, 8u, false, false);
        goto L4146B650;
    L4146B650:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B650u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x38], xmm0 */
        xmm_store((g(R::Edi) + 0x38u), 0u, 4u, false, false);
        goto L4146B655;
    L4146B655:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B655u, cpu, fp, flags); /* cmp byte ptr [edi + 0x8b], 0 */
        {
            const U a = load((g(R::Edi) + 0x8Bu), 1u, false), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146B65C;
    L4146B65C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B65Cu, cpu, fp, flags); /* mov esi, ebx */
        cpu.reg(R::Esi) = cpu.reg(R::Ebx);
        goto L4146B65E;
    L4146B65E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B65Eu, cpu, fp, flags); /* jne 0x4146b75e */
        if (!equal())
            goto L4146B75E;
        goto L4146B664;
    L4146B664:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B664u, cpu, fp, flags); /* mov byte ptr [edi + 0x8b], 1 */
        store((g(R::Edi) + 0x8Bu), 0x1u, 1u, false);
        goto L4146B66B;
    L4146B66B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B66Bu, cpu, fp,
                                        flags); /* test byte ptr [ebp - 0xf0], 1 */
        logical(load((g(R::Ebp) + 0xFFFFFF10u), 1u, true) & 0x1u, 8u);
        goto L4146B672;
    L4146B672:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B672u, cpu, fp, flags); /* jne 0x4146b6b0 */
        if (!equal())
            goto L4146B6B0;
        goto L4146B674;
    L4146B674:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B674u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146B679;
    L4146B679:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B679u, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146B67C;
    L4146B67C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B67Cu, cpu, fp, flags); /* ucomiss xmm1, xmm0 */
        numeric(0x4146B67Cu, Op::Ucomiss, 1u, 0u, Kind::XmmRegister);
        goto L4146B67F;
    L4146B67F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B67Fu, cpu, fp, flags); /* jae 0x4146b751 */
        if (!below())
            goto L4146B751;
        goto L4146B685;
    L4146B685:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B685u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [0x4207744c] */
        numeric(0x4146B685u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (0x4207744Cu), 4u, false);
        goto L4146B68C;
    L4146B68C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B68Cu, cpu, fp, flags); /* ja 0x4146b751 */
        if (above())
            goto L4146B751;
        goto L4146B692;
    L4146B692:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B692u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0xa0], 0x3e800000 */
        store((g(R::Edi) + 0xA0u), 0x3E800000u, 4u, false);
        goto L4146B69C;
    L4146B69C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B69Cu, cpu, fp, flags); /* jmp 0x4146b75b */
        goto L4146B75B;
    L4146B6A1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6A1u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x108], 0 */
        store((g(R::Edi) + 0x108u), 0x0u, 4u, false);
        goto L4146B6AB;
    L4146B6AB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6ABu, cpu, fp, flags); /* jmp 0x4146ca72 */
        goto L4146CA72;
    L4146B6B0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6B0u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146B6B3;
    L4146B6B3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6B3u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x90], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF70u), 0u, 16u, true, false);
        goto L4146B6BA;
    L4146B6BA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6BAu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xa0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF60u), 0u, 16u, true, false);
        goto L4146B6C1;
    L4146B6C1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6C1u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x80], 0 */
        store((g(R::Ebp) + 0xFFFFFF80u), 0x0u, 4u, true);
        goto L4146B6C8;
    L4146B6C8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6C8u, cpu, fp,
                                        flags); /* movaps xmm1, xmmword ptr [0x4205a5d0] */
        xmm_load((0x4205A5D0u), 1u, 16u, false, true);
        goto L4146B6CF;
    L4146B6CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6CFu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x74], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 16u, true, false);
        goto L4146B6D3;
    L4146B6D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6D3u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x5c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFA4u), 0u, 16u, true, false);
        goto L4146B6D7;
    L4146B6D7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6D7u, cpu, fp, flags); /* mov eax, 0x7a6f89ce */
        set(R::Eax, 0x7A6F89CEu);
        goto L4146B6DC;
    L4146B6DC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6DCu, cpu, fp, flags); /* add eax, 0x715a9c4 */
        {
            const U a = g(R::Eax), b = 0x715A9C4u, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B6E1;
    L4146B6E1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6E1u, cpu, fp, flags); /* rol eax, 9 */
        rotate(R::Eax, 0x9u, true);
        goto L4146B6E4;
    L4146B6E4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6E4u, cpu, fp, flags); /* rol eax, 0x10 */
        rotate(R::Eax, 0x10u, true);
        goto L4146B6E7;
    L4146B6E7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6E7u, cpu, fp, flags); /* rol eax, 0xe */
        rotate(R::Eax, 0xEu, true);
        goto L4146B6EA;
    L4146B6EA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6EAu, cpu, fp, flags); /* add eax, 0x3f6776cb */
        {
            const U a = g(R::Eax), b = 0x3F6776CBu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B6EF;
    L4146B6EF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6EFu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B6F0;
    L4146B6F0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6F0u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 8] */
        xmm_load((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146B6F5;
    L4146B6F5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6F5u, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [0x4205a584] */
        numeric(0x4146B6F5u, Op::Addss, 0u, 0u, Kind::CapturedMemory, (0x4205A584u), 4u, false);
        goto L4146B6FD;
    L4146B6FD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B6FDu, cpu, fp, flags); /* movsd xmm1, qword ptr [edi] */
        xmm_load((g(R::Edi)), 1u, 8u, false, false);
        goto L4146B701;
    L4146B701:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B701u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x154], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFEACu), 1u, 8u, true, false);
        goto L4146B709;
    L4146B709:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B709u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x14c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEB4u), 0u, 4u, true, false);
        goto L4146B711;
    L4146B711:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B711u, cpu, fp, flags); /* lea edx, [ebp - 0xa0] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFF60u));
        goto L4146B717;
    L4146B717:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B717u, cpu, fp, flags); /* lea esi, [ebp - 0x154] */
        set(R::Esi, (g(R::Ebp) + 0xFFFFFEACu));
        goto L4146B71D;
    L4146B71D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B71Du, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146B71F;
    L4146B71F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B71Fu, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146B720;
    L4146B720:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B720u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146B721;
    L4146B721:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B721u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146B722;
    L4146B722:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B722u, cpu, fp, flags); /* push edi */
        cpu.push_word(g(R::Edi));
        goto L4146B723;
    L4146B723:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B723u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146B723u);
        goto L4146B728;
    L4146B728:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B728u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 0u, 4u, false, false);
        goto L4146B730;
    L4146B730:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B730u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [ebp - 0x74] */
        numeric(0x4146B730u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF8Cu), 4u,
                true);
        goto L4146B734;
    L4146B734:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B734u, cpu, fp, flags); /* ja 0x4146b742 */
        if (above())
            goto L4146B742;
        goto L4146B736;
    L4146B736:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B736u, cpu, fp, flags); /* cmp byte ptr [ebp - 0x6a], 0 */
        {
            const U a = load((g(R::Ebp) + 0xFFFFFF96u), 1u, true), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146B73A;
    L4146B73A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B73Au, cpu, fp, flags); /* jne 0x4146b742 */
        if (!equal())
            goto L4146B742;
        goto L4146B73C;
    L4146B73C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B73Cu, cpu, fp, flags); /* cmp byte ptr [ebp - 0x69], 0 */
        {
            const U a = load((g(R::Ebp) + 0xFFFFFF97u), 1u, true), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146B740;
    L4146B740:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B740u, cpu, fp, flags); /* je 0x4146b751 */
        if (equal())
            goto L4146B751;
        goto L4146B742;
    L4146B742:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B742u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 0u, 4u, true, false);
        goto L4146B747;
    L4146B747:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B747u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [edi + 0x40] */
        numeric(0x4146B747u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x40u), 4u, false);
        goto L4146B74B;
    L4146B74B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B74Bu, cpu, fp, flags); /* jae 0x4146c713 */
        if (!below())
            goto L4146C713;
        goto L4146B751;
    L4146B751:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B751u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0xa0], 0x3f800000 */
        store((g(R::Edi) + 0xA0u), 0x3F800000u, 4u, false);
        goto L4146B75B;
    L4146B75B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B75Bu, cpu, fp, flags); /* mov esi, dword ptr [ebp + 8] */
        set(R::Esi, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146B75E;
    L4146B75E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B75Eu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146B763;
    L4146B763:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B763u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x100], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF00u), 0u, 4u, true, false);
        goto L4146B76B;
    L4146B76B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B76Bu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x80] */
        xmm_load((g(R::Edi) + 0x80u), 0u, 4u, false, false);
        goto L4146B773;
    L4146B773:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B773u, cpu, fp, flags); /* mov byte ptr [edi + 0x89], 0 */
        store((g(R::Edi) + 0x89u), 0x0u, 1u, false);
        goto L4146B77A;
    L4146B77A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B77Au, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x84], xmm0 */
        xmm_store((g(R::Edi) + 0x84u), 0u, 4u, false, false);
        goto L4146B782;
    L4146B782:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B782u, cpu, fp, flags); /* mov eax, 0x3a027046 */
        set(R::Eax, 0x3A027046u);
        goto L4146B787;
    L4146B787:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B787u, cpu, fp, flags); /* xor eax, 0x44e21098 */
        {
            const U result = g(R::Eax) ^ 0x44E21098u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146B78C;
    L4146B78C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B78Cu, cpu, fp, flags); /* sub eax, 0x4afbfe16 */
        {
            const U a = g(R::Eax), b = 0x4AFBFE16u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146B791;
    L4146B791:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B791u, cpu, fp, flags); /* sub eax, 0x4893ac87 */
        {
            const U a = g(R::Eax), b = 0x4893AC87u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146B796;
    L4146B796:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B796u, cpu, fp, flags); /* add eax, 0x14b149bf */
        {
            const U a = g(R::Eax), b = 0x14B149BFu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B79B;
    L4146B79B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B79Bu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xc0], eax */
        store((g(R::Ebp) + 0xFFFFFF40u), g(R::Eax), 4u, true);
        goto L4146B7A1;
    L4146B7A1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7A1u, cpu, fp,
                                        flags); /* mov esi, dword ptr [esi + 0x30] */
        set(R::Esi, load((g(R::Esi) + 0x30u), 4u, false));
        goto L4146B7A4;
    L4146B7A4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7A4u, cpu, fp, flags); /* mov eax, 0x40a99b1b */
        set(R::Eax, 0x40A99B1Bu);
        goto L4146B7A9;
    L4146B7A9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7A9u, cpu, fp, flags); /* ror ebx, 0x20 */
        rotate(R::Ebx, 0x20u, false);
        goto L4146B7AC;
    L4146B7AC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7ACu, cpu, fp, flags); /* ror eax, 0x1c */
        rotate(R::Eax, 0x1Cu, false);
        goto L4146B7AF;
    L4146B7AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7AFu, cpu, fp, flags); /* add eax, 0x68923f32 */
        {
            const U a = g(R::Eax), b = 0x68923F32u, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146B7B4;
    L4146B7B4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7B4u, cpu, fp, flags); /* ror eax, 0x15 */
        rotate(R::Eax, 0x15u, false);
        goto L4146B7B7;
    L4146B7B7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7B7u, cpu, fp, flags); /* xor eax, 0x5f87339d */
        {
            const U result = g(R::Eax) ^ 0x5F87339Du;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146B7BC;
    L4146B7BC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7BCu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B7BD;
    L4146B7BD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7BDu, cpu, fp, flags); /* test eax, esi */
        logical(g(R::Eax) & g(R::Esi), 32u);
        goto L4146B7BF;
    L4146B7BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7BFu, cpu, fp, flags); /* je 0x4146b9a8 */
        if (equal())
            goto L4146B9A8;
        goto L4146B7C5;
    L4146B7C5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7C5u, cpu, fp,
                                        flags); /* mov eax, dword ptr [edi + 0x78] */
        set(R::Eax, load((g(R::Edi) + 0x78u), 4u, false));
        goto L4146B7C8;
    L4146B7C8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7C8u, cpu, fp, flags); /* mov ecx, dword ptr [ebp + 8] */
        set(R::Ecx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146B7CB;
    L4146B7CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7CBu, cpu, fp, flags); /* test al, 1 */
        logical(part(R::Eax, 8u, 0u) & 0x1u, 8u);
        goto L4146B7CD;
    L4146B7CD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7CDu, cpu, fp, flags); /* je 0x4146b7e7 */
        if (equal())
            goto L4146B7E7;
        goto L4146B7CF;
    L4146B7CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7CFu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x84] */
        xmm_load((g(R::Edi) + 0x84u), 0u, 4u, false, false);
        goto L4146B7D7;
    L4146B7D7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7D7u, cpu, fp,
                                        flags); /* mulss xmm0, dword ptr [edi + 0x8c] */
        numeric(0x4146B7D7u, Op::Mulss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x8Cu), 4u, false);
        goto L4146B7DF;
    L4146B7DF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7DFu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x84], xmm0 */
        xmm_store((g(R::Edi) + 0x84u), 0u, 4u, false, false);
        goto L4146B7E7;
    L4146B7E7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7E7u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xc0], eax */
        store((g(R::Ebp) + 0xFFFFFF40u), g(R::Eax), 4u, true);
        goto L4146B7ED;
    L4146B7ED:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7EDu, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 0x9c] */
        xmm_load((g(R::Edi) + 0x9Cu), 1u, 4u, false, false);
        goto L4146B7F5;
    L4146B7F5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7F5u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146B7F8;
    L4146B7F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7F8u, cpu, fp, flags); /* ucomiss xmm0, xmm1 */
        numeric(0x4146B7F8u, Op::Ucomiss, 0u, 1u, Kind::XmmRegister);
        goto L4146B7FB;
    L4146B7FB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7FBu, cpu, fp, flags); /* jae 0x4146b850 */
        if (!below())
            goto L4146B850;
        goto L4146B7FD;
    L4146B7FD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B7FDu, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [0x420709cc] */
        xmm_load((0x420709CCu), 2u, 4u, false, false);
        goto L4146B805;
    L4146B805:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B805u, cpu, fp, flags); /* mulss xmm2, xmm1 */
        numeric(0x4146B805u, Op::Mulss, 2u, 1u, Kind::XmmRegister);
        goto L4146B809;
    L4146B809:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B809u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146B811;
    L4146B811:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B811u, cpu, fp, flags); /* addss xmm2, xmm3 */
        numeric(0x4146B811u, Op::Addss, 2u, 3u, Kind::XmmRegister);
        goto L4146B815;
    L4146B815:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B815u, cpu, fp, flags); /* maxss xmm2, xmm0 */
        numeric(0x4146B815u, Op::Maxss, 2u, 0u, Kind::XmmRegister);
        goto L4146B819;
    L4146B819:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B819u, cpu, fp, flags); /* minss xmm2, xmm3 */
        numeric(0x4146B819u, Op::Minss, 2u, 3u, Kind::XmmRegister);
        goto L4146B81D;
    L4146B81D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B81Du, cpu, fp, flags); /* mulss xmm2, xmm2 */
        numeric(0x4146B81Du, Op::Mulss, 2u, 2u, Kind::XmmRegister);
        goto L4146B821;
    L4146B821:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B821u, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [edi + 0x84] */
        numeric(0x4146B821u, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x84u), 4u, false);
        goto L4146B829;
    L4146B829:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B829u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x84], xmm2 */
        xmm_store((g(R::Edi) + 0x84u), 2u, 4u, false, false);
        goto L4146B831;
    L4146B831:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B831u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146B836;
    L4146B836:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B836u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [edi + 0x50] */
        xmm_load((g(R::Edi) + 0x50u), 2u, 4u, false, false);
        goto L4146B83B;
    L4146B83B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B83Bu, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [eax + 0x20] */
        numeric(0x4146B83Bu, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146B840;
    L4146B840:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B840u, cpu, fp, flags); /* subss xmm1, xmm2 */
        numeric(0x4146B840u, Op::Subss, 1u, 2u, Kind::XmmRegister);
        goto L4146B844;
    L4146B844:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B844u, cpu, fp, flags); /* maxss xmm1, xmm0 */
        numeric(0x4146B844u, Op::Maxss, 1u, 0u, Kind::XmmRegister);
        goto L4146B848;
    L4146B848:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B848u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x9c], xmm1 */
        xmm_store((g(R::Edi) + 0x9Cu), 1u, 4u, false, false);
        goto L4146B850;
    L4146B850:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B850u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [edi + 0x30] */
        xmm_load((g(R::Edi) + 0x30u), 1u, 8u, false, false);
        goto L4146B855;
    L4146B855:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B855u, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146B858;
    L4146B858:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B858u, cpu, fp, flags); /* mulps xmm2, xmm1 */
        numeric(0x4146B858u, Op::Mulps, 2u, 1u, Kind::XmmRegister);
        goto L4146B85B;
    L4146B85B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B85Bu, cpu, fp, flags); /* movaps xmm4, xmm2 */
        fp.copy_field(xmm(4u), 0, xmm(2u), 0, 16);
        goto L4146B85E;
    L4146B85E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B85Eu, cpu, fp, flags); /* shufps xmm4, xmm2, 0x55 */
        shuffle(4u, 2u, 0x55u, false);
        goto L4146B862;
    L4146B862:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B862u, cpu, fp, flags); /* addss xmm4, xmm2 */
        numeric(0x4146B862u, Op::Addss, 4u, 2u, Kind::XmmRegister);
        goto L4146B866;
    L4146B866:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B866u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [edi + 0x38] */
        xmm_load((g(R::Edi) + 0x38u), 2u, 4u, false, false);
        goto L4146B86B;
    L4146B86B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B86Bu, cpu, fp, flags); /* movaps xmm3, xmm2 */
        fp.copy_field(xmm(3u), 0, xmm(2u), 0, 16);
        goto L4146B86E;
    L4146B86E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B86Eu, cpu, fp, flags); /* mulss xmm3, xmm2 */
        numeric(0x4146B86Eu, Op::Mulss, 3u, 2u, Kind::XmmRegister);
        goto L4146B872;
    L4146B872:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B872u, cpu, fp, flags); /* addss xmm3, xmm4 */
        numeric(0x4146B872u, Op::Addss, 3u, 4u, Kind::XmmRegister);
        goto L4146B876;
    L4146B876:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B876u, cpu, fp, flags); /* ucomiss xmm3, xmm0 */
        numeric(0x4146B876u, Op::Ucomiss, 3u, 0u, Kind::XmmRegister);
        goto L4146B879;
    L4146B879:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B879u, cpu, fp, flags); /* je 0x4146b8cc */
        if (equal())
            goto L4146B8CC;
        goto L4146B87B;
    L4146B87B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B87Bu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x84] */
        xmm_load((g(R::Edi) + 0x84u), 0u, 4u, false, false);
        goto L4146B883;
    L4146B883:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B883u, cpu, fp, flags); /* movaps xmm4, xmm0 */
        fp.copy_field(xmm(4u), 0, xmm(0u), 0, 16);
        goto L4146B886;
    L4146B886:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B886u, cpu, fp, flags); /* mulss xmm4, xmm0 */
        numeric(0x4146B886u, Op::Mulss, 4u, 0u, Kind::XmmRegister);
        goto L4146B88A;
    L4146B88A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B88Au, cpu, fp, flags); /* ucomiss xmm3, xmm4 */
        numeric(0x4146B88Au, Op::Ucomiss, 3u, 4u, Kind::XmmRegister);
        goto L4146B88D;
    L4146B88D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B88Du, cpu, fp, flags); /* jbe 0x4146b8cc */
        if (below_equal())
            goto L4146B8CC;
        goto L4146B88F;
    L4146B88F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B88Fu, cpu, fp, flags); /* xorps xmm4, xmm4 */
        bit_register(4u, 4u, Bits::Xor);
        goto L4146B892;
    L4146B892:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B892u, cpu, fp, flags); /* rsqrtss xmm4, xmm3 */
        numeric(0x4146B892u, Op::Rsqrtss, 4u, 3u, Kind::XmmRegister);
        goto L4146B896;
    L4146B896:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B896u, cpu, fp, flags); /* mulss xmm3, xmm4 */
        numeric(0x4146B896u, Op::Mulss, 3u, 4u, Kind::XmmRegister);
        goto L4146B89A;
    L4146B89A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B89Au, cpu, fp, flags); /* mulss xmm3, xmm4 */
        numeric(0x4146B89Au, Op::Mulss, 3u, 4u, Kind::XmmRegister);
        goto L4146B89E;
    L4146B89E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B89Eu, cpu, fp,
                                        flags); /* addss xmm3, dword ptr [0x4205a534] */
        numeric(0x4146B89Eu, Op::Addss, 3u, 0u, Kind::CapturedMemory, (0x4205A534u), 4u, false);
        goto L4146B8A6;
    L4146B8A6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8A6u, cpu, fp,
                                        flags); /* mulss xmm4, dword ptr [0x4205a530] */
        numeric(0x4146B8A6u, Op::Mulss, 4u, 0u, Kind::CapturedMemory, (0x4205A530u), 4u, false);
        goto L4146B8AE;
    L4146B8AE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8AEu, cpu, fp, flags); /* mulss xmm0, xmm4 */
        numeric(0x4146B8AEu, Op::Mulss, 0u, 4u, Kind::XmmRegister);
        goto L4146B8B2;
    L4146B8B2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8B2u, cpu, fp, flags); /* mulss xmm0, xmm3 */
        numeric(0x4146B8B2u, Op::Mulss, 0u, 3u, Kind::XmmRegister);
        goto L4146B8B6;
    L4146B8B6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8B6u, cpu, fp, flags); /* movaps xmm3, xmm0 */
        fp.copy_field(xmm(3u), 0, xmm(0u), 0, 16);
        goto L4146B8B9;
    L4146B8B9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8B9u, cpu, fp, flags); /* unpcklps xmm3, xmm0 */
        unpack(3u, 0u, 4u);
        goto L4146B8BC;
    L4146B8BC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8BCu, cpu, fp, flags); /* mulps xmm3, xmm1 */
        numeric(0x4146B8BCu, Op::Mulps, 3u, 1u, Kind::XmmRegister);
        goto L4146B8BF;
    L4146B8BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8BFu, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x30], xmm3 */
        xmm_store((g(R::Edi) + 0x30u), 3u, 8u, false, false);
        goto L4146B8C3;
    L4146B8C3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8C3u, cpu, fp, flags); /* mulss xmm0, xmm2 */
        numeric(0x4146B8C3u, Op::Mulss, 0u, 2u, Kind::XmmRegister);
        goto L4146B8C7;
    L4146B8C7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8C7u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x38], xmm0 */
        xmm_store((g(R::Edi) + 0x38u), 0u, 4u, false, false);
        goto L4146B8CC;
    L4146B8CC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8CCu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146B8D1;
    L4146B8D1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8D1u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [eax + 0x20] */
        xmm_load((g(R::Eax) + 0x20u), 0u, 4u, false, false);
        goto L4146B8D6;
    L4146B8D6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8D6u, cpu, fp,
                                        flags); /* mulss xmm0, dword ptr [0x4205aeb0] */
        numeric(0x4146B8D6u, Op::Mulss, 0u, 0u, Kind::CapturedMemory, (0x4205AEB0u), 4u, false);
        goto L4146B8DE;
    L4146B8DE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8DEu, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 0x90] */
        xmm_load((g(R::Edi) + 0x90u), 1u, 4u, false, false);
        goto L4146B8E6;
    L4146B8E6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8E6u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [0x4206d034] */
        xmm_load((0x4206D034u), 2u, 4u, false, false);
        goto L4146B8EE;
    L4146B8EE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8EEu, cpu, fp, flags); /* movaps xmm3, xmm2 */
        fp.copy_field(xmm(3u), 0, xmm(2u), 0, 16);
        goto L4146B8F1;
    L4146B8F1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8F1u, cpu, fp, flags); /* subss xmm3, xmm1 */
        numeric(0x4146B8F1u, Op::Subss, 3u, 1u, Kind::XmmRegister);
        goto L4146B8F5;
    L4146B8F5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8F5u, cpu, fp, flags); /* ucomiss xmm3, xmm0 */
        numeric(0x4146B8F5u, Op::Ucomiss, 3u, 0u, Kind::XmmRegister);
        goto L4146B8F8;
    L4146B8F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8F8u, cpu, fp, flags); /* jbe 0x4146b903 */
        if (below_equal())
            goto L4146B903;
        goto L4146B8FA;
    L4146B8FA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8FAu, cpu, fp, flags); /* addss xmm0, xmm1 */
        numeric(0x4146B8FAu, Op::Addss, 0u, 1u, Kind::XmmRegister);
        goto L4146B8FE;
    L4146B8FE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B8FEu, cpu, fp, flags); /* movaps xmm2, xmm0 */
        fp.copy_field(xmm(2u), 0, xmm(0u), 0, 16);
        goto L4146B901;
    L4146B901:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B901u, cpu, fp, flags); /* jmp 0x4146b919 */
        goto L4146B919;
    L4146B903:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B903u, cpu, fp,
                                        flags); /* movaps xmm4, xmmword ptr [0x4205a560] */
        xmm_load((0x4205A560u), 4u, 16u, false, true);
        goto L4146B90A;
    L4146B90A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B90Au, cpu, fp, flags); /* xorps xmm4, xmm0 */
        bit_register(4u, 0u, Bits::Xor);
        goto L4146B90D;
    L4146B90D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B90Du, cpu, fp, flags); /* ucomiss xmm3, xmm4 */
        numeric(0x4146B90Du, Op::Ucomiss, 3u, 4u, Kind::XmmRegister);
        goto L4146B910;
    L4146B910:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B910u, cpu, fp, flags); /* jae 0x4146b919 */
        if (!below())
            goto L4146B919;
        goto L4146B912;
    L4146B912:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B912u, cpu, fp, flags); /* subss xmm1, xmm0 */
        numeric(0x4146B912u, Op::Subss, 1u, 0u, Kind::XmmRegister);
        goto L4146B916;
    L4146B916:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B916u, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146B919;
    L4146B919:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B919u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x90], xmm2 */
        xmm_store((g(R::Edi) + 0x90u), 2u, 4u, false, false);
        goto L4146B921;
    L4146B921:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B921u, cpu, fp,
                                        flags); /* mov esi, dword ptr [ecx + 0x30] */
        set(R::Esi, load((g(R::Ecx) + 0x30u), 4u, false));
        goto L4146B924;
    L4146B924:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B924u, cpu, fp, flags); /* mov eax, 0x6d4cd5c5 */
        set(R::Eax, 0x6D4CD5C5u);
        goto L4146B929;
    L4146B929:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B929u, cpu, fp, flags); /* xor eax, 0x6d4cc5c5 */
        {
            const U result = g(R::Eax) ^ 0x6D4CC5C5u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146B92E;
    L4146B92E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B92Eu, cpu, fp, flags); /* ror esi, 0x20 */
        rotate(R::Esi, 0x20u, false);
        goto L4146B931;
    L4146B931:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B931u, cpu, fp, flags); /* ror ebx, 0x20 */
        rotate(R::Ebx, 0x20u, false);
        goto L4146B934;
    L4146B934:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B934u, cpu, fp, flags); /* rol eax, 8 */
        rotate(R::Eax, 0x8u, true);
        goto L4146B937;
    L4146B937:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B937u, cpu, fp, flags); /* rol eax, 0xe */
        rotate(R::Eax, 0xEu, true);
        goto L4146B93A;
    L4146B93A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B93Au, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B93B;
    L4146B93B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B93Bu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B93C;
    L4146B93C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B93Cu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146B93D;
    L4146B93D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B93Du, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x94] */
        xmm_load((g(R::Edi) + 0x94u), 0u, 4u, false, false);
        goto L4146B945;
    L4146B945:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B945u, cpu, fp, flags); /* test eax, esi */
        logical(g(R::Eax) & g(R::Esi), 32u);
        goto L4146B947;
    L4146B947:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B947u, cpu, fp, flags); /* je 0x4146ba18 */
        if (equal())
            goto L4146BA18;
        goto L4146B94D;
    L4146B94D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B94Du, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [0x4205a554] */
        numeric(0x4146B94Du, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (0x4205A554u), 4u, false);
        goto L4146B954;
    L4146B954:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B954u, cpu, fp, flags); /* jae 0x4146ba70 */
        if (!below())
            goto L4146BA70;
        goto L4146B95A;
    L4146B95A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B95Au, cpu, fp, flags); /* xor eax, eax */
        set(R::Eax, 0);
        logical(0, 32u);
        goto L4146B95C;
    L4146B95C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B95Cu, cpu, fp, flags); /* cmp byte ptr [edi + 0x88], 0 */
        {
            const U a = load((g(R::Edi) + 0x88u), 1u, false), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146B963;
    L4146B963:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B963u, cpu, fp, flags); /* sete al */
        set_part(R::Eax, 8u, 0u, U(equal()));
        goto L4146B966;
    L4146B966:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B966u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [eax*4 + 0x42077450] */
        xmm_load((g(R::Eax) * 4u + 0x42077450u), 2u, 4u, false, false);
        goto L4146B96F;
    L4146B96F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B96Fu, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [edi + 0x90] */
        numeric(0x4146B96Fu, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x90u), 4u, false);
        goto L4146B977;
    L4146B977:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B977u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146B97C;
    L4146B97C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B97Cu, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [eax + 0x20] */
        numeric(0x4146B97Cu, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146B981;
    L4146B981:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B981u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 1u, 4u, false, false);
        goto L4146B989;
    L4146B989:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B989u, cpu, fp, flags); /* movaps xmm3, xmm1 */
        fp.copy_field(xmm(3u), 0, xmm(1u), 0, 16);
        goto L4146B98C;
    L4146B98C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B98Cu, cpu, fp, flags); /* subss xmm3, xmm0 */
        numeric(0x4146B98Cu, Op::Subss, 3u, 0u, Kind::XmmRegister);
        goto L4146B990;
    L4146B990:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B990u, cpu, fp, flags); /* ucomiss xmm3, xmm2 */
        numeric(0x4146B990u, Op::Ucomiss, 3u, 2u, Kind::XmmRegister);
        goto L4146B993;
    L4146B993:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B993u, cpu, fp, flags); /* mov ecx, dword ptr [ebp + 8] */
        set(R::Ecx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146B996;
    L4146B996:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B996u, cpu, fp, flags); /* jbe 0x4146ba7a */
        if (below_equal())
            goto L4146BA7A;
        goto L4146B99C;
    L4146B99C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B99Cu, cpu, fp, flags); /* addss xmm2, xmm0 */
        numeric(0x4146B99Cu, Op::Addss, 2u, 0u, Kind::XmmRegister);
        goto L4146B9A0;
    L4146B9A0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9A0u, cpu, fp, flags); /* movaps xmm1, xmm2 */
        fp.copy_field(xmm(1u), 0, xmm(2u), 0, 16);
        goto L4146B9A3;
    L4146B9A3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9A3u, cpu, fp, flags); /* jmp 0x4146ba94 */
        goto L4146BA94;
    L4146B9A8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9A8u, cpu, fp,
                                        flags); /* mov edx, dword ptr [ebp - 0xc0] */
        set(R::Edx, load((g(R::Ebp) + 0xFFFFFF40u), 4u, true));
        goto L4146B9AE;
    L4146B9AE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9AEu, cpu, fp,
                                        flags); /* mov eax, dword ptr [edi + 0x78] */
        set(R::Eax, load((g(R::Edi) + 0x78u), 4u, false));
        goto L4146B9B1;
    L4146B9B1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9B1u, cpu, fp, flags); /* mov ecx, dword ptr [ebp + 8] */
        set(R::Ecx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146B9B4;
    L4146B9B4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9B4u, cpu, fp, flags); /* test al, 2 */
        logical(part(R::Eax, 8u, 0u) & 0x2u, 8u);
        goto L4146B9B6;
    L4146B9B6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9B6u, cpu, fp, flags); /* jne 0x4146b7cb */
        if (!equal())
            goto L4146B7CB;
        goto L4146B9BC;
    L4146B9BC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9BCu, cpu, fp,
                                        flags); /* and edx, dword ptr [ecx + 0x30] */
        {
            const U result = g(R::Edx) & load((g(R::Ecx) + 0x30u), 4u, false);
            set(R::Edx, result);
            logical(result, 32u);
        }
        goto L4146B9BF;
    L4146B9BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9BFu, cpu, fp, flags); /* je 0x4146b7cb */
        if (equal())
            goto L4146B7CB;
        goto L4146B9C5;
    L4146B9C5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9C5u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 0u, 4u, false, false);
        goto L4146B9CA;
    L4146B9CA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9CAu, cpu, fp, flags); /* mulss xmm0, xmm0 */
        numeric(0x4146B9CAu, Op::Mulss, 0u, 0u, Kind::XmmRegister);
        goto L4146B9CE;
    L4146B9CE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9CEu, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [edi + 0x28] */
        xmm_load((g(R::Edi) + 0x28u), 1u, 8u, false, false);
        goto L4146B9D3;
    L4146B9D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9D3u, cpu, fp, flags); /* mulps xmm1, xmm1 */
        numeric(0x4146B9D3u, Op::Mulps, 1u, 1u, Kind::XmmRegister);
        goto L4146B9D6;
    L4146B9D6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9D6u, cpu, fp, flags); /* addss xmm0, xmm1 */
        numeric(0x4146B9D6u, Op::Addss, 0u, 1u, Kind::XmmRegister);
        goto L4146B9DA;
    L4146B9DA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9DAu, cpu, fp, flags); /* shufps xmm1, xmm1, 0x55 */
        shuffle(1u, 1u, 0x55u, false);
        goto L4146B9DE;
    L4146B9DE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9DEu, cpu, fp, flags); /* addss xmm1, xmm0 */
        numeric(0x4146B9DEu, Op::Addss, 1u, 0u, Kind::XmmRegister);
        goto L4146B9E2;
    L4146B9E2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9E2u, cpu, fp, flags); /* sqrtss xmm1, xmm1 */
        numeric(0x4146B9E2u, Op::Sqrtss, 1u, 1u, Kind::XmmRegister);
        goto L4146B9E6;
    L4146B9E6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9E6u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x84] */
        xmm_load((g(R::Edi) + 0x84u), 0u, 4u, false, false);
        goto L4146B9EE;
    L4146B9EE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9EEu, cpu, fp,
                                        flags); /* mulss xmm0, dword ptr [0x4206ce04] */
        numeric(0x4146B9EEu, Op::Mulss, 0u, 0u, Kind::CapturedMemory, (0x4206CE04u), 4u, false);
        goto L4146B9F6;
    L4146B9F6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9F6u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [0x42072558] */
        xmm_load((0x42072558u), 2u, 4u, false, false);
        goto L4146B9FE;
    L4146B9FE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146B9FEu, cpu, fp, flags); /* addss xmm2, xmm0 */
        numeric(0x4146B9FEu, Op::Addss, 2u, 0u, Kind::XmmRegister);
        goto L4146BA02;
    L4146BA02:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA02u, cpu, fp, flags); /* ucomiss xmm1, xmm2 */
        numeric(0x4146BA02u, Op::Ucomiss, 1u, 2u, Kind::XmmRegister);
        goto L4146BA05;
    L4146BA05:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA05u, cpu, fp, flags); /* jae 0x4146b7cb */
        if (!below())
            goto L4146B7CB;
        goto L4146BA0B;
    L4146BA0B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA0Bu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x84], xmm0 */
        xmm_store((g(R::Edi) + 0x84u), 0u, 4u, false, false);
        goto L4146BA13;
    L4146BA13:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA13u, cpu, fp, flags); /* jmp 0x4146b7cb */
        goto L4146B7CB;
    L4146BA18:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA18u, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146BA1B;
    L4146BA1B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA1Bu, cpu, fp, flags); /* ucomiss xmm0, xmm1 */
        numeric(0x4146BA1Bu, Op::Ucomiss, 0u, 1u, Kind::XmmRegister);
        goto L4146BA1E;
    L4146BA1E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA1Eu, cpu, fp, flags); /* jbe 0x4146ba70 */
        if (below_equal())
            goto L4146BA70;
        goto L4146BA20;
    L4146BA20:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA20u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 0x90] */
        xmm_load((g(R::Edi) + 0x90u), 1u, 4u, false, false);
        goto L4146BA28;
    L4146BA28:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA28u, cpu, fp,
                                        flags); /* maxss xmm1, dword ptr [0x4205a628] */
        numeric(0x4146BA28u, Op::Maxss, 1u, 0u, Kind::CapturedMemory, (0x4205A628u), 4u, false);
        goto L4146BA30;
    L4146BA30:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA30u, cpu, fp, flags); /* cmp byte ptr [edi + 0x88], 0 */
        {
            const U a = load((g(R::Edi) + 0x88u), 1u, false), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146BA37;
    L4146BA37:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA37u, cpu, fp, flags); /* mov ecx, dword ptr [ebp + 8] */
        set(R::Ecx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146BA3A;
    L4146BA3A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA3Au, cpu, fp, flags); /* je 0x4146ba44 */
        if (equal())
            goto L4146BA44;
        goto L4146BA3C;
    L4146BA3C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA3Cu, cpu, fp,
                                        flags); /* mulss xmm1, dword ptr [0x420709c4] */
        numeric(0x4146BA3Cu, Op::Mulss, 1u, 0u, Kind::CapturedMemory, (0x420709C4u), 4u, false);
        goto L4146BA44;
    L4146BA44:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA44u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146BA49;
    L4146BA49:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA49u, cpu, fp,
                                        flags); /* mulss xmm1, dword ptr [eax + 0x20] */
        numeric(0x4146BA49u, Op::Mulss, 1u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146BA4E;
    L4146BA4E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA4Eu, cpu, fp,
                                        flags); /* movaps xmm2, xmmword ptr [0x4205a560] */
        xmm_load((0x4205A560u), 2u, 16u, false, true);
        goto L4146BA55;
    L4146BA55:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA55u, cpu, fp, flags); /* xorps xmm2, xmm0 */
        bit_register(2u, 0u, Bits::Xor);
        goto L4146BA58;
    L4146BA58:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA58u, cpu, fp, flags); /* ucomiss xmm1, xmm2 */
        numeric(0x4146BA58u, Op::Ucomiss, 1u, 2u, Kind::XmmRegister);
        goto L4146BA5B;
    L4146BA5B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA5Bu, cpu, fp, flags); /* jae 0x4146baef */
        if (!below())
            goto L4146BAEF;
        goto L4146BA61;
    L4146BA61:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA61u, cpu, fp, flags); /* addss xmm0, xmm1 */
        numeric(0x4146BA61u, Op::Addss, 0u, 1u, Kind::XmmRegister);
        goto L4146BA65;
    L4146BA65:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA65u, cpu, fp,
                                        flags); /* mov eax, dword ptr [ebp - 0xc0] */
        set(R::Eax, load((g(R::Ebp) + 0xFFFFFF40u), 4u, true));
        goto L4146BA6B;
    L4146BA6B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA6Bu, cpu, fp, flags); /* jmp 0x4146bafe */
        goto L4146BAFE;
    L4146BA70:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA70u, cpu, fp, flags); /* xor eax, eax */
        set(R::Eax, 0);
        logical(0, 32u);
        goto L4146BA72;
    L4146BA72:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA72u, cpu, fp, flags); /* mov ecx, dword ptr [ebp + 8] */
        set(R::Ecx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146BA75;
    L4146BA75:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA75u, cpu, fp, flags); /* jmp 0x4146bc0d */
        goto L4146BC0D;
    L4146BA7A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA7Au, cpu, fp,
                                        flags); /* movaps xmm4, xmmword ptr [0x4205a560] */
        xmm_load((0x4205A560u), 4u, 16u, false, true);
        goto L4146BA81;
    L4146BA81:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA81u, cpu, fp, flags); /* xorps xmm4, xmm2 */
        bit_register(4u, 2u, Bits::Xor);
        goto L4146BA84;
    L4146BA84:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA84u, cpu, fp, flags); /* ucomiss xmm3, xmm4 */
        numeric(0x4146BA84u, Op::Ucomiss, 3u, 4u, Kind::XmmRegister);
        goto L4146BA87;
    L4146BA87:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA87u, cpu, fp, flags); /* jae 0x4146bba0 */
        if (!below())
            goto L4146BBA0;
        goto L4146BA8D;
    L4146BA8D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA8Du, cpu, fp, flags); /* subss xmm0, xmm2 */
        numeric(0x4146BA8Du, Op::Subss, 0u, 2u, Kind::XmmRegister);
        goto L4146BA91;
    L4146BA91:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA91u, cpu, fp, flags); /* movaps xmm1, xmm0 */
        fp.copy_field(xmm(1u), 0, xmm(0u), 0, 16);
        goto L4146BA94;
    L4146BA94:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA94u, cpu, fp,
                                        flags); /* mov eax, dword ptr [ebp - 0xc0] */
        set(R::Eax, load((g(R::Ebp) + 0xFFFFFF40u), 4u, true));
        goto L4146BA9A;
    L4146BA9A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BA9Au, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x94], xmm1 */
        xmm_store((g(R::Edi) + 0x94u), 1u, 4u, false, false);
        goto L4146BAA2;
    L4146BAA2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAA2u, cpu, fp,
                                        flags); /* ucomiss xmm1, dword ptr [0x4205a554] */
        numeric(0x4146BAA2u, Op::Ucomiss, 1u, 0u, Kind::CapturedMemory, (0x4205A554u), 4u, false);
        goto L4146BAA9;
    L4146BAA9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAA9u, cpu, fp, flags); /* jae 0x4146bbaa */
        if (!below())
            goto L4146BBAA;
        goto L4146BAAF;
    L4146BAAF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAAFu, cpu, fp, flags); /* and eax, 1 */
        {
            const U result = g(R::Eax) & 0x1u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BAB2;
    L4146BAB2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAB2u, cpu, fp, flags); /* je 0x4146bbaa */
        if (equal())
            goto L4146BBAA;
        goto L4146BAB8;
    L4146BAB8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAB8u, cpu, fp, flags); /* movaps xmm0, xmm1 */
        fp.copy_field(xmm(0u), 0, xmm(1u), 0, 16);
        goto L4146BABB;
    L4146BABB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BABBu, cpu, fp, flags); /* addss xmm0, xmm1 */
        numeric(0x4146BABBu, Op::Addss, 0u, 1u, Kind::XmmRegister);
        goto L4146BABF;
    L4146BABF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BABFu, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [0x4205a534] */
        numeric(0x4146BABFu, Op::Addss, 0u, 0u, Kind::CapturedMemory, (0x4205A534u), 4u, false);
        goto L4146BAC7;
    L4146BAC7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAC7u, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146BACA;
    L4146BACA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BACAu, cpu, fp, flags); /* mulss xmm2, xmm1 */
        numeric(0x4146BACAu, Op::Mulss, 2u, 1u, Kind::XmmRegister);
        goto L4146BACE;
    L4146BACE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BACEu, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [0x4205af44] */
        numeric(0x4146BACEu, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (0x4205AF44u), 4u, false);
        goto L4146BAD6;
    L4146BAD6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAD6u, cpu, fp, flags); /* mulss xmm2, xmm0 */
        numeric(0x4146BAD6u, Op::Mulss, 2u, 0u, Kind::XmmRegister);
        goto L4146BADA;
    L4146BADA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BADAu, cpu, fp,
                                        flags); /* addss xmm2, dword ptr [0x4205ac74] */
        numeric(0x4146BADAu, Op::Addss, 2u, 0u, Kind::CapturedMemory, (0x4205AC74u), 4u, false);
        goto L4146BAE2;
    L4146BAE2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAE2u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x98], xmm2 */
        xmm_store((g(R::Edi) + 0x98u), 2u, 4u, false, false);
        goto L4146BAEA;
    L4146BAEA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAEAu, cpu, fp, flags); /* jmp 0x4146bbef */
        goto L4146BBEF;
    L4146BAEF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAEFu, cpu, fp, flags); /* ucomiss xmm0, xmm1 */
        numeric(0x4146BAEFu, Op::Ucomiss, 0u, 1u, Kind::XmmRegister);
        goto L4146BAF2;
    L4146BAF2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAF2u, cpu, fp,
                                        flags); /* mov eax, dword ptr [ebp - 0xc0] */
        set(R::Eax, load((g(R::Ebp) + 0xFFFFFF40u), 4u, true));
        goto L4146BAF8;
    L4146BAF8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAF8u, cpu, fp, flags); /* jbe 0x4146bb65 */
        if (below_equal())
            goto L4146BB65;
        goto L4146BAFA;
    L4146BAFA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAFAu, cpu, fp, flags); /* subss xmm0, xmm1 */
        numeric(0x4146BAFAu, Op::Subss, 0u, 1u, Kind::XmmRegister);
        goto L4146BAFE;
    L4146BAFE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BAFEu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x94], xmm0 */
        xmm_store((g(R::Edi) + 0x94u), 0u, 4u, false, false);
        goto L4146BB06;
    L4146BB06:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB06u, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146BB09;
    L4146BB09:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB09u, cpu, fp, flags); /* ucomiss xmm0, xmm1 */
        numeric(0x4146BB09u, Op::Ucomiss, 0u, 1u, Kind::XmmRegister);
        goto L4146BB0C;
    L4146BB0C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB0Cu, cpu, fp, flags); /* jbe 0x4146bb65 */
        if (below_equal())
            goto L4146BB65;
        goto L4146BB0E;
    L4146BB0E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB0Eu, cpu, fp,
                                        flags); /* mov eax, dword ptr [ebp - 0xc0] */
        set(R::Eax, load((g(R::Ebp) + 0xFFFFFF40u), 4u, true));
        goto L4146BB14;
    L4146BB14:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB14u, cpu, fp, flags); /* and eax, 1 */
        {
            const U result = g(R::Eax) & 0x1u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BB17;
    L4146BB17:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB17u, cpu, fp,
                                        flags); /* mov eax, dword ptr [ebp - 0xc0] */
        set(R::Eax, load((g(R::Ebp) + 0xFFFFFF40u), 4u, true));
        goto L4146BB1D;
    L4146BB1D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB1Du, cpu, fp, flags); /* je 0x4146bb65 */
        if (equal())
            goto L4146BB65;
        goto L4146BB1F;
    L4146BB1F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB1Fu, cpu, fp, flags); /* movaps xmm1, xmm0 */
        fp.copy_field(xmm(1u), 0, xmm(0u), 0, 16);
        goto L4146BB22;
    L4146BB22:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB22u, cpu, fp, flags); /* addss xmm1, xmm0 */
        numeric(0x4146BB22u, Op::Addss, 1u, 0u, Kind::XmmRegister);
        goto L4146BB26;
    L4146BB26:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB26u, cpu, fp,
                                        flags); /* addss xmm1, dword ptr [0x4205a534] */
        numeric(0x4146BB26u, Op::Addss, 1u, 0u, Kind::CapturedMemory, (0x4205A534u), 4u, false);
        goto L4146BB2E;
    L4146BB2E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB2Eu, cpu, fp, flags); /* movaps xmm2, xmm0 */
        fp.copy_field(xmm(2u), 0, xmm(0u), 0, 16);
        goto L4146BB31;
    L4146BB31:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB31u, cpu, fp, flags); /* mulss xmm2, xmm0 */
        numeric(0x4146BB31u, Op::Mulss, 2u, 0u, Kind::XmmRegister);
        goto L4146BB35;
    L4146BB35:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB35u, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [0x4205af44] */
        numeric(0x4146BB35u, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (0x4205AF44u), 4u, false);
        goto L4146BB3D;
    L4146BB3D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB3Du, cpu, fp, flags); /* mulss xmm2, xmm1 */
        numeric(0x4146BB3Du, Op::Mulss, 2u, 1u, Kind::XmmRegister);
        goto L4146BB41;
    L4146BB41:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB41u, cpu, fp,
                                        flags); /* addss xmm2, dword ptr [0x4205ac74] */
        numeric(0x4146BB41u, Op::Addss, 2u, 0u, Kind::CapturedMemory, (0x4205AC74u), 4u, false);
        goto L4146BB49;
    L4146BB49:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB49u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x98], xmm2 */
        xmm_store((g(R::Edi) + 0x98u), 2u, 4u, false, false);
        goto L4146BB51;
    L4146BB51:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB51u, cpu, fp, flags); /* mov al, 1 */
        set_part(R::Eax, 8u, 0u, 0x1u);
        goto L4146BB53;
    L4146BB53:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB53u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [0x4206db58] */
        numeric(0x4146BB53u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (0x4206DB58u), 4u, false);
        goto L4146BB5A;
    L4146BB5A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB5Au, cpu, fp, flags); /* ja 0x4146bc0d */
        if (above())
            goto L4146BC0D;
        goto L4146BB60;
    L4146BB60:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB60u, cpu, fp,
                                        flags); /* mov eax, dword ptr [edi + 0x78] */
        set(R::Eax, load((g(R::Edi) + 0x78u), 4u, false));
        goto L4146BB63;
    L4146BB63:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB63u, cpu, fp, flags); /* jmp 0x4146bb97 */
        goto L4146BB97;
    L4146BB65:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB65u, cpu, fp, flags); /* test al, 1 */
        logical(part(R::Eax, 8u, 0u) & 0x1u, 8u);
        goto L4146BB67;
    L4146BB67:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB67u, cpu, fp, flags); /* jne 0x4146bb7b */
        if (!equal())
            goto L4146BB7B;
        goto L4146BB69;
    L4146BB69:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB69u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 8] */
        xmm_load((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146BB6E;
    L4146BB6E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB6Eu, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [0x4206d000] */
        numeric(0x4146BB6Eu, Op::Addss, 0u, 0u, Kind::CapturedMemory, (0x4206D000u), 4u, false);
        goto L4146BB76;
    L4146BB76:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB76u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 8], xmm0 */
        xmm_store((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146BB7B;
    L4146BB7B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB7Bu, cpu, fp,
                                        flags); /* mov eax, dword ptr [edi + 0x78] */
        set(R::Eax, load((g(R::Edi) + 0x78u), 4u, false));
        goto L4146BB7E;
    L4146BB7E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB7Eu, cpu, fp, flags); /* and eax, 0xfffffff9 */
        {
            const U result = g(R::Eax) & 0xFFFFFFF9u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BB81;
    L4146BB81:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB81u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x78], eax */
        store((g(R::Edi) + 0x78u), g(R::Eax), 4u, false);
        goto L4146BB84;
    L4146BB84:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB84u, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [0x42077470] */
        xmm_load((0x42077470u), 0u, 8u, false, false);
        goto L4146BB8C;
    L4146BB8C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB8Cu, cpu, fp,
                                        flags); /* movsd qword ptr [edi + 0x94], xmm0 */
        xmm_store((g(R::Edi) + 0x94u), 0u, 8u, false, false);
        goto L4146BB94;
    L4146BB94:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB94u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146BB97;
    L4146BB97:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB97u, cpu, fp, flags); /* test al, 6 */
        logical(part(R::Eax, 8u, 0u) & 0x6u, 8u);
        goto L4146BB99;
    L4146BB99:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB99u, cpu, fp, flags); /* je 0x4146bc0b */
        if (equal())
            goto L4146BC0B;
        goto L4146BB9B;
    L4146BB9B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB9Bu, cpu, fp, flags); /* and eax, 0xfffffff9 */
        {
            const U result = g(R::Eax) & 0xFFFFFFF9u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BB9E;
    L4146BB9E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BB9Eu, cpu, fp, flags); /* jmp 0x4146bc08 */
        goto L4146BC08;
    L4146BBA0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBA0u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x94], 0x3f800000 */
        store((g(R::Edi) + 0x94u), 0x3F800000u, 4u, false);
        goto L4146BBAA;
    L4146BBAA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBAAu, cpu, fp,
                                        flags); /* mov eax, dword ptr [edi + 0x78] */
        set(R::Eax, load((g(R::Edi) + 0x78u), 4u, false));
        goto L4146BBAD;
    L4146BBAD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBADu, cpu, fp, flags); /* test al, 2 */
        logical(part(R::Eax, 8u, 0u) & 0x2u, 8u);
        goto L4146BBAF;
    L4146BBAF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBAFu, cpu, fp, flags); /* jne 0x4146bbef */
        if (!equal())
            goto L4146BBEF;
        goto L4146BBB1;
    L4146BBB1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBB1u, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [0x42077460] */
        xmm_load((0x42077460u), 0u, 8u, false, false);
        goto L4146BBB9;
    L4146BBB9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBB9u, cpu, fp,
                                        flags); /* movsd qword ptr [edi + 0x94], xmm0 */
        xmm_store((g(R::Edi) + 0x94u), 0u, 8u, false, false);
        goto L4146BBC1;
    L4146BBC1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBC1u, cpu, fp, flags); /* or eax, 6 */
        {
            const U result = g(R::Eax) | 0x6u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BBC4;
    L4146BBC4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBC4u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x78], eax */
        store((g(R::Edi) + 0x78u), g(R::Eax), 4u, false);
        goto L4146BBC7;
    L4146BBC7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBC7u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 0u, 4u, false, false);
        goto L4146BBCF;
    L4146BBCF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBCFu, cpu, fp,
                                        flags); /* test byte ptr [ebp - 0xc0], 1 */
        logical(load((g(R::Ebp) + 0xFFFFFF40u), 1u, true) & 0x1u, 8u);
        goto L4146BBD6;
    L4146BBD6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBD6u, cpu, fp, flags); /* jne 0x4146bc08 */
        if (!equal())
            goto L4146BC08;
        goto L4146BBD8;
    L4146BBD8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBD8u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 8] */
        xmm_load((g(R::Edi) + 0x8u), 1u, 4u, false, false);
        goto L4146BBDD;
    L4146BBDD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBDDu, cpu, fp,
                                        flags); /* addss xmm1, dword ptr [0x4206cff8] */
        numeric(0x4146BBDDu, Op::Addss, 1u, 0u, Kind::CapturedMemory, (0x4206CFF8u), 4u, false);
        goto L4146BBE5;
    L4146BBE5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBE5u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 8], xmm1 */
        xmm_store((g(R::Edi) + 0x8u), 1u, 4u, false, false);
        goto L4146BBEA;
    L4146BBEA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBEAu, cpu, fp, flags); /* or eax, 4 */
        {
            const U result = g(R::Eax) | 0x4u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BBED;
    L4146BBED:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBEDu, cpu, fp, flags); /* jmp 0x4146bc08 */
        goto L4146BC08;
    L4146BBEF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBEFu, cpu, fp, flags); /* mov al, 1 */
        set_part(R::Eax, 8u, 0u, 0x1u);
        goto L4146BBF1;
    L4146BBF1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBF1u, cpu, fp,
                                        flags); /* ucomiss xmm1, dword ptr [0x4206cdbc] */
        numeric(0x4146BBF1u, Op::Ucomiss, 1u, 0u, Kind::CapturedMemory, (0x4206CDBCu), 4u, false);
        goto L4146BBF8;
    L4146BBF8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBF8u, cpu, fp, flags); /* jae 0x4146bbff */
        if (!below())
            goto L4146BBFF;
        goto L4146BBFA;
    L4146BBFA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBFAu, cpu, fp, flags); /* movaps xmm0, xmm1 */
        fp.copy_field(xmm(0u), 0, xmm(1u), 0, 16);
        goto L4146BBFD;
    L4146BBFD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBFDu, cpu, fp, flags); /* jmp 0x4146bc0d */
        goto L4146BC0D;
    L4146BBFF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BBFFu, cpu, fp,
                                        flags); /* mov eax, dword ptr [edi + 0x78] */
        set(R::Eax, load((g(R::Edi) + 0x78u), 4u, false));
        goto L4146BC02;
    L4146BC02:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC02u, cpu, fp, flags); /* or eax, 4 */
        {
            const U result = g(R::Eax) | 0x4u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BC05;
    L4146BC05:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC05u, cpu, fp, flags); /* movaps xmm0, xmm1 */
        fp.copy_field(xmm(0u), 0, xmm(1u), 0, 16);
        goto L4146BC08;
    L4146BC08:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC08u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x78], eax */
        store((g(R::Edi) + 0x78u), g(R::Eax), 4u, false);
        goto L4146BC0B;
    L4146BC0B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC0Bu, cpu, fp, flags); /* mov al, 1 */
        set_part(R::Eax, 8u, 0u, 0x1u);
        goto L4146BC0D;
    L4146BC0D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC0Du, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146BC10;
    L4146BC10:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC10u, cpu, fp, flags); /* ucomiss xmm0, xmm1 */
        numeric(0x4146BC10u, Op::Ucomiss, 0u, 1u, Kind::XmmRegister);
        goto L4146BC13;
    L4146BC13:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC13u, cpu, fp, flags); /* ja 0x4146bc19 */
        if (above())
            goto L4146BC19;
        goto L4146BC15;
    L4146BC15:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC15u, cpu, fp,
                                        flags); /* and byte ptr [edi + 0x78], 0xfb */
        {
            const U result = load((g(R::Edi) + 0x78u), 1u, false) & 0xFBu;
            store((g(R::Edi) + 0x78u), result, 1u, false);
            logical(result, 8u);
        }
        goto L4146BC19;
    L4146BC19:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC19u, cpu, fp, flags); /* cmp byte ptr [edi + 0x89], 0 */
        {
            const U a = load((g(R::Edi) + 0x89u), 1u, false), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146BC20;
    L4146BC20:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC20u, cpu, fp, flags); /* jne 0x4146bc9e */
        if (!equal())
            goto L4146BC9E;
        goto L4146BC22;
    L4146BC22:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC22u, cpu, fp, flags); /* test al, al */
        logical(part(R::Eax, 8u, 0u) & part(R::Eax, 8u, 0u), 8u);
        goto L4146BC24;
    L4146BC24:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC24u, cpu, fp, flags); /* jne 0x4146bc4f */
        if (!equal())
            goto L4146BC4F;
        goto L4146BC26;
    L4146BC26:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC26u, cpu, fp,
                                        flags); /* mov esi, dword ptr [ecx + 0x30] */
        set(R::Esi, load((g(R::Ecx) + 0x30u), 4u, false));
        goto L4146BC29;
    L4146BC29:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC29u, cpu, fp, flags); /* mov eax, 0xb5ae0f0f */
        set(R::Eax, 0xB5AE0F0Fu);
        goto L4146BC2E;
    L4146BC2E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC2Eu, cpu, fp, flags); /* ror eax, 8 */
        rotate(R::Eax, 0x8u, false);
        goto L4146BC31;
    L4146BC31:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC31u, cpu, fp, flags); /* add eax, 0x1cba8c5e */
        {
            const U a = g(R::Eax), b = 0x1CBA8C5Eu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146BC36;
    L4146BC36:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC36u, cpu, fp, flags); /* ror edx, 0x20 */
        rotate(R::Edx, 0x20u, false);
        goto L4146BC39;
    L4146BC39:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC39u, cpu, fp, flags); /* sub eax, 0x2c703a69 */
        {
            const U a = g(R::Eax), b = 0x2C703A69u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146BC3E;
    L4146BC3E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC3Eu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146BC3F;
    L4146BC3F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC3Fu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146BC40;
    L4146BC40:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC40u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146BC41;
    L4146BC41:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC41u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146BC42;
    L4146BC42:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC42u, cpu, fp, flags); /* mov ecx, dword ptr [ebp + 8] */
        set(R::Ecx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146BC45;
    L4146BC45:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC45u, cpu, fp, flags); /* test eax, esi */
        logical(g(R::Eax) & g(R::Esi), 32u);
        goto L4146BC47;
    L4146BC47:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC47u, cpu, fp, flags); /* jne 0x4146bc4f */
        if (!equal())
            goto L4146BC4F;
        goto L4146BC49;
    L4146BC49:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC49u, cpu, fp,
                                        flags); /* test byte ptr [edi + 0x78], 2 */
        logical(load((g(R::Edi) + 0x78u), 1u, false) & 0x2u, 8u);
        goto L4146BC4D;
    L4146BC4D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC4Du, cpu, fp, flags); /* je 0x4146bc9e */
        if (equal())
            goto L4146BC9E;
        goto L4146BC4F;
    L4146BC4F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC4Fu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x94] */
        xmm_load((g(R::Edi) + 0x94u), 0u, 4u, false, false);
        goto L4146BC57;
    L4146BC57:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC57u, cpu, fp,
                                        flags); /* mulss xmm0, dword ptr [0x4206da30] */
        numeric(0x4146BC57u, Op::Mulss, 0u, 0u, Kind::CapturedMemory, (0x4206DA30u), 4u, false);
        goto L4146BC5F;
    L4146BC5F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC5Fu, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [0x4205a554] */
        numeric(0x4146BC5Fu, Op::Addss, 0u, 0u, Kind::CapturedMemory, (0x4205A554u), 4u, false);
        goto L4146BC67;
    L4146BC67:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC67u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [edi + 0x30] */
        xmm_load((g(R::Edi) + 0x30u), 1u, 8u, false, false);
        goto L4146BC6C;
    L4146BC6C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC6Cu, cpu, fp, flags); /* movaps xmm2, xmm0 */
        fp.copy_field(xmm(2u), 0, xmm(0u), 0, 16);
        goto L4146BC6F;
    L4146BC6F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC6Fu, cpu, fp, flags); /* unpcklps xmm2, xmm0 */
        unpack(2u, 0u, 4u);
        goto L4146BC72;
    L4146BC72:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC72u, cpu, fp, flags); /* mulps xmm2, xmm1 */
        numeric(0x4146BC72u, Op::Mulps, 2u, 1u, Kind::XmmRegister);
        goto L4146BC75;
    L4146BC75:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC75u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x30], xmm2 */
        xmm_store((g(R::Edi) + 0x30u), 2u, 8u, false, false);
        goto L4146BC79;
    L4146BC79:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC79u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 0x38] */
        xmm_load((g(R::Edi) + 0x38u), 1u, 4u, false, false);
        goto L4146BC7E;
    L4146BC7E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC7Eu, cpu, fp, flags); /* mulss xmm1, xmm0 */
        numeric(0x4146BC7Eu, Op::Mulss, 1u, 0u, Kind::XmmRegister);
        goto L4146BC82;
    L4146BC82:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC82u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x38], xmm1 */
        xmm_store((g(R::Edi) + 0x38u), 1u, 4u, false, false);
        goto L4146BC87;
    L4146BC87:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC87u, cpu, fp,
                                        flags); /* mulss xmm0, dword ptr [edi + 0x84] */
        numeric(0x4146BC87u, Op::Mulss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x84u), 4u, false);
        goto L4146BC8F;
    L4146BC8F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC8Fu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x84], xmm0 */
        xmm_store((g(R::Edi) + 0x84u), 0u, 4u, false, false);
        goto L4146BC97;
    L4146BC97:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC97u, cpu, fp, flags); /* mov byte ptr [edi + 0x89], 1 */
        store((g(R::Edi) + 0x89u), 0x1u, 1u, false);
        goto L4146BC9E;
    L4146BC9E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BC9Eu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146BCA3;
    L4146BCA3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCA3u, cpu, fp,
                                        flags); /* subss xmm0, dword ptr [edi + 0x7c] */
        numeric(0x4146BCA3u, Op::Subss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x7Cu), 4u, false);
        goto L4146BCA8;
    L4146BCA8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCA8u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146BCAD;
    L4146BCAD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCADu, cpu, fp,
                                        flags); /* mov esi, dword ptr [ecx + 0x30] */
        set(R::Esi, load((g(R::Ecx) + 0x30u), 4u, false));
        goto L4146BCB0;
    L4146BCB0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCB0u, cpu, fp, flags); /* mov eax, 0x4e566023 */
        set(R::Eax, 0x4E566023u);
        goto L4146BCB5;
    L4146BCB5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCB5u, cpu, fp, flags); /* xor eax, 0x7fff12dd */
        {
            const U result = g(R::Eax) ^ 0x7FFF12DDu;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BCBA;
    L4146BCBA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCBAu, cpu, fp, flags); /* add eax, 0x23099d49 */
        {
            const U a = g(R::Eax), b = 0x23099D49u, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146BCBF;
    L4146BCBF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCBFu, cpu, fp, flags); /* sub eax, 0x50b31047 */
        {
            const U a = g(R::Eax), b = 0x50B31047u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146BCC4;
    L4146BCC4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCC4u, cpu, fp, flags); /* rol eax, 7 */
        rotate(R::Eax, 0x7u, true);
        goto L4146BCC7;
    L4146BCC7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCC7u, cpu, fp, flags); /* jmp 0x4146bcc9 */
        goto L4146BCC9;
    L4146BCC9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCC9u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edi + 0x78] */
        set(R::Ecx, load((g(R::Edi) + 0x78u), 4u, false));
        goto L4146BCCC;
    L4146BCCC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCCCu, cpu, fp, flags); /* test eax, esi */
        logical(g(R::Eax) & g(R::Esi), 32u);
        goto L4146BCCE;
    L4146BCCE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCCEu, cpu, fp, flags); /* je 0x4146bcee */
        if (equal())
            goto L4146BCEE;
        goto L4146BCD0;
    L4146BCD0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCD0u, cpu, fp, flags); /* mov eax, ecx */
        cpu.reg(R::Eax) = cpu.reg(R::Ecx);
        goto L4146BCD2;
    L4146BCD2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCD2u, cpu, fp, flags); /* and eax, 1 */
        {
            const U result = g(R::Eax) & 0x1u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BCD5;
    L4146BCD5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCD5u, cpu, fp, flags); /* mov ebx, dword ptr [ebp + 8] */
        set(R::Ebx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146BCD8;
    L4146BCD8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCD8u, cpu, fp, flags); /* je 0x4146bcf1 */
        if (equal())
            goto L4146BCF1;
        goto L4146BCDA;
    L4146BCDA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCDAu, cpu, fp, flags); /* cmp byte ptr [edi + 0x3c], 0 */
        {
            const U a = load((g(R::Edi) + 0x3Cu), 1u, false), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146BCDE;
    L4146BCDE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCDEu, cpu, fp, flags); /* je 0x4146c1b9 */
        if (equal())
            goto L4146C1B9;
        goto L4146BCE4;
    L4146BCE4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCE4u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146BCE9;
    L4146BCE9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCE9u, cpu, fp, flags); /* jmp 0x4146c243 */
        goto L4146C243;
    L4146BCEE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCEEu, cpu, fp, flags); /* mov ebx, dword ptr [ebp + 8] */
        set(R::Ebx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146BCF1;
    L4146BCF1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCF1u, cpu, fp, flags); /* test cl, 1 */
        logical(part(R::Ecx, 8u, 0u) & 0x1u, 8u);
        goto L4146BCF4;
    L4146BCF4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCF4u, cpu, fp, flags); /* jne 0x4146c2e5 */
        if (!equal())
            goto L4146C2E5;
        goto L4146BCFA;
    L4146BCFA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCFAu, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146BCFD;
    L4146BCFD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BCFDu, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x48], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFB8u), 0u, 8u, true, false);
        goto L4146BD01;
    L4146BD01:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD01u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x40], 0 */
        store((g(R::Ebp) + 0xFFFFFFC0u), 0x0u, 4u, true);
        goto L4146BD08;
    L4146BD08:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD08u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0xb0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF50u), 0u, 8u, true, false);
        goto L4146BD0F;
    L4146BD0F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD0Fu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xa8], 0 */
        store((g(R::Ebp) + 0xFFFFFF58u), 0x0u, 4u, true);
        goto L4146BD19;
    L4146BD19:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD19u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0xec], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF14u), 0u, 8u, true, false);
        goto L4146BD20;
    L4146BD20:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD20u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xe4], 0 */
        store((g(R::Ebp) + 0xFFFFFF1Cu), 0x0u, 4u, true);
        goto L4146BD2A;
    L4146BD2A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD2Au, cpu, fp, flags); /* add ebx, 0xc */
        {
            const U a = g(R::Ebx), b = 0xCu, result = a + b;
            set(R::Ebx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146BD2D;
    L4146BD2D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD2Du, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 0xffffffff */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0xFFFFFFFFu, 4u, true);
        goto L4146BD34;
    L4146BD34:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD34u, cpu, fp, flags); /* lea eax, [ebp - 0xec] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFF14u));
        goto L4146BD3A;
    L4146BD3A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD3Au, cpu, fp, flags); /* lea ecx, [ebp - 0xb0] */
        set(R::Ecx, (g(R::Ebp) + 0xFFFFFF50u));
        goto L4146BD40;
    L4146BD40:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD40u, cpu, fp, flags); /* lea edx, [ebp - 0x48] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFFB8u));
        goto L4146BD43;
    L4146BD43:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD43u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146BD44;
    L4146BD44:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD44u, cpu, fp, flags); /* push ecx */
        cpu.push_word(g(R::Ecx));
        goto L4146BD45;
    L4146BD45:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD45u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146BD46;
    L4146BD46:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD46u, cpu, fp, flags); /* push ebx */
        cpu.push_word(g(R::Ebx));
        goto L4146BD47;
    L4146BD47:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD47u, cpu, fp, flags); /* call 0x41574070 */
        child(Child::AngleFirst, 0x4146BD47u);
        goto L4146BD4C;
    L4146BD4C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD4Cu, cpu, fp, flags); /* add esp, 0x10 */
        {
            const U a = g(R::Esp), b = 0x10u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146BD4F;
    L4146BD4F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD4Fu, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146BD52;
    L4146BD52:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD52u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [ebp - 0x40] */
        numeric(0x4146BD52u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFFC0u), 4u,
                true);
        goto L4146BD56;
    L4146BD56:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD56u, cpu, fp, flags); /* je 0x4146bd9a */
        if (equal())
            goto L4146BD9A;
        goto L4146BD58;
    L4146BD58:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD58u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0x48] */
        xmm_load((g(R::Ebp) + 0xFFFFFFB8u), 1u, 8u, true, false);
        goto L4146BD5D;
    L4146BD5D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD5Du, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146BD60;
    L4146BD60:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD60u, cpu, fp, flags); /* mulps xmm2, xmm1 */
        numeric(0x4146BD60u, Op::Mulps, 2u, 1u, Kind::XmmRegister);
        goto L4146BD63;
    L4146BD63:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD63u, cpu, fp, flags); /* movaps xmm3, xmm2 */
        fp.copy_field(xmm(3u), 0, xmm(2u), 0, 16);
        goto L4146BD66;
    L4146BD66:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD66u, cpu, fp, flags); /* shufps xmm3, xmm2, 0x55 */
        shuffle(3u, 2u, 0x55u, false);
        goto L4146BD6A;
    L4146BD6A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD6Au, cpu, fp, flags); /* addss xmm3, xmm2 */
        numeric(0x4146BD6Au, Op::Addss, 3u, 2u, Kind::XmmRegister);
        goto L4146BD6E;
    L4146BD6E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD6Eu, cpu, fp, flags); /* xorps xmm2, xmm2 */
        bit_register(2u, 2u, Bits::Xor);
        goto L4146BD71;
    L4146BD71:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD71u, cpu, fp, flags); /* sqrtss xmm2, xmm3 */
        numeric(0x4146BD71u, Op::Sqrtss, 2u, 3u, Kind::XmmRegister);
        goto L4146BD75;
    L4146BD75:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD75u, cpu, fp,
                                        flags); /* addss xmm2, dword ptr [0x4205a5cc] */
        numeric(0x4146BD75u, Op::Addss, 2u, 0u, Kind::CapturedMemory, (0x4205A5CCu), 4u, false);
        goto L4146BD7D;
    L4146BD7D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD7Du, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146BD85;
    L4146BD85:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD85u, cpu, fp, flags); /* divss xmm3, xmm2 */
        numeric(0x4146BD85u, Op::Divss, 3u, 2u, Kind::XmmRegister);
        goto L4146BD89;
    L4146BD89:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD89u, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146BD8C;
    L4146BD8C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD8Cu, cpu, fp, flags); /* mulps xmm3, xmm1 */
        numeric(0x4146BD8Cu, Op::Mulps, 3u, 1u, Kind::XmmRegister);
        goto L4146BD8F;
    L4146BD8F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD8Fu, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x48], xmm3 */
        xmm_store((g(R::Ebp) + 0xFFFFFFB8u), 3u, 8u, true, false);
        goto L4146BD93;
    L4146BD93:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD93u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x40], 0 */
        store((g(R::Ebp) + 0xFFFFFFC0u), 0x0u, 4u, true);
        goto L4146BD9A;
    L4146BD9A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BD9Au, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [ebp - 0xa8] */
        numeric(0x4146BD9Au, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF58u), 4u,
                true);
        goto L4146BDA1;
    L4146BDA1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDA1u, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [ebp - 0xb0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF50u), 0u, 8u, true, false);
        goto L4146BDA9;
    L4146BDA9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDA9u, cpu, fp, flags); /* je 0x4146bdef */
        if (equal())
            goto L4146BDEF;
        goto L4146BDAB;
    L4146BDAB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDABu, cpu, fp, flags); /* movaps xmm1, xmm0 */
        fp.copy_field(xmm(1u), 0, xmm(0u), 0, 16);
        goto L4146BDAE;
    L4146BDAE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDAEu, cpu, fp, flags); /* mulps xmm1, xmm0 */
        numeric(0x4146BDAEu, Op::Mulps, 1u, 0u, Kind::XmmRegister);
        goto L4146BDB1;
    L4146BDB1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDB1u, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146BDB4;
    L4146BDB4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDB4u, cpu, fp, flags); /* shufps xmm2, xmm1, 0x55 */
        shuffle(2u, 1u, 0x55u, false);
        goto L4146BDB8;
    L4146BDB8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDB8u, cpu, fp, flags); /* addss xmm2, xmm1 */
        numeric(0x4146BDB8u, Op::Addss, 2u, 1u, Kind::XmmRegister);
        goto L4146BDBC;
    L4146BDBC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDBCu, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146BDBF;
    L4146BDBF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDBFu, cpu, fp, flags); /* sqrtss xmm1, xmm2 */
        numeric(0x4146BDBFu, Op::Sqrtss, 1u, 2u, Kind::XmmRegister);
        goto L4146BDC3;
    L4146BDC3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDC3u, cpu, fp,
                                        flags); /* addss xmm1, dword ptr [0x4205a5cc] */
        numeric(0x4146BDC3u, Op::Addss, 1u, 0u, Kind::CapturedMemory, (0x4205A5CCu), 4u, false);
        goto L4146BDCB;
    L4146BDCB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDCBu, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 2u, 4u, false, false);
        goto L4146BDD3;
    L4146BDD3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDD3u, cpu, fp, flags); /* divss xmm2, xmm1 */
        numeric(0x4146BDD3u, Op::Divss, 2u, 1u, Kind::XmmRegister);
        goto L4146BDD7;
    L4146BDD7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDD7u, cpu, fp, flags); /* shufps xmm2, xmm2, 0 */
        shuffle(2u, 2u, 0x0u, false);
        goto L4146BDDB;
    L4146BDDB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDDBu, cpu, fp, flags); /* mulps xmm0, xmm2 */
        numeric(0x4146BDDBu, Op::Mulps, 0u, 2u, Kind::XmmRegister);
        goto L4146BDDE;
    L4146BDDE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDDEu, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0xb0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF50u), 0u, 8u, true, false);
        goto L4146BDE5;
    L4146BDE5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDE5u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xa8], 0 */
        store((g(R::Ebp) + 0xFFFFFF58u), 0x0u, 4u, true);
        goto L4146BDEF;
    L4146BDEF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDEFu, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [edi + 0x30] */
        xmm_load((g(R::Edi) + 0x30u), 2u, 16u, false, false);
        goto L4146BDF3;
    L4146BDF3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDF3u, cpu, fp,
                                        flags); /* movups xmm1, xmmword ptr [edi + 0x34] */
        xmm_load((g(R::Edi) + 0x34u), 1u, 16u, false, false);
        goto L4146BDF7;
    L4146BDF7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDF7u, cpu, fp,
                                        flags); /* movsd xmm3, qword ptr [ebp - 0x48] */
        xmm_load((g(R::Ebp) + 0xFFFFFFB8u), 3u, 8u, true, false);
        goto L4146BDFC;
    L4146BDFC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BDFCu, cpu, fp, flags); /* shufps xmm2, xmm2, 0 */
        shuffle(2u, 2u, 0x0u, false);
        goto L4146BE00;
    L4146BE00:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE00u, cpu, fp, flags); /* mulps xmm2, xmm3 */
        numeric(0x4146BE00u, Op::Mulps, 2u, 3u, Kind::XmmRegister);
        goto L4146BE03;
    L4146BE03:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE03u, cpu, fp, flags); /* shufps xmm1, xmm1, 0 */
        shuffle(1u, 1u, 0x0u, false);
        goto L4146BE07;
    L4146BE07:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE07u, cpu, fp, flags); /* mulps xmm1, xmm0 */
        numeric(0x4146BE07u, Op::Mulps, 1u, 0u, Kind::XmmRegister);
        goto L4146BE0A;
    L4146BE0A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE0Au, cpu, fp, flags); /* addps xmm1, xmm2 */
        numeric(0x4146BE0Au, Op::Addps, 1u, 2u, Kind::XmmRegister);
        goto L4146BE0D;
    L4146BE0D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE0Du, cpu, fp, flags); /* movaps xmm0, xmm1 */
        fp.copy_field(xmm(0u), 0, xmm(1u), 0, 16);
        goto L4146BE10;
    L4146BE10:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE10u, cpu, fp, flags); /* mulps xmm0, xmm1 */
        numeric(0x4146BE10u, Op::Mulps, 0u, 1u, Kind::XmmRegister);
        goto L4146BE13;
    L4146BE13:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE13u, cpu, fp, flags); /* movaps xmm2, xmm0 */
        fp.copy_field(xmm(2u), 0, xmm(0u), 0, 16);
        goto L4146BE16;
    L4146BE16:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE16u, cpu, fp, flags); /* shufps xmm2, xmm0, 0x55 */
        shuffle(2u, 0u, 0x55u, false);
        goto L4146BE1A;
    L4146BE1A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE1Au, cpu, fp, flags); /* addss xmm2, xmm0 */
        numeric(0x4146BE1Au, Op::Addss, 2u, 0u, Kind::XmmRegister);
        goto L4146BE1E;
    L4146BE1E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE1Eu, cpu, fp, flags); /* sqrtss xmm2, xmm2 */
        numeric(0x4146BE1Eu, Op::Sqrtss, 2u, 2u, Kind::XmmRegister);
        goto L4146BE22;
    L4146BE22:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE22u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146BE25;
    L4146BE25:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE25u, cpu, fp, flags); /* xorps xmm4, xmm4 */
        bit_register(4u, 4u, Bits::Xor);
        goto L4146BE28;
    L4146BE28:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE28u, cpu, fp, flags); /* cmpltss xmm4, xmm2 */
        numeric(0x4146BE28u, Op::CmpLtSs, 4u, 2u, Kind::XmmRegister);
        goto L4146BE2D;
    L4146BE2D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE2Du, cpu, fp, flags); /* movaps xmm3, xmm4 */
        fp.copy_field(xmm(3u), 0, xmm(4u), 0, 16);
        goto L4146BE30;
    L4146BE30:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE30u, cpu, fp, flags); /* andps xmm3, xmm2 */
        bit_register(3u, 2u, Bits::And);
        goto L4146BE33;
    L4146BE33:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE33u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 5u, 4u, false, false);
        goto L4146BE3B;
    L4146BE3B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE3Bu, cpu, fp, flags); /* andnps xmm4, xmm5 */
        bit_register(4u, 5u, Bits::AndNot);
        goto L4146BE3E;
    L4146BE3E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE3Eu, cpu, fp, flags); /* orps xmm4, xmm3 */
        bit_register(4u, 3u, Bits::Or);
        goto L4146BE41;
    L4146BE41:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE41u, cpu, fp, flags); /* movaps xmm3, xmm5 */
        fp.copy_field(xmm(3u), 0, xmm(5u), 0, 16);
        goto L4146BE44;
    L4146BE44:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE44u, cpu, fp, flags); /* divss xmm3, xmm4 */
        numeric(0x4146BE44u, Op::Divss, 3u, 4u, Kind::XmmRegister);
        goto L4146BE48;
    L4146BE48:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE48u, cpu, fp, flags); /* shufps xmm3, xmm3, 0 */
        shuffle(3u, 3u, 0x0u, false);
        goto L4146BE4C;
    L4146BE4C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE4Cu, cpu, fp,
                                        flags); /* minss xmm2, dword ptr [edi + 0x84] */
        numeric(0x4146BE4Cu, Op::Minss, 2u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x84u), 4u, false);
        goto L4146BE54;
    L4146BE54:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE54u, cpu, fp, flags); /* mulps xmm3, xmm1 */
        numeric(0x4146BE54u, Op::Mulps, 3u, 1u, Kind::XmmRegister);
        goto L4146BE57;
    L4146BE57:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE57u, cpu, fp,
                                        flags); /* movss xmm4, dword ptr [edi + 0x70] */
        xmm_load((g(R::Edi) + 0x70u), 4u, 4u, false, false);
        goto L4146BE5C;
    L4146BE5C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE5Cu, cpu, fp, flags); /* minss xmm4, xmm2 */
        numeric(0x4146BE5Cu, Op::Minss, 4u, 2u, Kind::XmmRegister);
        goto L4146BE60;
    L4146BE60:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE60u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146BE65;
    L4146BE65:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE65u, cpu, fp, flags); /* movaps xmm5, xmm3 */
        fp.copy_field(xmm(5u), 0, xmm(3u), 0, 16);
        goto L4146BE68;
    L4146BE68:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE68u, cpu, fp, flags); /* mulps xmm5, xmm1 */
        numeric(0x4146BE68u, Op::Mulps, 5u, 1u, Kind::XmmRegister);
        goto L4146BE6B;
    L4146BE6B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE6Bu, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146BE6E;
    L4146BE6E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE6Eu, cpu, fp, flags); /* shufps xmm6, xmm5, 0x55 */
        shuffle(6u, 5u, 0x55u, false);
        goto L4146BE72;
    L4146BE72:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE72u, cpu, fp, flags); /* addss xmm6, xmm5 */
        numeric(0x4146BE72u, Op::Addss, 6u, 5u, Kind::XmmRegister);
        goto L4146BE76;
    L4146BE76:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE76u, cpu, fp, flags); /* subss xmm4, xmm6 */
        numeric(0x4146BE76u, Op::Subss, 4u, 6u, Kind::XmmRegister);
        goto L4146BE7A;
    L4146BE7A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE7Au, cpu, fp, flags); /* ucomiss xmm4, xmm0 */
        numeric(0x4146BE7Au, Op::Ucomiss, 4u, 0u, Kind::XmmRegister);
        goto L4146BE7D;
    L4146BE7D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE7Du, cpu, fp, flags); /* jbe 0x4146bea8 */
        if (below_equal())
            goto L4146BEA8;
        goto L4146BE7F;
    L4146BE7F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE7Fu, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [edi + 0x6c] */
        numeric(0x4146BE7Fu, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x6Cu), 4u, false);
        goto L4146BE84;
    L4146BE84:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE84u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146BE89;
    L4146BE89:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE89u, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [eax + 0x20] */
        numeric(0x4146BE89u, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146BE8E;
    L4146BE8E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE8Eu, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [edi + 0xa0] */
        numeric(0x4146BE8Eu, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0xA0u), 4u, false);
        goto L4146BE96;
    L4146BE96:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE96u, cpu, fp, flags); /* minss xmm4, xmm2 */
        numeric(0x4146BE96u, Op::Minss, 4u, 2u, Kind::XmmRegister);
        goto L4146BE9A;
    L4146BE9A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE9Au, cpu, fp, flags); /* shufps xmm4, xmm4, 0 */
        shuffle(4u, 4u, 0x0u, false);
        goto L4146BE9E;
    L4146BE9E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BE9Eu, cpu, fp, flags); /* mulps xmm4, xmm3 */
        numeric(0x4146BE9Eu, Op::Mulps, 4u, 3u, Kind::XmmRegister);
        goto L4146BEA1;
    L4146BEA1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEA1u, cpu, fp, flags); /* addps xmm1, xmm4 */
        numeric(0x4146BEA1u, Op::Addps, 1u, 4u, Kind::XmmRegister);
        goto L4146BEA4;
    L4146BEA4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEA4u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm1 */
        xmm_store((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146BEA8;
    L4146BEA8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEA8u, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146BEAB;
    L4146BEAB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEABu, cpu, fp, flags); /* mulps xmm2, xmm1 */
        numeric(0x4146BEABu, Op::Mulps, 2u, 1u, Kind::XmmRegister);
        goto L4146BEAE;
    L4146BEAE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEAEu, cpu, fp, flags); /* movaps xmm3, xmm2 */
        fp.copy_field(xmm(3u), 0, xmm(2u), 0, 16);
        goto L4146BEB1;
    L4146BEB1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEB1u, cpu, fp, flags); /* shufps xmm3, xmm2, 0x55 */
        shuffle(3u, 2u, 0x55u, false);
        goto L4146BEB5;
    L4146BEB5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEB5u, cpu, fp, flags); /* addss xmm3, xmm2 */
        numeric(0x4146BEB5u, Op::Addss, 3u, 2u, Kind::XmmRegister);
        goto L4146BEB9;
    L4146BEB9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEB9u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 2u, 4u, false, false);
        goto L4146BEBE;
    L4146BEBE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEBEu, cpu, fp, flags); /* movaps xmm4, xmm2 */
        fp.copy_field(xmm(4u), 0, xmm(2u), 0, 16);
        goto L4146BEC1;
    L4146BEC1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEC1u, cpu, fp, flags); /* mulss xmm4, xmm2 */
        numeric(0x4146BEC1u, Op::Mulss, 4u, 2u, Kind::XmmRegister);
        goto L4146BEC5;
    L4146BEC5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEC5u, cpu, fp, flags); /* addss xmm4, xmm3 */
        numeric(0x4146BEC5u, Op::Addss, 4u, 3u, Kind::XmmRegister);
        goto L4146BEC9;
    L4146BEC9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEC9u, cpu, fp, flags); /* xorps xmm3, xmm3 */
        bit_register(3u, 3u, Bits::Xor);
        goto L4146BECC;
    L4146BECC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BECCu, cpu, fp, flags); /* sqrtss xmm3, xmm4 */
        numeric(0x4146BECCu, Op::Sqrtss, 3u, 4u, Kind::XmmRegister);
        goto L4146BED0;
    L4146BED0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BED0u, cpu, fp, flags); /* ucomiss xmm3, xmm0 */
        numeric(0x4146BED0u, Op::Ucomiss, 3u, 0u, Kind::XmmRegister);
        goto L4146BED3;
    L4146BED3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BED3u, cpu, fp, flags); /* jbe 0x4146c99f */
        if (below_equal())
            goto L4146C99F;
        goto L4146BED9;
    L4146BED9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BED9u, cpu, fp, flags); /* mov eax, dword ptr [edi + 8] */
        set(R::Eax, load((g(R::Edi) + 0x8u), 4u, false));
        goto L4146BEDC;
    L4146BEDC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEDCu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x14c], eax */
        store((g(R::Ebp) + 0xFFFFFEB4u), g(R::Eax), 4u, true);
        goto L4146BEE2;
    L4146BEE2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEE2u, cpu, fp, flags); /* movsd xmm0, qword ptr [edi] */
        xmm_load((g(R::Edi)), 0u, 8u, false, false);
        goto L4146BEE6;
    L4146BEE6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEE6u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x154], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEACu), 0u, 8u, true, false);
        goto L4146BEEE;
    L4146BEEE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEEEu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146BEF3;
    L4146BEF3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEF3u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [eax + 0x20] */
        xmm_load((g(R::Eax) + 0x20u), 3u, 4u, false, false);
        goto L4146BEF8;
    L4146BEF8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEF8u, cpu, fp, flags); /* mulss xmm2, xmm3 */
        numeric(0x4146BEF8u, Op::Mulss, 2u, 3u, Kind::XmmRegister);
        goto L4146BEFC;
    L4146BEFC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BEFCu, cpu, fp,
                                        flags); /* addss xmm2, dword ptr [ebp - 0x14c] */
        numeric(0x4146BEFCu, Op::Addss, 2u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFEB4u), 4u,
                true);
        goto L4146BF04;
    L4146BF04:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF04u, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146BF07;
    L4146BF07:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF07u, cpu, fp, flags); /* mulps xmm3, xmm1 */
        numeric(0x4146BF07u, Op::Mulps, 3u, 1u, Kind::XmmRegister);
        goto L4146BF0A;
    L4146BF0A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF0Au, cpu, fp, flags); /* addps xmm3, xmm0 */
        numeric(0x4146BF0Au, Op::Addps, 3u, 0u, Kind::XmmRegister);
        goto L4146BF0D;
    L4146BF0D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF0Du, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x34], xmm3 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 3u, 8u, true, false);
        goto L4146BF11;
    L4146BF11:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF11u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x2c], xmm2 */
        xmm_store((g(R::Ebp) + 0xFFFFFFD4u), 2u, 4u, true, false);
        goto L4146BF16;
    L4146BF16:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF16u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146BF19;
    L4146BF19:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF19u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x90], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF70u), 0u, 16u, true, false);
        goto L4146BF20;
    L4146BF20:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF20u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xa0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF60u), 0u, 16u, true, false);
        goto L4146BF27;
    L4146BF27:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF27u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x80], 0 */
        store((g(R::Ebp) + 0xFFFFFF80u), 0x0u, 4u, true);
        goto L4146BF2E;
    L4146BF2E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF2Eu, cpu, fp,
                                        flags); /* movaps xmm1, xmmword ptr [0x4205a5d0] */
        xmm_load((0x4205A5D0u), 1u, 16u, false, true);
        goto L4146BF35;
    L4146BF35:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF35u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x74], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 16u, true, false);
        goto L4146BF39;
    L4146BF39:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF39u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x5c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFA4u), 0u, 16u, true, false);
        goto L4146BF3D;
    L4146BF3D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF3Du, cpu, fp, flags); /* mov eax, 0x3b57865f */
        set(R::Eax, 0x3B57865Fu);
        goto L4146BF42;
    L4146BF42:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF42u, cpu, fp, flags); /* ror eax, 0x16 */
        rotate(R::Eax, 0x16u, false);
        goto L4146BF45;
    L4146BF45:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF45u, cpu, fp, flags); /* sub eax, 0x406f852a */
        {
            const U a = g(R::Eax), b = 0x406F852Au, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146BF4A;
    L4146BF4A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF4Au, cpu, fp, flags); /* xor eax, 0x650050a */
        {
            const U result = g(R::Eax) ^ 0x650050Au;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BF4F;
    L4146BF4F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF4Fu, cpu, fp, flags); /* xor eax, 0x19f8b2c2 */
        {
            const U result = g(R::Eax) ^ 0x19F8B2C2u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146BF54;
    L4146BF54:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF54u, cpu, fp, flags); /* jmp 0x4146bf56 */
        goto L4146BF56;
    L4146BF56:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF56u, cpu, fp, flags); /* lea esi, [ebp - 0xa0] */
        set(R::Esi, (g(R::Ebp) + 0xFFFFFF60u));
        goto L4146BF5C;
    L4146BF5C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF5Cu, cpu, fp, flags); /* lea ebx, [ebp - 0x34] */
        set(R::Ebx, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146BF5F;
    L4146BF5F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF5Fu, cpu, fp, flags); /* lea edx, [ebp - 0x154] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFEACu));
        goto L4146BF65;
    L4146BF65:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF65u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146BF67;
    L4146BF67:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF67u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146BF68;
    L4146BF68:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF68u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146BF69;
    L4146BF69:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF69u, cpu, fp, flags); /* push ebx */
        cpu.push_word(g(R::Ebx));
        goto L4146BF6A;
    L4146BF6A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF6Au, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146BF6B;
    L4146BF6B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF6Bu, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146BF6Bu);
        goto L4146BF70;
    L4146BF70:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF70u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [ebp - 0x74] */
        xmm_load((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 4u, true, false);
        goto L4146BF75;
    L4146BF75:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF75u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 0u, 4u, false, false);
        goto L4146BF7D;
    L4146BF7D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF7Du, cpu, fp, flags); /* ucomiss xmm0, xmm1 */
        numeric(0x4146BF7Du, Op::Ucomiss, 0u, 1u, Kind::XmmRegister);
        goto L4146BF80;
    L4146BF80:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF80u, cpu, fp, flags); /* je 0x4146c19b */
        if (equal())
            goto L4146C19B;
        goto L4146BF86;
    L4146BF86:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF86u, cpu, fp, flags); /* mov byte ptr [edi + 0x8a], 1 */
        store((g(R::Edi) + 0x8Au), 0x1u, 1u, false);
        goto L4146BF8D;
    L4146BF8D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF8Du, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146BF92;
    L4146BF92:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF92u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 3u, 4u, true, false);
        goto L4146BF97;
    L4146BF97:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF97u, cpu, fp, flags); /* movaps xmm5, xmm3 */
        fp.copy_field(xmm(5u), 0, xmm(3u), 0, 16);
        goto L4146BF9A;
    L4146BF9A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF9Au, cpu, fp, flags); /* mulss xmm5, xmm0 */
        numeric(0x4146BF9Au, Op::Mulss, 5u, 0u, Kind::XmmRegister);
        goto L4146BF9E;
    L4146BF9E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BF9Eu, cpu, fp,
                                        flags); /* movsd xmm2, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146BFA3;
    L4146BFA3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFA3u, cpu, fp,
                                        flags); /* movsd xmm4, qword ptr [ebp - 0x88] */
        xmm_load((g(R::Ebp) + 0xFFFFFF78u), 4u, 8u, true, false);
        goto L4146BFAB;
    L4146BFAB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFABu, cpu, fp, flags); /* movaps xmm6, xmm4 */
        fp.copy_field(xmm(6u), 0, xmm(4u), 0, 16);
        goto L4146BFAE;
    L4146BFAE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFAEu, cpu, fp, flags); /* mulps xmm6, xmm2 */
        numeric(0x4146BFAEu, Op::Mulps, 6u, 2u, Kind::XmmRegister);
        goto L4146BFB1;
    L4146BFB1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFB1u, cpu, fp, flags); /* movaps xmm7, xmm6 */
        fp.copy_field(xmm(7u), 0, xmm(6u), 0, 16);
        goto L4146BFB4;
    L4146BFB4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFB4u, cpu, fp, flags); /* shufps xmm7, xmm6, 0x55 */
        shuffle(7u, 6u, 0x55u, false);
        goto L4146BFB8;
    L4146BFB8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFB8u, cpu, fp, flags); /* addss xmm7, xmm6 */
        numeric(0x4146BFB8u, Op::Addss, 7u, 6u, Kind::XmmRegister);
        goto L4146BFBC;
    L4146BFBC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFBCu, cpu, fp, flags); /* addss xmm7, xmm5 */
        numeric(0x4146BFBCu, Op::Addss, 7u, 5u, Kind::XmmRegister);
        goto L4146BFC0;
    L4146BFC0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFC0u, cpu, fp, flags); /* movaps xmm5, xmm7 */
        fp.copy_field(xmm(5u), 0, xmm(7u), 0, 16);
        goto L4146BFC3;
    L4146BFC3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFC3u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146BFC3u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146BFC7;
    L4146BFC7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFC7u, cpu, fp, flags); /* shufps xmm7, xmm7, 0 */
        shuffle(7u, 7u, 0x0u, false);
        goto L4146BFCB;
    L4146BFCB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFCBu, cpu, fp, flags); /* mulps xmm7, xmm4 */
        numeric(0x4146BFCBu, Op::Mulps, 7u, 4u, Kind::XmmRegister);
        goto L4146BFCE;
    L4146BFCE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFCEu, cpu, fp, flags); /* subps xmm2, xmm7 */
        numeric(0x4146BFCEu, Op::Subps, 2u, 7u, Kind::XmmRegister);
        goto L4146BFD1;
    L4146BFD1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFD1u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm2 */
        xmm_store((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146BFD5;
    L4146BFD5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFD5u, cpu, fp, flags); /* subss xmm0, xmm5 */
        numeric(0x4146BFD5u, Op::Subss, 0u, 5u, Kind::XmmRegister);
        goto L4146BFD9;
    L4146BFD9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFD9u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146BFDE;
    L4146BFDE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFDEu, cpu, fp, flags); /* movaps xmm5, xmm2 */
        fp.copy_field(xmm(5u), 0, xmm(2u), 0, 16);
        goto L4146BFE1;
    L4146BFE1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFE1u, cpu, fp, flags); /* mulps xmm5, xmm4 */
        numeric(0x4146BFE1u, Op::Mulps, 5u, 4u, Kind::XmmRegister);
        goto L4146BFE4;
    L4146BFE4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFE4u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146BFE7;
    L4146BFE7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFE7u, cpu, fp, flags); /* shufps xmm6, xmm5, 0x55 */
        shuffle(6u, 5u, 0x55u, false);
        goto L4146BFEB;
    L4146BFEB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFEBu, cpu, fp, flags); /* addss xmm6, xmm5 */
        numeric(0x4146BFEBu, Op::Addss, 6u, 5u, Kind::XmmRegister);
        goto L4146BFEF;
    L4146BFEF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFEFu, cpu, fp, flags); /* movaps xmm5, xmm0 */
        fp.copy_field(xmm(5u), 0, xmm(0u), 0, 16);
        goto L4146BFF2;
    L4146BFF2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFF2u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146BFF2u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146BFF6;
    L4146BFF6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFF6u, cpu, fp, flags); /* addss xmm5, xmm6 */
        numeric(0x4146BFF6u, Op::Addss, 5u, 6u, Kind::XmmRegister);
        goto L4146BFFA;
    L4146BFFA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFFAu, cpu, fp, flags); /* xorps xmm6, xmm6 */
        bit_register(6u, 6u, Bits::Xor);
        goto L4146BFFD;
    L4146BFFD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146BFFDu, cpu, fp, flags); /* ucomiss xmm5, xmm6 */
        numeric(0x4146BFFDu, Op::Ucomiss, 5u, 6u, Kind::XmmRegister);
        goto L4146C000;
    L4146C000:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C000u, cpu, fp, flags); /* jae 0x4146c020 */
        if (!below())
            goto L4146C020;
        goto L4146C002;
    L4146C002:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C002u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146C005;
    L4146C005:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C005u, cpu, fp, flags); /* shufps xmm6, xmm5, 0 */
        shuffle(6u, 5u, 0x0u, false);
        goto L4146C009;
    L4146C009:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C009u, cpu, fp, flags); /* mulps xmm6, xmm4 */
        numeric(0x4146C009u, Op::Mulps, 6u, 4u, Kind::XmmRegister);
        goto L4146C00C;
    L4146C00C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C00Cu, cpu, fp, flags); /* subps xmm2, xmm6 */
        numeric(0x4146C00Cu, Op::Subps, 2u, 6u, Kind::XmmRegister);
        goto L4146C00F;
    L4146C00F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C00Fu, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm2 */
        xmm_store((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146C013;
    L4146C013:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C013u, cpu, fp, flags); /* mulss xmm3, xmm5 */
        numeric(0x4146C013u, Op::Mulss, 3u, 5u, Kind::XmmRegister);
        goto L4146C017;
    L4146C017:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C017u, cpu, fp, flags); /* subss xmm0, xmm3 */
        numeric(0x4146C017u, Op::Subss, 0u, 3u, Kind::XmmRegister);
        goto L4146C01B;
    L4146C01B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C01Bu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146C020;
    L4146C020:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C020u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146C025;
    L4146C025:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C025u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146C02D;
    L4146C02D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C02Du, cpu, fp, flags); /* subss xmm3, xmm1 */
        numeric(0x4146C02Du, Op::Subss, 3u, 1u, Kind::XmmRegister);
        goto L4146C031;
    L4146C031:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C031u, cpu, fp,
                                        flags); /* mulss xmm3, dword ptr [eax + 0x20] */
        numeric(0x4146C031u, Op::Mulss, 3u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146C036;
    L4146C036:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C036u, cpu, fp, flags); /* mulss xmm0, xmm3 */
        numeric(0x4146C036u, Op::Mulss, 0u, 3u, Kind::XmmRegister);
        goto L4146C03A;
    L4146C03A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C03Au, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [ebp - 0x8c] */
        numeric(0x4146C03Au, Op::Addss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF74u), 4u,
                true);
        goto L4146C042;
    L4146C042:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C042u, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146C045;
    L4146C045:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C045u, cpu, fp, flags); /* mulps xmm3, xmm2 */
        numeric(0x4146C045u, Op::Mulps, 3u, 2u, Kind::XmmRegister);
        goto L4146C048;
    L4146C048:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C048u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 1u, 8u, true, false);
        goto L4146C050;
    L4146C050:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C050u, cpu, fp, flags); /* addps xmm1, xmm3 */
        numeric(0x4146C050u, Op::Addps, 1u, 3u, Kind::XmmRegister);
        goto L4146C053;
    L4146C053:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C053u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x34], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 1u, 8u, true, false);
        goto L4146C057;
    L4146C057:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C057u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x2c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFD4u), 0u, 4u, true, false);
        goto L4146C05C;
    L4146C05C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C05Cu, cpu, fp, flags); /* mov eax, 0x92308855 */
        set(R::Eax, 0x92308855u);
        goto L4146C061;
    L4146C061:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C061u, cpu, fp, flags); /* sub eax, 0x6cf72191 */
        {
            const U a = g(R::Eax), b = 0x6CF72191u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146C066;
    L4146C066:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C066u, cpu, fp, flags); /* xor eax, 0xa2de0d6 */
        {
            const U result = g(R::Eax) ^ 0xA2DE0D6u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146C06B;
    L4146C06B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C06Bu, cpu, fp, flags); /* xor eax, 0x2d15c619 */
        {
            const U result = g(R::Eax) ^ 0x2D15C619u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146C070;
    L4146C070:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C070u, cpu, fp, flags); /* ror ebx, 0x20 */
        rotate(R::Ebx, 0x20u, false);
        goto L4146C073;
    L4146C073:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C073u, cpu, fp, flags); /* jmp 0x4146c075 */
        goto L4146C075;
    L4146C075:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C075u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146C077;
    L4146C077:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C077u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146C078;
    L4146C078:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C078u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146C079;
    L4146C079:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C079u, cpu, fp, flags); /* lea eax, [ebp - 0x34] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146C07C;
    L4146C07C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C07Cu, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146C07D;
    L4146C07D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C07Du, cpu, fp, flags); /* lea eax, [ebp - 0x94] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFF6Cu));
        goto L4146C083;
    L4146C083:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C083u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146C084;
    L4146C084:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C084u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146C084u);
        goto L4146C089;
    L4146C089:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C089u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [ebp - 0x74] */
        xmm_load((g(R::Ebp) + 0xFFFFFF8Cu), 2u, 4u, true, false);
        goto L4146C08E;
    L4146C08E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C08Eu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 0u, 4u, false, false);
        goto L4146C096;
    L4146C096:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C096u, cpu, fp, flags); /* ucomiss xmm0, xmm2 */
        numeric(0x4146C096u, Op::Ucomiss, 0u, 2u, Kind::XmmRegister);
        goto L4146C099;
    L4146C099:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C099u, cpu, fp, flags); /* je 0x4146c19b */
        if (equal())
            goto L4146C19B;
        goto L4146C09F;
    L4146C09F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C09Fu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146C0A4;
    L4146C0A4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0A4u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 3u, 4u, true, false);
        goto L4146C0A9;
    L4146C0A9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0A9u, cpu, fp, flags); /* movaps xmm5, xmm3 */
        fp.copy_field(xmm(5u), 0, xmm(3u), 0, 16);
        goto L4146C0AC;
    L4146C0AC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0ACu, cpu, fp, flags); /* mulss xmm5, xmm0 */
        numeric(0x4146C0ACu, Op::Mulss, 5u, 0u, Kind::XmmRegister);
        goto L4146C0B0;
    L4146C0B0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0B0u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146C0B5;
    L4146C0B5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0B5u, cpu, fp,
                                        flags); /* movsd xmm4, qword ptr [ebp - 0x88] */
        xmm_load((g(R::Ebp) + 0xFFFFFF78u), 4u, 8u, true, false);
        goto L4146C0BD;
    L4146C0BD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0BDu, cpu, fp, flags); /* movaps xmm6, xmm4 */
        fp.copy_field(xmm(6u), 0, xmm(4u), 0, 16);
        goto L4146C0C0;
    L4146C0C0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0C0u, cpu, fp, flags); /* mulps xmm6, xmm1 */
        numeric(0x4146C0C0u, Op::Mulps, 6u, 1u, Kind::XmmRegister);
        goto L4146C0C3;
    L4146C0C3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0C3u, cpu, fp, flags); /* movaps xmm7, xmm6 */
        fp.copy_field(xmm(7u), 0, xmm(6u), 0, 16);
        goto L4146C0C6;
    L4146C0C6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0C6u, cpu, fp, flags); /* shufps xmm7, xmm6, 0x55 */
        shuffle(7u, 6u, 0x55u, false);
        goto L4146C0CA;
    L4146C0CA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0CAu, cpu, fp, flags); /* addss xmm7, xmm6 */
        numeric(0x4146C0CAu, Op::Addss, 7u, 6u, Kind::XmmRegister);
        goto L4146C0CE;
    L4146C0CE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0CEu, cpu, fp, flags); /* addss xmm7, xmm5 */
        numeric(0x4146C0CEu, Op::Addss, 7u, 5u, Kind::XmmRegister);
        goto L4146C0D2;
    L4146C0D2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0D2u, cpu, fp, flags); /* movaps xmm5, xmm7 */
        fp.copy_field(xmm(5u), 0, xmm(7u), 0, 16);
        goto L4146C0D5;
    L4146C0D5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0D5u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146C0D5u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146C0D9;
    L4146C0D9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0D9u, cpu, fp, flags); /* shufps xmm7, xmm7, 0 */
        shuffle(7u, 7u, 0x0u, false);
        goto L4146C0DD;
    L4146C0DD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0DDu, cpu, fp, flags); /* mulps xmm7, xmm4 */
        numeric(0x4146C0DDu, Op::Mulps, 7u, 4u, Kind::XmmRegister);
        goto L4146C0E0;
    L4146C0E0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0E0u, cpu, fp, flags); /* subps xmm1, xmm7 */
        numeric(0x4146C0E0u, Op::Subps, 1u, 7u, Kind::XmmRegister);
        goto L4146C0E3;
    L4146C0E3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0E3u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm1 */
        xmm_store((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146C0E7;
    L4146C0E7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0E7u, cpu, fp, flags); /* subss xmm0, xmm5 */
        numeric(0x4146C0E7u, Op::Subss, 0u, 5u, Kind::XmmRegister);
        goto L4146C0EB;
    L4146C0EB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0EBu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146C0F0;
    L4146C0F0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0F0u, cpu, fp, flags); /* movaps xmm5, xmm1 */
        fp.copy_field(xmm(5u), 0, xmm(1u), 0, 16);
        goto L4146C0F3;
    L4146C0F3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0F3u, cpu, fp, flags); /* mulps xmm5, xmm4 */
        numeric(0x4146C0F3u, Op::Mulps, 5u, 4u, Kind::XmmRegister);
        goto L4146C0F6;
    L4146C0F6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0F6u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146C0F9;
    L4146C0F9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0F9u, cpu, fp, flags); /* shufps xmm6, xmm5, 0x55 */
        shuffle(6u, 5u, 0x55u, false);
        goto L4146C0FD;
    L4146C0FD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C0FDu, cpu, fp, flags); /* addss xmm6, xmm5 */
        numeric(0x4146C0FDu, Op::Addss, 6u, 5u, Kind::XmmRegister);
        goto L4146C101;
    L4146C101:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C101u, cpu, fp, flags); /* movaps xmm5, xmm0 */
        fp.copy_field(xmm(5u), 0, xmm(0u), 0, 16);
        goto L4146C104;
    L4146C104:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C104u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146C104u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146C108;
    L4146C108:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C108u, cpu, fp, flags); /* addss xmm5, xmm6 */
        numeric(0x4146C108u, Op::Addss, 5u, 6u, Kind::XmmRegister);
        goto L4146C10C;
    L4146C10C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C10Cu, cpu, fp, flags); /* xorps xmm6, xmm6 */
        bit_register(6u, 6u, Bits::Xor);
        goto L4146C10F;
    L4146C10F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C10Fu, cpu, fp, flags); /* ucomiss xmm5, xmm6 */
        numeric(0x4146C10Fu, Op::Ucomiss, 5u, 6u, Kind::XmmRegister);
        goto L4146C112;
    L4146C112:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C112u, cpu, fp, flags); /* jae 0x4146c132 */
        if (!below())
            goto L4146C132;
        goto L4146C114;
    L4146C114:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C114u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146C117;
    L4146C117:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C117u, cpu, fp, flags); /* shufps xmm6, xmm5, 0 */
        shuffle(6u, 5u, 0x0u, false);
        goto L4146C11B;
    L4146C11B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C11Bu, cpu, fp, flags); /* mulps xmm6, xmm4 */
        numeric(0x4146C11Bu, Op::Mulps, 6u, 4u, Kind::XmmRegister);
        goto L4146C11E;
    L4146C11E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C11Eu, cpu, fp, flags); /* subps xmm1, xmm6 */
        numeric(0x4146C11Eu, Op::Subps, 1u, 6u, Kind::XmmRegister);
        goto L4146C121;
    L4146C121:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C121u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm1 */
        xmm_store((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146C125;
    L4146C125:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C125u, cpu, fp, flags); /* mulss xmm3, xmm5 */
        numeric(0x4146C125u, Op::Mulss, 3u, 5u, Kind::XmmRegister);
        goto L4146C129;
    L4146C129:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C129u, cpu, fp, flags); /* subss xmm0, xmm3 */
        numeric(0x4146C129u, Op::Subss, 0u, 3u, Kind::XmmRegister);
        goto L4146C12D;
    L4146C12D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C12Du, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146C132;
    L4146C132:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C132u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146C137;
    L4146C137:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C137u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146C13F;
    L4146C13F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C13Fu, cpu, fp, flags); /* subss xmm3, xmm2 */
        numeric(0x4146C13Fu, Op::Subss, 3u, 2u, Kind::XmmRegister);
        goto L4146C143;
    L4146C143:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C143u, cpu, fp,
                                        flags); /* mulss xmm3, dword ptr [eax + 0x20] */
        numeric(0x4146C143u, Op::Mulss, 3u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146C148;
    L4146C148:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C148u, cpu, fp, flags); /* mulss xmm0, xmm3 */
        numeric(0x4146C148u, Op::Mulss, 0u, 3u, Kind::XmmRegister);
        goto L4146C14C;
    L4146C14C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C14Cu, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [ebp - 0x8c] */
        numeric(0x4146C14Cu, Op::Addss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF74u), 4u,
                true);
        goto L4146C154;
    L4146C154:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C154u, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146C157;
    L4146C157:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C157u, cpu, fp, flags); /* mulps xmm3, xmm1 */
        numeric(0x4146C157u, Op::Mulps, 3u, 1u, Kind::XmmRegister);
        goto L4146C15A;
    L4146C15A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C15Au, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 1u, 8u, true, false);
        goto L4146C162;
    L4146C162:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C162u, cpu, fp, flags); /* addps xmm1, xmm3 */
        numeric(0x4146C162u, Op::Addps, 1u, 3u, Kind::XmmRegister);
        goto L4146C165;
    L4146C165:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C165u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x34], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 1u, 8u, true, false);
        goto L4146C169;
    L4146C169:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C169u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x2c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFD4u), 0u, 4u, true, false);
        goto L4146C16E;
    L4146C16E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C16Eu, cpu, fp, flags); /* mov eax, 0x95d69964 */
        set(R::Eax, 0x95D69964u);
        goto L4146C173;
    L4146C173:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C173u, cpu, fp, flags); /* add eax, 0x4096cfd2 */
        {
            const U a = g(R::Eax), b = 0x4096CFD2u, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146C178;
    L4146C178:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C178u, cpu, fp, flags); /* rol eax, 0x10 */
        rotate(R::Eax, 0x10u, true);
        goto L4146C17B;
    L4146C17B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C17Bu, cpu, fp, flags); /* ror eax, 0xf */
        rotate(R::Eax, 0xFu, false);
        goto L4146C17E;
    L4146C17E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C17Eu, cpu, fp, flags); /* ror eax, 3 */
        rotate(R::Eax, 0x3u, false);
        goto L4146C181;
    L4146C181:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C181u, cpu, fp, flags); /* add eax, 0x4c65e5be */
        {
            const U a = g(R::Eax), b = 0x4C65E5BEu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146C186;
    L4146C186:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C186u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C187;
    L4146C187:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C187u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146C189;
    L4146C189:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C189u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146C18A;
    L4146C18A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C18Au, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146C18B;
    L4146C18B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C18Bu, cpu, fp, flags); /* lea eax, [ebp - 0x34] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146C18E;
    L4146C18E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C18Eu, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146C18F;
    L4146C18F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C18Fu, cpu, fp, flags); /* lea eax, [ebp - 0x94] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFF6Cu));
        goto L4146C195;
    L4146C195:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C195u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146C196;
    L4146C196:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C196u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146C196u);
        goto L4146C19B;
    L4146C19B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C19Bu, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 0u, 8u, true, false);
        goto L4146C1A3;
    L4146C1A3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1A3u, cpu, fp, flags); /* movsd qword ptr [edi], xmm0 */
        xmm_store((g(R::Edi)), 0u, 8u, false, false);
        goto L4146C1A7;
    L4146C1A7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1A7u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x8c] */
        xmm_load((g(R::Ebp) + 0xFFFFFF74u), 0u, 4u, true, false);
        goto L4146C1AF;
    L4146C1AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1AFu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 8], xmm0 */
        xmm_store((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146C1B4;
    L4146C1B4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1B4u, cpu, fp, flags); /* jmp 0x4146c99f */
        goto L4146C99F;
    L4146C1B9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1B9u, cpu, fp,
                                        flags); /* mov esi, dword ptr [edi + 0x108] */
        set(R::Esi, load((g(R::Edi) + 0x108u), 4u, false));
        goto L4146C1BF;
    L4146C1BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1BFu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x425006f4] */
        set(R::Eax, load((0x425006F4u), 4u, false));
        goto L4146C1C4;
    L4146C1C4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1C4u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146C1CA;
    L4146C1CA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1CAu, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146C1CAu));
        goto L4146C1D1;
    L4146C1D1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1D1u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146C1D4;
    L4146C1D4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1D4u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146C1DA;
    L4146C1DA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1DAu, cpu, fp, flags); /* jg 0x4146d809 */
        if (greater())
            goto L4146D809;
        goto L4146C1E0;
    L4146C1E0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1E0u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x425007fc] */
        set(R::Eax, load((0x425007FCu), 4u, false));
        goto L4146C1E5;
    L4146C1E5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1E5u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [eax + esi] */
        xmm_load((g(R::Eax) + g(R::Esi)), 1u, 4u, false, false);
        goto L4146C1EA;
    L4146C1EA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1EAu, cpu, fp,
                                        flags); /* mulss xmm1, dword ptr [0x4206cde4] */
        numeric(0x4146C1EAu, Op::Mulss, 1u, 0u, Kind::CapturedMemory, (0x4206CDE4u), 4u, false);
        goto L4146C1F2;
    L4146C1F2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1F2u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146C1F5;
    L4146C1F5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1F5u, cpu, fp, flags); /* ucomiss xmm1, xmm0 */
        numeric(0x4146C1F5u, Op::Ucomiss, 1u, 0u, Kind::XmmRegister);
        goto L4146C1F8;
    L4146C1F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1F8u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146C1FD;
    L4146C1FD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1FDu, cpu, fp, flags); /* jbe 0x4146c243 */
        if (below_equal())
            goto L4146C243;
        goto L4146C1FF;
    L4146C1FF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C1FFu, cpu, fp,
                                        flags); /* movsd xmm2, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146C204;
    L4146C204:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C204u, cpu, fp, flags); /* movaps xmm3, xmm2 */
        fp.copy_field(xmm(3u), 0, xmm(2u), 0, 16);
        goto L4146C207;
    L4146C207:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C207u, cpu, fp, flags); /* mulps xmm3, xmm2 */
        numeric(0x4146C207u, Op::Mulps, 3u, 2u, Kind::XmmRegister);
        goto L4146C20A;
    L4146C20A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C20Au, cpu, fp, flags); /* movaps xmm4, xmm3 */
        fp.copy_field(xmm(4u), 0, xmm(3u), 0, 16);
        goto L4146C20D;
    L4146C20D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C20Du, cpu, fp, flags); /* shufps xmm4, xmm3, 0x55 */
        shuffle(4u, 3u, 0x55u, false);
        goto L4146C211;
    L4146C211:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C211u, cpu, fp, flags); /* addss xmm4, xmm3 */
        numeric(0x4146C211u, Op::Addss, 4u, 3u, Kind::XmmRegister);
        goto L4146C215;
    L4146C215:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C215u, cpu, fp, flags); /* movaps xmm3, xmm0 */
        fp.copy_field(xmm(3u), 0, xmm(0u), 0, 16);
        goto L4146C218;
    L4146C218:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C218u, cpu, fp, flags); /* mulss xmm3, xmm0 */
        numeric(0x4146C218u, Op::Mulss, 3u, 0u, Kind::XmmRegister);
        goto L4146C21C;
    L4146C21C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C21Cu, cpu, fp, flags); /* addss xmm3, xmm4 */
        numeric(0x4146C21Cu, Op::Addss, 3u, 4u, Kind::XmmRegister);
        goto L4146C220;
    L4146C220:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C220u, cpu, fp, flags); /* sqrtss xmm3, xmm3 */
        numeric(0x4146C220u, Op::Sqrtss, 3u, 3u, Kind::XmmRegister);
        goto L4146C224;
    L4146C224:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C224u, cpu, fp, flags); /* ucomiss xmm3, xmm1 */
        numeric(0x4146C224u, Op::Ucomiss, 3u, 1u, Kind::XmmRegister);
        goto L4146C227;
    L4146C227:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C227u, cpu, fp, flags); /* jbe 0x4146c243 */
        if (below_equal())
            goto L4146C243;
        goto L4146C229;
    L4146C229:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C229u, cpu, fp, flags); /* divss xmm1, xmm3 */
        numeric(0x4146C229u, Op::Divss, 1u, 3u, Kind::XmmRegister);
        goto L4146C22D;
    L4146C22D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C22Du, cpu, fp, flags); /* movaps xmm3, xmm1 */
        fp.copy_field(xmm(3u), 0, xmm(1u), 0, 16);
        goto L4146C230;
    L4146C230:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C230u, cpu, fp, flags); /* unpcklps xmm3, xmm1 */
        unpack(3u, 1u, 4u);
        goto L4146C233;
    L4146C233:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C233u, cpu, fp, flags); /* mulps xmm3, xmm2 */
        numeric(0x4146C233u, Op::Mulps, 3u, 2u, Kind::XmmRegister);
        goto L4146C236;
    L4146C236:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C236u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm3 */
        xmm_store((g(R::Edi) + 0x24u), 3u, 8u, false, false);
        goto L4146C23A;
    L4146C23A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C23Au, cpu, fp, flags); /* mulss xmm0, xmm1 */
        numeric(0x4146C23Au, Op::Mulss, 0u, 1u, Kind::XmmRegister);
        goto L4146C23E;
    L4146C23E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C23Eu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146C243;
    L4146C243:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C243u, cpu, fp,
                                        flags); /* mov eax, dword ptr [edi + 0x78] */
        set(R::Eax, load((g(R::Edi) + 0x78u), 4u, false));
        goto L4146C246;
    L4146C246:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C246u, cpu, fp, flags); /* mov ecx, eax */
        cpu.reg(R::Ecx) = cpu.reg(R::Eax);
        goto L4146C248;
    L4146C248:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C248u, cpu, fp, flags); /* and ecx, 0xfffffffe */
        {
            const U result = g(R::Ecx) & 0xFFFFFFFEu;
            set(R::Ecx, result);
            logical(result, 32u);
        }
        goto L4146C24B;
    L4146C24B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C24Bu, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x78], ecx */
        store((g(R::Edi) + 0x78u), g(R::Ecx), 4u, false);
        goto L4146C24E;
    L4146C24E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C24Eu, cpu, fp, flags); /* movaps xmm1, xmm0 */
        fp.copy_field(xmm(1u), 0, xmm(0u), 0, 16);
        goto L4146C251;
    L4146C251:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C251u, cpu, fp, flags); /* test al, 6 */
        logical(part(R::Eax, 8u, 0u) & 0x6u, 8u);
        goto L4146C253;
    L4146C253:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C253u, cpu, fp, flags); /* je 0x4146c25d */
        if (equal())
            goto L4146C25D;
        goto L4146C255;
    L4146C255:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C255u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [0x4206db34] */
        xmm_load((0x4206DB34u), 1u, 4u, false, false);
        goto L4146C25D;
    L4146C25D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C25Du, cpu, fp,
                                        flags); /* addss xmm1, dword ptr [edi + 0x48] */
        numeric(0x4146C25Du, Op::Addss, 1u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x48u), 4u, false);
        goto L4146C262;
    L4146C262:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C262u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm1 */
        xmm_store((g(R::Edi) + 0x2Cu), 1u, 4u, false, false);
        goto L4146C267;
    L4146C267:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C267u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [edi + 0x9c] */
        xmm_load((g(R::Edi) + 0x9Cu), 3u, 4u, false, false);
        goto L4146C26F;
    L4146C26F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C26Fu, cpu, fp, flags); /* xorps xmm2, xmm2 */
        bit_register(2u, 2u, Bits::Xor);
        goto L4146C272;
    L4146C272:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C272u, cpu, fp, flags); /* ucomiss xmm2, xmm3 */
        numeric(0x4146C272u, Op::Ucomiss, 2u, 3u, Kind::XmmRegister);
        goto L4146C275;
    L4146C275:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C275u, cpu, fp, flags); /* jae 0x4146c2a0 */
        if (!below())
            goto L4146C2A0;
        goto L4146C277;
    L4146C277:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C277u, cpu, fp,
                                        flags); /* movss xmm4, dword ptr [0x420709cc] */
        xmm_load((0x420709CCu), 4u, 4u, false, false);
        goto L4146C27F;
    L4146C27F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C27Fu, cpu, fp, flags); /* mulss xmm4, xmm3 */
        numeric(0x4146C27Fu, Op::Mulss, 4u, 3u, Kind::XmmRegister);
        goto L4146C283;
    L4146C283:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C283u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 5u, 4u, false, false);
        goto L4146C28B;
    L4146C28B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C28Bu, cpu, fp, flags); /* addss xmm4, xmm5 */
        numeric(0x4146C28Bu, Op::Addss, 4u, 5u, Kind::XmmRegister);
        goto L4146C28F;
    L4146C28F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C28Fu, cpu, fp, flags); /* maxss xmm4, xmm2 */
        numeric(0x4146C28Fu, Op::Maxss, 4u, 2u, Kind::XmmRegister);
        goto L4146C293;
    L4146C293:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C293u, cpu, fp, flags); /* minss xmm4, xmm5 */
        numeric(0x4146C293u, Op::Minss, 4u, 5u, Kind::XmmRegister);
        goto L4146C297;
    L4146C297:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C297u, cpu, fp, flags); /* mulss xmm1, xmm4 */
        numeric(0x4146C297u, Op::Mulss, 1u, 4u, Kind::XmmRegister);
        goto L4146C29B;
    L4146C29B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C29Bu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm1 */
        xmm_store((g(R::Edi) + 0x2Cu), 1u, 4u, false, false);
        goto L4146C2A0;
    L4146C2A0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2A0u, cpu, fp,
                                        flags); /* subss xmm1, dword ptr [edi + 0x7c] */
        numeric(0x4146C2A0u, Op::Subss, 1u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x7Cu), 4u, false);
        goto L4146C2A5;
    L4146C2A5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2A5u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm1 */
        xmm_store((g(R::Edi) + 0x2Cu), 1u, 4u, false, false);
        goto L4146C2AA;
    L4146C2AA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2AAu, cpu, fp, flags); /* subss xmm1, xmm0 */
        numeric(0x4146C2AAu, Op::Subss, 1u, 0u, Kind::XmmRegister);
        goto L4146C2AE;
    L4146C2AE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2AEu, cpu, fp,
                                        flags); /* mulss xmm1, dword ptr [edi + 0x58] */
        numeric(0x4146C2AEu, Op::Mulss, 1u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x58u), 4u, false);
        goto L4146C2B3;
    L4146C2B3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2B3u, cpu, fp, flags); /* addss xmm1, xmm3 */
        numeric(0x4146C2B3u, Op::Addss, 1u, 3u, Kind::XmmRegister);
        goto L4146C2B7;
    L4146C2B7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2B7u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x5c] */
        xmm_load((g(R::Edi) + 0x5Cu), 0u, 4u, false, false);
        goto L4146C2BC;
    L4146C2BC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2BCu, cpu, fp, flags); /* maxss xmm2, xmm1 */
        numeric(0x4146C2BCu, Op::Maxss, 2u, 1u, Kind::XmmRegister);
        goto L4146C2C0;
    L4146C2C0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2C0u, cpu, fp, flags); /* movaps xmm3, xmm0 */
        fp.copy_field(xmm(3u), 0, xmm(0u), 0, 16);
        goto L4146C2C3;
    L4146C2C3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2C3u, cpu, fp, flags); /* cmpltss xmm3, xmm1 */
        numeric(0x4146C2C3u, Op::CmpLtSs, 3u, 1u, Kind::XmmRegister);
        goto L4146C2C8;
    L4146C2C8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2C8u, cpu, fp, flags); /* movaps xmm1, xmm3 */
        fp.copy_field(xmm(1u), 0, xmm(3u), 0, 16);
        goto L4146C2CB;
    L4146C2CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2CBu, cpu, fp, flags); /* andnps xmm1, xmm2 */
        bit_register(1u, 2u, Bits::AndNot);
        goto L4146C2CE;
    L4146C2CE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2CEu, cpu, fp, flags); /* andps xmm3, xmm0 */
        bit_register(3u, 0u, Bits::And);
        goto L4146C2D1;
    L4146C2D1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2D1u, cpu, fp, flags); /* orps xmm3, xmm1 */
        bit_register(3u, 1u, Bits::Or);
        goto L4146C2D4;
    L4146C2D4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2D4u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x9c], xmm3 */
        xmm_store((g(R::Edi) + 0x9Cu), 3u, 4u, false, false);
        goto L4146C2DC;
    L4146C2DC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2DCu, cpu, fp, flags); /* test cl, 1 */
        logical(part(R::Ecx, 8u, 0u) & 0x1u, 8u);
        goto L4146C2DF;
    L4146C2DF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2DFu, cpu, fp, flags); /* je 0x4146bcfa */
        if (equal())
            goto L4146BCFA;
        goto L4146C2E5;
    L4146C2E5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2E5u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x2c], 0 */
        store((g(R::Edi) + 0x2Cu), 0x0u, 4u, false);
        goto L4146C2EC;
    L4146C2EC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2ECu, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 0u, 8u, false, false);
        goto L4146C2F1;
    L4146C2F1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2F1u, cpu, fp, flags); /* movaps xmm1, xmm0 */
        fp.copy_field(xmm(1u), 0, xmm(0u), 0, 16);
        goto L4146C2F4;
    L4146C2F4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2F4u, cpu, fp, flags); /* mulps xmm1, xmm0 */
        numeric(0x4146C2F4u, Op::Mulps, 1u, 0u, Kind::XmmRegister);
        goto L4146C2F7;
    L4146C2F7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2F7u, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146C2FA;
    L4146C2FA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2FAu, cpu, fp, flags); /* shufps xmm2, xmm1, 0x55 */
        shuffle(2u, 1u, 0x55u, false);
        goto L4146C2FE;
    L4146C2FE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C2FEu, cpu, fp, flags); /* addss xmm2, xmm1 */
        numeric(0x4146C2FEu, Op::Addss, 2u, 1u, Kind::XmmRegister);
        goto L4146C302;
    L4146C302:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C302u, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146C305;
    L4146C305:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C305u, cpu, fp, flags); /* sqrtss xmm1, xmm2 */
        numeric(0x4146C305u, Op::Sqrtss, 1u, 2u, Kind::XmmRegister);
        goto L4146C309;
    L4146C309:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C309u, cpu, fp,
                                        flags); /* ucomiss xmm1, dword ptr [0x4206cdbc] */
        numeric(0x4146C309u, Op::Ucomiss, 1u, 0u, Kind::CapturedMemory, (0x4206CDBCu), 4u, false);
        goto L4146C310;
    L4146C310:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C310u, cpu, fp, flags); /* jbe 0x4146c357 */
        if (below_equal())
            goto L4146C357;
        goto L4146C312;
    L4146C312:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C312u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [edi + 0x60] */
        xmm_load((g(R::Edi) + 0x60u), 2u, 4u, false, false);
        goto L4146C317;
    L4146C317:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C317u, cpu, fp, flags); /* maxss xmm2, xmm1 */
        numeric(0x4146C317u, Op::Maxss, 2u, 1u, Kind::XmmRegister);
        goto L4146C31B;
    L4146C31B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C31Bu, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [edi + 0x64] */
        numeric(0x4146C31Bu, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x64u), 4u, false);
        goto L4146C320;
    L4146C320:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C320u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146C325;
    L4146C325:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C325u, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [eax + 0x20] */
        numeric(0x4146C325u, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146C32A;
    L4146C32A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C32Au, cpu, fp, flags); /* movaps xmm3, xmm1 */
        fp.copy_field(xmm(3u), 0, xmm(1u), 0, 16);
        goto L4146C32D;
    L4146C32D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C32Du, cpu, fp, flags); /* subss xmm3, xmm2 */
        numeric(0x4146C32Du, Op::Subss, 3u, 2u, Kind::XmmRegister);
        goto L4146C331;
    L4146C331:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C331u, cpu, fp, flags); /* xorps xmm2, xmm2 */
        bit_register(2u, 2u, Bits::Xor);
        goto L4146C334;
    L4146C334:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C334u, cpu, fp, flags); /* maxss xmm2, xmm3 */
        numeric(0x4146C334u, Op::Maxss, 2u, 3u, Kind::XmmRegister);
        goto L4146C338;
    L4146C338:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C338u, cpu, fp, flags); /* ucomiss xmm2, xmm1 */
        numeric(0x4146C338u, Op::Ucomiss, 2u, 1u, Kind::XmmRegister);
        goto L4146C33B;
    L4146C33B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C33Bu, cpu, fp, flags); /* je 0x4146c374 */
        if (equal())
            goto L4146C374;
        goto L4146C33D;
    L4146C33D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C33Du, cpu, fp, flags); /* divss xmm2, xmm1 */
        numeric(0x4146C33Du, Op::Divss, 2u, 1u, Kind::XmmRegister);
        goto L4146C341;
    L4146C341:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C341u, cpu, fp, flags); /* movaps xmm1, xmm2 */
        fp.copy_field(xmm(1u), 0, xmm(2u), 0, 16);
        goto L4146C344;
    L4146C344:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C344u, cpu, fp, flags); /* mulss xmm1, xmm0 */
        numeric(0x4146C344u, Op::Mulss, 1u, 0u, Kind::XmmRegister);
        goto L4146C348;
    L4146C348:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C348u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x24], xmm1 */
        xmm_store((g(R::Edi) + 0x24u), 1u, 4u, false, false);
        goto L4146C34D;
    L4146C34D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C34Du, cpu, fp, flags); /* shufps xmm0, xmm0, 0x55 */
        shuffle(0u, 0u, 0x55u, false);
        goto L4146C351;
    L4146C351:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C351u, cpu, fp, flags); /* mulss xmm0, xmm2 */
        numeric(0x4146C351u, Op::Mulss, 0u, 2u, Kind::XmmRegister);
        goto L4146C355;
    L4146C355:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C355u, cpu, fp, flags); /* jmp 0x4146c361 */
        goto L4146C361;
    L4146C357:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C357u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x24], 0 */
        store((g(R::Edi) + 0x24u), 0x0u, 4u, false);
        goto L4146C35E;
    L4146C35E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C35Eu, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146C361;
    L4146C361:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C361u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x28], xmm0 */
        xmm_store((g(R::Edi) + 0x28u), 0u, 4u, false, false);
        goto L4146C366;
    L4146C366:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C366u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x2c], 0 */
        store((g(R::Edi) + 0x2Cu), 0x0u, 4u, false);
        goto L4146C36D;
    L4146C36D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C36Du, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 0xffffffff */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0xFFFFFFFFu, 4u, true);
        goto L4146C374;
    L4146C374:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C374u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146C377;
    L4146C377:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C377u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0xb0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF50u), 0u, 8u, true, false);
        goto L4146C37E;
    L4146C37E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C37Eu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xa8], 0 */
        store((g(R::Ebp) + 0xFFFFFF58u), 0x0u, 4u, true);
        goto L4146C388;
    L4146C388:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C388u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0xec], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF14u), 0u, 8u, true, false);
        goto L4146C38F;
    L4146C38F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C38Fu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xe4], 0 */
        store((g(R::Ebp) + 0xFFFFFF1Cu), 0x0u, 4u, true);
        goto L4146C399;
    L4146C399:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C399u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x18c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFE74u), 0u, 8u, true, false);
        goto L4146C3A0;
    L4146C3A0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3A0u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x184], 0 */
        store((g(R::Ebp) + 0xFFFFFE7Cu), 0x0u, 4u, true);
        goto L4146C3AA;
    L4146C3AA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3AAu, cpu, fp, flags); /* lea eax, [ebx + 0xc] */
        set(R::Eax, (g(R::Ebx) + 0xCu));
        goto L4146C3AD;
    L4146C3AD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3ADu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 0xffffffff */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0xFFFFFFFFu, 4u, true);
        goto L4146C3B4;
    L4146C3B4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3B4u, cpu, fp, flags); /* lea ecx, [ebp - 0x18c] */
        set(R::Ecx, (g(R::Ebp) + 0xFFFFFE74u));
        goto L4146C3BA;
    L4146C3BA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3BAu, cpu, fp, flags); /* lea edx, [ebp - 0xec] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFF14u));
        goto L4146C3C0;
    L4146C3C0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3C0u, cpu, fp, flags); /* lea esi, [ebp - 0xb0] */
        set(R::Esi, (g(R::Ebp) + 0xFFFFFF50u));
        goto L4146C3C6;
    L4146C3C6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3C6u, cpu, fp, flags); /* push ecx */
        cpu.push_word(g(R::Ecx));
        goto L4146C3C7;
    L4146C3C7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3C7u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146C3C8;
    L4146C3C8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3C8u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146C3C9;
    L4146C3C9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3C9u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146C3CA;
    L4146C3CA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3CAu, cpu, fp, flags); /* call 0x41574070 */
        child(Child::AngleSecond, 0x4146C3CAu);
        goto L4146C3CF;
    L4146C3CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3CFu, cpu, fp, flags); /* add esp, 0x10 */
        {
            const U a = g(R::Esp), b = 0x10u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146C3D2;
    L4146C3D2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3D2u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146C3D5;
    L4146C3D5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3D5u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [ebp - 0xa8] */
        numeric(0x4146C3D5u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF58u), 4u,
                true);
        goto L4146C3DC;
    L4146C3DC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3DCu, cpu, fp, flags); /* je 0x4146c429 */
        if (equal())
            goto L4146C429;
        goto L4146C3DE;
    L4146C3DE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3DEu, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0xb0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF50u), 1u, 8u, true, false);
        goto L4146C3E6;
    L4146C3E6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3E6u, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146C3E9;
    L4146C3E9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3E9u, cpu, fp, flags); /* mulps xmm2, xmm1 */
        numeric(0x4146C3E9u, Op::Mulps, 2u, 1u, Kind::XmmRegister);
        goto L4146C3EC;
    L4146C3EC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3ECu, cpu, fp, flags); /* movaps xmm3, xmm2 */
        fp.copy_field(xmm(3u), 0, xmm(2u), 0, 16);
        goto L4146C3EF;
    L4146C3EF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3EFu, cpu, fp, flags); /* shufps xmm3, xmm2, 0x55 */
        shuffle(3u, 2u, 0x55u, false);
        goto L4146C3F3;
    L4146C3F3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3F3u, cpu, fp, flags); /* addss xmm3, xmm2 */
        numeric(0x4146C3F3u, Op::Addss, 3u, 2u, Kind::XmmRegister);
        goto L4146C3F7;
    L4146C3F7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3F7u, cpu, fp, flags); /* xorps xmm2, xmm2 */
        bit_register(2u, 2u, Bits::Xor);
        goto L4146C3FA;
    L4146C3FA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3FAu, cpu, fp, flags); /* sqrtss xmm2, xmm3 */
        numeric(0x4146C3FAu, Op::Sqrtss, 2u, 3u, Kind::XmmRegister);
        goto L4146C3FE;
    L4146C3FE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C3FEu, cpu, fp,
                                        flags); /* addss xmm2, dword ptr [0x4205a5cc] */
        numeric(0x4146C3FEu, Op::Addss, 2u, 0u, Kind::CapturedMemory, (0x4205A5CCu), 4u, false);
        goto L4146C406;
    L4146C406:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C406u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146C40E;
    L4146C40E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C40Eu, cpu, fp, flags); /* divss xmm3, xmm2 */
        numeric(0x4146C40Eu, Op::Divss, 3u, 2u, Kind::XmmRegister);
        goto L4146C412;
    L4146C412:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C412u, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146C415;
    L4146C415:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C415u, cpu, fp, flags); /* mulps xmm3, xmm1 */
        numeric(0x4146C415u, Op::Mulps, 3u, 1u, Kind::XmmRegister);
        goto L4146C418;
    L4146C418:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C418u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0xb0], xmm3 */
        xmm_store((g(R::Ebp) + 0xFFFFFF50u), 3u, 8u, true, false);
        goto L4146C41F;
    L4146C41F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C41Fu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xa8], 0 */
        store((g(R::Ebp) + 0xFFFFFF58u), 0x0u, 4u, true);
        goto L4146C429;
    L4146C429:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C429u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [ebp - 0xe4] */
        numeric(0x4146C429u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF1Cu), 4u,
                true);
        goto L4146C430;
    L4146C430:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C430u, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [ebp - 0xec] */
        xmm_load((g(R::Ebp) + 0xFFFFFF14u), 0u, 8u, true, false);
        goto L4146C438;
    L4146C438:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C438u, cpu, fp, flags); /* je 0x4146c47e */
        if (equal())
            goto L4146C47E;
        goto L4146C43A;
    L4146C43A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C43Au, cpu, fp, flags); /* movaps xmm1, xmm0 */
        fp.copy_field(xmm(1u), 0, xmm(0u), 0, 16);
        goto L4146C43D;
    L4146C43D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C43Du, cpu, fp, flags); /* mulps xmm1, xmm0 */
        numeric(0x4146C43Du, Op::Mulps, 1u, 0u, Kind::XmmRegister);
        goto L4146C440;
    L4146C440:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C440u, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146C443;
    L4146C443:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C443u, cpu, fp, flags); /* shufps xmm2, xmm1, 0x55 */
        shuffle(2u, 1u, 0x55u, false);
        goto L4146C447;
    L4146C447:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C447u, cpu, fp, flags); /* addss xmm2, xmm1 */
        numeric(0x4146C447u, Op::Addss, 2u, 1u, Kind::XmmRegister);
        goto L4146C44B;
    L4146C44B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C44Bu, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146C44E;
    L4146C44E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C44Eu, cpu, fp, flags); /* sqrtss xmm1, xmm2 */
        numeric(0x4146C44Eu, Op::Sqrtss, 1u, 2u, Kind::XmmRegister);
        goto L4146C452;
    L4146C452:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C452u, cpu, fp,
                                        flags); /* addss xmm1, dword ptr [0x4205a5cc] */
        numeric(0x4146C452u, Op::Addss, 1u, 0u, Kind::CapturedMemory, (0x4205A5CCu), 4u, false);
        goto L4146C45A;
    L4146C45A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C45Au, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 2u, 4u, false, false);
        goto L4146C462;
    L4146C462:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C462u, cpu, fp, flags); /* divss xmm2, xmm1 */
        numeric(0x4146C462u, Op::Divss, 2u, 1u, Kind::XmmRegister);
        goto L4146C466;
    L4146C466:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C466u, cpu, fp, flags); /* shufps xmm2, xmm2, 0 */
        shuffle(2u, 2u, 0x0u, false);
        goto L4146C46A;
    L4146C46A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C46Au, cpu, fp, flags); /* mulps xmm0, xmm2 */
        numeric(0x4146C46Au, Op::Mulps, 0u, 2u, Kind::XmmRegister);
        goto L4146C46D;
    L4146C46D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C46Du, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0xec], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF14u), 0u, 8u, true, false);
        goto L4146C474;
    L4146C474:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C474u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xe4], 0 */
        store((g(R::Ebp) + 0xFFFFFF1Cu), 0x0u, 4u, true);
        goto L4146C47E;
    L4146C47E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C47Eu, cpu, fp,
                                        flags); /* movups xmm3, xmmword ptr [edi + 0x30] */
        xmm_load((g(R::Edi) + 0x30u), 3u, 16u, false, false);
        goto L4146C482;
    L4146C482:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C482u, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [edi + 0x34] */
        xmm_load((g(R::Edi) + 0x34u), 2u, 16u, false, false);
        goto L4146C486;
    L4146C486:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C486u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 0x84] */
        xmm_load((g(R::Edi) + 0x84u), 1u, 4u, false, false);
        goto L4146C48E;
    L4146C48E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C48Eu, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x2c], 0 */
        store((g(R::Edi) + 0x2Cu), 0x0u, 4u, false);
        goto L4146C495;
    L4146C495:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C495u, cpu, fp,
                                        flags); /* movsd xmm4, qword ptr [ebp - 0xb0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF50u), 4u, 8u, true, false);
        goto L4146C49D;
    L4146C49D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C49Du, cpu, fp, flags); /* shufps xmm3, xmm3, 0 */
        shuffle(3u, 3u, 0x0u, false);
        goto L4146C4A1;
    L4146C4A1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4A1u, cpu, fp, flags); /* mulps xmm3, xmm4 */
        numeric(0x4146C4A1u, Op::Mulps, 3u, 4u, Kind::XmmRegister);
        goto L4146C4A4;
    L4146C4A4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4A4u, cpu, fp, flags); /* shufps xmm2, xmm2, 0 */
        shuffle(2u, 2u, 0x0u, false);
        goto L4146C4A8;
    L4146C4A8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4A8u, cpu, fp, flags); /* mulps xmm2, xmm0 */
        numeric(0x4146C4A8u, Op::Mulps, 2u, 0u, Kind::XmmRegister);
        goto L4146C4AB;
    L4146C4AB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4ABu, cpu, fp, flags); /* addps xmm2, xmm3 */
        numeric(0x4146C4ABu, Op::Addps, 2u, 3u, Kind::XmmRegister);
        goto L4146C4AE;
    L4146C4AE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4AEu, cpu, fp, flags); /* movaps xmm0, xmm2 */
        fp.copy_field(xmm(0u), 0, xmm(2u), 0, 16);
        goto L4146C4B1;
    L4146C4B1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4B1u, cpu, fp, flags); /* mulps xmm0, xmm2 */
        numeric(0x4146C4B1u, Op::Mulps, 0u, 2u, Kind::XmmRegister);
        goto L4146C4B4;
    L4146C4B4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4B4u, cpu, fp, flags); /* movaps xmm3, xmm0 */
        fp.copy_field(xmm(3u), 0, xmm(0u), 0, 16);
        goto L4146C4B7;
    L4146C4B7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4B7u, cpu, fp, flags); /* shufps xmm3, xmm0, 0x55 */
        shuffle(3u, 0u, 0x55u, false);
        goto L4146C4BB;
    L4146C4BB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4BBu, cpu, fp, flags); /* addss xmm3, xmm0 */
        numeric(0x4146C4BBu, Op::Addss, 3u, 0u, Kind::XmmRegister);
        goto L4146C4BF;
    L4146C4BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4BFu, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146C4C2;
    L4146C4C2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4C2u, cpu, fp, flags); /* sqrtss xmm0, xmm3 */
        numeric(0x4146C4C2u, Op::Sqrtss, 0u, 3u, Kind::XmmRegister);
        goto L4146C4C6;
    L4146C4C6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4C6u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146C4CE;
    L4146C4CE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4CEu, cpu, fp, flags); /* movaps xmm5, xmm1 */
        fp.copy_field(xmm(5u), 0, xmm(1u), 0, 16);
        goto L4146C4D1;
    L4146C4D1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4D1u, cpu, fp, flags); /* minss xmm5, xmm0 */
        numeric(0x4146C4D1u, Op::Minss, 5u, 0u, Kind::XmmRegister);
        goto L4146C4D5;
    L4146C4D5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4D5u, cpu, fp, flags); /* maxss xmm0, xmm3 */
        numeric(0x4146C4D5u, Op::Maxss, 0u, 3u, Kind::XmmRegister);
        goto L4146C4D9;
    L4146C4D9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4D9u, cpu, fp, flags); /* divss xmm3, xmm0 */
        numeric(0x4146C4D9u, Op::Divss, 3u, 0u, Kind::XmmRegister);
        goto L4146C4DD;
    L4146C4DD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4DDu, cpu, fp, flags); /* shufps xmm3, xmm3, 0 */
        shuffle(3u, 3u, 0x0u, false);
        goto L4146C4E1;
    L4146C4E1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4E1u, cpu, fp, flags); /* mulps xmm3, xmm2 */
        numeric(0x4146C4E1u, Op::Mulps, 3u, 2u, Kind::XmmRegister);
        goto L4146C4E4;
    L4146C4E4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4E4u, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 0u, 8u, false, false);
        goto L4146C4E9;
    L4146C4E9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4E9u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xc0], xmm3 */
        xmm_store((g(R::Ebp) + 0xFFFFFF40u), 3u, 16u, true, false);
        goto L4146C4F0;
    L4146C4F0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4F0u, cpu, fp, flags); /* movaps xmm2, xmm3 */
        fp.copy_field(xmm(2u), 0, xmm(3u), 0, 16);
        goto L4146C4F3;
    L4146C4F3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4F3u, cpu, fp, flags); /* mulps xmm2, xmm0 */
        numeric(0x4146C4F3u, Op::Mulps, 2u, 0u, Kind::XmmRegister);
        goto L4146C4F6;
    L4146C4F6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4F6u, cpu, fp, flags); /* movaps xmm3, xmm2 */
        fp.copy_field(xmm(3u), 0, xmm(2u), 0, 16);
        goto L4146C4F9;
    L4146C4F9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4F9u, cpu, fp, flags); /* shufps xmm3, xmm2, 0x55 */
        shuffle(3u, 2u, 0x55u, false);
        goto L4146C4FD;
    L4146C4FD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C4FDu, cpu, fp, flags); /* addss xmm3, xmm2 */
        numeric(0x4146C4FDu, Op::Addss, 3u, 2u, Kind::XmmRegister);
        goto L4146C501;
    L4146C501:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C501u, cpu, fp, flags); /* movaps xmm2, xmm5 */
        fp.copy_field(xmm(2u), 0, xmm(5u), 0, 16);
        goto L4146C504;
    L4146C504:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C504u, cpu, fp, flags); /* subss xmm2, xmm3 */
        numeric(0x4146C504u, Op::Subss, 2u, 3u, Kind::XmmRegister);
        goto L4146C508;
    L4146C508:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C508u, cpu, fp, flags); /* xorps xmm4, xmm4 */
        bit_register(4u, 4u, Bits::Xor);
        goto L4146C50B;
    L4146C50B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C50Bu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x174], xmm2 */
        xmm_store((g(R::Ebp) + 0xFFFFFE8Cu), 2u, 16u, true, false);
        goto L4146C512;
    L4146C512:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C512u, cpu, fp, flags); /* ucomiss xmm2, xmm4 */
        numeric(0x4146C512u, Op::Ucomiss, 2u, 4u, Kind::XmmRegister);
        goto L4146C515;
    L4146C515:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C515u, cpu, fp, flags); /* jbe 0x4146c92e */
        if (below_equal())
            goto L4146C92E;
        goto L4146C51B;
    L4146C51B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C51Bu, cpu, fp,
                                        flags); /* mov esi, dword ptr [ebx + 0x30] */
        set(R::Esi, load((g(R::Ebx) + 0x30u), 4u, false));
        goto L4146C51E;
    L4146C51E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C51Eu, cpu, fp, flags); /* mov eax, 0x7eab1db7 */
        set(R::Eax, 0x7EAB1DB7u);
        goto L4146C523;
    L4146C523:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C523u, cpu, fp, flags); /* xor eax, 0x605c9128 */
        {
            const U result = g(R::Eax) ^ 0x605C9128u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146C528;
    L4146C528:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C528u, cpu, fp, flags); /* rol eax, 0x1a */
        rotate(R::Eax, 0x1Au, true);
        goto L4146C52B;
    L4146C52B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C52Bu, cpu, fp, flags); /* add eax, 0xf954c1b */
        {
            const U a = g(R::Eax), b = 0xF954C1Bu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146C530;
    L4146C530:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C530u, cpu, fp, flags); /* add eax, 0x73eed5b7 */
        {
            const U a = g(R::Eax), b = 0x73EED5B7u, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146C535;
    L4146C535:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C535u, cpu, fp, flags); /* jmp 0x4146c537 */
        goto L4146C537;
    L4146C537:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C537u, cpu, fp, flags); /* mov cl, 1 */
        set_part(R::Ecx, 8u, 0u, 0x1u);
        goto L4146C539;
    L4146C539:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C539u, cpu, fp, flags); /* test eax, esi */
        logical(g(R::Eax) & g(R::Esi), 32u);
        goto L4146C53B;
    L4146C53B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C53Bu, cpu, fp, flags); /* jne 0x4146c554 */
        if (!equal())
            goto L4146C554;
        goto L4146C53D;
    L4146C53D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C53Du, cpu, fp,
                                        flags); /* movzx eax, byte ptr [edi + 0x78] */
        set(R::Eax, load((g(R::Edi) + 0x78u), 1u, false));
        goto L4146C541;
    L4146C541:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C541u, cpu, fp, flags); /* and al, 2 */
        {
            const U result = part(R::Eax, 8u, 0u) & 0x2u;
            set_part(R::Eax, 8u, 0u, result);
            logical(result, 8u);
        }
        goto L4146C543;
    L4146C543:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C543u, cpu, fp, flags); /* shr al, 1 */
        shift_right(R::Eax, 8u, 0u, 0x1u);
        goto L4146C545;
    L4146C545:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C545u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146C548;
    L4146C548:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C548u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [edi + 0x94] */
        numeric(0x4146C548u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x94u), 4u, false);
        goto L4146C54F;
    L4146C54F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C54Fu, cpu, fp, flags); /* setb cl */
        set_part(R::Ecx, 8u, 0u, U(below()));
        goto L4146C552;
    L4146C552:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C552u, cpu, fp, flags); /* or cl, al */
        {
            const U result = part(R::Ecx, 8u, 0u) | part(R::Eax, 8u, 0u);
            set_part(R::Ecx, 8u, 0u, result);
            logical(result, 8u);
        }
        goto L4146C554;
    L4146C554:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C554u, cpu, fp,
                                        flags); /* mov byte ptr [ebp - 0xd0], cl */
        store((g(R::Ebp) + 0xFFFFFF30u), part(R::Ecx, 8u, 0u), 1u, true);
        goto L4146C55A;
    L4146C55A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C55Au, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xe0], xmm3 */
        xmm_store((g(R::Ebp) + 0xFFFFFF20u), 3u, 16u, true, false);
        goto L4146C561;
    L4146C561:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C561u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x68] */
        xmm_load((g(R::Edi) + 0x68u), 0u, 4u, false, false);
        goto L4146C566;
    L4146C566:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C566u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x164], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFE9Cu), 0u, 16u, true, false);
        goto L4146C56D;
    L4146C56D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C56Du, cpu, fp, flags); /* mov eax, 0x256308ef */
        set(R::Eax, 0x256308EFu);
        goto L4146C572;
    L4146C572:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C572u, cpu, fp, flags); /* sub eax, 0x1dc31fba */
        {
            const U a = g(R::Eax), b = 0x1DC31FBAu, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146C577;
    L4146C577:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C577u, cpu, fp, flags); /* sub eax, 0x3c7ddd30 */
        {
            const U a = g(R::Eax), b = 0x3C7DDD30u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146C57C;
    L4146C57C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C57Cu, cpu, fp, flags); /* rol eax, 0x1a */
        rotate(R::Eax, 0x1Au, true);
        goto L4146C57F;
    L4146C57F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C57Fu, cpu, fp, flags); /* sub eax, 0x172a8830 */
        {
            const U a = g(R::Eax), b = 0x172A8830u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146C584;
    L4146C584:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C584u, cpu, fp, flags); /* jmp 0x4146c586 */
        goto L4146C586;
    L4146C586:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C586u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x3c], eax */
        store((g(R::Ebp) + 0xFFFFFFC4u), g(R::Eax), 4u, true);
        goto L4146C589;
    L4146C589:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C589u, cpu, fp, flags); /* test eax, esi */
        logical(g(R::Eax) & g(R::Esi), 32u);
        goto L4146C58B;
    L4146C58B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C58Bu, cpu, fp, flags); /* sete bl */
        set_part(R::Ebx, 8u, 0u, U(equal()));
        goto L4146C58E;
    L4146C58E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C58Eu, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edi + 0x108] */
        set(R::Ecx, load((g(R::Edi) + 0x108u), 4u, false));
        goto L4146C594;
    L4146C594:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C594u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x42518540] */
        set(R::Eax, load((0x42518540u), 4u, false));
        goto L4146C599;
    L4146C599:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C599u, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146C599u));
        goto L4146C5A0;
    L4146C5A0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5A0u, cpu, fp,
                                        flags); /* mov eax, dword ptr [edx + eax*4] */
        set(R::Eax, load((g(R::Edx) + g(R::Eax) * 4u), 4u, false));
        goto L4146C5A3;
    L4146C5A3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5A3u, cpu, fp,
                                        flags); /* mov edx, dword ptr [0x424fd7a8] */
        set(R::Edx, load((0x424FD7A8u), 4u, false));
        goto L4146C5A9;
    L4146C5A9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5A9u, cpu, fp, flags); /* cmp edx, dword ptr [eax + 8] */
        {
            const U a = g(R::Edx), b = load((g(R::Eax) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146C5AF;
    L4146C5AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5AFu, cpu, fp, flags); /* jg 0x4146d72e */
        if (greater())
            goto L4146D72E;
        goto L4146C5B5;
    L4146C5B5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5B5u, cpu, fp,
                                        flags); /* maxss xmm5, dword ptr [0x4205ac80] */
        numeric(0x4146C5B5u, Op::Maxss, 5u, 0u, Kind::CapturedMemory, (0x4205AC80u), 4u, false);
        goto L4146C5BD;
    L4146C5BD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5BDu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x24], xmm5 */
        xmm_store((g(R::Ebp) + 0xFFFFFFDCu), 5u, 4u, true, false);
        goto L4146C5C2;
    L4146C5C2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5C2u, cpu, fp,
                                        flags); /* add ecx, dword ptr [0x424b0020] */
        {
            const U a = g(R::Ecx), b = load((0x424B0020u), 4u, false), result = a + b;
            set(R::Ecx, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146C5C8;
    L4146C5C8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5C8u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 0xffffffff */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0xFFFFFFFFu, 4u, true);
        goto L4146C5CF;
    L4146C5CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5CFu, cpu, fp, flags); /* call 0x413130e0 */
        child(Child::EntityHandle, 0x4146C5CFu);
        goto L4146C5D4;
    L4146C5D4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5D4u, cpu, fp, flags); /* mov ecx, eax */
        cpu.reg(R::Ecx) = cpu.reg(R::Eax);
        goto L4146C5D6;
    L4146C5D6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5D6u, cpu, fp, flags); /* xor eax, eax */
        set(R::Eax, 0);
        logical(0, 32u);
        goto L4146C5D8;
    L4146C5D8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5D8u, cpu, fp, flags); /* test ecx, ecx */
        logical(g(R::Ecx) & g(R::Ecx), 32u);
        goto L4146C5DA;
    L4146C5DA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5DAu, cpu, fp, flags); /* je 0x4146c6ce */
        if (equal())
            goto L4146C6CE;
        goto L4146C5E0;
    L4146C5E0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5E0u, cpu, fp, flags); /* cmp byte ptr [edi + 0x3d], 0 */
        {
            const U a = load((g(R::Edi) + 0x3Du), 1u, false), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146C5E4;
    L4146C5E4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5E4u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [ebp - 0x24] */
        xmm_load((g(R::Ebp) + 0xFFFFFFDCu), 1u, 4u, true, false);
        goto L4146C5E9;
    L4146C5E9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5E9u, cpu, fp, flags); /* movaps xmm4, xmm1 */
        fp.copy_field(xmm(4u), 0, xmm(1u), 0, 16);
        goto L4146C5EC;
    L4146C5EC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5ECu, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 5u, 4u, false, false);
        goto L4146C5F4;
    L4146C5F4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5F4u, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 2u, 16u, true, false);
        goto L4146C5FB;
    L4146C5FB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5FBu, cpu, fp, flags); /* movaps xmm3, xmm1 */
        fp.copy_field(xmm(3u), 0, xmm(1u), 0, 16);
        goto L4146C5FE;
    L4146C5FE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C5FEu, cpu, fp,
                                        flags); /* mov bh, byte ptr [ebp - 0xd0] */
        set_part(R::Ebx, 8u, 8u, load((g(R::Ebp) + 0xFFFFFF30u), 1u, true));
        goto L4146C604;
    L4146C604:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C604u, cpu, fp, flags); /* je 0x4146c7b4 */
        if (equal())
            goto L4146C7B4;
        goto L4146C60A;
    L4146C60A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C60Au, cpu, fp,
                                        flags); /* mov byte ptr [ebp - 0x1d], bl */
        store((g(R::Ebp) + 0xFFFFFFE3u), part(R::Ebx, 8u, 0u), 1u, true);
        goto L4146C60D;
    L4146C60D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C60Du, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xa4], esi */
        store((g(R::Ebp) + 0xFFFFFF5Cu), g(R::Esi), 4u, true);
        goto L4146C613;
    L4146C613:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C613u, cpu, fp, flags); /* mov esi, ecx */
        cpu.reg(R::Esi) = cpu.reg(R::Ecx);
        goto L4146C615;
    L4146C615:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C615u, cpu, fp, flags); /* call 0x41b68fe0 */
        child(Child::Resource, 0x4146C615u);
        goto L4146C61A;
    L4146C61A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C61Au, cpu, fp, flags); /* mov ebx, eax */
        cpu.reg(R::Ebx) = cpu.reg(R::Eax);
        goto L4146C61C;
    L4146C61C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C61Cu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x424fdd68] */
        set(R::Eax, load((0x424FDD68u), 4u, false));
        goto L4146C621;
    L4146C621:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C621u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146C627;
    L4146C627:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C627u, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146C627u));
        goto L4146C62E;
    L4146C62E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C62Eu, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146C631;
    L4146C631:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C631u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146C637;
    L4146C637:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C637u, cpu, fp, flags); /* jg 0x4146d8c0 */
        if (greater())
            goto L4146D8C0;
        goto L4146C63D;
    L4146C63D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C63Du, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x42500358] */
        set(R::Eax, load((0x42500358u), 4u, false));
        goto L4146C642;
    L4146C642:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C642u, cpu, fp, flags); /* xor ecx, ecx */
        set(R::Ecx, 0);
        logical(0, 32u);
        goto L4146C644;
    L4146C644:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C644u, cpu, fp, flags); /* cmp dword ptr [eax + esi], 0 */
        {
            const U a = load((g(R::Eax) + g(R::Esi)), 4u, false), b = 0x0u;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146C648;
    L4146C648:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C648u, cpu, fp, flags); /* setne cl */
        set_part(R::Ecx, 8u, 0u, U(!equal()));
        goto L4146C64B;
    L4146C64B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C64Bu, cpu, fp,
                                        flags); /* movss xmm4, dword ptr [ebx + ecx*4 + 0x134] */
        xmm_load((g(R::Ebx) + g(R::Ecx) * 4u + 0x134u), 4u, 4u, false, false);
        goto L4146C654;
    L4146C654:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C654u, cpu, fp,
                                        flags); /* cmp dword ptr [ebx + 0x1d0], 2 */
        {
            const U a = load((g(R::Ebx) + 0x1D0u), 4u, false), b = 0x2u;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146C65B;
    L4146C65B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C65Bu, cpu, fp, flags); /* jl 0x4146c6f3 */
        if (less())
            goto L4146C6F3;
        goto L4146C661;
    L4146C661:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C661u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x4c], esi */
        store((g(R::Ebp) + 0xFFFFFFB4u), g(R::Esi), 4u, true);
        goto L4146C664;
    L4146C664:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C664u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x424fdd70] */
        set(R::Eax, load((0x424FDD70u), 4u, false));
        goto L4146C669;
    L4146C669:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C669u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146C66F;
    L4146C66F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C66Fu, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146C66Fu));
        goto L4146C676;
    L4146C676:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C676u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146C679;
    L4146C679:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C679u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146C67F;
    L4146C67F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C67Fu, cpu, fp,
                                        flags); /* movzx ebx, byte ptr [ebp - 0x1d] */
        set(R::Ebx, load((g(R::Ebp) + 0xFFFFFFE3u), 1u, true));
        goto L4146C683;
    L4146C683:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C683u, cpu, fp,
                                        flags); /* mov bh, byte ptr [ebp - 0xd0] */
        set_part(R::Ebx, 8u, 8u, load((g(R::Ebp) + 0xFFFFFF30u), 1u, true));
        goto L4146C689;
    L4146C689:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C689u, cpu, fp, flags); /* jg 0x4146da54 */
        if (greater())
            goto L4146DA54;
        goto L4146C68F;
    L4146C68F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C68Fu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x425007dc] */
        set(R::Eax, load((0x425007DCu), 4u, false));
        goto L4146C694;
    L4146C694:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C694u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [ebp - 0x4c] */
        set(R::Ecx, load((g(R::Ebp) + 0xFFFFFFB4u), 4u, true));
        goto L4146C697;
    L4146C697:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C697u, cpu, fp, flags); /* cmp dword ptr [eax + ecx], 0 */
        {
            const U a = load((g(R::Eax) + g(R::Ecx)), 4u, false), b = 0x0u;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146C69B;
    L4146C69B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C69Bu, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 2u, 16u, true, false);
        goto L4146C6A2;
    L4146C6A2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6A2u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [ebp - 0x24] */
        xmm_load((g(R::Ebp) + 0xFFFFFFDCu), 3u, 4u, true, false);
        goto L4146C6A7;
    L4146C6A7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6A7u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [ebp - 0xa4] */
        set(R::Ecx, load((g(R::Ebp) + 0xFFFFFF5Cu), 4u, true));
        goto L4146C6AD;
    L4146C6AD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6ADu, cpu, fp, flags); /* jle 0x4146c77e */
        if (less_equal())
            goto L4146C77E;
        goto L4146C6B3;
    L4146C6B3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6B3u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4206ce04] */
        xmm_load((0x4206CE04u), 0u, 4u, false, false);
        goto L4146C6BB;
    L4146C6BB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6BBu, cpu, fp, flags); /* mulss xmm0, xmm4 */
        numeric(0x4146C6BBu, Op::Mulss, 0u, 4u, Kind::XmmRegister);
        goto L4146C6BF;
    L4146C6BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6BFu, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [0x4206ce08] */
        numeric(0x4146C6BFu, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (0x4206CE08u), 4u, false);
        goto L4146C6C6;
    L4146C6C6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6C6u, cpu, fp, flags); /* setb al */
        set_part(R::Eax, 8u, 0u, U(below()));
        goto L4146C6C9;
    L4146C6C9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6C9u, cpu, fp, flags); /* jmp 0x4146c780 */
        goto L4146C780;
    L4146C6CE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6CEu, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [ebp - 0x24] */
        xmm_load((g(R::Ebp) + 0xFFFFFFDCu), 1u, 4u, true, false);
        goto L4146C6D3;
    L4146C6D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6D3u, cpu, fp, flags); /* movaps xmm4, xmm1 */
        fp.copy_field(xmm(4u), 0, xmm(1u), 0, 16);
        goto L4146C6D6;
    L4146C6D6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6D6u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 5u, 4u, false, false);
        goto L4146C6DE;
    L4146C6DE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6DEu, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 2u, 16u, true, false);
        goto L4146C6E5;
    L4146C6E5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6E5u, cpu, fp, flags); /* movaps xmm3, xmm1 */
        fp.copy_field(xmm(3u), 0, xmm(1u), 0, 16);
        goto L4146C6E8;
    L4146C6E8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6E8u, cpu, fp,
                                        flags); /* mov bh, byte ptr [ebp - 0xd0] */
        set_part(R::Ebx, 8u, 8u, load((g(R::Ebp) + 0xFFFFFF30u), 1u, true));
        goto L4146C6EE;
    L4146C6EE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6EEu, cpu, fp, flags); /* jmp 0x4146c7b4 */
        goto L4146C7B4;
    L4146C6F3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6F3u, cpu, fp, flags); /* xor eax, eax */
        set(R::Eax, 0);
        logical(0, 32u);
        goto L4146C6F5;
    L4146C6F5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6F5u, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 2u, 16u, true, false);
        goto L4146C6FC;
    L4146C6FC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C6FCu, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [ebp - 0x24] */
        xmm_load((g(R::Ebp) + 0xFFFFFFDCu), 3u, 4u, true, false);
        goto L4146C701;
    L4146C701:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C701u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [ebp - 0xa4] */
        set(R::Ecx, load((g(R::Ebp) + 0xFFFFFF5Cu), 4u, true));
        goto L4146C707;
    L4146C707:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C707u, cpu, fp,
                                        flags); /* movzx ebx, byte ptr [ebp - 0x1d] */
        set(R::Ebx, load((g(R::Ebp) + 0xFFFFFFE3u), 1u, true));
        goto L4146C70B;
    L4146C70B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C70Bu, cpu, fp,
                                        flags); /* mov bh, byte ptr [ebp - 0xd0] */
        set_part(R::Ebx, 8u, 8u, load((g(R::Ebp) + 0xFFFFFF30u), 1u, true));
        goto L4146C711;
    L4146C711:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C711u, cpu, fp, flags); /* jmp 0x4146c780 */
        goto L4146C780;
    L4146C713:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C713u, cpu, fp, flags); /* mov eax, 0x38b0a136 */
        set(R::Eax, c.operands.instruction_operand_word(0x4146C714u));
        goto L4146C718;
    L4146C718:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C718u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C719;
    L4146C719:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C719u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C71A;
    L4146C71A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C71Au, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C71B;
    L4146C71B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C71Bu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C71C;
    L4146C71C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C71Cu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C71D;
    L4146C71D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C71Du, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C71E;
    L4146C71E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C71Eu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C71F;
    L4146C71F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C71Fu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C720;
    L4146C720:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C720u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C721;
    L4146C721:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C721u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C722;
    L4146C722:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C722u, cpu, fp, flags); /* ror ecx, 0x20 */
        rotate(R::Ecx, 0x20u, false);
        goto L4146C725;
    L4146C725:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C725u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C726;
    L4146C726:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C726u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C727;
    L4146C727:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C727u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C728;
    L4146C728:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C728u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C729;
    L4146C729:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C729u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C72A;
    L4146C72A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C72Au, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C72B;
    L4146C72B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C72Bu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C72C;
    L4146C72C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C72Cu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C72D;
    L4146C72D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C72Du, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C72E;
    L4146C72E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C72Eu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C72F;
    L4146C72F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C72Fu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C730;
    L4146C730:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C730u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C731;
    L4146C731:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C731u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C732;
    L4146C732:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C732u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C733;
    L4146C733:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C733u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C734;
    L4146C734:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C734u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C735;
    L4146C735:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C735u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C736;
    L4146C736:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C736u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x154], eax */
        store((g(R::Ebp) + 0xFFFFFEACu), g(R::Eax), 4u, true);
        goto L4146C73C;
    L4146C73C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C73Cu, cpu, fp,
                                        flags); /* mov ecx, dword ptr [ebp - 0x154] */
        set(R::Ecx, load((g(R::Ebp) + 0xFFFFFEACu), 4u, true));
        goto L4146C742;
    L4146C742:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C742u, cpu, fp, flags); /* lea eax, [edi + 0xa0] */
        set(R::Eax, (g(R::Edi) + 0xA0u));
        goto L4146C748;
    L4146C748:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C748u, cpu, fp,
                                        flags); /* movsx edx, word ptr [ebp - 0x60] */
        set(R::Edx, std::bit_cast<U>(std::int32_t(std::bit_cast<std::int16_t>(
                        std::uint16_t(load((g(R::Ebp) + 0xFFFFFFA0u), 2u, true))))));
        goto L4146C74C;
    L4146C74C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C74Cu, cpu, fp, flags); /* mov esi, dword ptr [ecx] */
        set(R::Esi, load((g(R::Ecx)), 4u, false));
        goto L4146C74E;
    L4146C74E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C74Eu, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146C750;
    L4146C750:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C750u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146C751;
    L4146C751:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C751u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146C753;
    L4146C753:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C753u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146C755;
    L4146C755:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C755u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146C756;
    L4146C756:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C756u, cpu, fp, flags); /* call dword ptr [esi + 0x10] */
        {
            const U table = g(R::Esi), target = load((g(R::Esi) + 0x10u), 4, false);
            primitive(Algorithm::Surface, 0x4146C756u, 3u, table, target);
        }
        goto L4146C759;
    L4146C759:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C759u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0xa0] */
        xmm_load((g(R::Edi) + 0xA0u), 0u, 4u, false, false);
        goto L4146C761;
    L4146C761:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C761u, cpu, fp,
                                        flags); /* mulss xmm0, dword ptr [0x4206db5c] */
        numeric(0x4146C761u, Op::Mulss, 0u, 0u, Kind::CapturedMemory, (0x4206DB5Cu), 4u, false);
        goto L4146C769;
    L4146C769:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C769u, cpu, fp,
                                        flags); /* minss xmm0, dword ptr [0x4205a554] */
        numeric(0x4146C769u, Op::Minss, 0u, 0u, Kind::CapturedMemory, (0x4205A554u), 4u, false);
        goto L4146C771;
    L4146C771:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C771u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0xa0], xmm0 */
        xmm_store((g(R::Edi) + 0xA0u), 0u, 4u, false, false);
        goto L4146C779;
    L4146C779:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C779u, cpu, fp, flags); /* jmp 0x4146b75b */
        goto L4146B75B;
    L4146C77E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C77Eu, cpu, fp, flags); /* xor eax, eax */
        set(R::Eax, 0);
        logical(0, 32u);
        goto L4146C780;
    L4146C780:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C780u, cpu, fp,
                                        flags); /* mulss xmm4, dword ptr [0x4206ce0c] */
        numeric(0x4146C780u, Op::Mulss, 4u, 0u, Kind::CapturedMemory, (0x4206CE0Cu), 4u, false);
        goto L4146C788;
    L4146C788:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C788u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 1u, 4u, false, false);
        goto L4146C790;
    L4146C790:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C790u, cpu, fp, flags); /* minss xmm4, xmm1 */
        numeric(0x4146C790u, Op::Minss, 4u, 1u, Kind::XmmRegister);
        goto L4146C794;
    L4146C794:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C794u, cpu, fp, flags); /* movaps xmm0, xmm4 */
        fp.copy_field(xmm(0u), 0, xmm(4u), 0, 16);
        goto L4146C797;
    L4146C797:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C797u, cpu, fp, flags); /* test al, al */
        logical(part(R::Eax, 8u, 0u) & part(R::Eax, 8u, 0u), 8u);
        goto L4146C799;
    L4146C799:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C799u, cpu, fp, flags); /* jne 0x4146c79e */
        if (!equal())
            goto L4146C79E;
        goto L4146C79B;
    L4146C79B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C79Bu, cpu, fp, flags); /* movaps xmm0, xmm1 */
        fp.copy_field(xmm(0u), 0, xmm(1u), 0, 16);
        goto L4146C79E;
    L4146C79E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C79Eu, cpu, fp, flags); /* movaps xmm5, xmm0 */
        fp.copy_field(xmm(5u), 0, xmm(0u), 0, 16);
        goto L4146C7A1;
    L4146C7A1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7A1u, cpu, fp, flags); /* test bh, bh */
        logical(part(R::Ebx, 8u, 8u) & part(R::Ebx, 8u, 8u), 8u);
        goto L4146C7A3;
    L4146C7A3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7A3u, cpu, fp, flags); /* jne 0x4146c7a8 */
        if (!equal())
            goto L4146C7A8;
        goto L4146C7A5;
    L4146C7A5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7A5u, cpu, fp, flags); /* movaps xmm5, xmm4 */
        fp.copy_field(xmm(5u), 0, xmm(4u), 0, 16);
        goto L4146C7A8;
    L4146C7A8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7A8u, cpu, fp,
                                        flags); /* test dword ptr [ebp - 0x3c], ecx */
        logical(load((g(R::Ebp) + 0xFFFFFFC4u), 4u, true) & g(R::Ecx), 32u);
        goto L4146C7AB;
    L4146C7AB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7ABu, cpu, fp, flags); /* je 0x4146c7b0 */
        if (equal())
            goto L4146C7B0;
        goto L4146C7AD;
    L4146C7AD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7ADu, cpu, fp, flags); /* movaps xmm5, xmm0 */
        fp.copy_field(xmm(5u), 0, xmm(0u), 0, 16);
        goto L4146C7B0;
    L4146C7B0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7B0u, cpu, fp, flags); /* mulss xmm4, xmm3 */
        numeric(0x4146C7B0u, Op::Mulss, 4u, 3u, Kind::XmmRegister);
        goto L4146C7B4;
    L4146C7B4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7B4u, cpu, fp, flags); /* or bl, bh */
        {
            const U result = part(R::Ebx, 8u, 0u) | part(R::Ebx, 8u, 8u);
            set_part(R::Ebx, 8u, 0u, result);
            logical(result, 8u);
        }
        goto L4146C7B6;
    L4146C7B6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7B6u, cpu, fp, flags); /* test bh, bh */
        logical(part(R::Ebx, 8u, 8u) & part(R::Ebx, 8u, 8u), 8u);
        goto L4146C7B8;
    L4146C7B8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7B8u, cpu, fp, flags); /* je 0x4146c7ca */
        if (equal())
            goto L4146C7CA;
        goto L4146C7BA;
    L4146C7BA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7BAu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4206ce10] */
        xmm_load((0x4206CE10u), 0u, 4u, false, false);
        goto L4146C7C2;
    L4146C7C2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7C2u, cpu, fp, flags); /* minss xmm5, xmm0 */
        numeric(0x4146C7C2u, Op::Minss, 5u, 0u, Kind::XmmRegister);
        goto L4146C7C6;
    L4146C7C6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7C6u, cpu, fp, flags); /* mulss xmm4, xmm0 */
        numeric(0x4146C7C6u, Op::Mulss, 4u, 0u, Kind::XmmRegister);
        goto L4146C7CA;
    L4146C7CA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7CAu, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146C7CAu, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146C7CE;
    L4146C7CE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7CEu, cpu, fp, flags); /* test bl, bl */
        logical(part(R::Ebx, 8u, 0u) & part(R::Ebx, 8u, 0u), 8u);
        goto L4146C7D0;
    L4146C7D0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7D0u, cpu, fp, flags); /* jne 0x4146c8e4 */
        if (!equal())
            goto L4146C8E4;
        goto L4146C7D6;
    L4146C7D6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7D6u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x24], eax */
        store((g(R::Ebp) + 0xFFFFFFDCu), g(R::Eax), 4u, true);
        goto L4146C7D9;
    L4146C7D9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7D9u, cpu, fp,
                                        flags); /* mov esi, dword ptr [edi + 0x108] */
        set(R::Esi, load((g(R::Edi) + 0x108u), 4u, false));
        goto L4146C7DF;
    L4146C7DF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7DFu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x42500884] */
        set(R::Eax, load((0x42500884u), 4u, false));
        goto L4146C7E4;
    L4146C7E4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7E4u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146C7EA;
    L4146C7EA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7EAu, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146C7EAu));
        goto L4146C7F1;
    L4146C7F1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7F1u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146C7F4;
    L4146C7F4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7F4u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146C7FA;
    L4146C7FA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C7FAu, cpu, fp, flags); /* jg 0x4146d971 */
        if (greater())
            goto L4146D971;
        goto L4146C800;
    L4146C800:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C800u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x42500850] */
        set(R::Eax, load((0x42500850u), 4u, false));
        goto L4146C805;
    L4146C805:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C805u, cpu, fp, flags); /* cmp byte ptr [eax + esi], 0 */
        {
            const U a = load((g(R::Eax) + g(R::Esi)), 1u, false), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146C809;
    L4146C809:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C809u, cpu, fp, flags); /* jne 0x4146c893 */
        if (!equal())
            goto L4146C893;
        goto L4146C80F;
    L4146C80F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C80Fu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0xd0], xmm5 */
        xmm_store((g(R::Ebp) + 0xFFFFFF30u), 5u, 4u, true, false);
        goto L4146C817;
    L4146C817:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C817u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x38], xmm4 */
        xmm_store((g(R::Ebp) + 0xFFFFFFC8u), 4u, 4u, true, false);
        goto L4146C81C;
    L4146C81C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C81Cu, cpu, fp,
                                        flags); /* mov esi, dword ptr [edi + 0x108] */
        set(R::Esi, load((g(R::Edi) + 0x108u), 4u, false));
        goto L4146C822;
    L4146C822:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C822u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x425007f4] */
        set(R::Eax, load((0x425007F4u), 4u, false));
        goto L4146C827;
    L4146C827:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C827u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146C82D;
    L4146C82D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C82Du, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146C82Du));
        goto L4146C834;
    L4146C834:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C834u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146C837;
    L4146C837:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C837u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146C83D;
    L4146C83D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C83Du, cpu, fp, flags); /* jg 0x4146db1b */
        if (greater())
            goto L4146DB1B;
        goto L4146C843;
    L4146C843:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C843u, cpu, fp,
                                        flags); /* add esi, dword ptr [0x424fdd60] */
        {
            const U a = g(R::Esi), b = load((0x424FDD60u), 4u, false), result = a + b;
            set(R::Esi, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146C849;
    L4146C849:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C849u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 0xffffffff */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0xFFFFFFFFu, 4u, true);
        goto L4146C850;
    L4146C850:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C850u, cpu, fp, flags); /* mov ecx, esi */
        cpu.reg(R::Ecx) = cpu.reg(R::Esi);
        goto L4146C852;
    L4146C852:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C852u, cpu, fp, flags); /* call 0x413130e0 */
        child(Child::EntityHandle, 0x4146C852u);
        goto L4146C857;
    L4146C857:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C857u, cpu, fp, flags); /* test eax, eax */
        logical(g(R::Eax) & g(R::Eax), 32u);
        goto L4146C859;
    L4146C859:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C859u, cpu, fp, flags); /* setne al */
        set_part(R::Eax, 8u, 0u, U(!equal()));
        goto L4146C85C;
    L4146C85C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C85Cu, cpu, fp, flags); /* or al, byte ptr [ebp - 0x24] */
        {
            const U result = part(R::Eax, 8u, 0u) | load((g(R::Ebp) + 0xFFFFFFDCu), 1u, true);
            set_part(R::Eax, 8u, 0u, result);
            logical(result, 8u);
        }
        goto L4146C85F;
    L4146C85F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C85Fu, cpu, fp, flags); /* je 0x4146c877 */
        if (equal())
            goto L4146C877;
        goto L4146C861;
    L4146C861:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C861u, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 2u, 16u, true, false);
        goto L4146C868;
    L4146C868:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C868u, cpu, fp,
                                        flags); /* movss xmm4, dword ptr [ebp - 0x38] */
        xmm_load((g(R::Ebp) + 0xFFFFFFC8u), 4u, 4u, true, false);
        goto L4146C86D;
    L4146C86D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C86Du, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [ebp - 0xd0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF30u), 5u, 4u, true, false);
        goto L4146C875;
    L4146C875:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C875u, cpu, fp, flags); /* jmp 0x4146c893 */
        goto L4146C893;
    L4146C877:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C877u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [ebp - 0xd0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF30u), 5u, 4u, true, false);
        goto L4146C87F;
    L4146C87F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C87Fu, cpu, fp,
                                        flags); /* mulss xmm5, dword ptr [0x4206ce04] */
        numeric(0x4146C87Fu, Op::Mulss, 5u, 0u, Kind::CapturedMemory, (0x4206CE04u), 4u, false);
        goto L4146C887;
    L4146C887:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C887u, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 2u, 16u, true, false);
        goto L4146C88E;
    L4146C88E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C88Eu, cpu, fp,
                                        flags); /* movss xmm4, dword ptr [ebp - 0x38] */
        xmm_load((g(R::Ebp) + 0xFFFFFFC8u), 4u, 4u, true, false);
        goto L4146C893;
    L4146C893:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C893u, cpu, fp,
                                        flags); /* maxss xmm2, dword ptr [0x4205a5c4] */
        numeric(0x4146C893u, Op::Maxss, 2u, 0u, Kind::CapturedMemory, (0x4205A5C4u), 4u, false);
        goto L4146C89B;
    L4146C89B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C89Bu, cpu, fp,
                                        flags); /* mulss xmm4, dword ptr [0x4206ce04] */
        numeric(0x4146C89Bu, Op::Mulss, 4u, 0u, Kind::CapturedMemory, (0x4206CE04u), 4u, false);
        goto L4146C8A3;
    L4146C8A3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8A3u, cpu, fp,
                                        flags); /* addss xmm4, dword ptr [0x4206ce14] */
        numeric(0x4146C8A3u, Op::Addss, 4u, 0u, Kind::CapturedMemory, (0x4206CE14u), 4u, false);
        goto L4146C8AB;
    L4146C8AB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8ABu, cpu, fp, flags); /* ucomiss xmm2, xmm4 */
        numeric(0x4146C8ABu, Op::Ucomiss, 2u, 4u, Kind::XmmRegister);
        goto L4146C8AE;
    L4146C8AE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8AEu, cpu, fp, flags); /* jbe 0x4146c8e4 */
        if (below_equal())
            goto L4146C8E4;
        goto L4146C8B0;
    L4146C8B0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8B0u, cpu, fp, flags); /* subss xmm2, xmm4 */
        numeric(0x4146C8B0u, Op::Subss, 2u, 4u, Kind::XmmRegister);
        goto L4146C8B4;
    L4146C8B4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8B4u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146C8B7;
    L4146C8B7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8B7u, cpu, fp, flags); /* maxss xmm2, xmm0 */
        numeric(0x4146C8B7u, Op::Maxss, 2u, 0u, Kind::XmmRegister);
        goto L4146C8BB;
    L4146C8BB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8BBu, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [0x4206ce18] */
        numeric(0x4146C8BBu, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (0x4206CE18u), 4u, false);
        goto L4146C8C3;
    L4146C8C3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8C3u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 1u, 4u, false, false);
        goto L4146C8CB;
    L4146C8CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8CBu, cpu, fp, flags); /* addss xmm2, xmm1 */
        numeric(0x4146C8CBu, Op::Addss, 2u, 1u, Kind::XmmRegister);
        goto L4146C8CF;
    L4146C8CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8CFu, cpu, fp, flags); /* maxss xmm2, xmm0 */
        numeric(0x4146C8CFu, Op::Maxss, 2u, 0u, Kind::XmmRegister);
        goto L4146C8D3;
    L4146C8D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8D3u, cpu, fp, flags); /* minss xmm2, xmm1 */
        numeric(0x4146C8D3u, Op::Minss, 2u, 1u, Kind::XmmRegister);
        goto L4146C8D7;
    L4146C8D7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8D7u, cpu, fp,
                                        flags); /* movups xmm0, xmmword ptr [ebp - 0x164] */
        xmm_load((g(R::Ebp) + 0xFFFFFE9Cu), 0u, 16u, true, false);
        goto L4146C8DE;
    L4146C8DE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8DEu, cpu, fp, flags); /* mulss xmm0, xmm2 */
        numeric(0x4146C8DEu, Op::Mulss, 0u, 2u, Kind::XmmRegister);
        goto L4146C8E2;
    L4146C8E2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8E2u, cpu, fp, flags); /* jmp 0x4146c8eb */
        goto L4146C8EB;
    L4146C8E4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8E4u, cpu, fp,
                                        flags); /* movups xmm0, xmmword ptr [ebp - 0x164] */
        xmm_load((g(R::Ebp) + 0xFFFFFE9Cu), 0u, 16u, true, false);
        goto L4146C8EB;
    L4146C8EB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8EBu, cpu, fp, flags); /* mulss xmm5, xmm0 */
        numeric(0x4146C8EBu, Op::Mulss, 5u, 0u, Kind::XmmRegister);
        goto L4146C8EF;
    L4146C8EF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8EFu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146C8F4;
    L4146C8F4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8F4u, cpu, fp,
                                        flags); /* mulss xmm5, dword ptr [eax + 0x20] */
        numeric(0x4146C8F4u, Op::Mulss, 5u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146C8F9;
    L4146C8F9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C8F9u, cpu, fp,
                                        flags); /* mulss xmm5, dword ptr [edi + 0xa0] */
        numeric(0x4146C8F9u, Op::Mulss, 5u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0xA0u), 4u, false);
        goto L4146C901;
    L4146C901:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C901u, cpu, fp,
                                        flags); /* movups xmm1, xmmword ptr [ebp - 0x174] */
        xmm_load((g(R::Ebp) + 0xFFFFFE8Cu), 1u, 16u, true, false);
        goto L4146C908;
    L4146C908:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C908u, cpu, fp, flags); /* minss xmm1, xmm5 */
        numeric(0x4146C908u, Op::Minss, 1u, 5u, Kind::XmmRegister);
        goto L4146C90C;
    L4146C90C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C90Cu, cpu, fp, flags); /* shufps xmm1, xmm1, 0 */
        shuffle(1u, 1u, 0x0u, false);
        goto L4146C910;
    L4146C910:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C910u, cpu, fp,
                                        flags); /* movups xmm0, xmmword ptr [ebp - 0xc0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF40u), 0u, 16u, true, false);
        goto L4146C917;
    L4146C917:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C917u, cpu, fp, flags); /* mulps xmm1, xmm0 */
        numeric(0x4146C917u, Op::Mulps, 1u, 0u, Kind::XmmRegister);
        goto L4146C91A;
    L4146C91A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C91Au, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 0u, 8u, false, false);
        goto L4146C91F;
    L4146C91F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C91Fu, cpu, fp, flags); /* addps xmm0, xmm1 */
        numeric(0x4146C91Fu, Op::Addps, 0u, 1u, Kind::XmmRegister);
        goto L4146C922;
    L4146C922:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C922u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm0 */
        xmm_store((g(R::Edi) + 0x24u), 0u, 8u, false, false);
        goto L4146C926;
    L4146C926:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C926u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 0x84] */
        xmm_load((g(R::Edi) + 0x84u), 1u, 4u, false, false);
        goto L4146C92E;
    L4146C92E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C92Eu, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x2c], 0 */
        store((g(R::Edi) + 0x2Cu), 0x0u, 4u, false);
        goto L4146C935;
    L4146C935:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C935u, cpu, fp, flags); /* movaps xmm2, xmm0 */
        fp.copy_field(xmm(2u), 0, xmm(0u), 0, 16);
        goto L4146C938;
    L4146C938:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C938u, cpu, fp, flags); /* mulps xmm2, xmm0 */
        numeric(0x4146C938u, Op::Mulps, 2u, 0u, Kind::XmmRegister);
        goto L4146C93B;
    L4146C93B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C93Bu, cpu, fp, flags); /* movaps xmm3, xmm2 */
        fp.copy_field(xmm(3u), 0, xmm(2u), 0, 16);
        goto L4146C93E;
    L4146C93E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C93Eu, cpu, fp, flags); /* shufps xmm3, xmm2, 0x55 */
        shuffle(3u, 2u, 0x55u, false);
        goto L4146C942;
    L4146C942:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C942u, cpu, fp, flags); /* addss xmm3, xmm2 */
        numeric(0x4146C942u, Op::Addss, 3u, 2u, Kind::XmmRegister);
        goto L4146C946;
    L4146C946:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C946u, cpu, fp, flags); /* xorps xmm2, xmm2 */
        bit_register(2u, 2u, Bits::Xor);
        goto L4146C949;
    L4146C949:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C949u, cpu, fp, flags); /* sqrtss xmm2, xmm3 */
        numeric(0x4146C949u, Op::Sqrtss, 2u, 3u, Kind::XmmRegister);
        goto L4146C94D;
    L4146C94D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C94Du, cpu, fp, flags); /* ucomiss xmm2, xmm1 */
        numeric(0x4146C94Du, Op::Ucomiss, 2u, 1u, Kind::XmmRegister);
        goto L4146C950;
    L4146C950:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C950u, cpu, fp, flags); /* jbe 0x4146c97d */
        if (below_equal())
            goto L4146C97D;
        goto L4146C952;
    L4146C952:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C952u, cpu, fp, flags); /* divss xmm1, xmm2 */
        numeric(0x4146C952u, Op::Divss, 1u, 2u, Kind::XmmRegister);
        goto L4146C956;
    L4146C956:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C956u, cpu, fp, flags); /* shufps xmm1, xmm1, 0 */
        shuffle(1u, 1u, 0x0u, false);
        goto L4146C95A;
    L4146C95A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C95Au, cpu, fp, flags); /* mulps xmm0, xmm1 */
        numeric(0x4146C95Au, Op::Mulps, 0u, 1u, Kind::XmmRegister);
        goto L4146C95D;
    L4146C95D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C95Du, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm0 */
        xmm_store((g(R::Edi) + 0x24u), 0u, 8u, false, false);
        goto L4146C961;
    L4146C961:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C961u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x2c], 0 */
        store((g(R::Edi) + 0x2Cu), 0x0u, 4u, false);
        goto L4146C968;
    L4146C968:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C968u, cpu, fp, flags); /* movaps xmm1, xmm0 */
        fp.copy_field(xmm(1u), 0, xmm(0u), 0, 16);
        goto L4146C96B;
    L4146C96B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C96Bu, cpu, fp, flags); /* mulps xmm1, xmm0 */
        numeric(0x4146C96Bu, Op::Mulps, 1u, 0u, Kind::XmmRegister);
        goto L4146C96E;
    L4146C96E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C96Eu, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146C971;
    L4146C971:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C971u, cpu, fp, flags); /* shufps xmm2, xmm1, 0x55 */
        shuffle(2u, 1u, 0x55u, false);
        goto L4146C975;
    L4146C975:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C975u, cpu, fp, flags); /* addss xmm2, xmm1 */
        numeric(0x4146C975u, Op::Addss, 2u, 1u, Kind::XmmRegister);
        goto L4146C979;
    L4146C979:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C979u, cpu, fp, flags); /* sqrtss xmm2, xmm2 */
        numeric(0x4146C979u, Op::Sqrtss, 2u, 2u, Kind::XmmRegister);
        goto L4146C97D;
    L4146C97D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C97Du, cpu, fp,
                                        flags); /* ucomiss xmm2, dword ptr [0x4205a554] */
        numeric(0x4146C97Du, Op::Ucomiss, 2u, 0u, Kind::CapturedMemory, (0x4205A554u), 4u, false);
        goto L4146C984;
    L4146C984:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C984u, cpu, fp, flags); /* jae 0x4146cb4d */
        if (!below())
            goto L4146CB4D;
        goto L4146C98A;
    L4146C98A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C98Au, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146C98D;
    L4146C98D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C98Du, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm0 */
        xmm_store((g(R::Edi) + 0x24u), 0u, 8u, false, false);
        goto L4146C991;
    L4146C991:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C991u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x2c], 0 */
        store((g(R::Edi) + 0x2Cu), 0x0u, 4u, false);
        goto L4146C998;
    L4146C998:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C998u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 0xffffffff */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0xFFFFFFFFu, 4u, true);
        goto L4146C99F;
    L4146C99F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C99Fu, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146C9A2;
    L4146C9A2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9A2u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x90], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF70u), 0u, 16u, true, false);
        goto L4146C9A9;
    L4146C9A9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9A9u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xa0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF60u), 0u, 16u, true, false);
        goto L4146C9B0;
    L4146C9B0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9B0u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x80], 0 */
        store((g(R::Ebp) + 0xFFFFFF80u), 0x0u, 4u, true);
        goto L4146C9B7;
    L4146C9B7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9B7u, cpu, fp,
                                        flags); /* movaps xmm1, xmmword ptr [0x4205a5d0] */
        xmm_load((0x4205A5D0u), 1u, 16u, false, true);
        goto L4146C9BE;
    L4146C9BE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9BEu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x74], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 16u, true, false);
        goto L4146C9C2;
    L4146C9C2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9C2u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x5c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFA4u), 0u, 16u, true, false);
        goto L4146C9C6;
    L4146C9C6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9C6u, cpu, fp, flags); /* mov eax, 0x27ee4b43 */
        set(R::Eax, 0x27EE4B43u);
        goto L4146C9CB;
    L4146C9CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9CBu, cpu, fp, flags); /* ror edx, 0x20 */
        rotate(R::Edx, 0x20u, false);
        goto L4146C9CE;
    L4146C9CE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9CEu, cpu, fp, flags); /* xor eax, 0x1d346bcb */
        {
            const U result = g(R::Eax) ^ 0x1D346BCBu;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146C9D3;
    L4146C9D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9D3u, cpu, fp, flags); /* ror eax, 0xa */
        rotate(R::Eax, 0xAu, false);
        goto L4146C9D6;
    L4146C9D6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9D6u, cpu, fp, flags); /* ror eax, 0x1b */
        rotate(R::Eax, 0x1Bu, false);
        goto L4146C9D9;
    L4146C9D9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9D9u, cpu, fp, flags); /* sub eax, 0x3fd590f9 */
        {
            const U a = g(R::Eax), b = 0x3FD590F9u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146C9DE;
    L4146C9DE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9DEu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146C9DF;
    L4146C9DF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9DFu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 8] */
        xmm_load((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146C9E4;
    L4146C9E4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9E4u, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [0x4205a584] */
        numeric(0x4146C9E4u, Op::Addss, 0u, 0u, Kind::CapturedMemory, (0x4205A584u), 4u, false);
        goto L4146C9EC;
    L4146C9EC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9ECu, cpu, fp, flags); /* movsd xmm1, qword ptr [edi] */
        xmm_load((g(R::Edi)), 1u, 8u, false, false);
        goto L4146C9F0;
    L4146C9F0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9F0u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x154], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFEACu), 1u, 8u, true, false);
        goto L4146C9F8;
    L4146C9F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146C9F8u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x14c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEB4u), 0u, 4u, true, false);
        goto L4146CA00;
    L4146CA00:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA00u, cpu, fp, flags); /* lea edx, [ebp - 0xa0] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFF60u));
        goto L4146CA06;
    L4146CA06:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA06u, cpu, fp, flags); /* lea esi, [ebp - 0x154] */
        set(R::Esi, (g(R::Ebp) + 0xFFFFFEACu));
        goto L4146CA0C;
    L4146CA0C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA0Cu, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146CA0E;
    L4146CA0E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA0Eu, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146CA0F;
    L4146CA0F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA0Fu, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CA10;
    L4146CA10:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA10u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146CA11;
    L4146CA11:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA11u, cpu, fp, flags); /* push edi */
        cpu.push_word(g(R::Edi));
        goto L4146CA12;
    L4146CA12:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA12u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146CA12u);
        goto L4146CA17;
    L4146CA17:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA17u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 1u, 4u, false, false);
        goto L4146CA1F;
    L4146CA1F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA1Fu, cpu, fp,
                                        flags); /* ucomiss xmm1, dword ptr [ebp - 0x74] */
        numeric(0x4146CA1Fu, Op::Ucomiss, 1u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF8Cu), 4u,
                true);
        goto L4146CA23;
    L4146CA23:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA23u, cpu, fp, flags); /* ja 0x4146ca31 */
        if (above())
            goto L4146CA31;
        goto L4146CA25;
    L4146CA25:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA25u, cpu, fp, flags); /* cmp byte ptr [ebp - 0x6a], 0 */
        {
            const U a = load((g(R::Ebp) + 0xFFFFFF96u), 1u, true), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146CA29;
    L4146CA29:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA29u, cpu, fp, flags); /* jne 0x4146ca31 */
        if (!equal())
            goto L4146CA31;
        goto L4146CA2B;
    L4146CA2B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA2Bu, cpu, fp, flags); /* cmp byte ptr [ebp - 0x69], 0 */
        {
            const U a = load((g(R::Ebp) + 0xFFFFFF97u), 1u, true), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146CA2F;
    L4146CA2F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA2Fu, cpu, fp, flags); /* je 0x4146ca3c */
        if (equal())
            goto L4146CA3C;
        goto L4146CA31;
    L4146CA31:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA31u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 0u, 4u, true, false);
        goto L4146CA36;
    L4146CA36:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA36u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [edi + 0x40] */
        numeric(0x4146CA36u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x40u), 4u, false);
        goto L4146CA3A;
    L4146CA3A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA3Au, cpu, fp, flags); /* jae 0x4146ca88 */
        if (!below())
            goto L4146CA88;
        goto L4146CA3C;
    L4146CA3C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA3Cu, cpu, fp,
                                        flags); /* and byte ptr [edi + 0x78], 0xfe */
        {
            const U result = load((g(R::Edi) + 0x78u), 1u, false) & 0xFEu;
            store((g(R::Edi) + 0x78u), result, 1u, false);
            logical(result, 8u);
        }
        goto L4146CA40;
    L4146CA40:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA40u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146CA45;
    L4146CA45:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA45u, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146CA48;
    L4146CA48:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA48u, cpu, fp, flags); /* ucomiss xmm1, xmm0 */
        numeric(0x4146CA48u, Op::Ucomiss, 1u, 0u, Kind::XmmRegister);
        goto L4146CA4B;
    L4146CA4B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA4Bu, cpu, fp, flags); /* jae 0x4146ca60 */
        if (!below())
            goto L4146CA60;
        goto L4146CA4D;
    L4146CA4D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA4Du, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [0x4207744c] */
        numeric(0x4146CA4Du, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (0x4207744Cu), 4u, false);
        goto L4146CA54;
    L4146CA54:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA54u, cpu, fp, flags); /* ja 0x4146ca60 */
        if (above())
            goto L4146CA60;
        goto L4146CA56;
    L4146CA56:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA56u, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0xa0], 0x3e800000 */
        store((g(R::Edi) + 0xA0u), 0x3E800000u, 4u, false);
        goto L4146CA60;
    L4146CA60:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA60u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146CA65;
    L4146CA65:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA65u, cpu, fp,
                                        flags); /* subss xmm0, dword ptr [edi + 0x7c] */
        numeric(0x4146CA65u, Op::Subss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x7Cu), 4u, false);
        goto L4146CA6A;
    L4146CA6A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA6Au, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146CA6F;
    L4146CA6F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA6Fu, cpu, fp, flags); /* inc dword ptr [edi + 0x74] */
        {
            const U a = load((g(R::Edi) + 0x74u), 4u, false), result = a + 1;
            store((g(R::Edi) + 0x74u), result, 4u, false);
            arithmetic(a, 1, result, true, 32u, All & ~CF);
        }
        goto L4146CA72;
    L4146CA72:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA72u, cpu, fp,
                                        flags); /* mov eax, dword ptr [ebp - 0x18] */
        set(R::Eax, load((g(R::Ebp) + 0xFFFFFFE8u), 4u, true));
        goto L4146CA75;
    L4146CA75:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA75u, cpu, fp, flags); /* mov dword ptr fs:[0], eax */
        cpu.define_exception_chain_head(g(R::Eax));
        goto L4146CA7B;
    L4146CA7B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA7Bu, cpu, fp, flags); /* add esp, 0x180 */
        {
            const U a = g(R::Esp), b = 0x180u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146CA81;
    L4146CA81:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA81u, cpu, fp, flags); /* pop esi */
        set(R::Esi, cpu.pop_word());
        goto L4146CA82;
    L4146CA82:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA82u, cpu, fp, flags); /* pop edi */
        set(R::Edi, cpu.pop_word());
        goto L4146CA83;
    L4146CA83:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA83u, cpu, fp, flags); /* pop ebx */
        set(R::Ebx, cpu.pop_word());
        goto L4146CA84;
    L4146CA84:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA84u, cpu, fp, flags); /* pop ebp */
        set(R::Ebp, cpu.pop_word());
        goto L4146CA85;
    L4146CA85:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA85u, cpu, fp, flags); /* ret 4 */
        cpu.return_from_closed(parent.return_eip, 4);
        return;
    L4146CA88:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA88u, cpu, fp,
                                        flags); /* test byte ptr [ebp - 0xf0], 1 */
        logical(load((g(R::Ebp) + 0xFFFFFF10u), 1u, true) & 0x1u, 8u);
        goto L4146CA8F;
    L4146CA8F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA8Fu, cpu, fp, flags); /* jne 0x4146cd08 */
        if (!equal())
            goto L4146CD08;
        goto L4146CA95;
    L4146CA95:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA95u, cpu, fp, flags); /* mov eax, 0xbbe4883e */
        set(R::Eax, c.operands.instruction_operand_word(0x4146CA96u));
        goto L4146CA9A;
    L4146CA9A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA9Au, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CA9B;
    L4146CA9B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA9Bu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CA9C;
    L4146CA9C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA9Cu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CA9D;
    L4146CA9D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA9Du, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CA9E;
    L4146CA9E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA9Eu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CA9F;
    L4146CA9F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CA9Fu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA0;
    L4146CAA0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA0u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA1;
    L4146CAA1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA1u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA2;
    L4146CAA2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA2u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA3;
    L4146CAA3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA3u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA4;
    L4146CAA4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA4u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA5;
    L4146CAA5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA5u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA6;
    L4146CAA6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA6u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA7;
    L4146CAA7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA7u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA8;
    L4146CAA8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA8u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAA9;
    L4146CAA9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAA9u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAAA;
    L4146CAAA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAAAu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAAB;
    L4146CAAB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAABu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAAC;
    L4146CAAC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAACu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAAD;
    L4146CAAD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAADu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAAE;
    L4146CAAE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAAEu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAAF;
    L4146CAAF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAAFu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAB0;
    L4146CAB0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAB0u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAB1;
    L4146CAB1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAB1u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAB2;
    L4146CAB2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAB2u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAB3;
    L4146CAB3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAB3u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAB4;
    L4146CAB4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAB4u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAB5;
    L4146CAB5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAB5u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAB6;
    L4146CAB6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAB6u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAB7;
    L4146CAB7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAB7u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CAB8;
    L4146CAB8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAB8u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x154], eax */
        store((g(R::Ebp) + 0xFFFFFEACu), g(R::Eax), 4u, true);
        goto L4146CABE;
    L4146CABE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CABEu, cpu, fp,
                                        flags); /* mov ecx, dword ptr [ebp - 0x154] */
        set(R::Ecx, load((g(R::Ebp) + 0xFFFFFEACu), 4u, true));
        goto L4146CAC4;
    L4146CAC4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAC4u, cpu, fp, flags); /* lea eax, [edi + 0xa0] */
        set(R::Eax, (g(R::Edi) + 0xA0u));
        goto L4146CACA;
    L4146CACA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CACAu, cpu, fp,
                                        flags); /* movsx edx, word ptr [ebp - 0x60] */
        set(R::Edx, std::bit_cast<U>(std::int32_t(std::bit_cast<std::int16_t>(
                        std::uint16_t(load((g(R::Ebp) + 0xFFFFFFA0u), 2u, true))))));
        goto L4146CACE;
    L4146CACE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CACEu, cpu, fp, flags); /* mov esi, dword ptr [ecx] */
        set(R::Esi, load((g(R::Ecx)), 4u, false));
        goto L4146CAD0;
    L4146CAD0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAD0u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146CAD2;
    L4146CAD2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAD2u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CAD3;
    L4146CAD3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAD3u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146CAD5;
    L4146CAD5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAD5u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146CAD7;
    L4146CAD7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAD7u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146CAD8;
    L4146CAD8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAD8u, cpu, fp, flags); /* call dword ptr [esi + 0x10] */
        {
            const U table = g(R::Esi), target = load((g(R::Esi) + 0x10u), 4, false);
            primitive(Algorithm::Surface, 0x4146CAD8u, 3u, table, target);
        }
        goto L4146CADB;
    L4146CADB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CADBu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0xa0] */
        xmm_load((g(R::Edi) + 0xA0u), 0u, 4u, false, false);
        goto L4146CAE3;
    L4146CAE3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAE3u, cpu, fp,
                                        flags); /* mulss xmm0, dword ptr [0x4206db5c] */
        numeric(0x4146CAE3u, Op::Mulss, 0u, 0u, Kind::CapturedMemory, (0x4206DB5Cu), 4u, false);
        goto L4146CAEB;
    L4146CAEB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAEBu, cpu, fp,
                                        flags); /* minss xmm0, dword ptr [0x4205a554] */
        numeric(0x4146CAEBu, Op::Minss, 0u, 0u, Kind::CapturedMemory, (0x4205A554u), 4u, false);
        goto L4146CAF3;
    L4146CAF3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAF3u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0xa0], xmm0 */
        xmm_store((g(R::Edi) + 0xA0u), 0u, 4u, false, false);
        goto L4146CAFB;
    L4146CAFB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAFBu, cpu, fp, flags); /* or byte ptr [edi + 0x78], 1 */
        {
            const U result = load((g(R::Edi) + 0x78u), 1u, false) | 0x1u;
            store((g(R::Edi) + 0x78u), result, 1u, false);
            logical(result, 8u);
        }
        goto L4146CAFF;
    L4146CAFF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CAFFu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x5c] */
        xmm_load((g(R::Edi) + 0x5Cu), 0u, 4u, false, false);
        goto L4146CB04;
    L4146CB04:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB04u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 0x9c] */
        xmm_load((g(R::Edi) + 0x9Cu), 1u, 4u, false, false);
        goto L4146CB0C;
    L4146CB0C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB0Cu, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [ebp - 0x100] */
        xmm_load((g(R::Ebp) + 0xFFFFFF00u), 2u, 4u, true, false);
        goto L4146CB14;
    L4146CB14:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB14u, cpu, fp,
                                        flags); /* mulss xmm2, dword ptr [edi + 0x54] */
        numeric(0x4146CB14u, Op::Mulss, 2u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x54u), 4u, false);
        goto L4146CB19;
    L4146CB19:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB19u, cpu, fp, flags); /* subss xmm1, xmm2 */
        numeric(0x4146CB19u, Op::Subss, 1u, 2u, Kind::XmmRegister);
        goto L4146CB1D;
    L4146CB1D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB1Du, cpu, fp, flags); /* xorps xmm2, xmm2 */
        bit_register(2u, 2u, Bits::Xor);
        goto L4146CB20;
    L4146CB20:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB20u, cpu, fp, flags); /* maxss xmm2, xmm1 */
        numeric(0x4146CB20u, Op::Maxss, 2u, 1u, Kind::XmmRegister);
        goto L4146CB24;
    L4146CB24:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB24u, cpu, fp, flags); /* movaps xmm3, xmm0 */
        fp.copy_field(xmm(3u), 0, xmm(0u), 0, 16);
        goto L4146CB27;
    L4146CB27:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB27u, cpu, fp, flags); /* cmpltss xmm3, xmm1 */
        numeric(0x4146CB27u, Op::CmpLtSs, 3u, 1u, Kind::XmmRegister);
        goto L4146CB2C;
    L4146CB2C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB2Cu, cpu, fp, flags); /* movaps xmm1, xmm3 */
        fp.copy_field(xmm(1u), 0, xmm(3u), 0, 16);
        goto L4146CB2F;
    L4146CB2F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB2Fu, cpu, fp, flags); /* andnps xmm1, xmm2 */
        bit_register(1u, 2u, Bits::AndNot);
        goto L4146CB32;
    L4146CB32:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB32u, cpu, fp, flags); /* andps xmm3, xmm0 */
        bit_register(3u, 0u, Bits::And);
        goto L4146CB35;
    L4146CB35:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB35u, cpu, fp, flags); /* orps xmm3, xmm1 */
        bit_register(3u, 1u, Bits::Or);
        goto L4146CB38;
    L4146CB38:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB38u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 1u, 4u, false, false);
        goto L4146CB40;
    L4146CB40:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB40u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x9c], xmm3 */
        xmm_store((g(R::Edi) + 0x9Cu), 3u, 4u, false, false);
        goto L4146CB48;
    L4146CB48:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB48u, cpu, fp, flags); /* jmp 0x4146cd0c */
        goto L4146CD0C;
    L4146CB4D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB4Du, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146CB52;
    L4146CB52:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB52u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 8] */
        xmm_load((g(R::Edi) + 0x8u), 1u, 4u, false, false);
        goto L4146CB57;
    L4146CB57:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB57u, cpu, fp, flags); /* movsd xmm2, qword ptr [edi] */
        xmm_load((g(R::Edi)), 2u, 8u, false, false);
        goto L4146CB5B;
    L4146CB5B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB5Bu, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [eax + 0x20] */
        xmm_load((g(R::Eax) + 0x20u), 3u, 4u, false, false);
        goto L4146CB60;
    L4146CB60:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB60u, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146CB63;
    L4146CB63:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB63u, cpu, fp, flags); /* mulps xmm3, xmm0 */
        numeric(0x4146CB63u, Op::Mulps, 3u, 0u, Kind::XmmRegister);
        goto L4146CB66;
    L4146CB66:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB66u, cpu, fp, flags); /* addps xmm3, xmm2 */
        numeric(0x4146CB66u, Op::Addps, 3u, 2u, Kind::XmmRegister);
        goto L4146CB69;
    L4146CB69:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB69u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x180], xmm3 */
        xmm_store((g(R::Ebp) + 0xFFFFFE80u), 3u, 8u, true, false);
        goto L4146CB70;
    L4146CB70:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB70u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x178], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFE88u), 1u, 4u, true, false);
        goto L4146CB78;
    L4146CB78:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB78u, cpu, fp, flags); /* lea esi, [edi + 0xa4] */
        set(R::Esi, (g(R::Edi) + 0xA4u));
        goto L4146CB7E;
    L4146CB7E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB7Eu, cpu, fp, flags); /* mov eax, 0x8bfc2707 */
        set(R::Eax, 0x8BFC2707u);
        goto L4146CB83;
    L4146CB83:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB83u, cpu, fp, flags); /* add eax, 0x1ac938cc */
        {
            const U a = g(R::Eax), b = 0x1AC938CCu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146CB88;
    L4146CB88:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB88u, cpu, fp, flags); /* xor eax, 0x4391fe7d */
        {
            const U result = g(R::Eax) ^ 0x4391FE7Du;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146CB8D;
    L4146CB8D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB8Du, cpu, fp, flags); /* sub eax, 0x2fdba302 */
        {
            const U a = g(R::Eax), b = 0x2FDBA302u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146CB92;
    L4146CB92:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB92u, cpu, fp, flags); /* add eax, 0x4c88415f */
        {
            const U a = g(R::Eax), b = 0x4C88415Fu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146CB97;
    L4146CB97:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB97u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 0xffffffff */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0xFFFFFFFFu, 4u, true);
        goto L4146CB9E;
    L4146CB9E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CB9Eu, cpu, fp, flags); /* lea edx, [ebp - 0x180] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFE80u));
        goto L4146CBA4;
    L4146CBA4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBA4u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146CBA6;
    L4146CBA6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBA6u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146CBA7;
    L4146CBA7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBA7u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CBA8;
    L4146CBA8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBA8u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146CBA9;
    L4146CBA9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBA9u, cpu, fp, flags); /* push edi */
        cpu.push_word(g(R::Edi));
        goto L4146CBAA;
    L4146CBAA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBAAu, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146CBAAu);
        goto L4146CBAF;
    L4146CBAF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBAFu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 0u, 4u, false, false);
        goto L4146CBB7;
    L4146CBB7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBB7u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [edi + 0xd0] */
        numeric(0x4146CBB7u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0xD0u), 4u, false);
        goto L4146CBBE;
    L4146CBBE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBBEu, cpu, fp, flags); /* jne 0x4146cd56 */
        if (!equal())
            goto L4146CD56;
        goto L4146CBC4;
    L4146CBC4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBC4u, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [edi + 0xb0] */
        xmm_load((g(R::Edi) + 0xB0u), 0u, 8u, false, false);
        goto L4146CBCC;
    L4146CBCC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBCCu, cpu, fp, flags); /* movsd qword ptr [edi], xmm0 */
        xmm_store((g(R::Edi)), 0u, 8u, false, false);
        goto L4146CBD0;
    L4146CBD0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBD0u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0xb8] */
        xmm_load((g(R::Edi) + 0xB8u), 0u, 4u, false, false);
        goto L4146CBD8;
    L4146CBD8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBD8u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 8], xmm0 */
        xmm_store((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146CBDD;
    L4146CBDD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBDDu, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146CBE0;
    L4146CBE0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBE0u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x90], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF70u), 0u, 16u, true, false);
        goto L4146CBE7;
    L4146CBE7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBE7u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xa0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF60u), 0u, 16u, true, false);
        goto L4146CBEE;
    L4146CBEE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBEEu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x80], 0 */
        store((g(R::Ebp) + 0xFFFFFF80u), 0x0u, 4u, true);
        goto L4146CBF5;
    L4146CBF5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBF5u, cpu, fp,
                                        flags); /* movaps xmm1, xmmword ptr [0x4205a5d0] */
        xmm_load((0x4205A5D0u), 1u, 16u, false, true);
        goto L4146CBFC;
    L4146CBFC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CBFCu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x74], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 16u, true, false);
        goto L4146CC00;
    L4146CC00:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC00u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x5c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFA4u), 0u, 16u, true, false);
        goto L4146CC04;
    L4146CC04:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC04u, cpu, fp, flags); /* mov eax, dword ptr [edi + 8] */
        set(R::Eax, load((g(R::Edi) + 0x8u), 4u, false));
        goto L4146CC07;
    L4146CC07:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC07u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x14c], eax */
        store((g(R::Ebp) + 0xFFFFFEB4u), g(R::Eax), 4u, true);
        goto L4146CC0D;
    L4146CC0D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC0Du, cpu, fp, flags); /* movsd xmm0, qword ptr [edi] */
        xmm_load((g(R::Edi)), 0u, 8u, false, false);
        goto L4146CC11;
    L4146CC11:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC11u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x154], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEACu), 0u, 8u, true, false);
        goto L4146CC19;
    L4146CC19:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC19u, cpu, fp, flags); /* mov eax, dword ptr [edi + 8] */
        set(R::Eax, load((g(R::Edi) + 0x8u), 4u, false));
        goto L4146CC1C;
    L4146CC1C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC1Cu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x2c], eax */
        store((g(R::Ebp) + 0xFFFFFFD4u), g(R::Eax), 4u, true);
        goto L4146CC1F;
    L4146CC1F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC1Fu, cpu, fp, flags); /* movsd xmm0, qword ptr [edi] */
        xmm_load((g(R::Edi)), 0u, 8u, false, false);
        goto L4146CC23;
    L4146CC23:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC23u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x34], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 0u, 8u, true, false);
        goto L4146CC28;
    L4146CC28:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC28u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x14c] */
        xmm_load((g(R::Ebp) + 0xFFFFFEB4u), 0u, 4u, true, false);
        goto L4146CC30;
    L4146CC30:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC30u, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [0x4205a9f8] */
        numeric(0x4146CC30u, Op::Addss, 0u, 0u, Kind::CapturedMemory, (0x4205A9F8u), 4u, false);
        goto L4146CC38;
    L4146CC38:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC38u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x14c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEB4u), 0u, 4u, true, false);
        goto L4146CC40;
    L4146CC40:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC40u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x2c] */
        xmm_load((g(R::Ebp) + 0xFFFFFFD4u), 0u, 4u, true, false);
        goto L4146CC45;
    L4146CC45:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC45u, cpu, fp,
                                        flags); /* subss xmm0, dword ptr [edi + 0x4c] */
        numeric(0x4146CC45u, Op::Subss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x4Cu), 4u, false);
        goto L4146CC4A;
    L4146CC4A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC4Au, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x2c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFD4u), 0u, 4u, true, false);
        goto L4146CC4F;
    L4146CC4F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC4Fu, cpu, fp, flags); /* mov eax, 0xe21d8e5b */
        set(R::Eax, 0xE21D8E5Bu);
        goto L4146CC54;
    L4146CC54:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC54u, cpu, fp, flags); /* ror edx, 0x20 */
        rotate(R::Edx, 0x20u, false);
        goto L4146CC57;
    L4146CC57:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC57u, cpu, fp, flags); /* add eax, 0x33e67425 */
        {
            const U a = g(R::Eax), b = 0x33E67425u, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146CC5C;
    L4146CC5C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC5Cu, cpu, fp, flags); /* ror esi, 0x20 */
        rotate(R::Esi, 0x20u, false);
        goto L4146CC5F;
    L4146CC5F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC5Fu, cpu, fp, flags); /* ror eax, 0x19 */
        rotate(R::Eax, 0x19u, false);
        goto L4146CC62;
    L4146CC62:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC62u, cpu, fp, flags); /* ror edx, 0x20 */
        rotate(R::Edx, 0x20u, false);
        goto L4146CC65;
    L4146CC65:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC65u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CC66;
    L4146CC66:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC66u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CC67;
    L4146CC67:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC67u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CC68;
    L4146CC68:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC68u, cpu, fp, flags); /* lea esi, [ebp - 0xa0] */
        set(R::Esi, (g(R::Ebp) + 0xFFFFFF60u));
        goto L4146CC6E;
    L4146CC6E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC6Eu, cpu, fp, flags); /* lea edx, [ebp - 0x154] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFEACu));
        goto L4146CC74;
    L4146CC74:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC74u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146CC76;
    L4146CC76:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC76u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146CC77;
    L4146CC77:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC77u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CC78;
    L4146CC78:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC78u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146CC79;
    L4146CC79:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC79u, cpu, fp, flags); /* push edi */
        cpu.push_word(g(R::Edi));
        goto L4146CC7A;
    L4146CC7A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC7Au, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146CC7Au);
        goto L4146CC7F;
    L4146CC7F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC7Fu, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 0u, 8u, true, false);
        goto L4146CC87;
    L4146CC87:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC87u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x154], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEACu), 0u, 8u, true, false);
        goto L4146CC8F;
    L4146CC8F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC8Fu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x8c] */
        xmm_load((g(R::Ebp) + 0xFFFFFF74u), 0u, 4u, true, false);
        goto L4146CC97;
    L4146CC97:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC97u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x14c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEB4u), 0u, 4u, true, false);
        goto L4146CC9F;
    L4146CC9F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CC9Fu, cpu, fp, flags); /* mov eax, 0x9aa53742 */
        set(R::Eax, 0x9AA53742u);
        goto L4146CCA4;
    L4146CCA4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCA4u, cpu, fp, flags); /* rol eax, 1 */
        rotate(R::Eax, 0x1u, true);
        goto L4146CCA7;
    L4146CCA7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCA7u, cpu, fp, flags); /* sub eax, 0x3b513fa9 */
        {
            const U a = g(R::Eax), b = 0x3B513FA9u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146CCAC;
    L4146CCAC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCACu, cpu, fp, flags); /* ror edx, 0x20 */
        rotate(R::Edx, 0x20u, false);
        goto L4146CCAF;
    L4146CCAF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCAFu, cpu, fp, flags); /* rol eax, 0xe */
        rotate(R::Eax, 0xEu, true);
        goto L4146CCB2;
    L4146CCB2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCB2u, cpu, fp, flags); /* xor eax, 0x49b67e75 */
        {
            const U result = g(R::Eax) ^ 0x49B67E75u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146CCB7;
    L4146CCB7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCB7u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CCB8;
    L4146CCB8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCB8u, cpu, fp, flags); /* lea edx, [ebp - 0x34] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146CCBB;
    L4146CCBB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCBBu, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146CCBD;
    L4146CCBD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCBDu, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146CCBE;
    L4146CCBE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCBEu, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CCBF;
    L4146CCBF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCBFu, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146CCC0;
    L4146CCC0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCC0u, cpu, fp, flags); /* lea eax, [ebp - 0x154] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFEACu));
        goto L4146CCC6;
    L4146CCC6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCC6u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CCC7;
    L4146CCC7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCC7u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146CCC7u);
        goto L4146CCCC;
    L4146CCCC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCCCu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x74] */
        xmm_load((g(R::Ebp) + 0xFFFFFF8Cu), 0u, 4u, true, false);
        goto L4146CCD1;
    L4146CCD1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCD1u, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146CCD4;
    L4146CCD4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCD4u, cpu, fp, flags); /* ucomiss xmm1, xmm0 */
        numeric(0x4146CCD4u, Op::Ucomiss, 1u, 0u, Kind::XmmRegister);
        goto L4146CCD7;
    L4146CCD7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCD7u, cpu, fp, flags); /* jae 0x4146c998 */
        if (!below())
            goto L4146C998;
        goto L4146CCDD;
    L4146CCDD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCDDu, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [0x4205a554] */
        numeric(0x4146CCDDu, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (0x4205A554u), 4u, false);
        goto L4146CCE4;
    L4146CCE4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCE4u, cpu, fp, flags); /* jae 0x4146c998 */
        if (!below())
            goto L4146C998;
        goto L4146CCEA;
    L4146CCEA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCEAu, cpu, fp, flags); /* cmp byte ptr [ebp - 0x69], 0 */
        {
            const U a = load((g(R::Ebp) + 0xFFFFFF97u), 1u, true), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146CCEE;
    L4146CCEE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCEEu, cpu, fp, flags); /* jne 0x4146c998 */
        if (!equal())
            goto L4146C998;
        goto L4146CCF4;
    L4146CCF4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCF4u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 0u, 4u, true, false);
        goto L4146CCF9;
    L4146CCF9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCF9u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [edi + 0x40] */
        numeric(0x4146CCF9u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x40u), 4u, false);
        goto L4146CCFD;
    L4146CCFD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CCFDu, cpu, fp, flags); /* jae 0x4146d6f3 */
        if (!below())
            goto L4146D6F3;
        goto L4146CD03;
    L4146CD03:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD03u, cpu, fp, flags); /* jmp 0x4146c998 */
        goto L4146C998;
    L4146CD08:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD08u, cpu, fp, flags); /* or byte ptr [edi + 0x78], 1 */
        {
            const U result = load((g(R::Edi) + 0x78u), 1u, false) | 0x1u;
            store((g(R::Edi) + 0x78u), result, 1u, false);
            logical(result, 8u);
        }
        goto L4146CD0C;
    L4146CD0C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD0Cu, cpu, fp,
                                        flags); /* mov dword ptr [edi + 0x2c], 0 */
        store((g(R::Edi) + 0x2Cu), 0x0u, 4u, false);
        goto L4146CD13;
    L4146CD13:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD13u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x8c] */
        xmm_load((g(R::Edi) + 0x8Cu), 0u, 4u, false, false);
        goto L4146CD1B;
    L4146CD1B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD1Bu, cpu, fp, flags); /* ucomiss xmm1, xmm0 */
        numeric(0x4146CD1Bu, Op::Ucomiss, 1u, 0u, Kind::XmmRegister);
        goto L4146CD1E;
    L4146CD1E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD1Eu, cpu, fp, flags); /* jbe 0x4146ca6f */
        if (below_equal())
            goto L4146CA6F;
        goto L4146CD24;
    L4146CD24:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD24u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146CD29;
    L4146CD29:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD29u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [eax + 0x20] */
        xmm_load((g(R::Eax) + 0x20u), 1u, 4u, false, false);
        goto L4146CD2E;
    L4146CD2E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD2Eu, cpu, fp,
                                        flags); /* mulss xmm1, dword ptr [0x420709c4] */
        numeric(0x4146CD2Eu, Op::Mulss, 1u, 0u, Kind::CapturedMemory, (0x420709C4u), 4u, false);
        goto L4146CD36;
    L4146CD36:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD36u, cpu, fp, flags); /* addss xmm1, xmm0 */
        numeric(0x4146CD36u, Op::Addss, 1u, 0u, Kind::XmmRegister);
        goto L4146CD3A;
    L4146CD3A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD3Au, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146CD3D;
    L4146CD3D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD3Du, cpu, fp, flags); /* maxss xmm0, xmm1 */
        numeric(0x4146CD3Du, Op::Maxss, 0u, 1u, Kind::XmmRegister);
        goto L4146CD41;
    L4146CD41:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD41u, cpu, fp,
                                        flags); /* minss xmm0, dword ptr [0x4205a554] */
        numeric(0x4146CD41u, Op::Minss, 0u, 0u, Kind::CapturedMemory, (0x4205A554u), 4u, false);
        goto L4146CD49;
    L4146CD49:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD49u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x8c], xmm0 */
        xmm_store((g(R::Edi) + 0x8Cu), 0u, 4u, false, false);
        goto L4146CD51;
    L4146CD51:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD51u, cpu, fp, flags); /* jmp 0x4146ca6f */
        goto L4146CA6F;
    L4146CD56:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD56u, cpu, fp, flags); /* movss xmm3, dword ptr [edi] */
        xmm_load((g(R::Edi)), 3u, 4u, false, false);
        goto L4146CD5A;
    L4146CD5A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD5Au, cpu, fp,
                                        flags); /* movsd xmm2, qword ptr [edi + 4] */
        xmm_load((g(R::Edi) + 0x4u), 2u, 8u, false, false);
        goto L4146CD5F;
    L4146CD5F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD5Fu, cpu, fp,
                                        flags); /* movsd xmm4, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 4u, 8u, false, false);
        goto L4146CD64;
    L4146CD64:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD64u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 5u, 4u, false, false);
        goto L4146CD69;
    L4146CD69:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD69u, cpu, fp, flags); /* movaps xmm0, xmm4 */
        fp.copy_field(xmm(0u), 0, xmm(4u), 0, 16);
        goto L4146CD6C;
    L4146CD6C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD6Cu, cpu, fp, flags); /* mulps xmm0, xmm4 */
        numeric(0x4146CD6Cu, Op::Mulps, 0u, 4u, Kind::XmmRegister);
        goto L4146CD6F;
    L4146CD6F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD6Fu, cpu, fp, flags); /* movaps xmm1, xmm0 */
        fp.copy_field(xmm(1u), 0, xmm(0u), 0, 16);
        goto L4146CD72;
    L4146CD72:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD72u, cpu, fp, flags); /* shufps xmm1, xmm0, 0x55 */
        shuffle(1u, 0u, 0x55u, false);
        goto L4146CD76;
    L4146CD76:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD76u, cpu, fp, flags); /* addss xmm1, xmm0 */
        numeric(0x4146CD76u, Op::Addss, 1u, 0u, Kind::XmmRegister);
        goto L4146CD7A;
    L4146CD7A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD7Au, cpu, fp, flags); /* movaps xmm0, xmm5 */
        fp.copy_field(xmm(0u), 0, xmm(5u), 0, 16);
        goto L4146CD7D;
    L4146CD7D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD7Du, cpu, fp, flags); /* mulss xmm0, xmm5 */
        numeric(0x4146CD7Du, Op::Mulss, 0u, 5u, Kind::XmmRegister);
        goto L4146CD81;
    L4146CD81:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD81u, cpu, fp, flags); /* addss xmm0, xmm1 */
        numeric(0x4146CD81u, Op::Addss, 0u, 1u, Kind::XmmRegister);
        goto L4146CD85;
    L4146CD85:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD85u, cpu, fp, flags); /* sqrtss xmm0, xmm0 */
        numeric(0x4146CD85u, Op::Sqrtss, 0u, 0u, Kind::XmmRegister);
        goto L4146CD89;
    L4146CD89:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD89u, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146CD8C;
    L4146CD8C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD8Cu, cpu, fp, flags); /* ucomiss xmm0, xmm1 */
        numeric(0x4146CD8Cu, Op::Ucomiss, 0u, 1u, Kind::XmmRegister);
        goto L4146CD8F;
    L4146CD8F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD8Fu, cpu, fp, flags); /* movaps xmm0, xmm5 */
        fp.copy_field(xmm(0u), 0, xmm(5u), 0, 16);
        goto L4146CD92;
    L4146CD92:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD92u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x174], xmm3 */
        xmm_store((g(R::Ebp) + 0xFFFFFE8Cu), 3u, 16u, true, false);
        goto L4146CD99;
    L4146CD99:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CD99u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xc0], xmm2 */
        xmm_store((g(R::Ebp) + 0xFFFFFF40u), 2u, 16u, true, false);
        goto L4146CDA0;
    L4146CDA0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDA0u, cpu, fp, flags); /* movaps xmm1, xmm4 */
        fp.copy_field(xmm(1u), 0, xmm(4u), 0, 16);
        goto L4146CDA3;
    L4146CDA3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDA3u, cpu, fp, flags); /* jbe 0x4146d0a9 */
        if (below_equal())
            goto L4146D0A9;
        goto L4146CDA9;
    L4146CDA9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDA9u, cpu, fp, flags); /* mov eax, dword ptr [edi + 8] */
        set(R::Eax, load((g(R::Edi) + 0x8u), 4u, false));
        goto L4146CDAC;
    L4146CDAC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDACu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x14c], eax */
        store((g(R::Ebp) + 0xFFFFFEB4u), g(R::Eax), 4u, true);
        goto L4146CDB2;
    L4146CDB2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDB2u, cpu, fp, flags); /* movsd xmm0, qword ptr [edi] */
        xmm_load((g(R::Edi)), 0u, 8u, false, false);
        goto L4146CDB6;
    L4146CDB6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDB6u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x154], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEACu), 0u, 8u, true, false);
        goto L4146CDBE;
    L4146CDBE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDBEu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146CDC3;
    L4146CDC3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDC3u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [eax + 0x20] */
        xmm_load((g(R::Eax) + 0x20u), 1u, 4u, false, false);
        goto L4146CDC8;
    L4146CDC8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDC8u, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146CDCB;
    L4146CDCB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDCBu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x24], xmm5 */
        xmm_store((g(R::Ebp) + 0xFFFFFFDCu), 5u, 4u, true, false);
        goto L4146CDD0;
    L4146CDD0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDD0u, cpu, fp, flags); /* mulss xmm2, xmm5 */
        numeric(0x4146CDD0u, Op::Mulss, 2u, 5u, Kind::XmmRegister);
        goto L4146CDD4;
    L4146CDD4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDD4u, cpu, fp,
                                        flags); /* addss xmm2, dword ptr [ebp - 0x14c] */
        numeric(0x4146CDD4u, Op::Addss, 2u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFEB4u), 4u,
                true);
        goto L4146CDDC;
    L4146CDDC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDDCu, cpu, fp, flags); /* unpcklps xmm1, xmm1 */
        unpack(1u, 1u, 4u);
        goto L4146CDDF;
    L4146CDDF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDDFu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xe0], xmm4 */
        xmm_store((g(R::Ebp) + 0xFFFFFF20u), 4u, 16u, true, false);
        goto L4146CDE6;
    L4146CDE6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDE6u, cpu, fp, flags); /* mulps xmm1, xmm4 */
        numeric(0x4146CDE6u, Op::Mulps, 1u, 4u, Kind::XmmRegister);
        goto L4146CDE9;
    L4146CDE9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDE9u, cpu, fp, flags); /* addps xmm1, xmm0 */
        numeric(0x4146CDE9u, Op::Addps, 1u, 0u, Kind::XmmRegister);
        goto L4146CDEC;
    L4146CDEC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDECu, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x34], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 1u, 8u, true, false);
        goto L4146CDF0;
    L4146CDF0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDF0u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x2c], xmm2 */
        xmm_store((g(R::Ebp) + 0xFFFFFFD4u), 2u, 4u, true, false);
        goto L4146CDF5;
    L4146CDF5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDF5u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146CDF8;
    L4146CDF8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDF8u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x90], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF70u), 0u, 16u, true, false);
        goto L4146CDFF;
    L4146CDFF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CDFFu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xa0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF60u), 0u, 16u, true, false);
        goto L4146CE06;
    L4146CE06:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE06u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x80], 0 */
        store((g(R::Ebp) + 0xFFFFFF80u), 0x0u, 4u, true);
        goto L4146CE0D;
    L4146CE0D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE0Du, cpu, fp,
                                        flags); /* movaps xmm1, xmmword ptr [0x4205a5d0] */
        xmm_load((0x4205A5D0u), 1u, 16u, false, true);
        goto L4146CE14;
    L4146CE14:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE14u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x74], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 16u, true, false);
        goto L4146CE18;
    L4146CE18:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE18u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x5c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFA4u), 0u, 16u, true, false);
        goto L4146CE1C;
    L4146CE1C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE1Cu, cpu, fp, flags); /* mov eax, 0xc069f2db */
        set(R::Eax, 0xC069F2DBu);
        goto L4146CE21;
    L4146CE21:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE21u, cpu, fp, flags); /* ror edx, 0x20 */
        rotate(R::Edx, 0x20u, false);
        goto L4146CE24;
    L4146CE24:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE24u, cpu, fp, flags); /* rol eax, 0x14 */
        rotate(R::Eax, 0x14u, true);
        goto L4146CE27;
    L4146CE27:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE27u, cpu, fp, flags); /* rol eax, 6 */
        rotate(R::Eax, 0x6u, true);
        goto L4146CE2A;
    L4146CE2A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE2Au, cpu, fp, flags); /* xor eax, 0x2075c445 */
        {
            const U result = g(R::Eax) ^ 0x2075C445u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146CE2F;
    L4146CE2F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE2Fu, cpu, fp, flags); /* sub eax, 0x4d732383 */
        {
            const U a = g(R::Eax), b = 0x4D732383u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146CE34;
    L4146CE34:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE34u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CE35;
    L4146CE35:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE35u, cpu, fp, flags); /* lea esi, [ebp - 0xa0] */
        set(R::Esi, (g(R::Ebp) + 0xFFFFFF60u));
        goto L4146CE3B;
    L4146CE3B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE3Bu, cpu, fp, flags); /* lea ebx, [ebp - 0x34] */
        set(R::Ebx, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146CE3E;
    L4146CE3E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE3Eu, cpu, fp, flags); /* lea edx, [ebp - 0x154] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFEACu));
        goto L4146CE44;
    L4146CE44:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE44u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146CE46;
    L4146CE46:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE46u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146CE47;
    L4146CE47:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE47u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CE48;
    L4146CE48:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE48u, cpu, fp, flags); /* push ebx */
        cpu.push_word(g(R::Ebx));
        goto L4146CE49;
    L4146CE49:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE49u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146CE4A;
    L4146CE4A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE4Au, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146CE4Au);
        goto L4146CE4F;
    L4146CE4F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE4Fu, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [ebp - 0x74] */
        xmm_load((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 4u, true, false);
        goto L4146CE54;
    L4146CE54:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE54u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 0u, 4u, false, false);
        goto L4146CE5C;
    L4146CE5C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE5Cu, cpu, fp, flags); /* ucomiss xmm0, xmm1 */
        numeric(0x4146CE5Cu, Op::Ucomiss, 0u, 1u, Kind::XmmRegister);
        goto L4146CE5F;
    L4146CE5F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE5Fu, cpu, fp, flags); /* je 0x4146d07a */
        if (equal())
            goto L4146D07A;
        goto L4146CE65;
    L4146CE65:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE65u, cpu, fp, flags); /* mov byte ptr [edi + 0x8a], 1 */
        store((g(R::Edi) + 0x8Au), 0x1u, 1u, false);
        goto L4146CE6C;
    L4146CE6C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE6Cu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146CE71;
    L4146CE71:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE71u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 3u, 4u, true, false);
        goto L4146CE76;
    L4146CE76:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE76u, cpu, fp, flags); /* movaps xmm5, xmm3 */
        fp.copy_field(xmm(5u), 0, xmm(3u), 0, 16);
        goto L4146CE79;
    L4146CE79:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE79u, cpu, fp, flags); /* mulss xmm5, xmm0 */
        numeric(0x4146CE79u, Op::Mulss, 5u, 0u, Kind::XmmRegister);
        goto L4146CE7D;
    L4146CE7D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE7Du, cpu, fp,
                                        flags); /* movsd xmm2, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146CE82;
    L4146CE82:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE82u, cpu, fp,
                                        flags); /* movsd xmm4, qword ptr [ebp - 0x88] */
        xmm_load((g(R::Ebp) + 0xFFFFFF78u), 4u, 8u, true, false);
        goto L4146CE8A;
    L4146CE8A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE8Au, cpu, fp, flags); /* movaps xmm6, xmm4 */
        fp.copy_field(xmm(6u), 0, xmm(4u), 0, 16);
        goto L4146CE8D;
    L4146CE8D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE8Du, cpu, fp, flags); /* mulps xmm6, xmm2 */
        numeric(0x4146CE8Du, Op::Mulps, 6u, 2u, Kind::XmmRegister);
        goto L4146CE90;
    L4146CE90:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE90u, cpu, fp, flags); /* movaps xmm7, xmm6 */
        fp.copy_field(xmm(7u), 0, xmm(6u), 0, 16);
        goto L4146CE93;
    L4146CE93:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE93u, cpu, fp, flags); /* shufps xmm7, xmm6, 0x55 */
        shuffle(7u, 6u, 0x55u, false);
        goto L4146CE97;
    L4146CE97:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE97u, cpu, fp, flags); /* addss xmm7, xmm6 */
        numeric(0x4146CE97u, Op::Addss, 7u, 6u, Kind::XmmRegister);
        goto L4146CE9B;
    L4146CE9B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE9Bu, cpu, fp, flags); /* addss xmm7, xmm5 */
        numeric(0x4146CE9Bu, Op::Addss, 7u, 5u, Kind::XmmRegister);
        goto L4146CE9F;
    L4146CE9F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CE9Fu, cpu, fp, flags); /* movaps xmm5, xmm7 */
        fp.copy_field(xmm(5u), 0, xmm(7u), 0, 16);
        goto L4146CEA2;
    L4146CEA2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEA2u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146CEA2u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146CEA6;
    L4146CEA6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEA6u, cpu, fp, flags); /* shufps xmm7, xmm7, 0 */
        shuffle(7u, 7u, 0x0u, false);
        goto L4146CEAA;
    L4146CEAA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEAAu, cpu, fp, flags); /* mulps xmm7, xmm4 */
        numeric(0x4146CEAAu, Op::Mulps, 7u, 4u, Kind::XmmRegister);
        goto L4146CEAD;
    L4146CEAD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEADu, cpu, fp, flags); /* subps xmm2, xmm7 */
        numeric(0x4146CEADu, Op::Subps, 2u, 7u, Kind::XmmRegister);
        goto L4146CEB0;
    L4146CEB0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEB0u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm2 */
        xmm_store((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146CEB4;
    L4146CEB4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEB4u, cpu, fp, flags); /* subss xmm0, xmm5 */
        numeric(0x4146CEB4u, Op::Subss, 0u, 5u, Kind::XmmRegister);
        goto L4146CEB8;
    L4146CEB8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEB8u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146CEBD;
    L4146CEBD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEBDu, cpu, fp, flags); /* movaps xmm5, xmm2 */
        fp.copy_field(xmm(5u), 0, xmm(2u), 0, 16);
        goto L4146CEC0;
    L4146CEC0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEC0u, cpu, fp, flags); /* mulps xmm5, xmm4 */
        numeric(0x4146CEC0u, Op::Mulps, 5u, 4u, Kind::XmmRegister);
        goto L4146CEC3;
    L4146CEC3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEC3u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146CEC6;
    L4146CEC6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEC6u, cpu, fp, flags); /* shufps xmm6, xmm5, 0x55 */
        shuffle(6u, 5u, 0x55u, false);
        goto L4146CECA;
    L4146CECA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CECAu, cpu, fp, flags); /* addss xmm6, xmm5 */
        numeric(0x4146CECAu, Op::Addss, 6u, 5u, Kind::XmmRegister);
        goto L4146CECE;
    L4146CECE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CECEu, cpu, fp, flags); /* movaps xmm5, xmm0 */
        fp.copy_field(xmm(5u), 0, xmm(0u), 0, 16);
        goto L4146CED1;
    L4146CED1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CED1u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146CED1u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146CED5;
    L4146CED5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CED5u, cpu, fp, flags); /* addss xmm5, xmm6 */
        numeric(0x4146CED5u, Op::Addss, 5u, 6u, Kind::XmmRegister);
        goto L4146CED9;
    L4146CED9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CED9u, cpu, fp, flags); /* xorps xmm6, xmm6 */
        bit_register(6u, 6u, Bits::Xor);
        goto L4146CEDC;
    L4146CEDC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEDCu, cpu, fp, flags); /* ucomiss xmm5, xmm6 */
        numeric(0x4146CEDCu, Op::Ucomiss, 5u, 6u, Kind::XmmRegister);
        goto L4146CEDF;
    L4146CEDF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEDFu, cpu, fp, flags); /* jae 0x4146ceff */
        if (!below())
            goto L4146CEFF;
        goto L4146CEE1;
    L4146CEE1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEE1u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146CEE4;
    L4146CEE4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEE4u, cpu, fp, flags); /* shufps xmm6, xmm5, 0 */
        shuffle(6u, 5u, 0x0u, false);
        goto L4146CEE8;
    L4146CEE8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEE8u, cpu, fp, flags); /* mulps xmm6, xmm4 */
        numeric(0x4146CEE8u, Op::Mulps, 6u, 4u, Kind::XmmRegister);
        goto L4146CEEB;
    L4146CEEB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEEBu, cpu, fp, flags); /* subps xmm2, xmm6 */
        numeric(0x4146CEEBu, Op::Subps, 2u, 6u, Kind::XmmRegister);
        goto L4146CEEE;
    L4146CEEE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEEEu, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm2 */
        xmm_store((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146CEF2;
    L4146CEF2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEF2u, cpu, fp, flags); /* mulss xmm3, xmm5 */
        numeric(0x4146CEF2u, Op::Mulss, 3u, 5u, Kind::XmmRegister);
        goto L4146CEF6;
    L4146CEF6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEF6u, cpu, fp, flags); /* subss xmm0, xmm3 */
        numeric(0x4146CEF6u, Op::Subss, 0u, 3u, Kind::XmmRegister);
        goto L4146CEFA;
    L4146CEFA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEFAu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146CEFF;
    L4146CEFF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CEFFu, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146CF07;
    L4146CF07:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF07u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146CF0C;
    L4146CF0C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF0Cu, cpu, fp, flags); /* subss xmm3, xmm1 */
        numeric(0x4146CF0Cu, Op::Subss, 3u, 1u, Kind::XmmRegister);
        goto L4146CF10;
    L4146CF10:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF10u, cpu, fp,
                                        flags); /* mulss xmm3, dword ptr [eax + 0x20] */
        numeric(0x4146CF10u, Op::Mulss, 3u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146CF15;
    L4146CF15:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF15u, cpu, fp, flags); /* mulss xmm0, xmm3 */
        numeric(0x4146CF15u, Op::Mulss, 0u, 3u, Kind::XmmRegister);
        goto L4146CF19;
    L4146CF19:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF19u, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [ebp - 0x8c] */
        numeric(0x4146CF19u, Op::Addss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF74u), 4u,
                true);
        goto L4146CF21;
    L4146CF21:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF21u, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146CF24;
    L4146CF24:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF24u, cpu, fp, flags); /* mulps xmm3, xmm2 */
        numeric(0x4146CF24u, Op::Mulps, 3u, 2u, Kind::XmmRegister);
        goto L4146CF27;
    L4146CF27:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF27u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 1u, 8u, true, false);
        goto L4146CF2F;
    L4146CF2F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF2Fu, cpu, fp, flags); /* addps xmm1, xmm3 */
        numeric(0x4146CF2Fu, Op::Addps, 1u, 3u, Kind::XmmRegister);
        goto L4146CF32;
    L4146CF32:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF32u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x34], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 1u, 8u, true, false);
        goto L4146CF36;
    L4146CF36:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF36u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x2c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFD4u), 0u, 4u, true, false);
        goto L4146CF3B;
    L4146CF3B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF3Bu, cpu, fp, flags); /* mov eax, 0xf02132e2 */
        set(R::Eax, 0xF02132E2u);
        goto L4146CF40;
    L4146CF40:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF40u, cpu, fp, flags); /* rol eax, 0xa */
        rotate(R::Eax, 0xAu, true);
        goto L4146CF43;
    L4146CF43:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF43u, cpu, fp, flags); /* sub eax, 0x44c089bf */
        {
            const U a = g(R::Eax), b = 0x44C089BFu, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146CF48;
    L4146CF48:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF48u, cpu, fp, flags); /* ror esi, 0x20 */
        rotate(R::Esi, 0x20u, false);
        goto L4146CF4B;
    L4146CF4B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF4Bu, cpu, fp, flags); /* ror eax, 0xe */
        rotate(R::Eax, 0xEu, false);
        goto L4146CF4E;
    L4146CF4E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF4Eu, cpu, fp, flags); /* rol eax, 0x1e */
        rotate(R::Eax, 0x1Eu, true);
        goto L4146CF51;
    L4146CF51:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF51u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CF52;
    L4146CF52:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF52u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CF53;
    L4146CF53:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF53u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146CF54;
    L4146CF54:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF54u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146CF56;
    L4146CF56:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF56u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146CF57;
    L4146CF57:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF57u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CF58;
    L4146CF58:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF58u, cpu, fp, flags); /* lea eax, [ebp - 0x34] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146CF5B;
    L4146CF5B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF5Bu, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CF5C;
    L4146CF5C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF5Cu, cpu, fp, flags); /* lea eax, [ebp - 0x94] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFF6Cu));
        goto L4146CF62;
    L4146CF62:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF62u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146CF63;
    L4146CF63:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF63u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146CF63u);
        goto L4146CF68;
    L4146CF68:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF68u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [ebp - 0x74] */
        xmm_load((g(R::Ebp) + 0xFFFFFF8Cu), 2u, 4u, true, false);
        goto L4146CF6D;
    L4146CF6D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF6Du, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 0u, 4u, false, false);
        goto L4146CF75;
    L4146CF75:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF75u, cpu, fp, flags); /* ucomiss xmm0, xmm2 */
        numeric(0x4146CF75u, Op::Ucomiss, 0u, 2u, Kind::XmmRegister);
        goto L4146CF78;
    L4146CF78:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF78u, cpu, fp, flags); /* je 0x4146d07a */
        if (equal())
            goto L4146D07A;
        goto L4146CF7E;
    L4146CF7E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF7Eu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146CF83;
    L4146CF83:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF83u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 3u, 4u, true, false);
        goto L4146CF88;
    L4146CF88:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF88u, cpu, fp, flags); /* movaps xmm5, xmm3 */
        fp.copy_field(xmm(5u), 0, xmm(3u), 0, 16);
        goto L4146CF8B;
    L4146CF8B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF8Bu, cpu, fp, flags); /* mulss xmm5, xmm0 */
        numeric(0x4146CF8Bu, Op::Mulss, 5u, 0u, Kind::XmmRegister);
        goto L4146CF8F;
    L4146CF8F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF8Fu, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146CF94;
    L4146CF94:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF94u, cpu, fp,
                                        flags); /* movsd xmm4, qword ptr [ebp - 0x88] */
        xmm_load((g(R::Ebp) + 0xFFFFFF78u), 4u, 8u, true, false);
        goto L4146CF9C;
    L4146CF9C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF9Cu, cpu, fp, flags); /* movaps xmm6, xmm4 */
        fp.copy_field(xmm(6u), 0, xmm(4u), 0, 16);
        goto L4146CF9F;
    L4146CF9F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CF9Fu, cpu, fp, flags); /* mulps xmm6, xmm1 */
        numeric(0x4146CF9Fu, Op::Mulps, 6u, 1u, Kind::XmmRegister);
        goto L4146CFA2;
    L4146CFA2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFA2u, cpu, fp, flags); /* movaps xmm7, xmm6 */
        fp.copy_field(xmm(7u), 0, xmm(6u), 0, 16);
        goto L4146CFA5;
    L4146CFA5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFA5u, cpu, fp, flags); /* shufps xmm7, xmm6, 0x55 */
        shuffle(7u, 6u, 0x55u, false);
        goto L4146CFA9;
    L4146CFA9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFA9u, cpu, fp, flags); /* addss xmm7, xmm6 */
        numeric(0x4146CFA9u, Op::Addss, 7u, 6u, Kind::XmmRegister);
        goto L4146CFAD;
    L4146CFAD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFADu, cpu, fp, flags); /* addss xmm7, xmm5 */
        numeric(0x4146CFADu, Op::Addss, 7u, 5u, Kind::XmmRegister);
        goto L4146CFB1;
    L4146CFB1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFB1u, cpu, fp, flags); /* movaps xmm5, xmm7 */
        fp.copy_field(xmm(5u), 0, xmm(7u), 0, 16);
        goto L4146CFB4;
    L4146CFB4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFB4u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146CFB4u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146CFB8;
    L4146CFB8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFB8u, cpu, fp, flags); /* shufps xmm7, xmm7, 0 */
        shuffle(7u, 7u, 0x0u, false);
        goto L4146CFBC;
    L4146CFBC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFBCu, cpu, fp, flags); /* mulps xmm7, xmm4 */
        numeric(0x4146CFBCu, Op::Mulps, 7u, 4u, Kind::XmmRegister);
        goto L4146CFBF;
    L4146CFBF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFBFu, cpu, fp, flags); /* subps xmm1, xmm7 */
        numeric(0x4146CFBFu, Op::Subps, 1u, 7u, Kind::XmmRegister);
        goto L4146CFC2;
    L4146CFC2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFC2u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm1 */
        xmm_store((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146CFC6;
    L4146CFC6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFC6u, cpu, fp, flags); /* subss xmm0, xmm5 */
        numeric(0x4146CFC6u, Op::Subss, 0u, 5u, Kind::XmmRegister);
        goto L4146CFCA;
    L4146CFCA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFCAu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146CFCF;
    L4146CFCF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFCFu, cpu, fp, flags); /* movaps xmm5, xmm1 */
        fp.copy_field(xmm(5u), 0, xmm(1u), 0, 16);
        goto L4146CFD2;
    L4146CFD2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFD2u, cpu, fp, flags); /* mulps xmm5, xmm4 */
        numeric(0x4146CFD2u, Op::Mulps, 5u, 4u, Kind::XmmRegister);
        goto L4146CFD5;
    L4146CFD5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFD5u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146CFD8;
    L4146CFD8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFD8u, cpu, fp, flags); /* shufps xmm6, xmm5, 0x55 */
        shuffle(6u, 5u, 0x55u, false);
        goto L4146CFDC;
    L4146CFDC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFDCu, cpu, fp, flags); /* addss xmm6, xmm5 */
        numeric(0x4146CFDCu, Op::Addss, 6u, 5u, Kind::XmmRegister);
        goto L4146CFE0;
    L4146CFE0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFE0u, cpu, fp, flags); /* movaps xmm5, xmm0 */
        fp.copy_field(xmm(5u), 0, xmm(0u), 0, 16);
        goto L4146CFE3;
    L4146CFE3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFE3u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146CFE3u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146CFE7;
    L4146CFE7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFE7u, cpu, fp, flags); /* addss xmm5, xmm6 */
        numeric(0x4146CFE7u, Op::Addss, 5u, 6u, Kind::XmmRegister);
        goto L4146CFEB;
    L4146CFEB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFEBu, cpu, fp, flags); /* xorps xmm6, xmm6 */
        bit_register(6u, 6u, Bits::Xor);
        goto L4146CFEE;
    L4146CFEE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFEEu, cpu, fp, flags); /* ucomiss xmm5, xmm6 */
        numeric(0x4146CFEEu, Op::Ucomiss, 5u, 6u, Kind::XmmRegister);
        goto L4146CFF1;
    L4146CFF1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFF1u, cpu, fp, flags); /* jae 0x4146d011 */
        if (!below())
            goto L4146D011;
        goto L4146CFF3;
    L4146CFF3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFF3u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146CFF6;
    L4146CFF6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFF6u, cpu, fp, flags); /* shufps xmm6, xmm5, 0 */
        shuffle(6u, 5u, 0x0u, false);
        goto L4146CFFA;
    L4146CFFA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFFAu, cpu, fp, flags); /* mulps xmm6, xmm4 */
        numeric(0x4146CFFAu, Op::Mulps, 6u, 4u, Kind::XmmRegister);
        goto L4146CFFD;
    L4146CFFD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146CFFDu, cpu, fp, flags); /* subps xmm1, xmm6 */
        numeric(0x4146CFFDu, Op::Subps, 1u, 6u, Kind::XmmRegister);
        goto L4146D000;
    L4146D000:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D000u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm1 */
        xmm_store((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146D004;
    L4146D004:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D004u, cpu, fp, flags); /* mulss xmm3, xmm5 */
        numeric(0x4146D004u, Op::Mulss, 3u, 5u, Kind::XmmRegister);
        goto L4146D008;
    L4146D008:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D008u, cpu, fp, flags); /* subss xmm0, xmm3 */
        numeric(0x4146D008u, Op::Subss, 0u, 3u, Kind::XmmRegister);
        goto L4146D00C;
    L4146D00C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D00Cu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146D011;
    L4146D011:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D011u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146D019;
    L4146D019:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D019u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146D01E;
    L4146D01E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D01Eu, cpu, fp, flags); /* subss xmm3, xmm2 */
        numeric(0x4146D01Eu, Op::Subss, 3u, 2u, Kind::XmmRegister);
        goto L4146D022;
    L4146D022:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D022u, cpu, fp,
                                        flags); /* mulss xmm3, dword ptr [eax + 0x20] */
        numeric(0x4146D022u, Op::Mulss, 3u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146D027;
    L4146D027:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D027u, cpu, fp, flags); /* mulss xmm0, xmm3 */
        numeric(0x4146D027u, Op::Mulss, 0u, 3u, Kind::XmmRegister);
        goto L4146D02B;
    L4146D02B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D02Bu, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [ebp - 0x8c] */
        numeric(0x4146D02Bu, Op::Addss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF74u), 4u,
                true);
        goto L4146D033;
    L4146D033:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D033u, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146D036;
    L4146D036:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D036u, cpu, fp, flags); /* mulps xmm3, xmm1 */
        numeric(0x4146D036u, Op::Mulps, 3u, 1u, Kind::XmmRegister);
        goto L4146D039;
    L4146D039:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D039u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 1u, 8u, true, false);
        goto L4146D041;
    L4146D041:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D041u, cpu, fp, flags); /* addps xmm1, xmm3 */
        numeric(0x4146D041u, Op::Addps, 1u, 3u, Kind::XmmRegister);
        goto L4146D044;
    L4146D044:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D044u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x34], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 1u, 8u, true, false);
        goto L4146D048;
    L4146D048:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D048u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x2c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFD4u), 0u, 4u, true, false);
        goto L4146D04D;
    L4146D04D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D04Du, cpu, fp, flags); /* mov eax, 0xde3de8c6 */
        set(R::Eax, 0xDE3DE8C6u);
        goto L4146D052;
    L4146D052:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D052u, cpu, fp, flags); /* add eax, 0x4ee44cd3 */
        {
            const U a = g(R::Eax), b = 0x4EE44CD3u, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D057;
    L4146D057:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D057u, cpu, fp, flags); /* sub eax, 0x41318e9b */
        {
            const U a = g(R::Eax), b = 0x41318E9Bu, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146D05C;
    L4146D05C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D05Cu, cpu, fp, flags); /* rol eax, 0x13 */
        rotate(R::Eax, 0x13u, true);
        goto L4146D05F;
    L4146D05F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D05Fu, cpu, fp, flags); /* sub eax, 0x35f61f7a */
        {
            const U a = g(R::Eax), b = 0x35F61F7Au, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146D064;
    L4146D064:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D064u, cpu, fp, flags); /* jmp 0x4146d066 */
        goto L4146D066;
    L4146D066:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D066u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146D068;
    L4146D068:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D068u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146D069;
    L4146D069:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D069u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D06A;
    L4146D06A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D06Au, cpu, fp, flags); /* lea eax, [ebp - 0x34] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146D06D;
    L4146D06D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D06Du, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D06E;
    L4146D06E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D06Eu, cpu, fp, flags); /* lea eax, [ebp - 0x94] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFF6Cu));
        goto L4146D074;
    L4146D074:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D074u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D075;
    L4146D075:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D075u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146D075u);
        goto L4146D07A;
    L4146D07A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D07Au, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 3u, 4u, true, false);
        goto L4146D082;
    L4146D082:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D082u, cpu, fp, flags); /* movss dword ptr [edi], xmm3 */
        xmm_store((g(R::Edi)), 3u, 4u, false, false);
        goto L4146D086;
    L4146D086:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D086u, cpu, fp,
                                        flags); /* movsd xmm2, qword ptr [ebp - 0x90] */
        xmm_load((g(R::Ebp) + 0xFFFFFF70u), 2u, 8u, true, false);
        goto L4146D08E;
    L4146D08E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D08Eu, cpu, fp,
                                        flags); /* movsd qword ptr [edi + 4], xmm2 */
        xmm_store((g(R::Edi) + 0x4u), 2u, 8u, false, false);
        goto L4146D093;
    L4146D093:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D093u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146D098;
    L4146D098:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D098u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146D09D;
    L4146D09D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D09Du, cpu, fp,
                                        flags); /* movups xmm4, xmmword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 4u, 16u, true, false);
        goto L4146D0A4;
    L4146D0A4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0A4u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [ebp - 0x24] */
        xmm_load((g(R::Ebp) + 0xFFFFFFDCu), 5u, 4u, true, false);
        goto L4146D0A9;
    L4146D0A9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0A9u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x164], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFE9Cu), 1u, 16u, true, false);
        goto L4146D0B0;
    L4146D0B0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0B0u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xd0], xmm2 */
        xmm_store((g(R::Ebp) + 0xFFFFFF30u), 2u, 16u, true, false);
        goto L4146D0B7;
    L4146D0B7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0B7u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x24], xmm3 */
        xmm_store((g(R::Ebp) + 0xFFFFFFDCu), 3u, 4u, true, false);
        goto L4146D0BC;
    L4146D0BC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0BCu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0xe0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF20u), 0u, 4u, true, false);
        goto L4146D0C4;
    L4146D0C4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0C4u, cpu, fp,
                                        flags); /* movups xmm1, xmmword ptr [ebp - 0x174] */
        xmm_load((g(R::Ebp) + 0xFFFFFE8Cu), 1u, 16u, true, false);
        goto L4146D0CB;
    L4146D0CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0CBu, cpu, fp, flags); /* movss dword ptr [edi], xmm1 */
        xmm_store((g(R::Edi)), 1u, 4u, false, false);
        goto L4146D0CF;
    L4146D0CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0CFu, cpu, fp,
                                        flags); /* movups xmm0, xmmword ptr [ebp - 0xc0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF40u), 0u, 16u, true, false);
        goto L4146D0D6;
    L4146D0D6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0D6u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 4], xmm0 */
        xmm_store((g(R::Edi) + 0x4u), 0u, 8u, false, false);
        goto L4146D0DA;
    L4146D0DA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0DAu, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm4 */
        xmm_store((g(R::Edi) + 0x24u), 4u, 8u, false, false);
        goto L4146D0DE;
    L4146D0DE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0DEu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm5 */
        xmm_store((g(R::Edi) + 0x2Cu), 5u, 4u, false, false);
        goto L4146D0E3;
    L4146D0E3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0E3u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0xfc], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFF04u), 1u, 4u, true, false);
        goto L4146D0EB;
    L4146D0EB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0EBu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0xf8], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF08u), 0u, 4u, true, false);
        goto L4146D0F3;
    L4146D0F3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0F3u, cpu, fp, flags); /* shufps xmm0, xmm0, 0x55 */
        shuffle(0u, 0u, 0x55u, false);
        goto L4146D0F7;
    L4146D0F7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0F7u, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [0x42076890] */
        numeric(0x4146D0F7u, Op::Addss, 0u, 0u, Kind::CapturedMemory, (0x42076890u), 4u, false);
        goto L4146D0FF;
    L4146D0FF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D0FFu, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [edi + 0x4c] */
        numeric(0x4146D0FFu, Op::Addss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x4Cu), 4u, false);
        goto L4146D104;
    L4146D104:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D104u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0xf4], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF0Cu), 0u, 4u, true, false);
        goto L4146D10C;
    L4146D10C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D10Cu, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146D10F;
    L4146D10F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D10Fu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x144], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEBCu), 0u, 16u, true, false);
        goto L4146D116;
    L4146D116:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D116u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x154], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEACu), 0u, 16u, true, false);
        goto L4146D11D;
    L4146D11D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D11Du, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x134], 0 */
        store((g(R::Ebp) + 0xFFFFFECCu), 0x0u, 4u, true);
        goto L4146D127;
    L4146D127:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D127u, cpu, fp,
                                        flags); /* movaps xmm1, xmmword ptr [0x4205a5d0] */
        xmm_load((0x4205A5D0u), 1u, 16u, false, true);
        goto L4146D12E;
    L4146D12E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D12Eu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x128], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFED8u), 1u, 16u, true, false);
        goto L4146D135;
    L4146D135:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D135u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x110], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFEF0u), 0u, 16u, true, false);
        goto L4146D13C;
    L4146D13C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D13Cu, cpu, fp, flags); /* mov eax, 0x5c5c39a2 */
        set(R::Eax, 0x5C5C39A2u);
        goto L4146D141;
    L4146D141:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D141u, cpu, fp, flags); /* rol eax, 3 */
        rotate(R::Eax, 0x3u, true);
        goto L4146D144;
    L4146D144:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D144u, cpu, fp, flags); /* xor eax, 0x32dcf21d */
        {
            const U result = g(R::Eax) ^ 0x32DCF21Du;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146D149;
    L4146D149:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D149u, cpu, fp, flags); /* sub eax, 0x2bb749d1 */
        {
            const U a = g(R::Eax), b = 0x2BB749D1u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146D14E;
    L4146D14E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D14Eu, cpu, fp, flags); /* add eax, 0x5d7b4acd */
        {
            const U a = g(R::Eax), b = 0x5D7B4ACDu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D153;
    L4146D153:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D153u, cpu, fp, flags); /* jmp 0x4146d155 */
        goto L4146D155;
    L4146D155:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D155u, cpu, fp, flags); /* lea esi, [ebp - 0x154] */
        set(R::Esi, (g(R::Ebp) + 0xFFFFFEACu));
        goto L4146D15B;
    L4146D15B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D15Bu, cpu, fp, flags); /* lea edx, [ebp - 0xfc] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFF04u));
        goto L4146D161;
    L4146D161:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D161u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146D163;
    L4146D163:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D163u, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146D164;
    L4146D164:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D164u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D165;
    L4146D165:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D165u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146D166;
    L4146D166:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D166u, cpu, fp, flags); /* push edi */
        cpu.push_word(g(R::Edi));
        goto L4146D167;
    L4146D167:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D167u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146D167u);
        goto L4146D16C;
    L4146D16C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D16Cu, cpu, fp,
                                        flags); /* movzx eax, byte ptr [ebp - 0x11d] */
        set(R::Eax, load((g(R::Ebp) + 0xFFFFFEE3u), 1u, true));
        goto L4146D173;
    L4146D173:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D173u, cpu, fp,
                                        flags); /* or al, byte ptr [ebp - 0x11e] */
        {
            const U result = part(R::Eax, 8u, 0u) | load((g(R::Ebp) + 0xFFFFFEE2u), 1u, true);
            set_part(R::Eax, 8u, 0u, result);
            logical(result, 8u);
        }
        goto L4146D179;
    L4146D179:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D179u, cpu, fp, flags); /* jne 0x4146d194 */
        if (!equal())
            goto L4146D194;
        goto L4146D17B;
    L4146D17B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D17Bu, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [ebp - 0x148] */
        xmm_load((g(R::Ebp) + 0xFFFFFEB8u), 0u, 8u, true, false);
        goto L4146D183;
    L4146D183:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D183u, cpu, fp, flags); /* movsd qword ptr [edi], xmm0 */
        xmm_store((g(R::Edi)), 0u, 8u, false, false);
        goto L4146D187;
    L4146D187:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D187u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x140] */
        xmm_load((g(R::Ebp) + 0xFFFFFEC0u), 0u, 4u, true, false);
        goto L4146D18F;
    L4146D18F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D18Fu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 8], xmm0 */
        xmm_store((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146D194;
    L4146D194:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D194u, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 0u, 8u, false, false);
        goto L4146D199;
    L4146D199:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D199u, cpu, fp, flags); /* movaps xmm1, xmm0 */
        fp.copy_field(xmm(1u), 0, xmm(0u), 0, 16);
        goto L4146D19C;
    L4146D19C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D19Cu, cpu, fp, flags); /* mulps xmm1, xmm0 */
        numeric(0x4146D19Cu, Op::Mulps, 1u, 0u, Kind::XmmRegister);
        goto L4146D19F;
    L4146D19F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D19Fu, cpu, fp, flags); /* movaps xmm2, xmm1 */
        fp.copy_field(xmm(2u), 0, xmm(1u), 0, 16);
        goto L4146D1A2;
    L4146D1A2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1A2u, cpu, fp, flags); /* shufps xmm2, xmm1, 0x55 */
        shuffle(2u, 1u, 0x55u, false);
        goto L4146D1A6;
    L4146D1A6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1A6u, cpu, fp, flags); /* addss xmm2, xmm1 */
        numeric(0x4146D1A6u, Op::Addss, 2u, 1u, Kind::XmmRegister);
        goto L4146D1AA;
    L4146D1AA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1AAu, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 1u, 4u, false, false);
        goto L4146D1AF;
    L4146D1AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1AFu, cpu, fp, flags); /* movaps xmm3, xmm1 */
        fp.copy_field(xmm(3u), 0, xmm(1u), 0, 16);
        goto L4146D1B2;
    L4146D1B2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1B2u, cpu, fp, flags); /* mulss xmm3, xmm1 */
        numeric(0x4146D1B2u, Op::Mulss, 3u, 1u, Kind::XmmRegister);
        goto L4146D1B6;
    L4146D1B6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1B6u, cpu, fp, flags); /* addss xmm3, xmm2 */
        numeric(0x4146D1B6u, Op::Addss, 3u, 2u, Kind::XmmRegister);
        goto L4146D1BA;
    L4146D1BA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1BAu, cpu, fp, flags); /* xorps xmm2, xmm2 */
        bit_register(2u, 2u, Bits::Xor);
        goto L4146D1BD;
    L4146D1BD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1BDu, cpu, fp, flags); /* sqrtss xmm2, xmm3 */
        numeric(0x4146D1BDu, Op::Sqrtss, 2u, 3u, Kind::XmmRegister);
        goto L4146D1C1;
    L4146D1C1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1C1u, cpu, fp, flags); /* xorps xmm3, xmm3 */
        bit_register(3u, 3u, Bits::Xor);
        goto L4146D1C4;
    L4146D1C4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1C4u, cpu, fp, flags); /* ucomiss xmm2, xmm3 */
        numeric(0x4146D1C4u, Op::Ucomiss, 2u, 3u, Kind::XmmRegister);
        goto L4146D1C7;
    L4146D1C7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1C7u, cpu, fp, flags); /* jbe 0x4146d4ae */
        if (below_equal())
            goto L4146D4AE;
        goto L4146D1CD;
    L4146D1CD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1CDu, cpu, fp, flags); /* mov eax, dword ptr [edi + 8] */
        set(R::Eax, load((g(R::Edi) + 0x8u), 4u, false));
        goto L4146D1D0;
    L4146D1D0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1D0u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x2c], eax */
        store((g(R::Ebp) + 0xFFFFFFD4u), g(R::Eax), 4u, true);
        goto L4146D1D3;
    L4146D1D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1D3u, cpu, fp, flags); /* movsd xmm2, qword ptr [edi] */
        xmm_load((g(R::Edi)), 2u, 8u, false, false);
        goto L4146D1D7;
    L4146D1D7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1D7u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x34], xmm2 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 2u, 8u, true, false);
        goto L4146D1DC;
    L4146D1DC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1DCu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146D1E1;
    L4146D1E1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1E1u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [eax + 0x20] */
        xmm_load((g(R::Eax) + 0x20u), 3u, 4u, false, false);
        goto L4146D1E6;
    L4146D1E6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1E6u, cpu, fp, flags); /* mulss xmm1, xmm3 */
        numeric(0x4146D1E6u, Op::Mulss, 1u, 3u, Kind::XmmRegister);
        goto L4146D1EA;
    L4146D1EA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1EAu, cpu, fp,
                                        flags); /* addss xmm1, dword ptr [ebp - 0x2c] */
        numeric(0x4146D1EAu, Op::Addss, 1u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFFD4u), 4u,
                true);
        goto L4146D1EF;
    L4146D1EF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1EFu, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146D1F2;
    L4146D1F2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1F2u, cpu, fp, flags); /* mulps xmm3, xmm0 */
        numeric(0x4146D1F2u, Op::Mulps, 3u, 0u, Kind::XmmRegister);
        goto L4146D1F5;
    L4146D1F5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1F5u, cpu, fp, flags); /* addps xmm3, xmm2 */
        numeric(0x4146D1F5u, Op::Addps, 3u, 2u, Kind::XmmRegister);
        goto L4146D1F8;
    L4146D1F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1F8u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x48], xmm3 */
        xmm_store((g(R::Ebp) + 0xFFFFFFB8u), 3u, 8u, true, false);
        goto L4146D1FC;
    L4146D1FC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D1FCu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x40], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFFC0u), 1u, 4u, true, false);
        goto L4146D201;
    L4146D201:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D201u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146D204;
    L4146D204:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D204u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x90], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF70u), 0u, 16u, true, false);
        goto L4146D20B;
    L4146D20B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D20Bu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xa0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF60u), 0u, 16u, true, false);
        goto L4146D212;
    L4146D212:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D212u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x80], 0 */
        store((g(R::Ebp) + 0xFFFFFF80u), 0x0u, 4u, true);
        goto L4146D219;
    L4146D219:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D219u, cpu, fp,
                                        flags); /* movaps xmm1, xmmword ptr [0x4205a5d0] */
        xmm_load((0x4205A5D0u), 1u, 16u, false, true);
        goto L4146D220;
    L4146D220:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D220u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x74], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 16u, true, false);
        goto L4146D224;
    L4146D224:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D224u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x5c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFA4u), 0u, 16u, true, false);
        goto L4146D228;
    L4146D228:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D228u, cpu, fp, flags); /* mov eax, 0xc92a97cc */
        set(R::Eax, 0xC92A97CCu);
        goto L4146D22D;
    L4146D22D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D22Du, cpu, fp, flags); /* xor eax, 0x626730f1 */
        {
            const U result = g(R::Eax) ^ 0x626730F1u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146D232;
    L4146D232:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D232u, cpu, fp, flags); /* xor eax, 0x6f53c791 */
        {
            const U result = g(R::Eax) ^ 0x6F53C791u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146D237;
    L4146D237:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D237u, cpu, fp, flags); /* ror eax, 0x16 */
        rotate(R::Eax, 0x16u, false);
        goto L4146D23A;
    L4146D23A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D23Au, cpu, fp, flags); /* xor eax, 0x7b83f31b */
        {
            const U result = g(R::Eax) ^ 0x7B83F31Bu;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146D23F;
    L4146D23F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D23Fu, cpu, fp, flags); /* jmp 0x4146d241 */
        goto L4146D241;
    L4146D241:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D241u, cpu, fp, flags); /* mov edx, esi */
        cpu.reg(R::Edx) = cpu.reg(R::Esi);
        goto L4146D243;
    L4146D243:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D243u, cpu, fp, flags); /* lea esi, [ebp - 0xa0] */
        set(R::Esi, (g(R::Ebp) + 0xFFFFFF60u));
        goto L4146D249;
    L4146D249:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D249u, cpu, fp, flags); /* lea ebx, [ebp - 0x48] */
        set(R::Ebx, (g(R::Ebp) + 0xFFFFFFB8u));
        goto L4146D24C;
    L4146D24C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D24Cu, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146D24E;
    L4146D24E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D24Eu, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146D24F;
    L4146D24F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D24Fu, cpu, fp, flags); /* mov esi, edx */
        cpu.reg(R::Esi) = cpu.reg(R::Edx);
        goto L4146D251;
    L4146D251:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D251u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D252;
    L4146D252:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D252u, cpu, fp, flags); /* push ebx */
        cpu.push_word(g(R::Ebx));
        goto L4146D253;
    L4146D253:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D253u, cpu, fp, flags); /* lea eax, [ebp - 0x34] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146D256;
    L4146D256:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D256u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D257;
    L4146D257:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D257u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146D257u);
        goto L4146D25C;
    L4146D25C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D25Cu, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [ebp - 0x74] */
        xmm_load((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 4u, true, false);
        goto L4146D261;
    L4146D261:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D261u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 0u, 4u, false, false);
        goto L4146D269;
    L4146D269:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D269u, cpu, fp, flags); /* ucomiss xmm0, xmm1 */
        numeric(0x4146D269u, Op::Ucomiss, 0u, 1u, Kind::XmmRegister);
        goto L4146D26C;
    L4146D26C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D26Cu, cpu, fp, flags); /* je 0x4146d493 */
        if (equal())
            goto L4146D493;
        goto L4146D272;
    L4146D272:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D272u, cpu, fp, flags); /* mov byte ptr [edi + 0x8a], 1 */
        store((g(R::Edi) + 0x8Au), 0x1u, 1u, false);
        goto L4146D279;
    L4146D279:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D279u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146D27E;
    L4146D27E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D27Eu, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 3u, 4u, true, false);
        goto L4146D283;
    L4146D283:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D283u, cpu, fp, flags); /* movaps xmm5, xmm3 */
        fp.copy_field(xmm(5u), 0, xmm(3u), 0, 16);
        goto L4146D286;
    L4146D286:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D286u, cpu, fp, flags); /* mulss xmm5, xmm0 */
        numeric(0x4146D286u, Op::Mulss, 5u, 0u, Kind::XmmRegister);
        goto L4146D28A;
    L4146D28A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D28Au, cpu, fp,
                                        flags); /* movsd xmm2, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146D28F;
    L4146D28F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D28Fu, cpu, fp,
                                        flags); /* movsd xmm4, qword ptr [ebp - 0x88] */
        xmm_load((g(R::Ebp) + 0xFFFFFF78u), 4u, 8u, true, false);
        goto L4146D297;
    L4146D297:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D297u, cpu, fp, flags); /* movaps xmm6, xmm4 */
        fp.copy_field(xmm(6u), 0, xmm(4u), 0, 16);
        goto L4146D29A;
    L4146D29A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D29Au, cpu, fp, flags); /* mulps xmm6, xmm2 */
        numeric(0x4146D29Au, Op::Mulps, 6u, 2u, Kind::XmmRegister);
        goto L4146D29D;
    L4146D29D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D29Du, cpu, fp, flags); /* movaps xmm7, xmm6 */
        fp.copy_field(xmm(7u), 0, xmm(6u), 0, 16);
        goto L4146D2A0;
    L4146D2A0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2A0u, cpu, fp, flags); /* shufps xmm7, xmm6, 0x55 */
        shuffle(7u, 6u, 0x55u, false);
        goto L4146D2A4;
    L4146D2A4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2A4u, cpu, fp, flags); /* addss xmm7, xmm6 */
        numeric(0x4146D2A4u, Op::Addss, 7u, 6u, Kind::XmmRegister);
        goto L4146D2A8;
    L4146D2A8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2A8u, cpu, fp, flags); /* addss xmm7, xmm5 */
        numeric(0x4146D2A8u, Op::Addss, 7u, 5u, Kind::XmmRegister);
        goto L4146D2AC;
    L4146D2AC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2ACu, cpu, fp, flags); /* movaps xmm5, xmm7 */
        fp.copy_field(xmm(5u), 0, xmm(7u), 0, 16);
        goto L4146D2AF;
    L4146D2AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2AFu, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146D2AFu, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146D2B3;
    L4146D2B3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2B3u, cpu, fp, flags); /* shufps xmm7, xmm7, 0 */
        shuffle(7u, 7u, 0x0u, false);
        goto L4146D2B7;
    L4146D2B7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2B7u, cpu, fp, flags); /* mulps xmm7, xmm4 */
        numeric(0x4146D2B7u, Op::Mulps, 7u, 4u, Kind::XmmRegister);
        goto L4146D2BA;
    L4146D2BA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2BAu, cpu, fp, flags); /* subps xmm2, xmm7 */
        numeric(0x4146D2BAu, Op::Subps, 2u, 7u, Kind::XmmRegister);
        goto L4146D2BD;
    L4146D2BD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2BDu, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm2 */
        xmm_store((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146D2C1;
    L4146D2C1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2C1u, cpu, fp, flags); /* subss xmm0, xmm5 */
        numeric(0x4146D2C1u, Op::Subss, 0u, 5u, Kind::XmmRegister);
        goto L4146D2C5;
    L4146D2C5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2C5u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146D2CA;
    L4146D2CA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2CAu, cpu, fp, flags); /* movaps xmm5, xmm2 */
        fp.copy_field(xmm(5u), 0, xmm(2u), 0, 16);
        goto L4146D2CD;
    L4146D2CD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2CDu, cpu, fp, flags); /* mulps xmm5, xmm4 */
        numeric(0x4146D2CDu, Op::Mulps, 5u, 4u, Kind::XmmRegister);
        goto L4146D2D0;
    L4146D2D0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2D0u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146D2D3;
    L4146D2D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2D3u, cpu, fp, flags); /* shufps xmm6, xmm5, 0x55 */
        shuffle(6u, 5u, 0x55u, false);
        goto L4146D2D7;
    L4146D2D7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2D7u, cpu, fp, flags); /* addss xmm6, xmm5 */
        numeric(0x4146D2D7u, Op::Addss, 6u, 5u, Kind::XmmRegister);
        goto L4146D2DB;
    L4146D2DB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2DBu, cpu, fp, flags); /* movaps xmm5, xmm0 */
        fp.copy_field(xmm(5u), 0, xmm(0u), 0, 16);
        goto L4146D2DE;
    L4146D2DE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2DEu, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146D2DEu, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146D2E2;
    L4146D2E2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2E2u, cpu, fp, flags); /* addss xmm5, xmm6 */
        numeric(0x4146D2E2u, Op::Addss, 5u, 6u, Kind::XmmRegister);
        goto L4146D2E6;
    L4146D2E6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2E6u, cpu, fp, flags); /* xorps xmm6, xmm6 */
        bit_register(6u, 6u, Bits::Xor);
        goto L4146D2E9;
    L4146D2E9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2E9u, cpu, fp, flags); /* ucomiss xmm5, xmm6 */
        numeric(0x4146D2E9u, Op::Ucomiss, 5u, 6u, Kind::XmmRegister);
        goto L4146D2EC;
    L4146D2EC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2ECu, cpu, fp, flags); /* jae 0x4146d30c */
        if (!below())
            goto L4146D30C;
        goto L4146D2EE;
    L4146D2EE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2EEu, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146D2F1;
    L4146D2F1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2F1u, cpu, fp, flags); /* shufps xmm6, xmm5, 0 */
        shuffle(6u, 5u, 0x0u, false);
        goto L4146D2F5;
    L4146D2F5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2F5u, cpu, fp, flags); /* mulps xmm6, xmm4 */
        numeric(0x4146D2F5u, Op::Mulps, 6u, 4u, Kind::XmmRegister);
        goto L4146D2F8;
    L4146D2F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2F8u, cpu, fp, flags); /* subps xmm2, xmm6 */
        numeric(0x4146D2F8u, Op::Subps, 2u, 6u, Kind::XmmRegister);
        goto L4146D2FB;
    L4146D2FB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2FBu, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm2 */
        xmm_store((g(R::Edi) + 0x24u), 2u, 8u, false, false);
        goto L4146D2FF;
    L4146D2FF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D2FFu, cpu, fp, flags); /* mulss xmm3, xmm5 */
        numeric(0x4146D2FFu, Op::Mulss, 3u, 5u, Kind::XmmRegister);
        goto L4146D303;
    L4146D303:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D303u, cpu, fp, flags); /* subss xmm0, xmm3 */
        numeric(0x4146D303u, Op::Subss, 0u, 3u, Kind::XmmRegister);
        goto L4146D307;
    L4146D307:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D307u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146D30C;
    L4146D30C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D30Cu, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146D314;
    L4146D314:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D314u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146D319;
    L4146D319:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D319u, cpu, fp, flags); /* subss xmm3, xmm1 */
        numeric(0x4146D319u, Op::Subss, 3u, 1u, Kind::XmmRegister);
        goto L4146D31D;
    L4146D31D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D31Du, cpu, fp,
                                        flags); /* mulss xmm3, dword ptr [eax + 0x20] */
        numeric(0x4146D31Du, Op::Mulss, 3u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146D322;
    L4146D322:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D322u, cpu, fp, flags); /* mulss xmm0, xmm3 */
        numeric(0x4146D322u, Op::Mulss, 0u, 3u, Kind::XmmRegister);
        goto L4146D326;
    L4146D326:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D326u, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [ebp - 0x8c] */
        numeric(0x4146D326u, Op::Addss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF74u), 4u,
                true);
        goto L4146D32E;
    L4146D32E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D32Eu, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146D331;
    L4146D331:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D331u, cpu, fp, flags); /* mulps xmm3, xmm2 */
        numeric(0x4146D331u, Op::Mulps, 3u, 2u, Kind::XmmRegister);
        goto L4146D334;
    L4146D334:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D334u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 1u, 8u, true, false);
        goto L4146D33C;
    L4146D33C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D33Cu, cpu, fp, flags); /* addps xmm1, xmm3 */
        numeric(0x4146D33Cu, Op::Addps, 1u, 3u, Kind::XmmRegister);
        goto L4146D33F;
    L4146D33F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D33Fu, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x48], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFFB8u), 1u, 8u, true, false);
        goto L4146D343;
    L4146D343:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D343u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x40], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFC0u), 0u, 4u, true, false);
        goto L4146D348;
    L4146D348:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D348u, cpu, fp, flags); /* mov eax, 0x91eb294 */
        set(R::Eax, 0x91EB294u);
        goto L4146D34D;
    L4146D34D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D34Du, cpu, fp, flags); /* xor eax, 0x74801487 */
        {
            const U result = g(R::Eax) ^ 0x74801487u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146D352;
    L4146D352:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D352u, cpu, fp, flags); /* ror edi, 0x20 */
        rotate(R::Edi, 0x20u, false);
        goto L4146D355;
    L4146D355:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D355u, cpu, fp, flags); /* xor eax, 0x7f9fe618 */
        {
            const U result = g(R::Eax) ^ 0x7F9FE618u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146D35A;
    L4146D35A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D35Au, cpu, fp, flags); /* ror esi, 0x20 */
        rotate(R::Esi, 0x20u, false);
        goto L4146D35D;
    L4146D35D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D35Du, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D35E;
    L4146D35E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D35Eu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D35F;
    L4146D35F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D35Fu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D360;
    L4146D360:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D360u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D361;
    L4146D361:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D361u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146D363;
    L4146D363:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D363u, cpu, fp, flags); /* lea edx, [ebp - 0xa0] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFF60u));
        goto L4146D369;
    L4146D369:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D369u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146D36A;
    L4146D36A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D36Au, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D36B;
    L4146D36B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D36Bu, cpu, fp, flags); /* lea eax, [ebp - 0x48] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFFB8u));
        goto L4146D36E;
    L4146D36E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D36Eu, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D36F;
    L4146D36F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D36Fu, cpu, fp, flags); /* lea eax, [ebp - 0x94] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFF6Cu));
        goto L4146D375;
    L4146D375:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D375u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D376;
    L4146D376:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D376u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146D376u);
        goto L4146D37B;
    L4146D37B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D37Bu, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [ebp - 0x74] */
        xmm_load((g(R::Ebp) + 0xFFFFFF8Cu), 2u, 4u, true, false);
        goto L4146D380;
    L4146D380:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D380u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 0u, 4u, false, false);
        goto L4146D388;
    L4146D388:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D388u, cpu, fp, flags); /* ucomiss xmm0, xmm2 */
        numeric(0x4146D388u, Op::Ucomiss, 0u, 2u, Kind::XmmRegister);
        goto L4146D38B;
    L4146D38B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D38Bu, cpu, fp, flags); /* je 0x4146d493 */
        if (equal())
            goto L4146D493;
        goto L4146D391;
    L4146D391:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D391u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 0x2c] */
        xmm_load((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146D396;
    L4146D396:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D396u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 3u, 4u, true, false);
        goto L4146D39B;
    L4146D39B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D39Bu, cpu, fp, flags); /* movaps xmm5, xmm3 */
        fp.copy_field(xmm(5u), 0, xmm(3u), 0, 16);
        goto L4146D39E;
    L4146D39E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D39Eu, cpu, fp, flags); /* mulss xmm5, xmm0 */
        numeric(0x4146D39Eu, Op::Mulss, 5u, 0u, Kind::XmmRegister);
        goto L4146D3A2;
    L4146D3A2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3A2u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [edi + 0x24] */
        xmm_load((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146D3A7;
    L4146D3A7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3A7u, cpu, fp,
                                        flags); /* movsd xmm4, qword ptr [ebp - 0x88] */
        xmm_load((g(R::Ebp) + 0xFFFFFF78u), 4u, 8u, true, false);
        goto L4146D3AF;
    L4146D3AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3AFu, cpu, fp, flags); /* movaps xmm6, xmm4 */
        fp.copy_field(xmm(6u), 0, xmm(4u), 0, 16);
        goto L4146D3B2;
    L4146D3B2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3B2u, cpu, fp, flags); /* mulps xmm6, xmm1 */
        numeric(0x4146D3B2u, Op::Mulps, 6u, 1u, Kind::XmmRegister);
        goto L4146D3B5;
    L4146D3B5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3B5u, cpu, fp, flags); /* movaps xmm7, xmm6 */
        fp.copy_field(xmm(7u), 0, xmm(6u), 0, 16);
        goto L4146D3B8;
    L4146D3B8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3B8u, cpu, fp, flags); /* shufps xmm7, xmm6, 0x55 */
        shuffle(7u, 6u, 0x55u, false);
        goto L4146D3BC;
    L4146D3BC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3BCu, cpu, fp, flags); /* addss xmm7, xmm6 */
        numeric(0x4146D3BCu, Op::Addss, 7u, 6u, Kind::XmmRegister);
        goto L4146D3C0;
    L4146D3C0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3C0u, cpu, fp, flags); /* addss xmm7, xmm5 */
        numeric(0x4146D3C0u, Op::Addss, 7u, 5u, Kind::XmmRegister);
        goto L4146D3C4;
    L4146D3C4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3C4u, cpu, fp, flags); /* movaps xmm5, xmm7 */
        fp.copy_field(xmm(5u), 0, xmm(7u), 0, 16);
        goto L4146D3C7;
    L4146D3C7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3C7u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146D3C7u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146D3CB;
    L4146D3CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3CBu, cpu, fp, flags); /* shufps xmm7, xmm7, 0 */
        shuffle(7u, 7u, 0x0u, false);
        goto L4146D3CF;
    L4146D3CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3CFu, cpu, fp, flags); /* mulps xmm7, xmm4 */
        numeric(0x4146D3CFu, Op::Mulps, 7u, 4u, Kind::XmmRegister);
        goto L4146D3D2;
    L4146D3D2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3D2u, cpu, fp, flags); /* subps xmm1, xmm7 */
        numeric(0x4146D3D2u, Op::Subps, 1u, 7u, Kind::XmmRegister);
        goto L4146D3D5;
    L4146D3D5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3D5u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm1 */
        xmm_store((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146D3D9;
    L4146D3D9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3D9u, cpu, fp, flags); /* subss xmm0, xmm5 */
        numeric(0x4146D3D9u, Op::Subss, 0u, 5u, Kind::XmmRegister);
        goto L4146D3DD;
    L4146D3DD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3DDu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146D3E2;
    L4146D3E2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3E2u, cpu, fp, flags); /* movaps xmm5, xmm1 */
        fp.copy_field(xmm(5u), 0, xmm(1u), 0, 16);
        goto L4146D3E5;
    L4146D3E5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3E5u, cpu, fp, flags); /* mulps xmm5, xmm4 */
        numeric(0x4146D3E5u, Op::Mulps, 5u, 4u, Kind::XmmRegister);
        goto L4146D3E8;
    L4146D3E8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3E8u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146D3EB;
    L4146D3EB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3EBu, cpu, fp, flags); /* shufps xmm6, xmm5, 0x55 */
        shuffle(6u, 5u, 0x55u, false);
        goto L4146D3EF;
    L4146D3EF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3EFu, cpu, fp, flags); /* addss xmm6, xmm5 */
        numeric(0x4146D3EFu, Op::Addss, 6u, 5u, Kind::XmmRegister);
        goto L4146D3F3;
    L4146D3F3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3F3u, cpu, fp, flags); /* movaps xmm5, xmm0 */
        fp.copy_field(xmm(5u), 0, xmm(0u), 0, 16);
        goto L4146D3F6;
    L4146D3F6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3F6u, cpu, fp, flags); /* mulss xmm5, xmm3 */
        numeric(0x4146D3F6u, Op::Mulss, 5u, 3u, Kind::XmmRegister);
        goto L4146D3FA;
    L4146D3FA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3FAu, cpu, fp, flags); /* addss xmm5, xmm6 */
        numeric(0x4146D3FAu, Op::Addss, 5u, 6u, Kind::XmmRegister);
        goto L4146D3FE;
    L4146D3FE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D3FEu, cpu, fp, flags); /* xorps xmm6, xmm6 */
        bit_register(6u, 6u, Bits::Xor);
        goto L4146D401;
    L4146D401:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D401u, cpu, fp, flags); /* ucomiss xmm5, xmm6 */
        numeric(0x4146D401u, Op::Ucomiss, 5u, 6u, Kind::XmmRegister);
        goto L4146D404;
    L4146D404:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D404u, cpu, fp, flags); /* jae 0x4146d424 */
        if (!below())
            goto L4146D424;
        goto L4146D406;
    L4146D406:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D406u, cpu, fp, flags); /* movaps xmm6, xmm5 */
        fp.copy_field(xmm(6u), 0, xmm(5u), 0, 16);
        goto L4146D409;
    L4146D409:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D409u, cpu, fp, flags); /* shufps xmm6, xmm5, 0 */
        shuffle(6u, 5u, 0x0u, false);
        goto L4146D40D;
    L4146D40D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D40Du, cpu, fp, flags); /* mulps xmm6, xmm4 */
        numeric(0x4146D40Du, Op::Mulps, 6u, 4u, Kind::XmmRegister);
        goto L4146D410;
    L4146D410:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D410u, cpu, fp, flags); /* subps xmm1, xmm6 */
        numeric(0x4146D410u, Op::Subps, 1u, 6u, Kind::XmmRegister);
        goto L4146D413;
    L4146D413:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D413u, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm1 */
        xmm_store((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146D417;
    L4146D417:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D417u, cpu, fp, flags); /* mulss xmm3, xmm5 */
        numeric(0x4146D417u, Op::Mulss, 3u, 5u, Kind::XmmRegister);
        goto L4146D41B;
    L4146D41B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D41Bu, cpu, fp, flags); /* subss xmm0, xmm3 */
        numeric(0x4146D41Bu, Op::Subss, 0u, 3u, Kind::XmmRegister);
        goto L4146D41F;
    L4146D41F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D41Fu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146D424;
    L4146D424:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D424u, cpu, fp,
                                        flags); /* movss xmm3, dword ptr [0x4205a554] */
        xmm_load((0x4205A554u), 3u, 4u, false, false);
        goto L4146D42C;
    L4146D42C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D42Cu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x4223ca04] */
        set(R::Eax, load((0x4223CA04u), 4u, false));
        goto L4146D431;
    L4146D431:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D431u, cpu, fp, flags); /* subss xmm3, xmm2 */
        numeric(0x4146D431u, Op::Subss, 3u, 2u, Kind::XmmRegister);
        goto L4146D435;
    L4146D435:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D435u, cpu, fp,
                                        flags); /* mulss xmm3, dword ptr [eax + 0x20] */
        numeric(0x4146D435u, Op::Mulss, 3u, 0u, Kind::CapturedMemory, (g(R::Eax) + 0x20u), 4u, false);
        goto L4146D43A;
    L4146D43A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D43Au, cpu, fp, flags); /* mulss xmm0, xmm3 */
        numeric(0x4146D43Au, Op::Mulss, 0u, 3u, Kind::XmmRegister);
        goto L4146D43E;
    L4146D43E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D43Eu, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [ebp - 0x8c] */
        numeric(0x4146D43Eu, Op::Addss, 0u, 0u, Kind::CapturedMemory, (g(R::Ebp) + 0xFFFFFF74u), 4u,
                true);
        goto L4146D446;
    L4146D446:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D446u, cpu, fp, flags); /* unpcklps xmm3, xmm3 */
        unpack(3u, 3u, 4u);
        goto L4146D449;
    L4146D449:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D449u, cpu, fp, flags); /* mulps xmm3, xmm1 */
        numeric(0x4146D449u, Op::Mulps, 3u, 1u, Kind::XmmRegister);
        goto L4146D44C;
    L4146D44C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D44Cu, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 1u, 8u, true, false);
        goto L4146D454;
    L4146D454:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D454u, cpu, fp, flags); /* addps xmm1, xmm3 */
        numeric(0x4146D454u, Op::Addps, 1u, 3u, Kind::XmmRegister);
        goto L4146D457;
    L4146D457:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D457u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0x48], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFFB8u), 1u, 8u, true, false);
        goto L4146D45B;
    L4146D45B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D45Bu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x40], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFC0u), 0u, 4u, true, false);
        goto L4146D460;
    L4146D460:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D460u, cpu, fp, flags); /* mov eax, 0x5acbd7c4 */
        set(R::Eax, 0x5ACBD7C4u);
        goto L4146D465;
    L4146D465:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D465u, cpu, fp, flags); /* rol eax, 0x14 */
        rotate(R::Eax, 0x14u, true);
        goto L4146D468;
    L4146D468:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D468u, cpu, fp, flags); /* add eax, 0x2fa450cb */
        {
            const U a = g(R::Eax), b = 0x2FA450CBu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D46D;
    L4146D46D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D46Du, cpu, fp, flags); /* ror eax, 0x1c */
        rotate(R::Eax, 0x1Cu, false);
        goto L4146D470;
    L4146D470:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D470u, cpu, fp, flags); /* ror eax, 9 */
        rotate(R::Eax, 0x9u, false);
        goto L4146D473;
    L4146D473:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D473u, cpu, fp, flags); /* sub eax, 0x435e0fe1 */
        {
            const U a = g(R::Eax), b = 0x435E0FE1u, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146D478;
    L4146D478:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D478u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D479;
    L4146D479:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D479u, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146D47B;
    L4146D47B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D47Bu, cpu, fp, flags); /* lea edx, [ebp - 0xa0] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFF60u));
        goto L4146D481;
    L4146D481:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D481u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146D482;
    L4146D482:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D482u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D483;
    L4146D483:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D483u, cpu, fp, flags); /* lea eax, [ebp - 0x48] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFFB8u));
        goto L4146D486;
    L4146D486:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D486u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D487;
    L4146D487:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D487u, cpu, fp, flags); /* lea eax, [ebp - 0x94] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFF6Cu));
        goto L4146D48D;
    L4146D48D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D48Du, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D48E;
    L4146D48E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D48Eu, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146D48Eu);
        goto L4146D493;
    L4146D493:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D493u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 1u, 8u, true, false);
        goto L4146D49B;
    L4146D49B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D49Bu, cpu, fp, flags); /* movsd qword ptr [edi], xmm1 */
        xmm_store((g(R::Edi)), 1u, 8u, false, false);
        goto L4146D49F;
    L4146D49F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D49Fu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x8c] */
        xmm_load((g(R::Ebp) + 0xFFFFFF74u), 0u, 4u, true, false);
        goto L4146D4A7;
    L4146D4A7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4A7u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 8], xmm0 */
        xmm_store((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146D4AC;
    L4146D4AC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4ACu, cpu, fp, flags); /* jmp 0x4146d4b7 */
        goto L4146D4B7;
    L4146D4AE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4AEu, cpu, fp, flags); /* movsd xmm1, qword ptr [edi] */
        xmm_load((g(R::Edi)), 1u, 8u, false, false);
        goto L4146D4B2;
    L4146D4B2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4B2u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [edi + 8] */
        xmm_load((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146D4B7;
    L4146D4B7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4B7u, cpu, fp,
                                        flags); /* movlps qword ptr [ebp - 0xfc], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFF04u), 1u, 8u, true, false);
        goto L4146D4BE;
    L4146D4BE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4BEu, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [0x42076894] */
        numeric(0x4146D4BEu, Op::Addss, 0u, 0u, Kind::CapturedMemory, (0x42076894u), 4u, false);
        goto L4146D4C6;
    L4146D4C6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4C6u, cpu, fp,
                                        flags); /* subss xmm0, dword ptr [edi + 0x4c] */
        numeric(0x4146D4C6u, Op::Subss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x4Cu), 4u, false);
        goto L4146D4CB;
    L4146D4CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4CBu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0xf4], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF0Cu), 0u, 4u, true, false);
        goto L4146D4D3;
    L4146D4D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4D3u, cpu, fp, flags); /* mov eax, 0x93a682db */
        set(R::Eax, 0x93A682DBu);
        goto L4146D4D8;
    L4146D4D8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4D8u, cpu, fp, flags); /* add eax, 0x7f3441be */
        {
            const U a = g(R::Eax), b = 0x7F3441BEu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D4DD;
    L4146D4DD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4DDu, cpu, fp, flags); /* xor eax, 0x126ae48d */
        {
            const U result = g(R::Eax) ^ 0x126AE48Du;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146D4E2;
    L4146D4E2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4E2u, cpu, fp, flags); /* ror eax, 1 */
        rotate(R::Eax, 0x1u, false);
        goto L4146D4E5;
    L4146D4E5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4E5u, cpu, fp, flags); /* ror eax, 0x13 */
        rotate(R::Eax, 0x13u, false);
        goto L4146D4E8;
    L4146D4E8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4E8u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D4E9;
    L4146D4E9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4E9u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D4EA;
    L4146D4EA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4EAu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D4EB;
    L4146D4EB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4EBu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D4EC;
    L4146D4EC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4ECu, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146D4EE;
    L4146D4EE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4EEu, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146D4EF;
    L4146D4EF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4EFu, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D4F0;
    L4146D4F0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4F0u, cpu, fp, flags); /* lea eax, [ebp - 0xfc] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFF04u));
        goto L4146D4F6;
    L4146D4F6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4F6u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D4F7;
    L4146D4F7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4F7u, cpu, fp, flags); /* push edi */
        cpu.push_word(g(R::Edi));
        goto L4146D4F8;
    L4146D4F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4F8u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146D4F8u);
        goto L4146D4FD;
    L4146D4FD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D4FDu, cpu, fp,
                                        flags); /* movzx eax, byte ptr [ebp - 0x11d] */
        set(R::Eax, load((g(R::Ebp) + 0xFFFFFEE3u), 1u, true));
        goto L4146D504;
    L4146D504:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D504u, cpu, fp,
                                        flags); /* or al, byte ptr [ebp - 0x11e] */
        {
            const U result = part(R::Eax, 8u, 0u) | load((g(R::Ebp) + 0xFFFFFEE2u), 1u, true);
            set_part(R::Eax, 8u, 0u, result);
            logical(result, 8u);
        }
        goto L4146D50A;
    L4146D50A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D50Au, cpu, fp, flags); /* jne 0x4146d54c */
        if (!equal())
            goto L4146D54C;
        goto L4146D50C;
    L4146D50C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D50Cu, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [ebp - 0x148] */
        xmm_load((g(R::Ebp) + 0xFFFFFEB8u), 0u, 8u, true, false);
        goto L4146D514;
    L4146D514:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D514u, cpu, fp, flags); /* movsd qword ptr [edi], xmm0 */
        xmm_store((g(R::Edi)), 0u, 8u, false, false);
        goto L4146D518;
    L4146D518:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D518u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [ebp - 0x140] */
        xmm_load((g(R::Ebp) + 0xFFFFFEC0u), 1u, 4u, true, false);
        goto L4146D520;
    L4146D520:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D520u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 8], xmm1 */
        xmm_store((g(R::Edi) + 0x8u), 1u, 4u, false, false);
        goto L4146D525;
    L4146D525:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D525u, cpu, fp,
                                        flags); /* movss xmm2, dword ptr [ebp - 0x134] */
        xmm_load((g(R::Ebp) + 0xFFFFFECCu), 2u, 4u, true, false);
        goto L4146D52D;
    L4146D52D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D52Du, cpu, fp, flags); /* lea eax, [edi + 0x40] */
        set(R::Eax, (g(R::Edi) + 0x40u));
        goto L4146D530;
    L4146D530:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D530u, cpu, fp,
                                        flags); /* ucomiss xmm2, dword ptr [edi + 0x40] */
        numeric(0x4146D530u, Op::Ucomiss, 2u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x40u), 4u, false);
        goto L4146D534;
    L4146D534:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D534u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [ebp - 0x24] */
        xmm_load((g(R::Ebp) + 0xFFFFFFDCu), 5u, 4u, true, false);
        goto L4146D539;
    L4146D539:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D539u, cpu, fp,
                                        flags); /* movups xmm6, xmmword ptr [ebp - 0xd0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF30u), 6u, 16u, true, false);
        goto L4146D540;
    L4146D540:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D540u, cpu, fp, flags); /* jb 0x4146d569 */
        if (below())
            goto L4146D569;
        goto L4146D542;
    L4146D542:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D542u, cpu, fp, flags); /* movlps qword ptr [edi], xmm0 */
        xmm_store((g(R::Edi)), 0u, 8u, false, false);
        goto L4146D545;
    L4146D545:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D545u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 8], xmm1 */
        xmm_store((g(R::Edi) + 0x8u), 1u, 4u, false, false);
        goto L4146D54A;
    L4146D54A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D54Au, cpu, fp, flags); /* jmp 0x4146d57a */
        goto L4146D57A;
    L4146D54C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D54Cu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x134] */
        xmm_load((g(R::Ebp) + 0xFFFFFECCu), 0u, 4u, true, false);
        goto L4146D554;
    L4146D554:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D554u, cpu, fp, flags); /* lea eax, [edi + 0x40] */
        set(R::Eax, (g(R::Edi) + 0x40u));
        goto L4146D557;
    L4146D557:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D557u, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [edi + 0x40] */
        numeric(0x4146D557u, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x40u), 4u, false);
        goto L4146D55B;
    L4146D55B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D55Bu, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [ebp - 0x24] */
        xmm_load((g(R::Ebp) + 0xFFFFFFDCu), 5u, 4u, true, false);
        goto L4146D560;
    L4146D560:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D560u, cpu, fp,
                                        flags); /* movups xmm6, xmmword ptr [ebp - 0xd0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF30u), 6u, 16u, true, false);
        goto L4146D567;
    L4146D567:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D567u, cpu, fp, flags); /* jae 0x4146d576 */
        if (!below())
            goto L4146D576;
        goto L4146D569;
    L4146D569:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D569u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x3c], eax */
        store((g(R::Ebp) + 0xFFFFFFC4u), g(R::Eax), 4u, true);
        goto L4146D56C;
    L4146D56C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D56Cu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 0u, 4u, true, false);
        goto L4146D574;
    L4146D574:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D574u, cpu, fp, flags); /* jmp 0x4146d5cb */
        goto L4146D5CB;
    L4146D576:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D576u, cpu, fp, flags); /* movsd xmm0, qword ptr [edi] */
        xmm_load((g(R::Edi)), 0u, 8u, false, false);
        goto L4146D57A;
    L4146D57A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D57Au, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x3c], eax */
        store((g(R::Ebp) + 0xFFFFFFC4u), g(R::Eax), 4u, true);
        goto L4146D57D;
    L4146D57D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D57Du, cpu, fp, flags); /* movaps xmm2, xmm5 */
        fp.copy_field(xmm(2u), 0, xmm(5u), 0, 16);
        goto L4146D580;
    L4146D580:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D580u, cpu, fp,
                                        flags); /* movups xmm4, xmmword ptr [ebp - 0x174] */
        xmm_load((g(R::Ebp) + 0xFFFFFE8Cu), 4u, 16u, true, false);
        goto L4146D587;
    L4146D587:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D587u, cpu, fp, flags); /* subss xmm2, xmm4 */
        numeric(0x4146D587u, Op::Subss, 2u, 4u, Kind::XmmRegister);
        goto L4146D58B;
    L4146D58B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D58Bu, cpu, fp, flags); /* mulss xmm2, xmm2 */
        numeric(0x4146D58Bu, Op::Mulss, 2u, 2u, Kind::XmmRegister);
        goto L4146D58F;
    L4146D58F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D58Fu, cpu, fp, flags); /* movaps xmm1, xmm6 */
        fp.copy_field(xmm(1u), 0, xmm(6u), 0, 16);
        goto L4146D592;
    L4146D592:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D592u, cpu, fp,
                                        flags); /* movups xmm3, xmmword ptr [ebp - 0xc0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF40u), 3u, 16u, true, false);
        goto L4146D599;
    L4146D599:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D599u, cpu, fp, flags); /* subss xmm1, xmm3 */
        numeric(0x4146D599u, Op::Subss, 1u, 3u, Kind::XmmRegister);
        goto L4146D59D;
    L4146D59D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D59Du, cpu, fp, flags); /* mulss xmm1, xmm1 */
        numeric(0x4146D59Du, Op::Mulss, 1u, 1u, Kind::XmmRegister);
        goto L4146D5A1;
    L4146D5A1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5A1u, cpu, fp, flags); /* addss xmm1, xmm2 */
        numeric(0x4146D5A1u, Op::Addss, 1u, 2u, Kind::XmmRegister);
        goto L4146D5A5;
    L4146D5A5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5A5u, cpu, fp, flags); /* shufps xmm3, xmm3, 0 */
        shuffle(3u, 3u, 0x0u, false);
        goto L4146D5A9;
    L4146D5A9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5A9u, cpu, fp, flags); /* movss xmm3, xmm4 */
        fp.copy_field(xmm(3u), 0, xmm(4u), 0, 4);
        goto L4146D5AD;
    L4146D5AD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5ADu, cpu, fp, flags); /* subps xmm0, xmm3 */
        numeric(0x4146D5ADu, Op::Subps, 0u, 3u, Kind::XmmRegister);
        goto L4146D5B0;
    L4146D5B0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5B0u, cpu, fp, flags); /* mulps xmm0, xmm0 */
        numeric(0x4146D5B0u, Op::Mulps, 0u, 0u, Kind::XmmRegister);
        goto L4146D5B3;
    L4146D5B3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5B3u, cpu, fp, flags); /* movaps xmm2, xmm0 */
        fp.copy_field(xmm(2u), 0, xmm(0u), 0, 16);
        goto L4146D5B6;
    L4146D5B6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5B6u, cpu, fp, flags); /* shufps xmm2, xmm0, 0x55 */
        shuffle(2u, 0u, 0x55u, false);
        goto L4146D5BA;
    L4146D5BA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5BAu, cpu, fp, flags); /* addss xmm2, xmm0 */
        numeric(0x4146D5BAu, Op::Addss, 2u, 0u, Kind::XmmRegister);
        goto L4146D5BE;
    L4146D5BE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5BEu, cpu, fp, flags); /* ucomiss xmm1, xmm2 */
        numeric(0x4146D5BEu, Op::Ucomiss, 1u, 2u, Kind::XmmRegister);
        goto L4146D5C1;
    L4146D5C1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5C1u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 0u, 4u, true, false);
        goto L4146D5C9;
    L4146D5C9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5C9u, cpu, fp, flags); /* jbe 0x4146d5de */
        if (below_equal())
            goto L4146D5DE;
        goto L4146D5CB;
    L4146D5CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5CBu, cpu, fp, flags); /* movss dword ptr [edi], xmm5 */
        xmm_store((g(R::Edi)), 5u, 4u, false, false);
        goto L4146D5CF;
    L4146D5CF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5CFu, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 4], xmm6 */
        xmm_store((g(R::Edi) + 0x4u), 6u, 8u, false, false);
        goto L4146D5D3;
    L4146D5D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5D3u, cpu, fp,
                                        flags); /* movups xmm1, xmmword ptr [ebp - 0x164] */
        xmm_load((g(R::Ebp) + 0xFFFFFE9Cu), 1u, 16u, true, false);
        goto L4146D5DA;
    L4146D5DA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5DAu, cpu, fp,
                                        flags); /* movlps qword ptr [edi + 0x24], xmm1 */
        xmm_store((g(R::Edi) + 0x24u), 1u, 8u, false, false);
        goto L4146D5DE;
    L4146D5DE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5DEu, cpu, fp,
                                        flags); /* movss dword ptr [edi + 0x2c], xmm0 */
        xmm_store((g(R::Edi) + 0x2Cu), 0u, 4u, false, false);
        goto L4146D5E3;
    L4146D5E3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5E3u, cpu, fp, flags); /* xorps xmm0, xmm0 */
        bit_register(0u, 0u, Bits::Xor);
        goto L4146D5E6;
    L4146D5E6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5E6u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x90], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF70u), 0u, 16u, true, false);
        goto L4146D5ED;
    L4146D5ED:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5EDu, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0xa0], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFF60u), 0u, 16u, true, false);
        goto L4146D5F4;
    L4146D5F4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5F4u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x80], 0 */
        store((g(R::Ebp) + 0xFFFFFF80u), 0x0u, 4u, true);
        goto L4146D5FB;
    L4146D5FB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D5FBu, cpu, fp,
                                        flags); /* movaps xmm1, xmmword ptr [0x4205a5d0] */
        xmm_load((0x4205A5D0u), 1u, 16u, false, true);
        goto L4146D602;
    L4146D602:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D602u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x74], xmm1 */
        xmm_store((g(R::Ebp) + 0xFFFFFF8Cu), 1u, 16u, true, false);
        goto L4146D606;
    L4146D606:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D606u, cpu, fp,
                                        flags); /* movups xmmword ptr [ebp - 0x5c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFA4u), 0u, 16u, true, false);
        goto L4146D60A;
    L4146D60A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D60Au, cpu, fp, flags); /* mov eax, dword ptr [edi + 8] */
        set(R::Eax, load((g(R::Edi) + 0x8u), 4u, false));
        goto L4146D60D;
    L4146D60D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D60Du, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x2c], eax */
        store((g(R::Ebp) + 0xFFFFFFD4u), g(R::Eax), 4u, true);
        goto L4146D610;
    L4146D610:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D610u, cpu, fp, flags); /* movsd xmm0, qword ptr [edi] */
        xmm_load((g(R::Edi)), 0u, 8u, false, false);
        goto L4146D614;
    L4146D614:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D614u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x34], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 0u, 8u, true, false);
        goto L4146D619;
    L4146D619:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D619u, cpu, fp, flags); /* mov eax, dword ptr [edi + 8] */
        set(R::Eax, load((g(R::Edi) + 0x8u), 4u, false));
        goto L4146D61C;
    L4146D61C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D61Cu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x40], eax */
        store((g(R::Ebp) + 0xFFFFFFC0u), g(R::Eax), 4u, true);
        goto L4146D61F;
    L4146D61F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D61Fu, cpu, fp, flags); /* movsd xmm0, qword ptr [edi] */
        xmm_load((g(R::Edi)), 0u, 8u, false, false);
        goto L4146D623;
    L4146D623:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D623u, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x48], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFB8u), 0u, 8u, true, false);
        goto L4146D628;
    L4146D628:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D628u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x2c] */
        xmm_load((g(R::Ebp) + 0xFFFFFFD4u), 0u, 4u, true, false);
        goto L4146D62D;
    L4146D62D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D62Du, cpu, fp,
                                        flags); /* addss xmm0, dword ptr [0x4205a9f8] */
        numeric(0x4146D62Du, Op::Addss, 0u, 0u, Kind::CapturedMemory, (0x4205A9F8u), 4u, false);
        goto L4146D635;
    L4146D635:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D635u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x2c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFD4u), 0u, 4u, true, false);
        goto L4146D63A;
    L4146D63A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D63Au, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x40] */
        xmm_load((g(R::Ebp) + 0xFFFFFFC0u), 0u, 4u, true, false);
        goto L4146D63F;
    L4146D63F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D63Fu, cpu, fp,
                                        flags); /* subss xmm0, dword ptr [edi + 0x4c] */
        numeric(0x4146D63Fu, Op::Subss, 0u, 0u, Kind::CapturedMemory, (g(R::Edi) + 0x4Cu), 4u, false);
        goto L4146D644;
    L4146D644:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D644u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x40], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFC0u), 0u, 4u, true, false);
        goto L4146D649;
    L4146D649:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D649u, cpu, fp, flags); /* mov eax, 0x679b9e66 */
        set(R::Eax, 0x679B9E66u);
        goto L4146D64E;
    L4146D64E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D64Eu, cpu, fp, flags); /* sub eax, 0x73abc29d */
        {
            const U a = g(R::Eax), b = 0x73ABC29Du, result = a - b;
            set(R::Eax, result);
            arithmetic(a, b, result, false, 32u);
        }
        goto L4146D653;
    L4146D653:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D653u, cpu, fp, flags); /* add eax, 0xcb029b8 */
        {
            const U a = g(R::Eax), b = 0xCB029B8u, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D658;
    L4146D658:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D658u, cpu, fp, flags); /* rol eax, 2 */
        rotate(R::Eax, 0x2u, true);
        goto L4146D65B;
    L4146D65B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D65Bu, cpu, fp, flags); /* rol eax, 0x17 */
        rotate(R::Eax, 0x17u, true);
        goto L4146D65E;
    L4146D65E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D65Eu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D65F;
    L4146D65F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D65Fu, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D660;
    L4146D660:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D660u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D661;
    L4146D661:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D661u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D662;
    L4146D662:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D662u, cpu, fp, flags); /* lea esi, [ebp - 0xa0] */
        set(R::Esi, (g(R::Ebp) + 0xFFFFFF60u));
        goto L4146D668;
    L4146D668:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D668u, cpu, fp, flags); /* lea edx, [ebp - 0x34] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146D66B;
    L4146D66B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D66Bu, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146D66D;
    L4146D66D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D66Du, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146D66E;
    L4146D66E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D66Eu, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D66F;
    L4146D66F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D66Fu, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146D670;
    L4146D670:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D670u, cpu, fp, flags); /* push edi */
        cpu.push_word(g(R::Edi));
        goto L4146D671;
    L4146D671:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D671u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146D671u);
        goto L4146D676;
    L4146D676:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D676u, cpu, fp,
                                        flags); /* movsd xmm0, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 0u, 8u, true, false);
        goto L4146D67E;
    L4146D67E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D67Eu, cpu, fp,
                                        flags); /* movsd qword ptr [ebp - 0x34], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFCCu), 0u, 8u, true, false);
        goto L4146D683;
    L4146D683:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D683u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x8c] */
        xmm_load((g(R::Ebp) + 0xFFFFFF74u), 0u, 4u, true, false);
        goto L4146D68B;
    L4146D68B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D68Bu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x2c], xmm0 */
        xmm_store((g(R::Ebp) + 0xFFFFFFD4u), 0u, 4u, true, false);
        goto L4146D690;
    L4146D690:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D690u, cpu, fp, flags); /* mov eax, 0x5061b36c */
        set(R::Eax, 0x5061B36Cu);
        goto L4146D695;
    L4146D695:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D695u, cpu, fp, flags); /* ror eax, 0x19 */
        rotate(R::Eax, 0x19u, false);
        goto L4146D698;
    L4146D698:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D698u, cpu, fp, flags); /* ror eax, 1 */
        rotate(R::Eax, 0x1u, false);
        goto L4146D69B;
    L4146D69B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D69Bu, cpu, fp, flags); /* add eax, 0x5eadc41e */
        {
            const U a = g(R::Eax), b = 0x5EADC41Eu, result = a + b;
            set(R::Eax, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D6A0;
    L4146D6A0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6A0u, cpu, fp, flags); /* xor eax, 0x751bdf39 */
        {
            const U result = g(R::Eax) ^ 0x751BDF39u;
            set(R::Eax, result);
            logical(result, 32u);
        }
        goto L4146D6A5;
    L4146D6A5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6A5u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D6A6;
    L4146D6A6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6A6u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D6A7;
    L4146D6A7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6A7u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D6A8;
    L4146D6A8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6A8u, cpu, fp, flags);
            /* nop  */ /* effective retained NOP */
        goto L4146D6A9;
    L4146D6A9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6A9u, cpu, fp, flags); /* lea edx, [ebp - 0x48] */
        set(R::Edx, (g(R::Ebp) + 0xFFFFFFB8u));
        goto L4146D6AC;
    L4146D6AC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6ACu, cpu, fp, flags); /* mov ecx, edi */
        cpu.reg(R::Ecx) = cpu.reg(R::Edi);
        goto L4146D6AE;
    L4146D6AE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6AEu, cpu, fp, flags); /* push esi */
        cpu.push_word(g(R::Esi));
        goto L4146D6AF;
    L4146D6AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6AFu, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D6B0;
    L4146D6B0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6B0u, cpu, fp, flags); /* push edx */
        cpu.push_word(g(R::Edx));
        goto L4146D6B1;
    L4146D6B1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6B1u, cpu, fp, flags); /* lea eax, [ebp - 0x34] */
        set(R::Eax, (g(R::Ebp) + 0xFFFFFFCCu));
        goto L4146D6B4;
    L4146D6B4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6B4u, cpu, fp, flags); /* push eax */
        cpu.push_word(g(R::Eax));
        goto L4146D6B5;
    L4146D6B5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6B5u, cpu, fp, flags); /* call 0x4146b100 */
        child(Child::Trace, 0x4146D6B5u);
        goto L4146D6BA;
    L4146D6BA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6BAu, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x74] */
        xmm_load((g(R::Ebp) + 0xFFFFFF8Cu), 0u, 4u, true, false);
        goto L4146D6BF;
    L4146D6BF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6BFu, cpu, fp, flags); /* xorps xmm1, xmm1 */
        bit_register(1u, 1u, Bits::Xor);
        goto L4146D6C2;
    L4146D6C2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6C2u, cpu, fp, flags); /* ucomiss xmm1, xmm0 */
        numeric(0x4146D6C2u, Op::Ucomiss, 1u, 0u, Kind::XmmRegister);
        goto L4146D6C5;
    L4146D6C5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6C5u, cpu, fp, flags); /* jae 0x4146c998 */
        if (!below())
            goto L4146C998;
        goto L4146D6CB;
    L4146D6CB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6CBu, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [0x4205a554] */
        numeric(0x4146D6CBu, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (0x4205A554u), 4u, false);
        goto L4146D6D2;
    L4146D6D2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6D2u, cpu, fp, flags); /* jae 0x4146c998 */
        if (!below())
            goto L4146C998;
        goto L4146D6D8;
    L4146D6D8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6D8u, cpu, fp, flags); /* cmp byte ptr [ebp - 0x69], 0 */
        {
            const U a = load((g(R::Ebp) + 0xFFFFFF97u), 1u, true), b = 0x0u;
            arithmetic(a, b, a - b, false, 8u);
        }
        goto L4146D6DC;
    L4146D6DC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6DCu, cpu, fp, flags); /* jne 0x4146c998 */
        if (!equal())
            goto L4146C998;
        goto L4146D6E2;
    L4146D6E2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6E2u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x80] */
        xmm_load((g(R::Ebp) + 0xFFFFFF80u), 0u, 4u, true, false);
        goto L4146D6E7;
    L4146D6E7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6E7u, cpu, fp,
                                        flags); /* mov eax, dword ptr [ebp - 0x3c] */
        set(R::Eax, load((g(R::Ebp) + 0xFFFFFFC4u), 4u, true));
        goto L4146D6EA;
    L4146D6EA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6EAu, cpu, fp,
                                        flags); /* ucomiss xmm0, dword ptr [eax] */
        numeric(0x4146D6EAu, Op::Ucomiss, 0u, 0u, Kind::CapturedMemory, (g(R::Eax)), 4u, false);
        goto L4146D6ED;
    L4146D6ED:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6EDu, cpu, fp, flags); /* jb 0x4146c998 */
        if (below())
            goto L4146C998;
        goto L4146D6F3;
    L4146D6F3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6F3u, cpu, fp,
                                        flags); /* movss xmm1, dword ptr [edi + 8] */
        xmm_load((g(R::Edi) + 0x8u), 1u, 4u, false, false);
        goto L4146D6F8;
    L4146D6F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D6F8u, cpu, fp,
                                        flags); /* movss xmm0, dword ptr [ebp - 0x8c] */
        xmm_load((g(R::Ebp) + 0xFFFFFF74u), 0u, 4u, true, false);
        goto L4146D700;
    L4146D700:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D700u, cpu, fp, flags); /* subss xmm1, xmm0 */
        numeric(0x4146D700u, Op::Subss, 1u, 0u, Kind::XmmRegister);
        goto L4146D704;
    L4146D704:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D704u, cpu, fp,
                                        flags); /* andps xmm1, xmmword ptr [0x4205a540] */
        bit_memory(1u, (0x4205A540u), false, Bits::And);
        goto L4146D70B;
    L4146D70B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D70Bu, cpu, fp,
                                        flags); /* ucomiss xmm1, dword ptr [0x42077480] */
        numeric(0x4146D70Bu, Op::Ucomiss, 1u, 0u, Kind::CapturedMemory, (0x42077480u), 4u, false);
        goto L4146D712;
    L4146D712:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D712u, cpu, fp, flags); /* jbe 0x4146c998 */
        if (below_equal())
            goto L4146C998;
        goto L4146D718;
    L4146D718:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D718u, cpu, fp,
                                        flags); /* movsd xmm1, qword ptr [ebp - 0x94] */
        xmm_load((g(R::Ebp) + 0xFFFFFF6Cu), 1u, 8u, true, false);
        goto L4146D720;
    L4146D720:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D720u, cpu, fp, flags); /* movsd qword ptr [edi], xmm1 */
        xmm_store((g(R::Edi)), 1u, 8u, false, false);
        goto L4146D724;
    L4146D724:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D724u, cpu, fp,
                                        flags); /* movss dword ptr [edi + 8], xmm0 */
        xmm_store((g(R::Edi) + 0x8u), 0u, 4u, false, false);
        goto L4146D729;
    L4146D729:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D729u, cpu, fp, flags); /* jmp 0x4146c998 */
        goto L4146C998;
    L4146D72E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D72Eu, cpu, fp, flags); /* push 0x424fd7a8 */
        cpu.push_word(0x424FD7A8u);
        goto L4146D733;
    L4146D733:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D733u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x24], xmm5 */
        xmm_store((g(R::Ebp) + 0xFFFFFFDCu), 5u, 4u, true, false);
        goto L4146D738;
    L4146D738:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D738u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x4c], ecx */
        store((g(R::Ebp) + 0xFFFFFFB4u), g(R::Ecx), 4u, true);
        goto L4146D73B;
    L4146D73B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D73Bu, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146D73Bu);
        goto L4146D740;
    L4146D740:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D740u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [ebp - 0x4c] */
        set(R::Ecx, load((g(R::Ebp) + 0xFFFFFFB4u), 4u, true));
        goto L4146D743;
    L4146D743:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D743u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [ebp - 0x24] */
        xmm_load((g(R::Ebp) + 0xFFFFFFDCu), 5u, 4u, true, false);
        goto L4146D748;
    L4146D748:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D748u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D74B;
    L4146D74B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D74Bu, cpu, fp,
                                        flags); /* cmp dword ptr [0x424fd7a8], -1 */
        {
            const U a = load((0x424FD7A8u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D752;
    L4146D752:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D752u, cpu, fp, flags); /* jne 0x4146c5b5 */
        if (!equal())
            goto L4146C5B5;
        goto L4146D758;
    L4146D758:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D758u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xa4], esi */
        store((g(R::Ebp) + 0xFFFFFF5Cu), g(R::Esi), 4u, true);
        goto L4146D75E;
    L4146D75E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D75Eu, cpu, fp,
                                        flags); /* mov byte ptr [ebp - 0x1d], bl */
        store((g(R::Ebp) + 0xFFFFFFE3u), part(R::Ebx, 8u, 0u), 1u, true);
        goto L4146D761;
    L4146D761:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D761u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x28], edi */
        store((g(R::Ebp) + 0xFFFFFFD8u), g(R::Edi), 4u, true);
        goto L4146D764;
    L4146D764:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D764u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x424b1c50] */
        set(R::Eax, load((0x424B1C50u), 4u, false));
        goto L4146D769;
    L4146D769:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D769u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146D76F;
    L4146D76F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D76Fu, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146D76Fu));
        goto L4146D776;
    L4146D776:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D776u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146D779;
    L4146D779:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D779u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D77F;
    L4146D77F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D77Fu, cpu, fp, flags); /* jg 0x4146dbc2 */
        if (greater())
            goto L4146DBC2;
        goto L4146D785;
    L4146D785:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D785u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 1 */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0x1u, 4u, true);
        goto L4146D78C;
    L4146D78C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D78Cu, cpu, fp, flags); /* mov ecx, 0x424f4b04 */
        set(R::Ecx, 0x424F4B04u);
        goto L4146D791;
    L4146D791:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D791u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146D793;
    L4146D793:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D793u, cpu, fp, flags); /* push 0xdd6c43f */
        cpu.push_word(0xDD6C43Fu);
        goto L4146D798;
    L4146D798:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D798u, cpu, fp, flags); /* push 0xbc62981a */
        cpu.push_word(0xBC62981Au);
        goto L4146D79D;
    L4146D79D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D79Du, cpu, fp, flags); /* call 0x41b89800 */
        child(Child::Property, 0x4146D79Du);
        goto L4146D7A2;
    L4146D7A2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7A2u, cpu, fp, flags); /* lea ecx, [eax - 0x12001] */
        set(R::Ecx, (g(R::Eax) + 0xFFFEDFFFu));
        goto L4146D7A8;
    L4146D7A8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7A8u, cpu, fp, flags); /* cmp ecx, 0xfffedefe */
        {
            const U a = g(R::Ecx), b = 0xFFFEDEFEu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D7AE;
    L4146D7AE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7AEu, cpu, fp, flags); /* ja 0x4146d7dd */
        if (!(above()))
            unsupported("movement native guard reached opaque alternative");
        goto L4146D7DD;
    L4146D7DD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7DDu, cpu, fp,
                                        flags); /* mov dword ptr [0x424b0020], eax */
        store((0x424B0020u), g(R::Eax), 4u, false);
        goto L4146D7E2;
    L4146D7E2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7E2u, cpu, fp, flags); /* push 0x424fd7a8 */
        cpu.push_word(0x424FD7A8u);
        goto L4146D7E7;
    L4146D7E7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7E7u, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146D7E7u);
        goto L4146D7EC;
    L4146D7EC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7ECu, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D7EF;
    L4146D7EF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7EFu, cpu, fp,
                                        flags); /* mov edi, dword ptr [ebp - 0x28] */
        set(R::Edi, load((g(R::Ebp) + 0xFFFFFFD8u), 4u, true));
        goto L4146D7F2;
    L4146D7F2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7F2u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [ebp - 0x24] */
        xmm_load((g(R::Ebp) + 0xFFFFFFDCu), 5u, 4u, true, false);
        goto L4146D7F7;
    L4146D7F7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7F7u, cpu, fp,
                                        flags); /* movzx ebx, byte ptr [ebp - 0x1d] */
        set(R::Ebx, load((g(R::Ebp) + 0xFFFFFFE3u), 1u, true));
        goto L4146D7FB;
    L4146D7FB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D7FBu, cpu, fp,
                                        flags); /* mov esi, dword ptr [ebp - 0xa4] */
        set(R::Esi, load((g(R::Ebp) + 0xFFFFFF5Cu), 4u, true));
        goto L4146D801;
    L4146D801:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D801u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [ebp - 0x4c] */
        set(R::Ecx, load((g(R::Ebp) + 0xFFFFFFB4u), 4u, true));
        goto L4146D804;
    L4146D804:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D804u, cpu, fp, flags); /* jmp 0x4146c5b5 */
        goto L4146C5B5;
    L4146D809:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D809u, cpu, fp, flags); /* push 0x425006f4 */
        cpu.push_word(0x425006F4u);
        goto L4146D80E;
    L4146D80E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D80Eu, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146D80Eu);
        goto L4146D813;
    L4146D813:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D813u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D816;
    L4146D816:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D816u, cpu, fp,
                                        flags); /* cmp dword ptr [0x425006f4], -1 */
        {
            const U a = load((0x425006F4u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D81D;
    L4146D81D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D81Du, cpu, fp, flags); /* jne 0x4146c1e0 */
        if (!equal())
            goto L4146C1E0;
        goto L4146D823;
    L4146D823:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D823u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0xc0], esi */
        store((g(R::Ebp) + 0xFFFFFF40u), g(R::Esi), 4u, true);
        goto L4146D829;
    L4146D829:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D829u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x28], edi */
        store((g(R::Ebp) + 0xFFFFFFD8u), g(R::Edi), 4u, true);
        goto L4146D82C;
    L4146D82C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D82Cu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x424b1c50] */
        set(R::Eax, load((0x424B1C50u), 4u, false));
        goto L4146D831;
    L4146D831:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D831u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146D837;
    L4146D837:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D837u, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146D837u));
        goto L4146D83E;
    L4146D83E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D83Eu, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146D841;
    L4146D841:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D841u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D847;
    L4146D847:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D847u, cpu, fp, flags); /* jg 0x4146dc19 */
        if (greater())
            goto L4146DC19;
        goto L4146D84D;
    L4146D84D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D84Du, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 0 */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0x0u, 4u, true);
        goto L4146D854;
    L4146D854:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D854u, cpu, fp, flags); /* mov ecx, 0x424f4b04 */
        set(R::Ecx, 0x424F4B04u);
        goto L4146D859;
    L4146D859:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D859u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146D85B;
    L4146D85B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D85Bu, cpu, fp, flags); /* push 0xc947893a */
        cpu.push_word(0xC947893Au);
        goto L4146D860;
    L4146D860:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D860u, cpu, fp, flags); /* push 0x801ee124 */
        cpu.push_word(0x801EE124u);
        goto L4146D865;
    L4146D865:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D865u, cpu, fp, flags); /* call 0x41b89800 */
        child(Child::Property, 0x4146D865u);
        goto L4146D86A;
    L4146D86A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D86Au, cpu, fp, flags); /* lea ecx, [eax - 0x12001] */
        set(R::Ecx, (g(R::Eax) + 0xFFFEDFFFu));
        goto L4146D870;
    L4146D870:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D870u, cpu, fp, flags); /* cmp ecx, 0xfffedefe */
        {
            const U a = g(R::Ecx), b = 0xFFFEDEFEu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D876;
    L4146D876:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D876u, cpu, fp, flags); /* ja 0x4146d89d */
        if (!(above()))
            unsupported("movement native guard reached opaque alternative");
        goto L4146D89D;
    L4146D89D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D89Du, cpu, fp,
                                        flags); /* mov dword ptr [0x425007fc], eax */
        store((0x425007FCu), g(R::Eax), 4u, false);
        goto L4146D8A2;
    L4146D8A2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8A2u, cpu, fp, flags); /* push 0x425006f4 */
        cpu.push_word(0x425006F4u);
        goto L4146D8A7;
    L4146D8A7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8A7u, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146D8A7u);
        goto L4146D8AC;
    L4146D8AC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8ACu, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D8AF;
    L4146D8AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8AFu, cpu, fp,
                                        flags); /* mov edi, dword ptr [ebp - 0x28] */
        set(R::Edi, load((g(R::Ebp) + 0xFFFFFFD8u), 4u, true));
        goto L4146D8B2;
    L4146D8B2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8B2u, cpu, fp, flags); /* mov ebx, dword ptr [ebp + 8] */
        set(R::Ebx, load((g(R::Ebp) + 0x8u), 4u, true));
        goto L4146D8B5;
    L4146D8B5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8B5u, cpu, fp,
                                        flags); /* mov esi, dword ptr [ebp - 0xc0] */
        set(R::Esi, load((g(R::Ebp) + 0xFFFFFF40u), 4u, true));
        goto L4146D8BB;
    L4146D8BB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8BBu, cpu, fp, flags); /* jmp 0x4146c1e0 */
        goto L4146C1E0;
    L4146D8C0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8C0u, cpu, fp, flags); /* push 0x424fdd68 */
        cpu.push_word(0x424FDD68u);
        goto L4146D8C5;
    L4146D8C5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8C5u, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146D8C5u);
        goto L4146D8CA;
    L4146D8CA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8CAu, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D8CD;
    L4146D8CD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8CDu, cpu, fp,
                                        flags); /* cmp dword ptr [0x424fdd68], -1 */
        {
            const U a = load((0x424FDD68u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D8D4;
    L4146D8D4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8D4u, cpu, fp, flags); /* jne 0x4146c63d */
        if (!equal())
            goto L4146C63D;
        goto L4146D8DA;
    L4146D8DA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8DAu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x38], ebx */
        store((g(R::Ebp) + 0xFFFFFFC8u), g(R::Ebx), 4u, true);
        goto L4146D8DD;
    L4146D8DD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8DDu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x4c], esi */
        store((g(R::Ebp) + 0xFFFFFFB4u), g(R::Esi), 4u, true);
        goto L4146D8E0;
    L4146D8E0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8E0u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x28], edi */
        store((g(R::Ebp) + 0xFFFFFFD8u), g(R::Edi), 4u, true);
        goto L4146D8E3;
    L4146D8E3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8E3u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x424b1c50] */
        set(R::Eax, load((0x424B1C50u), 4u, false));
        goto L4146D8E8;
    L4146D8E8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8E8u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146D8EE;
    L4146D8EE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8EEu, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146D8EEu));
        goto L4146D8F5;
    L4146D8F5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8F5u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146D8F8;
    L4146D8F8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8F8u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D8FE;
    L4146D8FE:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D8FEu, cpu, fp, flags); /* jg 0x4146dc70 */
        if (greater())
            goto L4146DC70;
        goto L4146D904;
    L4146D904:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D904u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 2 */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0x2u, 4u, true);
        goto L4146D90B;
    L4146D90B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D90Bu, cpu, fp, flags); /* mov ecx, 0x424f4b04 */
        set(R::Ecx, 0x424F4B04u);
        goto L4146D910;
    L4146D910:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D910u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146D912;
    L4146D912:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D912u, cpu, fp, flags); /* push 0xc0f65740 */
        cpu.push_word(0xC0F65740u);
        goto L4146D917;
    L4146D917:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D917u, cpu, fp, flags); /* push 0xc28f4f37 */
        cpu.push_word(0xC28F4F37u);
        goto L4146D91C;
    L4146D91C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D91Cu, cpu, fp, flags); /* call 0x41b89800 */
        child(Child::Property, 0x4146D91Cu);
        goto L4146D921;
    L4146D921:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D921u, cpu, fp, flags); /* lea ecx, [eax - 0x12001] */
        set(R::Ecx, (g(R::Eax) + 0xFFFEDFFFu));
        goto L4146D927;
    L4146D927:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D927u, cpu, fp, flags); /* cmp ecx, 0xfffedefe */
        {
            const U a = g(R::Ecx), b = 0xFFFEDEFEu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D92D;
    L4146D92D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D92Du, cpu, fp, flags); /* ja 0x4146d951 */
        if (!(above()))
            unsupported("movement native guard reached opaque alternative");
        goto L4146D951;
    L4146D951:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D951u, cpu, fp,
                                        flags); /* mov dword ptr [0x42500358], eax */
        store((0x42500358u), g(R::Eax), 4u, false);
        goto L4146D956;
    L4146D956:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D956u, cpu, fp, flags); /* push 0x424fdd68 */
        cpu.push_word(0x424FDD68u);
        goto L4146D95B;
    L4146D95B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D95Bu, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146D95Bu);
        goto L4146D960;
    L4146D960:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D960u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D963;
    L4146D963:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D963u, cpu, fp,
                                        flags); /* mov edi, dword ptr [ebp - 0x28] */
        set(R::Edi, load((g(R::Ebp) + 0xFFFFFFD8u), 4u, true));
        goto L4146D966;
    L4146D966:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D966u, cpu, fp,
                                        flags); /* mov esi, dword ptr [ebp - 0x4c] */
        set(R::Esi, load((g(R::Ebp) + 0xFFFFFFB4u), 4u, true));
        goto L4146D969;
    L4146D969:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D969u, cpu, fp,
                                        flags); /* mov ebx, dword ptr [ebp - 0x38] */
        set(R::Ebx, load((g(R::Ebp) + 0xFFFFFFC8u), 4u, true));
        goto L4146D96C;
    L4146D96C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D96Cu, cpu, fp, flags); /* jmp 0x4146c63d */
        goto L4146C63D;
    L4146D971:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D971u, cpu, fp, flags); /* push 0x42500884 */
        cpu.push_word(0x42500884u);
        goto L4146D976;
    L4146D976:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D976u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x38], xmm4 */
        xmm_store((g(R::Ebp) + 0xFFFFFFC8u), 4u, 4u, true, false);
        goto L4146D97B;
    L4146D97B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D97Bu, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0xd0], xmm5 */
        xmm_store((g(R::Ebp) + 0xFFFFFF30u), 5u, 4u, true, false);
        goto L4146D983;
    L4146D983:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D983u, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146D983u);
        goto L4146D988;
    L4146D988:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D988u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [ebp - 0xd0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF30u), 5u, 4u, true, false);
        goto L4146D990;
    L4146D990:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D990u, cpu, fp,
                                        flags); /* movss xmm4, dword ptr [ebp - 0x38] */
        xmm_load((g(R::Ebp) + 0xFFFFFFC8u), 4u, 4u, true, false);
        goto L4146D995;
    L4146D995:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D995u, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 2u, 16u, true, false);
        goto L4146D99C;
    L4146D99C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D99Cu, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146D99F;
    L4146D99F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D99Fu, cpu, fp,
                                        flags); /* cmp dword ptr [0x42500884], -1 */
        {
            const U a = load((0x42500884u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D9A6;
    L4146D9A6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9A6u, cpu, fp, flags); /* jne 0x4146c800 */
        if (!equal())
            goto L4146C800;
        goto L4146D9AC;
    L4146D9AC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9ACu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x3c], esi */
        store((g(R::Ebp) + 0xFFFFFFC4u), g(R::Esi), 4u, true);
        goto L4146D9AF;
    L4146D9AF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9AFu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x28], edi */
        store((g(R::Ebp) + 0xFFFFFFD8u), g(R::Edi), 4u, true);
        goto L4146D9B2;
    L4146D9B2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9B2u, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x424b1c50] */
        set(R::Eax, load((0x424B1C50u), 4u, false));
        goto L4146D9B7;
    L4146D9B7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9B7u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146D9BD;
    L4146D9BD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9BDu, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146D9BDu));
        goto L4146D9C4;
    L4146D9C4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9C4u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146D9C7;
    L4146D9C7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9C7u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D9CD;
    L4146D9CD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9CDu, cpu, fp, flags); /* jg 0x4146dcc7 */
        if (greater())
            goto L4146DCC7;
        goto L4146D9D3;
    L4146D9D3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9D3u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 4 */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0x4u, 4u, true);
        goto L4146D9DA;
    L4146D9DA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9DAu, cpu, fp, flags); /* mov ecx, 0x424f4b04 */
        set(R::Ecx, 0x424F4B04u);
        goto L4146D9DF;
    L4146D9DF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9DFu, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146D9E1;
    L4146D9E1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9E1u, cpu, fp, flags); /* push 0x358ec3ad */
        cpu.push_word(0x358EC3ADu);
        goto L4146D9E6;
    L4146D9E6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9E6u, cpu, fp, flags); /* push 0x72822e7f */
        cpu.push_word(0x72822E7Fu);
        goto L4146D9EB;
    L4146D9EB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9EBu, cpu, fp, flags); /* call 0x41b89800 */
        child(Child::Property, 0x4146D9EBu);
        goto L4146D9F0;
    L4146D9F0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9F0u, cpu, fp, flags); /* lea ecx, [eax - 0x12001] */
        set(R::Ecx, (g(R::Eax) + 0xFFFEDFFFu));
        goto L4146D9F6;
    L4146D9F6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9F6u, cpu, fp, flags); /* cmp ecx, 0xfffedefe */
        {
            const U a = g(R::Ecx), b = 0xFFFEDEFEu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146D9FC;
    L4146D9FC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146D9FCu, cpu, fp, flags); /* ja 0x4146da23 */
        if (!(above()))
            unsupported("movement native guard reached opaque alternative");
        goto L4146DA23;
    L4146DA23:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA23u, cpu, fp,
                                        flags); /* mov dword ptr [0x42500850], eax */
        store((0x42500850u), g(R::Eax), 4u, false);
        goto L4146DA28;
    L4146DA28:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA28u, cpu, fp, flags); /* push 0x42500884 */
        cpu.push_word(0x42500884u);
        goto L4146DA2D;
    L4146DA2D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA2Du, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146DA2Du);
        goto L4146DA32;
    L4146DA32:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA32u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DA35;
    L4146DA35:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA35u, cpu, fp,
                                        flags); /* mov edi, dword ptr [ebp - 0x28] */
        set(R::Edi, load((g(R::Ebp) + 0xFFFFFFD8u), 4u, true));
        goto L4146DA38;
    L4146DA38:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA38u, cpu, fp,
                                        flags); /* movups xmm2, xmmword ptr [ebp - 0xe0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF20u), 2u, 16u, true, false);
        goto L4146DA3F;
    L4146DA3F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA3Fu, cpu, fp,
                                        flags); /* movss xmm4, dword ptr [ebp - 0x38] */
        xmm_load((g(R::Ebp) + 0xFFFFFFC8u), 4u, 4u, true, false);
        goto L4146DA44;
    L4146DA44:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA44u, cpu, fp,
                                        flags); /* movss xmm5, dword ptr [ebp - 0xd0] */
        xmm_load((g(R::Ebp) + 0xFFFFFF30u), 5u, 4u, true, false);
        goto L4146DA4C;
    L4146DA4C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA4Cu, cpu, fp,
                                        flags); /* mov esi, dword ptr [ebp - 0x3c] */
        set(R::Esi, load((g(R::Ebp) + 0xFFFFFFC4u), 4u, true));
        goto L4146DA4F;
    L4146DA4F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA4Fu, cpu, fp, flags); /* jmp 0x4146c800 */
        goto L4146C800;
    L4146DA54:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA54u, cpu, fp, flags); /* push 0x424fdd70 */
        cpu.push_word(0x424FDD70u);
        goto L4146DA59;
    L4146DA59:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA59u, cpu, fp,
                                        flags); /* movss dword ptr [ebp - 0x38], xmm4 */
        xmm_store((g(R::Ebp) + 0xFFFFFFC8u), 4u, 4u, true, false);
        goto L4146DA5E;
    L4146DA5E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA5Eu, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146DA5Eu);
        goto L4146DA63;
    L4146DA63:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA63u, cpu, fp,
                                        flags); /* movss xmm4, dword ptr [ebp - 0x38] */
        xmm_load((g(R::Ebp) + 0xFFFFFFC8u), 4u, 4u, true, false);
        goto L4146DA68;
    L4146DA68:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA68u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DA6B;
    L4146DA6B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA6Bu, cpu, fp,
                                        flags); /* cmp dword ptr [0x424fdd70], -1 */
        {
            const U a = load((0x424FDD70u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DA72;
    L4146DA72:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA72u, cpu, fp, flags); /* jne 0x4146c68f */
        if (!equal())
            goto L4146C68F;
        goto L4146DA78;
    L4146DA78:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA78u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x28], edi */
        store((g(R::Ebp) + 0xFFFFFFD8u), g(R::Edi), 4u, true);
        goto L4146DA7B;
    L4146DA7B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA7Bu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x424b1c50] */
        set(R::Eax, load((0x424B1C50u), 4u, false));
        goto L4146DA80;
    L4146DA80:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA80u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146DA86;
    L4146DA86:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA86u, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146DA86u));
        goto L4146DA8D;
    L4146DA8D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA8Du, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146DA90;
    L4146DA90:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA90u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DA96;
    L4146DA96:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA96u, cpu, fp, flags); /* jg 0x4146dd25 */
        if (greater())
            goto L4146DD25;
        goto L4146DA9C;
    L4146DA9C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DA9Cu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 3 */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0x3u, 4u, true);
        goto L4146DAA3;
    L4146DAA3:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAA3u, cpu, fp, flags); /* mov ecx, 0x424f4b04 */
        set(R::Ecx, 0x424F4B04u);
        goto L4146DAA8;
    L4146DAA8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAA8u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146DAAA;
    L4146DAAA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAAAu, cpu, fp, flags); /* push 0x8c03480e */
        cpu.push_word(0x8C03480Eu);
        goto L4146DAAF;
    L4146DAAF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAAFu, cpu, fp, flags); /* push 0x17a05561 */
        cpu.push_word(0x17A05561u);
        goto L4146DAB4;
    L4146DAB4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAB4u, cpu, fp, flags); /* call 0x41b89800 */
        child(Child::Property, 0x4146DAB4u);
        goto L4146DAB9;
    L4146DAB9:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAB9u, cpu, fp, flags); /* lea ecx, [eax - 0x12001] */
        set(R::Ecx, (g(R::Eax) + 0xFFFEDFFFu));
        goto L4146DABF;
    L4146DABF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DABFu, cpu, fp, flags); /* cmp ecx, 0xfffedefe */
        {
            const U a = g(R::Ecx), b = 0xFFFEDEFEu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DAC5;
    L4146DAC5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAC5u, cpu, fp, flags); /* ja 0x4146daf2 */
        if (!(above()))
            unsupported("movement native guard reached opaque alternative");
        goto L4146DAF2;
    L4146DAF2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAF2u, cpu, fp,
                                        flags); /* mov dword ptr [0x425007dc], eax */
        store((0x425007DCu), g(R::Eax), 4u, false);
        goto L4146DAF7;
    L4146DAF7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAF7u, cpu, fp, flags); /* push 0x424fdd70 */
        cpu.push_word(0x424FDD70u);
        goto L4146DAFC;
    L4146DAFC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DAFCu, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146DAFCu);
        goto L4146DB01;
    L4146DB01:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB01u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DB04;
    L4146DB04:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB04u, cpu, fp,
                                        flags); /* mov edi, dword ptr [ebp - 0x28] */
        set(R::Edi, load((g(R::Ebp) + 0xFFFFFFD8u), 4u, true));
        goto L4146DB07;
    L4146DB07:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB07u, cpu, fp,
                                        flags); /* movss xmm4, dword ptr [ebp - 0x38] */
        xmm_load((g(R::Ebp) + 0xFFFFFFC8u), 4u, 4u, true, false);
        goto L4146DB0C;
    L4146DB0C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB0Cu, cpu, fp,
                                        flags); /* movzx ebx, byte ptr [ebp - 0x1d] */
        set(R::Ebx, load((g(R::Ebp) + 0xFFFFFFE3u), 1u, true));
        goto L4146DB10;
    L4146DB10:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB10u, cpu, fp,
                                        flags); /* mov bh, byte ptr [ebp - 0xd0] */
        set_part(R::Ebx, 8u, 8u, load((g(R::Ebp) + 0xFFFFFF30u), 1u, true));
        goto L4146DB16;
    L4146DB16:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB16u, cpu, fp, flags); /* jmp 0x4146c68f */
        goto L4146C68F;
    L4146DB1B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB1Bu, cpu, fp, flags); /* push 0x425007f4 */
        cpu.push_word(0x425007F4u);
        goto L4146DB20;
    L4146DB20:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB20u, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146DB20u);
        goto L4146DB25;
    L4146DB25:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB25u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DB28;
    L4146DB28:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB28u, cpu, fp,
                                        flags); /* cmp dword ptr [0x425007f4], -1 */
        {
            const U a = load((0x425007F4u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DB2F;
    L4146DB2F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB2Fu, cpu, fp, flags); /* jne 0x4146c843 */
        if (!equal())
            goto L4146C843;
        goto L4146DB35;
    L4146DB35:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB35u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x3c], esi */
        store((g(R::Ebp) + 0xFFFFFFC4u), g(R::Esi), 4u, true);
        goto L4146DB38;
    L4146DB38:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB38u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x28], edi */
        store((g(R::Ebp) + 0xFFFFFFD8u), g(R::Edi), 4u, true);
        goto L4146DB3B;
    L4146DB3B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB3Bu, cpu, fp,
                                        flags); /* mov eax, dword ptr [0x424b1c50] */
        set(R::Eax, load((0x424B1C50u), 4u, false));
        goto L4146DB40;
    L4146DB40:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB40u, cpu, fp,
                                        flags); /* mov ecx, dword ptr [0x42518540] */
        set(R::Ecx, load((0x42518540u), 4u, false));
        goto L4146DB46;
    L4146DB46:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB46u, cpu, fp, flags); /* mov edx, dword ptr fs:[0x2c] */
        set(R::Edx, c.data.tls_array_word_for_fs2c_load(0x4146DB46u));
        goto L4146DB4D;
    L4146DB4D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB4Du, cpu, fp,
                                        flags); /* mov ecx, dword ptr [edx + ecx*4] */
        set(R::Ecx, load((g(R::Edx) + g(R::Ecx) * 4u), 4u, false));
        goto L4146DB50;
    L4146DB50:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB50u, cpu, fp, flags); /* cmp eax, dword ptr [ecx + 8] */
        {
            const U a = g(R::Eax), b = load((g(R::Ecx) + 0x8u), 4u, false);
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DB56;
    L4146DB56:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB56u, cpu, fp, flags); /* jg 0x4146dd83 */
        if (greater())
            goto L4146DD83;
        goto L4146DB5C;
    L4146DB5C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB5Cu, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 5 */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0x5u, 4u, true);
        goto L4146DB63;
    L4146DB63:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB63u, cpu, fp, flags); /* mov ecx, 0x424f4b04 */
        set(R::Ecx, 0x424F4B04u);
        goto L4146DB68;
    L4146DB68:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB68u, cpu, fp, flags); /* push 0 */
        cpu.push_word(0x0u);
        goto L4146DB6A;
    L4146DB6A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB6Au, cpu, fp, flags); /* push 0x380d7a3e */
        cpu.push_word(0x380D7A3Eu);
        goto L4146DB6F;
    L4146DB6F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB6Fu, cpu, fp, flags); /* push 0x72822e7f */
        cpu.push_word(0x72822E7Fu);
        goto L4146DB74;
    L4146DB74:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB74u, cpu, fp, flags); /* call 0x41b89800 */
        child(Child::Property, 0x4146DB74u);
        goto L4146DB79;
    L4146DB79:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB79u, cpu, fp, flags); /* lea ecx, [eax - 0x12001] */
        set(R::Ecx, (g(R::Eax) + 0xFFFEDFFFu));
        goto L4146DB7F;
    L4146DB7F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB7Fu, cpu, fp, flags); /* cmp ecx, 0xfffedefe */
        {
            const U a = g(R::Ecx), b = 0xFFFEDEFEu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DB85;
    L4146DB85:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DB85u, cpu, fp, flags); /* ja 0x4146dba5 */
        if (!(above()))
            unsupported("movement native guard reached opaque alternative");
        goto L4146DBA5;
    L4146DBA5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBA5u, cpu, fp,
                                        flags); /* mov dword ptr [0x424fdd60], eax */
        store((0x424FDD60u), g(R::Eax), 4u, false);
        goto L4146DBAA;
    L4146DBAA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBAAu, cpu, fp, flags); /* push 0x425007f4 */
        cpu.push_word(0x425007F4u);
        goto L4146DBAF;
    L4146DBAF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBAFu, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146DBAFu);
        goto L4146DBB4;
    L4146DBB4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBB4u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DBB7;
    L4146DBB7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBB7u, cpu, fp,
                                        flags); /* mov edi, dword ptr [ebp - 0x28] */
        set(R::Edi, load((g(R::Ebp) + 0xFFFFFFD8u), 4u, true));
        goto L4146DBBA;
    L4146DBBA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBBAu, cpu, fp,
                                        flags); /* mov esi, dword ptr [ebp - 0x3c] */
        set(R::Esi, load((g(R::Ebp) + 0xFFFFFFC4u), 4u, true));
        goto L4146DBBD;
    L4146DBBD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBBDu, cpu, fp, flags); /* jmp 0x4146c843 */
        goto L4146C843;
    L4146DBC2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBC2u, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DBC7;
    L4146DBC7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBC7u, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146DBC7u);
        goto L4146DBCC;
    L4146DBCC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBCCu, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DBCF;
    L4146DBCF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBCFu, cpu, fp,
                                        flags); /* cmp dword ptr [0x424b1c50], -1 */
        {
            const U a = load((0x424B1C50u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DBD6;
    L4146DBD6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBD6u, cpu, fp, flags); /* jne 0x4146d785 */
        if (!equal())
            goto L4146D785;
        goto L4146DBDC;
    L4146DBDC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBDCu, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b04], 0 */
        store((0x424F4B04u), 0x0u, 4u, false);
        goto L4146DBE6;
    L4146DBE6:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBE6u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b08], 0 */
        store((0x424F4B08u), 0x0u, 4u, false);
        goto L4146DBF0;
    L4146DBF0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBF0u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b0c], 0 */
        store((0x424F4B0Cu), 0x0u, 4u, false);
        goto L4146DBFA;
    L4146DBFA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBFAu, cpu, fp, flags); /* push 0x412e8b30 */
        cpu.push_word(0x412E8B30u);
        goto L4146DBFF;
    L4146DBFF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DBFFu, cpu, fp, flags); /* call 0x41da7e9b */
        primitive(Algorithm::Register, 0x4146DBFFu);
        goto L4146DC04;
    L4146DC04:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC04u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DC07;
    L4146DC07:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC07u, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DC0C;
    L4146DC0C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC0Cu, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146DC0Cu);
        goto L4146DC11;
    L4146DC11:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC11u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DC14;
    L4146DC14:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC14u, cpu, fp, flags); /* jmp 0x4146d785 */
        goto L4146D785;
    L4146DC19:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC19u, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DC1E;
    L4146DC1E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC1Eu, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146DC1Eu);
        goto L4146DC23;
    L4146DC23:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC23u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DC26;
    L4146DC26:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC26u, cpu, fp,
                                        flags); /* cmp dword ptr [0x424b1c50], -1 */
        {
            const U a = load((0x424B1C50u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DC2D;
    L4146DC2D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC2Du, cpu, fp, flags); /* jne 0x4146d84d */
        if (!equal())
            goto L4146D84D;
        goto L4146DC33;
    L4146DC33:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC33u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b04], 0 */
        store((0x424F4B04u), 0x0u, 4u, false);
        goto L4146DC3D;
    L4146DC3D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC3Du, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b08], 0 */
        store((0x424F4B08u), 0x0u, 4u, false);
        goto L4146DC47;
    L4146DC47:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC47u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b0c], 0 */
        store((0x424F4B0Cu), 0x0u, 4u, false);
        goto L4146DC51;
    L4146DC51:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC51u, cpu, fp, flags); /* push 0x412e8b30 */
        cpu.push_word(0x412E8B30u);
        goto L4146DC56;
    L4146DC56:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC56u, cpu, fp, flags); /* call 0x41da7e9b */
        primitive(Algorithm::Register, 0x4146DC56u);
        goto L4146DC5B;
    L4146DC5B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC5Bu, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DC5E;
    L4146DC5E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC5Eu, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DC63;
    L4146DC63:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC63u, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146DC63u);
        goto L4146DC68;
    L4146DC68:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC68u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DC6B;
    L4146DC6B:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC6Bu, cpu, fp, flags); /* jmp 0x4146d84d */
        goto L4146D84D;
    L4146DC70:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC70u, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DC75;
    L4146DC75:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC75u, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146DC75u);
        goto L4146DC7A;
    L4146DC7A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC7Au, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DC7D;
    L4146DC7D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC7Du, cpu, fp,
                                        flags); /* cmp dword ptr [0x424b1c50], -1 */
        {
            const U a = load((0x424B1C50u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DC84;
    L4146DC84:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC84u, cpu, fp, flags); /* jne 0x4146d904 */
        if (!equal())
            goto L4146D904;
        goto L4146DC8A;
    L4146DC8A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC8Au, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b04], 0 */
        store((0x424F4B04u), 0x0u, 4u, false);
        goto L4146DC94;
    L4146DC94:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC94u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b08], 0 */
        store((0x424F4B08u), 0x0u, 4u, false);
        goto L4146DC9E;
    L4146DC9E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DC9Eu, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b0c], 0 */
        store((0x424F4B0Cu), 0x0u, 4u, false);
        goto L4146DCA8;
    L4146DCA8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCA8u, cpu, fp, flags); /* push 0x412e8b30 */
        cpu.push_word(0x412E8B30u);
        goto L4146DCAD;
    L4146DCAD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCADu, cpu, fp, flags); /* call 0x41da7e9b */
        primitive(Algorithm::Register, 0x4146DCADu);
        goto L4146DCB2;
    L4146DCB2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCB2u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DCB5;
    L4146DCB5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCB5u, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DCBA;
    L4146DCBA:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCBAu, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146DCBAu);
        goto L4146DCBF;
    L4146DCBF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCBFu, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DCC2;
    L4146DCC2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCC2u, cpu, fp, flags); /* jmp 0x4146d904 */
        goto L4146D904;
    L4146DCC7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCC7u, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DCCC;
    L4146DCCC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCCCu, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146DCCCu);
        goto L4146DCD1;
    L4146DCD1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCD1u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DCD4;
    L4146DCD4:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCD4u, cpu, fp,
                                        flags); /* cmp dword ptr [0x424b1c50], -1 */
        {
            const U a = load((0x424B1C50u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DCDB;
    L4146DCDB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCDBu, cpu, fp, flags); /* jne 0x4146d9d3 */
        if (!equal())
            goto L4146D9D3;
        goto L4146DCE1;
    L4146DCE1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCE1u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b04], 0 */
        store((0x424F4B04u), 0x0u, 4u, false);
        goto L4146DCEB;
    L4146DCEB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCEBu, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b08], 0 */
        store((0x424F4B08u), 0x0u, 4u, false);
        goto L4146DCF5;
    L4146DCF5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCF5u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b0c], 0 */
        store((0x424F4B0Cu), 0x0u, 4u, false);
        goto L4146DCFF;
    L4146DCFF:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DCFFu, cpu, fp, flags); /* push 0x412e8b30 */
        cpu.push_word(0x412E8B30u);
        goto L4146DD04;
    L4146DD04:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD04u, cpu, fp, flags); /* call 0x41da7e9b */
        primitive(Algorithm::Register, 0x4146DD04u);
        goto L4146DD09;
    L4146DD09:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD09u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DD0C;
    L4146DD0C:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD0Cu, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DD11;
    L4146DD11:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD11u, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146DD11u);
        goto L4146DD16;
    L4146DD16:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD16u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DD19;
    L4146DD19:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD19u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 4 */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0x4u, 4u, true);
        goto L4146DD20;
    L4146DD20:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD20u, cpu, fp, flags); /* jmp 0x4146d9d3 */
        goto L4146D9D3;
    L4146DD25:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD25u, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DD2A;
    L4146DD2A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD2Au, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146DD2Au);
        goto L4146DD2F;
    L4146DD2F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD2Fu, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DD32;
    L4146DD32:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD32u, cpu, fp,
                                        flags); /* cmp dword ptr [0x424b1c50], -1 */
        {
            const U a = load((0x424B1C50u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DD39;
    L4146DD39:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD39u, cpu, fp, flags); /* jne 0x4146da9c */
        if (!equal())
            goto L4146DA9C;
        goto L4146DD3F;
    L4146DD3F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD3Fu, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b04], 0 */
        store((0x424F4B04u), 0x0u, 4u, false);
        goto L4146DD49;
    L4146DD49:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD49u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b08], 0 */
        store((0x424F4B08u), 0x0u, 4u, false);
        goto L4146DD53;
    L4146DD53:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD53u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b0c], 0 */
        store((0x424F4B0Cu), 0x0u, 4u, false);
        goto L4146DD5D;
    L4146DD5D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD5Du, cpu, fp, flags); /* push 0x412e8b30 */
        cpu.push_word(0x412E8B30u);
        goto L4146DD62;
    L4146DD62:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD62u, cpu, fp, flags); /* call 0x41da7e9b */
        primitive(Algorithm::Register, 0x4146DD62u);
        goto L4146DD67;
    L4146DD67:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD67u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DD6A;
    L4146DD6A:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD6Au, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DD6F;
    L4146DD6F:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD6Fu, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146DD6Fu);
        goto L4146DD74;
    L4146DD74:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD74u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DD77;
    L4146DD77:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD77u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 3 */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0x3u, 4u, true);
        goto L4146DD7E;
    L4146DD7E:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD7Eu, cpu, fp, flags); /* jmp 0x4146da9c */
        goto L4146DA9C;
    L4146DD83:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD83u, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DD88;
    L4146DD88:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD88u, cpu, fp, flags); /* call 0x41da7c6a */
        primitive(Algorithm::Header, 0x4146DD88u);
        goto L4146DD8D;
    L4146DD8D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD8Du, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DD90;
    L4146DD90:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD90u, cpu, fp,
                                        flags); /* cmp dword ptr [0x424b1c50], -1 */
        {
            const U a = load((0x424B1C50u), 4u, false), b = 0xFFFFFFFFu;
            arithmetic(a, b, a - b, false, 32u);
        }
        goto L4146DD97;
    L4146DD97:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD97u, cpu, fp, flags); /* jne 0x4146db5c */
        if (!equal())
            goto L4146DB5C;
        goto L4146DD9D;
    L4146DD9D:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DD9Du, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b04], 0 */
        store((0x424F4B04u), 0x0u, 4u, false);
        goto L4146DDA7;
    L4146DDA7:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDA7u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b08], 0 */
        store((0x424F4B08u), 0x0u, 4u, false);
        goto L4146DDB1;
    L4146DDB1:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDB1u, cpu, fp,
                                        flags); /* mov dword ptr [0x424f4b0c], 0 */
        store((0x424F4B0Cu), 0x0u, 4u, false);
        goto L4146DDBB;
    L4146DDBB:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDBBu, cpu, fp, flags); /* push 0x412e8b30 */
        cpu.push_word(0x412E8B30u);
        goto L4146DDC0;
    L4146DDC0:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDC0u, cpu, fp, flags); /* call 0x41da7e9b */
        primitive(Algorithm::Register, 0x4146DDC0u);
        goto L4146DDC5;
    L4146DDC5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDC5u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DDC8;
    L4146DDC8:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDC8u, cpu, fp, flags); /* push 0x424b1c50 */
        cpu.push_word(0x424B1C50u);
        goto L4146DDCD;
    L4146DDCD:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDCDu, cpu, fp, flags); /* call 0x41da7ce4 */
        primitive(Algorithm::Footer, 0x4146DDCDu);
        goto L4146DDD2;
    L4146DDD2:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDD2u, cpu, fp, flags); /* add esp, 4 */
        {
            const U a = g(R::Esp), b = 0x4u, result = a + b;
            set(R::Esp, result);
            arithmetic(a, b, result, true, 32u);
        }
        goto L4146DDD5;
    L4146DDD5:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDD5u, cpu, fp,
                                        flags); /* mov dword ptr [ebp - 0x10], 5 */
        store((g(R::Ebp) + 0xFFFFFFF0u), 0x5u, 4u, true);
        goto L4146DDDC;
    L4146DDDC:
        FC_MOVEMENT_SHARED_NATIVE_TRACE(0x4146DDDCu, cpu, fp, flags); /* jmp 0x4146db5c */
        goto L4146DB5C;
    }
};
}
} // namespace movement_source_detail

void move_candidate_4146b2e0_with_abi_ordinary(const CandidateNativeCallBoundary& call,
                                               CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                                               CandidateNativeConditionState& flags,
                                               CandidateMovementSharedNativeComponents& c) {
    movement_source_detail::MovementSource(call, cpu, fp, flags, c).run();
}
}
