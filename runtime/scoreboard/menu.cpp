#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "menu.hpp"
#include "placement.hpp"
#if __has_include("../supertoss/supplied/nl_imgui.h")
#include "../supertoss/supplied/nl_imgui.h"
#else
#include "../native-menu/supplied/nl_imgui.h"
#endif
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include <new>

namespace scoreboard {
namespace {
constexpr auto Title = nl_menu::Hash("neverlose_scoreboard_equipment");
constexpr auto SharedFeatures = nl_menu::Hash("main_in-game_shared_features");
constexpr auto Tip = nl_menu::Hash("neverlose_scoreboard_equipment_desc");
constexpr auto Show = nl_menu::Hash("neverlose_scoreboard_equipment_show");
constexpr auto Seed = nl_menu::Hash("neverlose_scoreboard_equipment_init");
constexpr auto Scale = nl_menu::Hash("neverlose_scoreboard_equipment_scale");
constexpr auto Tint = nl_menu::Hash("neverlose_scoreboard_equipment_tint");
constexpr wchar_t SectionName[] = L"ScoreboardEquipment";
constexpr wchar_t Filename[] = L"scoreboard.ini";

struct Choice { const char* label; unsigned bit; };
constexpr Choice choices[] = {
    {"Primary", Primary}, {"Pistol", Pistol}, {"Grenades", Grenades},
    {"Zeus", Zeus}, {"C4", C4}, {"Armor", Armor}, {"Defuse kit", DefuseKit}
};
constexpr int KeepPopupOpen = 1 << 0;

const char* selection_text(unsigned items, char (&buffer)[32]) noexcept {
    if (items == AllItems) return "All";
    unsigned count{};
    const char* single{};
    for (const auto& choice : choices) {
        if (!(items & choice.bit)) continue;
        single = choice.label;
        ++count;
    }
    if (count == 1) return single;
    std::snprintf(buffer, sizeof(buffer), "%u selected", count);
    return buffer;
}

// ColorEdit4 keeps its own picker, alpha slider, tooltip and hit testing.
// The ordinary row label is separate so it aligns with Show and Scale.
constexpr int NoInputs = 1 << 5, NoLabel = 1 << 7, AlphaBar = 1 << 16;
float swatch_gap(float width, float text, float square, float inner) noexcept {
    return std::max(inner, width - text - square);
}
void color_row() {
    const auto width = nl_imgui::GetContentRegionAvail().x;
    const auto label = nl_imgui::CalcTextSize("Color");
    const auto square = nl_imgui::GetFrameHeight();
    const auto top = nl_imgui::GetCursorPosY();
    const auto gap = swatch_gap(width, label.x, square, nl_imgui::GetItemInnerSpacing().x);
    nl_imgui::SetCursorPosY(top + std::max(0.f, (square - label.y) * 0.5f));
    nl_imgui::Text("Color");
    nl_imgui::SameLine(0.f, gap);
    nl_imgui::SetCursorPosY(top);
}

nl_menu::Node* child(nl_menu::Node* parent, uint32_t hash) {
    auto* node = nl_menu::FindChild(parent, hash);
    return node && node->parent == parent ? node : nullptr;
}

// The main switch belongs to the profile. Callback widgets share appearance
// across profiles and publish only their numeric values to the scoreboard.
struct Appearance {
    std::atomic<unsigned> show{AllItems};
    std::atomic<int> scale{50};
    std::atomic<uint32_t> tint{0xffffff8cu};
    float editing[4]{1.f, 1.f, 1.f, 140.f / 255.f};
    wchar_t file[MAX_PATH]{};
    bool loaded{};
    const nl_menu::Node* pending{};
    decltype(&nl_imgui::BeginCombo) begin_combo = &nl_imgui::BeginCombo;
    decltype(&nl_imgui::EndCombo) end_combo = &nl_imgui::EndCombo;
    decltype(&nl_imgui::Selectable) selectable = &nl_imgui::Selectable;
    decltype(&nl_imgui::SliderInt) slider = &nl_imgui::SliderInt;
    decltype(&color_row) label = &color_row;
    decltype(&nl_imgui::ColorEdit4) color = &nl_imgui::ColorEdit4;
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
            if (std::wcslen(path) + std::size(Filename) > MAX_PATH) return;
            wcscpy_s(file, path);
            wcscat_s(file, Filename);
        }
        wchar_t value[32]{};
        wchar_t* end{};
        GetPrivateProfileStringW(SectionName, L"Show", L"", value, 32, file);
        const auto items = std::wcstoul(value, &end, 10);
        show = end != value && !*end && value[0] != L'-' && items > 0 && items <= AllItems
            ? static_cast<unsigned>(items) : static_cast<unsigned>(AllItems);
        GetPrivateProfileStringW(SectionName, L"Scale", L"50", value, 32, file);
        const auto size = std::wcstol(value, &end, 10);
        scale = end != value && !*end && size >= 10 && size <= 100 ? static_cast<int>(size) : 50;
        GetPrivateProfileStringW(SectionName, L"RGBA", L"FFFFFF8C", value, 32, file);
        const uint32_t rgba = std::wcslen(value) == 8 && std::wcsspn(value, L"0123456789ABCDEFabcdef") == 8
            ? static_cast<uint32_t>(std::wcstoul(value, nullptr, 16)) : 0xffffff8cu;
        tint = rgba;
        for (int i = 0; i < 4; ++i)
            editing[i] = static_cast<float>((rgba >> (24 - i * 8)) & 255u) / 255.f;
    }

