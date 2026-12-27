#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "supertoss_controls.hpp"
#include "strength_ui.hpp"
#include <new>

namespace nl_supertoss {
namespace {
nl_menu::Node* child(nl_menu::Node* parent, uint32_t hash) {
    auto* node = nl_menu::FindChild(parent, hash);
    return node && node->parent == parent ? node : nullptr;
}
}

bool __fastcall SuperTossControls::StrengthVisible(nl_menu::Node* row, void*) {
    for (auto* owner = options_; owner; owner = owner->next_option) {
        if (owner->strength != row) continue;
        const bool enabled = nl_controls::Value(owner->setting.value);
        if (!enabled) correction::Menu().Flush(row);
        return enabled;
    }
    return false;
}

bool __fastcall SuperTossControls::RenderStrength(nl_menu::Node* row, void*) {
    return StrengthVisible(row, nullptr) && correction::Menu().Draw(row);
}

void SuperTossControls::RegisterStrength(Root& owner) {
    auto* toggle = owner.setting.AsNode();
    auto* group = nl_controls::ChildContainer(toggle);
    nl_controls::OwnedBool seed{};
    if (!group) {
        // As with Direct Shot, the first typed child creates the switch's
        // native options collection. Only the collection can own a menu row.
        seed = nl_controls::CreateBool(toggle, nl_menu::Hash("neverlose_supertoss_init"));
        group = seed.container;
    }
    if (group && group != toggle && !nl_menu::FindChild(group, StrengthHash))
        owner.strength = nl_menu::CreateCallbackRow(group, StrengthHash, &RenderStrength);
    // Remove the temporary child before the sidebar is published. The menu
    // owns the cog, click handling, layout, popup and dismiss behavior.
    nl_controls::DestroyBool(seed);
    if (!owner.strength) return;
    owner.next_option = options_;
    options_ = &owner;
    // CreateCallbackRow owns a private table with an always-visible default.
    auto* table = reinterpret_cast<uintptr_t*>(owner.strength->vtable);
    table[0x24 / sizeof(uintptr_t)] = reinterpret_cast<uintptr_t>(&StrengthVisible);
    correction::Menu().Load();
}

void SuperTossControls::RemoveStrength(Root& owner) {
    if (!owner.strength) return;
    correction::Menu().Flush(owner.strength);
    for (auto** slot = &options_; *slot; slot = &(*slot)->next_option) {
        if (*slot != &owner) continue;
        *slot = owner.next_option;
        break;
    }
    nl_menu::Destroy(owner.strength);
    owner.strength = nullptr;
}

SuperTossControls::~SuperTossControls() {
    while (roots_) Destroy(roots_->sidebar);
}

bool SuperTossControls::Register(nl_menu::Node* root) {
    if (!root || root->vtable != nl_menu::SidebarVtable) return false;
    for (auto* owned = roots_; owned; owned = owned->next)
        if (owned->sidebar == root) return true;

    auto* category = child(root, MiscellaneousHash);
    auto* main = child(category, MainHash);
    auto* movement = child(main, MovementHash);
    if (!movement || nl_menu::FindChild(movement, LabelHash)) return false;

    // Allocate ownership before creating any native child. Failed native
    // registration cleans itself up in the supplied CreateBool adapter.
    auto* owned = new (std::nothrow) Root{root, {}, nullptr, nullptr, nullptr};
    if (!owned) return false;
    owned->setting = nl_controls::CreateBool(movement, LabelHash, TooltipHash, false);
    if (!owned->setting) {
        delete owned;
        return false;
    }
    RegisterStrength(*owned);
    owned->next = roots_;
    roots_ = owned;
    return true;
}

void SuperTossControls::Destroy(nl_menu::Node* root) {
    for (auto** slot = &roots_; *slot; slot = &(*slot)->next) {
        auto* owned = *slot;
        if (owned->sidebar != root) continue;
        *slot = owned->next;
        RemoveStrength(*owned);
        nl_controls::DestroyBool(owned->setting);
        delete owned;
        return;
    }
}

bool SuperTossControls::Enabled(const nl_menu::Node* published_root) const {
    for (const auto* owned = roots_; owned; owned = owned->next)
        if (owned->sidebar == published_root) return nl_controls::Value(owned->setting.value);
    return false;
}

bool SuperTossControls::OverriddenOff(const nl_menu::Node* root) const noexcept {
    for (auto* p = roots_; p; p = p->next) {
        if (p->sidebar != root || !p->setting.value) continue;
        // The helper deliberately forces SuperToss off during playback.
        // A saved off switch alone must not disable independent Auto Throw.
        const volatile unsigned char* bytes = p->setting.value->bytes;
        return bytes[0xBE] != 0 && bytes[0xBD] == 0;
    }
    return false;
}

const char* SuperTossControls::Text(uint32_t hash) noexcept {
    if (hash == LabelHash) return "SuperToss";
    if (hash == StrengthHash) return "Correction strength";
    if (hash == TooltipHash)
        return "100% gives the straightest throw. Lower values retain more sideways drift and can increase range.";
    return nullptr;
}

} // namespace nl_supertoss
