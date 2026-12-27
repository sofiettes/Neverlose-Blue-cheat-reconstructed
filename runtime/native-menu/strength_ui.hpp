#pragma once

#include "correction_strength.hpp"
#include "supplied/nl_imgui.h"
#include <cwchar>
#include <Windows.h>

namespace nl_supertoss::correction {
// A callback row has no typed storage in the native profile. Keep this
// preference beside the DLL. Only menu code touches the file.
struct StrengthUI {
    wchar_t file[MAX_PATH]{};
    bool loaded{};
    const void* pending{};
    decltype(&nl_imgui::SliderInt) slider = &nl_imgui::SliderInt;
    decltype(&nl_imgui::IsMouseDown) mouse_down = &nl_imgui::IsMouseDown;

    void Load() noexcept {
        if (loaded) return;
        loaded = true;
        if (!file[0]) {
            HMODULE module{};
            if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                    reinterpret_cast<LPCWSTR>(this), &module)) return;
            wchar_t path[MAX_PATH]{};
            const auto length = GetModuleFileNameW(module, path, MAX_PATH);
            if (!length || length >= MAX_PATH) return;
            auto* slash = std::wcsrchr(path, L'\\');
            if (!slash) return;
            slash[1] = 0;
            if (std::wcslen(path) + std::wcslen(L"supertoss.ini") >= MAX_PATH) return;
            wcscpy_s(file, path);
            wcscat_s(file, L"supertoss.ini");
        }
        wchar_t value[32]{};
        GetPrivateProfileStringW(L"SuperToss", L"CorrectionPercent", L"100",
                                 value, 32, file);
        wchar_t* end{};
        const auto parsed = std::wcstol(value, &end, 10);
        Set(end != value && !*end && parsed >= 0 && parsed <= 100 ? static_cast<int>(parsed) : 100);
    }

    void Flush(const void* owner) noexcept {
        if (!pending || pending != owner) return;
        pending = nullptr;
        wchar_t number[8]{};
        _itow_s(Get(), number, 10);
        if (file[0]) WritePrivateProfileStringW(L"SuperToss", L"CorrectionPercent", number, file);
    }

    // Only the native switch's options renderer calls this. Use its current
    // item width and ID scope just like the surrounding menu controls.
    bool Draw(const void* owner) noexcept {
        int value = Get();
        const bool changed = slider("Correction strength##SuperToss", &value, 0, 100, "%d%%", 0);
        if (changed) {
            Set(value);
            pending = owner;
        }
        if (pending == owner && !mouse_down(0)) Flush(owner);
        return changed;
    }
};

inline StrengthUI& Menu() noexcept {
    static StrengthUI menu;
    return menu;
}
} // namespace nl_supertoss::correction