    void Flush(const nl_menu::Node* row) noexcept {
        if (!pending || pending != row) return;
        pending = nullptr;
        if (!file[0]) return;
        wchar_t value[16]{};
        swprintf_s(value, L"%u", show.load());
        WritePrivateProfileStringW(SectionName, L"Show", value, file);
        _itow_s(scale.load(), value, 10);
        WritePrivateProfileStringW(SectionName, L"Scale", value, file);
        swprintf_s(value, L"%08X", static_cast<unsigned>(tint.load()));
        WritePrivateProfileStringW(SectionName, L"RGBA", value, file);
    }

    bool DrawSelection() noexcept {
        const auto current = show.load();
        char buffer[32]{};
        if (!begin_combo("Show##ScoreboardEquipment", selection_text(current, buffer), 0)) return false;
        // All is a shortcut. Picking one category from All isolates it in one click.
        unsigned picked = current == AllItems ? 0u : current;
        if (selectable("All", current == AllItems, KeepPopupOpen, {}, nullptr)) picked = 0;
        for (const auto& choice : choices) {
            if (selectable(choice.label, (picked & choice.bit) != 0, KeepPopupOpen, {}, nullptr))
                picked ^= choice.bit;
        }
        end_combo();
        if (!picked) picked = AllItems;
        if (picked == current) return false;
        show = picked;
        return true;
    }

    bool Draw(nl_menu::Node* row) noexcept {
        bool changed = false;
        if (row->hash == Show) {
            changed = DrawSelection();
        } else if (row->hash == Scale) {
            int current = scale.load();
            changed = slider("Scale##ScoreboardEquipment", &current, 10, 100, "%d%%", 0);
            if (changed) scale = std::clamp(current, 10, 100);
        } else if (row->hash == Tint) {
            label();
            changed = color("Color##ScoreboardEquipment", editing, NoInputs | NoLabel | AlphaBar);
            if (changed) {
                uint32_t rgba{};
                for (auto& channel : editing) {
                    channel = std::isfinite(channel) ? std::clamp(channel, 0.f, 1.f) : 0.f;
                    rgba = (rgba << 8) | static_cast<uint32_t>(channel * 255.f + 0.5f);
                }
                tint = rgba;
            }
        }
        if (changed) pending = row;
        if (pending == row && (row->hash == Show || !mouse_down(0))) Flush(row);
        return changed;
    }
};

