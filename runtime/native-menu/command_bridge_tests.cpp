#include "command_bridge.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
using namespace nl_supertoss::command_bridge;
int checks{};
void check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}

void* bridge_entry{};
void* command_to_pass{};
bool suppress_boolean{};
bool fill_input_stack{};
std::uint32_t command_stage{}, sequence{}, before_count{}, after_count{};
std::uint32_t before_sequence{}, after_sequence{}, after_stage{};
void* after_command{};
std::uint32_t before_flags{}, after_flags{};
std::uint32_t input_bits{}, original_bits{}, original_stage{};
void* original_command{};
std::uint32_t* original_slot{};
std::uint32_t original_ecx{}, original_edx{}, original_ebx{}, original_esi{}, original_edi{};
std::uint32_t original_flags{}, return_eax{}, captured_eax{}, captured_ecx{}, captured_edx{};
std::uint32_t captured_ebx{}, captured_esi{}, captured_edi{}, captured_flags{};
std::uintptr_t before_sp{}, after_sp{};
std::uint16_t initial_cw = 0x037F, returned_cw = 0x077F, callback_cw = 0x0F7F;
std::uint16_t original_cw{}, captured_cw{}, original_sw{}, captured_sw{};
std::uint32_t initial_csr = 0x1F80, returned_csr = 0x3F80, callback_csr = 0x7F80;
std::uint32_t original_csr{}, captured_csr{};
alignas(16) std::array<std::byte, 512> caller_fp_state{};
alignas(16) std::array<std::byte, 512> original_fp_state{}, before_fp_state{}, after_fp_state{};
alignas(16) std::array<std::uint32_t, 4> initial_xmm0{0x3F800000, 0x7FC12345, 0x80000000, 0x41000000};
alignas(16) std::array<std::uint32_t, 4> initial_xmm7{0x40000000, 0x40400000, 0x40800000, 0x40A00000};
alignas(16) std::array<std::uint32_t, 4> returned_xmm0{0xBF800000, 0x7FC54321, 0, 0x41800000};
alignas(16) std::array<std::uint32_t, 4> returned_xmm7{0xC0000000, 0xC0400000, 0xC0800000, 0xC0A00000};
alignas(16) std::array<std::uint32_t, 4> original_xmm0{}, original_xmm7{};
alignas(16) std::array<std::uint32_t, 4> captured_xmm0{}, captured_xmm7{};

void __cdecl Before() noexcept {
    __asm {
        pushfd
        pop dword ptr [before_flags]
        fxsave [before_fp_state]
        fldcw [callback_cw]
        ldmxcsr [callback_csr]
        fld1
        pxor xmm0, xmm0
        pxor xmm7, xmm7
    }
    ++before_count;
    before_sequence = sequence;
    sequence = 1;
    *static_cast<std::uint32_t*>(command_to_pass) = 1;
}

bool __cdecl After(void* command) noexcept {
    __asm {
        pushfd
        pop dword ptr [after_flags]
        fxsave [after_fp_state]
        fldcw [callback_cw]
        ldmxcsr [callback_csr]
        fld1
        pxor xmm0, xmm0
        pxor xmm7, xmm7
    }
    ++after_count;
    after_command = command;
    after_sequence = sequence;
    after_stage = *static_cast<std::uint32_t*>(command);
    sequence = 3;
    *static_cast<std::uint32_t*>(command) = 3;
    return suppress_boolean;
}

// A synthetic callee with the documented register/stack protocol. It writes
// through the caller-owned slot and returns a distinct machine state so both
// sides of the adapter's helper preservation can be checked independently.
__declspec(naked) void __stdcall Original(float, void*, std::uint32_t*) {
    __asm {
        push ebp
        mov ebp, esp
        pushfd
        pop dword ptr [original_flags]
        mov [original_ecx], ecx
        mov [original_edx], edx
        mov [original_ebx], ebx
        mov [original_esi], esi
        mov [original_edi], edi
        mov eax, [ebp + 8]
        mov [original_bits], eax
        mov eax, [ebp + 12]
        mov [original_command], eax
        mov edx, [eax]
        mov [original_stage], edx
        mov dword ptr [eax], 2
        mov dword ptr [sequence], 2
        mov eax, [ebp + 16]
        mov [original_slot], eax
        mov dword ptr [eax], 0BADA5501h
        fnstcw [original_cw]
        fnstsw [original_sw]
        stmxcsr [original_csr]
        movaps xmmword ptr [original_xmm0], xmm0
        movaps xmmword ptr [original_xmm7], xmm7
        fxsave [original_fp_state]

        fninit
        fldcw [returned_cw]
        ldmxcsr [returned_csr]
        fld1
        movaps xmm0, xmmword ptr [returned_xmm0]
        movaps xmm7, xmmword ptr [returned_xmm7]
        mov ecx, 0EC001122h
        mov edx, 0ED003344h
        mov eax, [return_eax]
        stc
        pop ebp
        ret 12
    }
}

