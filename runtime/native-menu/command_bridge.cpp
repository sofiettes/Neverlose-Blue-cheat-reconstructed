#include "command_bridge.hpp"

#if !defined(_MSC_VER) || !defined(_M_IX86)
#error The command bridge requires MSVC x86.
#endif

namespace nl_supertoss::command_bridge {
namespace {
void* original_target{};
Before before_callback{};
After after_callback{};
const unsigned int default_mxcsr = 0x1F80;

// Each helper call owns a separate aligned FXSAVE buffer. No machine state is
// stored in globals, so nested calls have independent preservation frames.
__declspec(naked) void Entry() {
    __asm {
        push ebp
        mov ebp, esp

        pushfd
        pushad
        mov eax, esp
        sub esp, 528
        and esp, 0FFFFFFF0h
        mov [esp + 512], eax
        fxsave [esp]
        fninit
        ldmxcsr [default_mxcsr]
        cld
        cmp dword ptr [before_callback], 0
        je before_done
        call dword ptr [before_callback]
    before_done:
        fxrstor [esp]
        mov esp, [esp + 512]
        popad
        popfd

        push dword ptr [ebp + 16]
        push dword ptr [ebp + 12]
        push dword ptr [ebp + 8]
        call dword ptr [original_target]

        pushfd
        pushad
        mov eax, esp
        sub esp, 528
        and esp, 0FFFFFFF0h
        mov [esp + 512], eax
        fxsave [esp]
        fninit
        ldmxcsr [default_mxcsr]
        cld
        cmp dword ptr [after_callback], 0
        je after_done
        // Keep ESP aligned before CALL, including the one argument.
        sub esp, 12
        push dword ptr [ebp + 12]
        call dword ptr [after_callback]
        add esp, 16
        test al, al
        je after_done
        // PUSHAD's saved EAX is at +28. Only its Boolean return byte changes.
        mov edx, [esp + 512]
        mov byte ptr [edx + 28], 0
    after_done:
        fxrstor [esp]
        mov esp, [esp + 512]
        popad
        popfd

        mov esp, ebp
        pop ebp
        ret 12
    }
}
}

bool Configure(void* original, Before before, After after) noexcept {
    if (!original || original == reinterpret_cast<void*>(&Entry)) return false;
    original_target = original;
    before_callback = before;
    after_callback = after;
    return true;
}

bool Ready() noexcept { return original_target != nullptr; }
void* EntryAddress() noexcept { return Ready() ? reinterpret_cast<void*>(&Entry) : nullptr; }

} // namespace nl_supertoss::command_bridge
