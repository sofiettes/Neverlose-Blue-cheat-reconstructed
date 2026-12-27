#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "auto_throw_controls.hpp"
#include "supplied/nl_imgui.h"
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cwchar>
#include <iterator>
#include <new>

namespace nl_supertoss {
namespace {
constexpr auto Title = nl_menu::Hash("neverlose_auto_throw");
constexpr auto Tip = nl_menu::Hash("neverlose_auto_throw_desc");
constexpr auto Seed = nl_menu::Hash("neverlose_auto_throw_init");
constexpr auto Damage = nl_menu::Hash("neverlose_auto_throw_he_damage");
constexpr auto Radius = nl_menu::Hash("neverlose_auto_throw_fire_radius");
constexpr wchar_t Section[] = L"AutoThrow";
constexpr wchar_t FileName[] = L"auto_throw.ini";

nl_menu::Node* child(nl_menu::Node* parent, uint32_t hash) {
    auto* node = nl_menu::FindChild(parent, hash);
    return node && node->parent == parent ? node : nullptr;
}

// Only the menu reads and writes the file. The native checkbox stays in its
// profile, and the callback sliders share preferences across sidebars.
struct AutoThrowUI {
    std::atomic<int> damage{AutoThrowSettings{}.damage};
    std::atomic<int> radius{AutoThrowSettings{}.radius};
    wchar_t file[MAX_PATH]{};
    bool loaded{};
    const void* pending{};
    decltype(&nl_imgui::SliderInt) slider = &nl_imgui::SliderInt;
    decltype(&nl_imgui::IsMouseDown) mouse_down = &nl_imgui::IsMouseDown;

    int ReadInt(const wchar_t* key, int limit, int fallback) const noexcept {
        wchar_t value[32]{};
        const auto n = GetPrivateProfileStringW(Section, key, L"", value, 32, file);
        if (!n || n >= 31) return fallback;
        wchar_t* end{};
        const auto x = std::wcstol(value, &end, 10);
        return end != value && !*end && x >= 0 && x <= limit ? static_cast<int>(x) : fallback;
    }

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
            if (std::wcslen(path) + std::size(FileName) > std::size(file)) return;
            wcscpy_s(file, path);
            wcscat_s(file, FileName);
        }
        damage = ReadInt(L"HEDamage", 100, AutoThrowSettings{}.damage);
        radius = ReadInt(L"FireRadius", 175, AutoThrowSettings{}.radius);
    }

    void Flush(const void* owner) noexcept {
        if (!pending || pending != owner) return;
        pending = nullptr;
        if (!file[0]) return;
        wchar_t value[8]{};
        _itow_s(damage.load(), value, 10);
        WritePrivateProfileStringW(Section, L"HEDamage", value, file);
        _itow_s(radius.load(), value, 10);
        WritePrivateProfileStringW(Section, L"FireRadius", value, file);
    }

    bool Draw(const void* owner, bool he) noexcept {
        auto& current = he ? damage : radius;
        const int limit = he ? 100 : 175;
        int value = current.load();
        const bool changed = slider(he ? "HE damage##AutoThrow" : "Fire radius##AutoThrow",
                                    &value, 0, limit, he ? "%d" : "%d u", 0);
        if (changed) {
            current = std::clamp(value, 0, limit);
            pending = owner;
        }
        if (pending == owner && !mouse_down(0)) Flush(owner);
        return changed;
    }
};

AutoThrowUI& preferences() noexcept {
    static AutoThrowUI ui;
    return ui;
}
}

struct AutoThrowControls::Root {
    nl_menu::Node* sidebar{};
    nl_controls::OwnedBool setting{};
    nl_menu::Node* he{};
    nl_menu::Node* fire{};
    Root* next{};
    Root* next_option{};
    inline static Root* options{};

