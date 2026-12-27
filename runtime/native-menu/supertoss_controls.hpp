#pragma once

#include "supplied/nl_controls.h"

namespace nl_supertoss {

// The host holds its existing sidebar-lifetime lock for all these operations.
// Destroy each registered root before its native sidebar destructor runs.
class SuperTossControls {
public:
    static constexpr uint32_t MiscellaneousHash = 0xC9B375F9;
    static constexpr uint32_t MainHash = 0x7C9A7F6A;
    static constexpr uint32_t MovementHash = 0x81914834;
    static constexpr uint32_t LabelHash = nl_menu::Hash("neverlose_supertoss");
    static constexpr uint32_t TooltipHash = nl_menu::Hash("neverlose_supertoss_desc");
    static constexpr uint32_t StrengthHash = nl_menu::Hash("neverlose_supertoss_correction_strength");

    SuperTossControls() = default;
    ~SuperTossControls();
    SuperTossControls(const SuperTossControls&) = delete;
    SuperTossControls& operator=(const SuperTossControls&) = delete;

    // Repeated registration of this owner's root succeeds without adding rows.
    // An existing row with the same label owned elsewhere is left untouched.
    bool Register(nl_menu::Node* root);
    void Destroy(nl_menu::Node* root);
    bool Enabled(const nl_menu::Node* published_root) const;
    bool OverriddenOff(const nl_menu::Node* published_root) const noexcept;
    static const char* Text(uint32_t hash) noexcept;

private:
    struct Root {
        nl_menu::Node* sidebar;
        nl_controls::OwnedBool setting;
        nl_menu::Node* strength;
        Root* next;
        Root* next_option;
    };
    Root* roots_{};
    // The menu invokes option callbacks with the row alone. Track the owner
    // explicitly, including temporary sidebars created during config loading.
    inline static Root* options_{};
    static bool __fastcall StrengthVisible(nl_menu::Node*, void*);
    static bool __fastcall RenderStrength(nl_menu::Node*, void*);
    static void RegisterStrength(Root&);
    static void RemoveStrength(Root&);
};

} // namespace nl_supertoss
