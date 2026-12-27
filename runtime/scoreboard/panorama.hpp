#pragma once
#include <cstring>

namespace scoreboard {
// Legacy Win32 PanoramaUIEngine001. Check the current target's ancestry
// whenever the previous HUD has gone away. Never use a menu as the HUD.
class Panorama {
    void* engine_{};
    void* hud_{};
    template<class F>
    static F method(void* object, unsigned slot) {
        return reinterpret_cast<F>((*static_cast<void***>(object))[slot]);
    }
    bool Valid(void* panel) const {
        using Fn = bool(__thiscall*)(void*, const void*);
        return panel && method<Fn>(engine_, 36)(engine_, panel);
    }
    static bool IsHud(void* panel) {
        using Fn = const char*(__thiscall*)(void*);
        const char* id = method<Fn>(panel, 9)(panel);
        return id && std::strcmp(id, "CSGOHud") == 0;
    }
public:
    using Fetch = void*(__cdecl*)(const char*, int*);
    bool Bind(Fetch fetch) {
        if (engine_) return true;
        using Get = void*(__thiscall*)(void*);
        auto* api = fetch ? fetch("PanoramaUIEngine001", nullptr) : nullptr;
        if (api) engine_ = method<Get>(api, 11)(api);
        return engine_ != nullptr;
    }
    bool Resolve(bool& fresh) {
        fresh = false;
        if (!engine_) return false;
        if (Valid(hud_) && IsHud(hud_)) return true;
        hud_ = nullptr;
        using Get = void*(__thiscall*)(void*);
        auto* panel = method<Get>(engine_, 56)(engine_);
        for (int i = 0; i < 80 && Valid(panel); ++i) {
            if (IsHud(panel)) {
                hud_ = panel;
                fresh = true;
                return true;
            }
            auto* parent = method<Get>(panel, 25)(panel);
            if (parent == panel) break;
            panel = parent;
        }
        return false;
    }
    bool Display(const char* frame) const {
        if (!frame || !engine_ || !Valid(hud_) || !IsHud(hud_)) return false;
        using Run = int(__thiscall*)(void*, void*, const char*, const char*, int, int, bool, bool);
        method<Run>(engine_, 113)(engine_, hud_, frame, "panorama/layout/hud/hud.xml", 8, 10, false, false);
        return true;
    }
};
}