// This source shim gives the adapter a real caller-owned saved-register slot.
__declspec(naked) std::uint32_t __stdcall Outer(float, void*) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esp
        push dword ptr [ebp + 12]
        push dword ptr [ebp + 8]
        call dword ptr [bridge_entry]
        pop ebx
        pop ebp
        ret 8
    }
}

void Invoke() {
    __asm {
        fxsave [caller_fp_state]
        push ebx
        push esi
        push edi
        mov [before_sp], esp
        fninit
        fldcw [initial_cw]
        ldmxcsr [initial_csr]
        cmp byte ptr [fill_input_stack], 0
        je stack_ready
        fld1
        fld1
        fld1
        fld1
        fld1
        fld1
        fld1
        fld1
    stack_ready:
        movaps xmm0, xmmword ptr [initial_xmm0]
        movaps xmm7, xmmword ptr [initial_xmm7]
        mov ecx, 0EC776655h
        mov edx, 0ED443322h
        mov ebx, 0EB101010h
        mov esi, 0E5222222h
        mov edi, 0ED333333h
        cmp eax, eax
        std
        push dword ptr [command_to_pass]
        push dword ptr [input_bits]
        call Outer
        mov [captured_eax], eax
        mov [captured_ecx], ecx
        mov [captured_edx], edx
        mov [captured_ebx], ebx
        mov [captured_esi], esi
        mov [captured_edi], edi
        pushfd
        pop dword ptr [captured_flags]
        fnstcw [captured_cw]
        fnstsw [captured_sw]
        stmxcsr [captured_csr]
        movaps xmmword ptr [captured_xmm0], xmm0
        movaps xmmword ptr [captured_xmm7], xmm7
        mov [after_sp], esp
        cld
        pop edi
        pop esi
        pop ebx
        fxrstor [caller_fp_state]
    }
}

void run(bool before, bool after, std::uint32_t bits, std::uint32_t result,
         bool suppress = false, bool full_stack = false) {
    check(Configure(reinterpret_cast<void*>(&Original), before ? &Before : nullptr,
                    after ? &After : nullptr), "valid configuration rejected");
    bridge_entry = EntryAddress();
    input_bits = bits;
    return_eax = result;
    before_count = after_count = sequence = 0;
    command_stage = 0;
    command_to_pass = &command_stage;
    suppress_boolean = suppress;
    fill_input_stack = full_stack;
    before_flags = after_flags = 0xFFFFFFFF;
    after_command = nullptr;
    Invoke();

    check(before_count == (before ? 1u : 0u) && after_count == (after ? 1u : 0u), "callback count changed");
    check(original_bits == bits && original_command == &command_stage, "stack arguments changed");
    check(reinterpret_cast<std::uintptr_t>(original_slot) == before_sp - 20, "caller-owned slot was replaced");
    check(captured_ebx == 0xBADA5501, "saved-register update did not reach the caller");
    check(original_ecx == 0xEC776655 && original_edx == 0xED443322 && original_ebx == 0xEB101010,
          "incoming register arguments changed");
    check(original_esi == 0xE5222222 && original_edi == 0xED333333, "nonvolatile register changed");
    const auto expected_result = after && suppress ? result & 0xFFFFFF00u : result;
    check(captured_eax == expected_result, "original return value changed outside opt-in Boolean suppression");
    check(captured_ecx == 0xEC001122 && captured_edx == 0xED003344, "post callback changed original registers");
    check(captured_esi == 0xE5222222 && captured_edi == 0xED333333 && before_sp == after_sp,
          "callee cleanup or nonvolatile registers changed");
    check((original_flags & 0x441) == 0x440 && (captured_flags & 0x441) == 0x441,
          "original or returned flags changed");
    check((!before || (before_flags & 0x400) == 0) && (!after || (after_flags & 0x400) == 0),
          "helper received a set direction flag");
    check(original_cw == initial_cw && original_csr == initial_csr && (original_sw & 0x3800) == 0,
          "before callback leaked floating-point state");
    check(original_fp_state[4] == (full_stack ? std::byte{0xFF} : std::byte{}),
          "before callback changed the original x87 stack");
    check(captured_cw == returned_cw && captured_csr == returned_csr && (captured_sw & 0x3800) == 0x3800,
          "after callback changed original floating-point state");
    check(original_xmm0 == initial_xmm0 && original_xmm7 == initial_xmm7,
          "before callback changed SIMD inputs");
    check(captured_xmm0 == returned_xmm0 && captured_xmm7 == returned_xmm7,
          "after callback changed SIMD return state");
    check(original_stage == (before ? 1u : 0u) && command_stage == (after ? 3u : 2u),
          "callback ordering or command mutation changed");
    check((!before || before_sequence == 0) && (!after || (after_sequence == 2 && after_stage == 2 && after_command == &command_stage)),
          "helper sequencing changed");
    auto defaults = [](const std::array<std::byte, 512>& state) {
        std::uint16_t control{};
        std::uint32_t mxcsr{};
        std::memcpy(&control, state.data(), sizeof(control));
        std::memcpy(&mxcsr, state.data() + 24, sizeof(mxcsr));
        return control == 0x037F && mxcsr == 0x1F80 && state[4] == std::byte{};
    };
    check((!before || defaults(before_fp_state)) && (!after || defaults(after_fp_state)),
          "helpers inherited a live x87 stack or nondefault control state");
}