Appearance& appearance() noexcept {
    static Appearance state;
    return state;
}
bool __fastcall draw_option(nl_menu::Node* row, void*) {
    return row && appearance().Draw(row);
}
}

struct Controls::Root {
    nl_menu::Node* sidebar{};
    nl_controls::OwnedBool enabled{};
    const nl_controls::Bool* shared{};
    nl_menu::Node* show{};
    nl_menu::Node* scale{};
    nl_menu::Node* tint{};
    Root* next{};

    bool Attach(nl_menu::Node* group) {
        // The In-Game card owns this checkbox for the sidebar's lifetime.
        const auto* row = child(group, SharedFeatures);
        if (row && row->vtable == nl_controls::NativeRuntime().bool_vtable)
            shared = reinterpret_cast<const nl_controls::Bool*>(row);
        enabled = nl_controls::CreateBool(group, Title, Tip, false);
        if (!enabled) return false;
        // Create the standard gear container before replacing its temporary switch.
        auto* options = nl_controls::ChildContainer(enabled.AsNode());
        nl_controls::OwnedBool seed{};
        if (!options) {
            seed = nl_controls::CreateBool(enabled.AsNode(), Seed);
            options = seed.container;
        }
        if (options && options != enabled.AsNode() && !nl_menu::FindChild(options, Show) &&
            !nl_menu::FindChild(options, Scale) && !nl_menu::FindChild(options, Tint))
            show = nl_menu::CreateCallbackRow(options, Show, &draw_option);
        nl_controls::DestroyBool(seed);
        if (!show) return false;
        scale = nl_menu::CreateCallbackRow(options, Scale, &draw_option);
        if (!scale) return false;
        tint = nl_menu::CreateCallbackRow(options, Tint, &draw_option);
        return tint != nullptr;
    }

    ~Root() {
        appearance().Flush(tint);
        appearance().Flush(scale);
        appearance().Flush(show);
        nl_menu::Destroy(tint);
        nl_menu::Destroy(scale);
        nl_menu::Destroy(show);
        nl_controls::DestroyBool(enabled);
    }
};

Controls::~Controls() {
    while (roots_) Destroy(roots_->sidebar);
}

bool Controls::Register(nl_menu::Node* root) {
    if (!root || root->vtable != nl_menu::SidebarVtable) return false;
    for (auto* p = roots_; p; p = p->next)
        if (p->sidebar == root) return true;
    auto* group = child(child(child(root, Category), Section), Group);
    if (!group || nl_menu::FindChild(group, Title)) return false;
    auto* entry = new (std::nothrow) Root;
    if (!entry || !entry->Attach(group)) {
        delete entry;
        return false;
    }
    appearance().Load();
    entry->sidebar = root;
    entry->next = roots_;
    roots_ = entry;
    return true;
}

void Controls::Destroy(nl_menu::Node* root) {
    for (auto** slot = &roots_; *slot; slot = &(*slot)->next) {
        if ((*slot)->sidebar != root) continue;
        auto* entry = *slot;
        *slot = entry->next;
        delete entry;
        return;
    }
}

Settings Controls::Read(const nl_menu::Node* root) const noexcept {
    Settings result{};
    for (auto* p = roots_; p; p = p->next) {
        if (p->sidebar != root) continue;
        result.enabled = nl_controls::Value(p->enabled.value);
        result.shared = nl_controls::Value(p->shared);
        result.show = appearance().show.load();
        result.scale = appearance().scale.load();
        const auto rgba = appearance().tint.load();
        for (int i = 0; i < 4; ++i)
            result.rgba[i] = static_cast<unsigned char>(rgba >> (24 - i * 8));
        break;
    }
    return result;
}

const char* Controls::Text(uint32_t hash) noexcept {
    if (hash == Title) return "Scoreboard Equipment";
    if (hash == Tip) return "Show equipment beside player names on the scoreboard.";
    if (hash == Show) return "Show";
    if (hash == Scale) return "Scale";
    if (hash == Tint) return "Color";
    return nullptr;
}
} // namespace scoreboard