    // Native callbacks receive the row alone. Resolve its own sidebar even
    // while the host temporarily opens a second profile.
    static Root* Active(nl_menu::Node* row) {
        for (auto* p = options; p; p = p->next_option) {
            if (p->he != row && p->fire != row) continue;
            if (nl_controls::Value(p->setting.value)) return p;
            preferences().Flush(p);
            break;
        }
        return nullptr;
    }
    static bool __fastcall Visible(nl_menu::Node* row, void*) { return Active(row) != nullptr; }
    static bool __fastcall Render(nl_menu::Node* row, void*) {
        auto* p = Active(row);
        return p && preferences().Draw(p, row == p->he);
    }

    bool Attach(nl_menu::Node* card) {
        setting = nl_controls::CreateBool(card, Title, Tip, false);
        if (!setting) return false;
        auto* toggle = setting.AsNode();
        auto* group = nl_controls::ChildContainer(toggle);
        nl_controls::OwnedBool seed{};
        if (!group) {
            // The first typed child creates the native gear group.
            seed = nl_controls::CreateBool(toggle, Seed);
            group = seed.container;
        }
        if (group && group != toggle && !nl_menu::FindChild(group, Damage) &&
            !nl_menu::FindChild(group, Radius))
            he = nl_menu::CreateCallbackRow(group, Damage, &Render);
        nl_controls::DestroyBool(seed);
        if (!he) return false;
        fire = nl_menu::CreateCallbackRow(group, Radius, &Render);
        if (!fire) return false;
        for (auto* row : {he, fire}) {
            auto* table = reinterpret_cast<uintptr_t*>(row->vtable);
            table[0x24 / sizeof(uintptr_t)] = reinterpret_cast<uintptr_t>(&Visible);
        }
        preferences().Load();
        next_option = options;
        options = this;
        return true;
    }

    ~Root() {
        preferences().Flush(this);
        for (auto** slot = &options; *slot; slot = &(*slot)->next_option) {
            if (*slot != this) continue;
            *slot = next_option;
            break;
        }
        nl_menu::Destroy(fire);
        nl_menu::Destroy(he);
        nl_controls::DestroyBool(setting);
    }
};

AutoThrowControls::~AutoThrowControls() {
    while (roots_) Destroy(roots_->sidebar);
}

bool AutoThrowControls::Register(nl_menu::Node* root) {
    if (!root || root->vtable != nl_menu::SidebarVtable) return false;
    for (auto* p = roots_; p; p = p->next)
        if (p->sidebar == root) return true;
    auto* misc = child(root, 0xC9B375F9);
    auto* main = child(misc, 0x7C9A7F6A);
    auto* card = child(main, nl_menu::Hash("main_in-game"));
    if (!card || nl_menu::FindChild(card, Title)) return false;
    auto* entry = new (std::nothrow) Root;
    if (!entry || !entry->Attach(card)) {
        delete entry;
        return false;
    }
    entry->sidebar = root;
    entry->next = roots_;
    roots_ = entry;
    return true;
}

void AutoThrowControls::Destroy(nl_menu::Node* root) {
    for (auto** slot = &roots_; *slot; slot = &(*slot)->next) {
        auto* entry = *slot;
        if (entry->sidebar != root) continue;
        *slot = entry->next;
        delete entry;
        return;
    }
}

AutoThrowSettings AutoThrowControls::Read(const nl_menu::Node* root) const noexcept {
    for (auto* p = roots_; p; p = p->next) {
        if (p->sidebar == root)
            return {nl_controls::Value(p->setting.value), preferences().damage.load(), preferences().radius.load()};
    }
    return {};
}

const char* AutoThrowControls::Text(uint32_t hash) noexcept {
    if (hash == Title) return "Auto Throw";
    if (hash == Damage) return "HE damage";
    if (hash == Radius) return "Fire radius";
    if (hash == Tip)
        return "Pull the pin manually. HE uses minimum damage. Molotov and incendiary grenades use "
               "radius in game units. Set a slider to 0 to disable that type.";
    return nullptr;
}

} // namespace nl_supertoss