struct SyntheticCommand {
    std::uint32_t stage;
    float angle;
};
bool change_command{};
float corrected_angle{};
bool __cdecl AdjustAngle(void* command) noexcept {
    auto& value = static_cast<SyntheticCommand*>(command)->angle;
    const float previous = value;
    if (change_command) value = corrected_angle;
    return value != previous;
}

void camera_semantics() {
    check(Configure(reinterpret_cast<void*>(&Original), nullptr, &AdjustAngle), "camera configuration rejected");
    bridge_entry = EntryAddress();
    for (bool original_boolean : {false, true}) {
        for (bool active : {false, true}) {
            for (float correction : {0.0f, -23.0f, 19.0f}) {
                SyntheticCommand command{0, 37.0f};
                float camera = command.angle;
                command_to_pass = &command;
                fill_input_stack = false;
                change_command = active;
                corrected_angle = command.angle + correction;
                const bool changed = active && correction != 0;
                return_eax = original_boolean ? 0x12345601u : 0x12345600u;
                input_bits = 0x3C888889;
                Invoke();
                // This host consumes the native Boolean in the same way as a
                // caller that conditionally copies command angles to its view.
                if (captured_eax & 0xFF) camera = command.angle;
                check(command.angle == (active ? corrected_angle : 37.0f), "command correction did not apply");
                check(camera == 37.0f, "corrected command leaked into the host camera");
                check(captured_eax == (changed ? return_eax & 0xFFFFFF00u : return_eax),
                      "unchanged command altered the original Boolean or upper EAX");
                check(before_sp == after_sp && captured_ebx == 0xBADA5501, "camera path changed caller protocol");
            }
        }
    }
}
}

int main() {
    try {
        check(!Ready() && !EntryAddress(), "unconfigured bridge published an entry");
        check(!Configure(nullptr), "null original accepted");
        for (bool before : {false, true})
            for (bool after : {false, true})
                for (std::uint32_t bits : {0u, 0x80000000u, 0x3F000000u, 0x7FC12345u})
                    for (std::uint32_t result : {0xABCDE100u, 0xABCDE101u})
                        run(before, after, bits, result);
        for (int i = 0; i < 2048; ++i)
            run(true, true, static_cast<std::uint32_t>(i), i % 2 ? 0xABCDEF01u : 0xABCDEF00u);
        for (std::uint32_t result : {0x11223300u, 0x11223301u})
            run(true, true, 0x3F000000u, result, true);
        for (bool before : {false, true})
            for (bool after : {false, true})
                run(before, after, 0x3F000000u, 0x12345601u, false, true);
        camera_semantics();
        const auto entry = EntryAddress();
        check(!Configure(entry) && Ready() && EntryAddress() == entry, "self recursion was accepted");
        check(!Configure(nullptr) && EntryAddress() == entry, "invalid reconfiguration discarded state");
        std::cout << "Passed " << checks << " synthetic command ABI checks\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
