#include "equipment_history.hpp"
#include "frame.hpp"
#include <algorithm>

namespace scoreboard {
namespace {
constexpr unsigned short vest = 50, suit = 51, kit = 55, knife = 42;
bool IsKnife(unsigned id) noexcept {
    return id == knife || id == 59 || (id >= 500 && id <= 526);
}

void Apply(Player& p, Action action, unsigned short item) noexcept {
    const bool remove = action == Action::Remove;
    if (item == vest || item == suit) {
        p.armor = !remove;
        if (item == suit || remove) p.helmet = !remove;
        return;
    }
    if (item == kit) { p.defuser = !remove; return; }
    if (IsKnife(item)) {
        if (action == Action::Equip) p.active = 0;
        return;
    }
    if (!Icon(item, AllItems)) return;
    // A replacement may arrive before the removal of the old gun.
    const unsigned exclusive = Icon(item, Primary) ? Primary : Icon(item, Pistol) ? Pistol : 0u;
    for (unsigned i = 0; i < p.count; ++i) {
        const auto carried = p.weapons[i];
        if (carried != item && (remove || !exclusive || !Icon(carried, exclusive))) continue;
        if (remove || carried != item) {
            if (p.active == carried) p.active = 0;
            p.weapons[i] = p.weapons[--p.count];
            p.weapons[p.count] = 0;
        } else {
            if (action == Action::Equip) p.active = item;
            return;
        }
        break;
    }
    if (!remove && p.count < 64) {
        p.weapons[p.count++] = item;
        if (action == Action::Equip) p.active = item;
    }
}

void Supplement(Player& gear, const Player& row) noexcept {
    for (unsigned i = 0; i < std::min(row.count, 64u); ++i)
        Apply(gear, Action::Acquire, row.weapons[i]);
    if (row.active) Apply(gear, Action::Equip, row.active);
    gear.armor |= row.armor;
    gear.helmet |= row.helmet;
    gear.defuser |= row.defuser;
}
}

unsigned short ItemId(std::string_view name, int definition) noexcept {
    if (definition > 0 && (Icon(definition, AllItems) || definition == vest ||
        definition == suit || definition == kit || IsKnife(definition)))
        return static_cast<unsigned short>(definition);
    if (name.starts_with("weapon_")) name.remove_prefix(7);
    if (name.starts_with("item_")) name.remove_prefix(5);
    if (name == "kevlar" || name == "armor") return vest;
    if (name == "assaultsuit" || name == "armor_helmet") return suit;
    if (name == "defuser" || name == "cutters") return kit;
    if (name == "knife" || name.starts_with("knife_") || name == "bayonet") return knife;
    if (name == "usp_silencer_off") name = "usp_silencer";
    if (name == "m4a1_silencer_off") name = "m4a1_silencer";
    for (unsigned short id = 1; id <= 83; ++id) {
        if (auto* icon = Icon(id, AllItems); icon && name == icon) return id;
    }
    return 0;
}

void EquipmentHistory::Clear() noexcept {
    for (auto& s : slots_) s = {};
    local_ = {};
}

void EquipmentHistory::Merge(Roster& current, const CoverageMap& coverage, const Markers& people,
                             int self, const Changes& changes, std::uint64_t now, bool listening) noexcept {
    if (!ValidSlot(self) || !people[self]) {
        Clear();
        return;
    }
    if (people[self] != local_ || changes.overflow) Clear();
    local_ = people[self];
    std::array<const Player*,65> rows{};
    for (unsigned i = 0; i < std::min(current.count,64u); ++i) {
        const auto& row = current.players[i];
        if (ValidSlot(row.index)) rows[row.index] = &row;
    }
    // Only keep an inventory while both its account and connection match.
    // Without lifecycle events, bridge short data gaps only.
    for (int i = 1; i <= 64; ++i) {
        auto& slot = slots_[i];
        const auto* row = rows[i];
        if (!people[i] || slot.owner != people[i] ||
            (coverage[i] == Coverage::Dead && !slot.awaiting_live) ||
            (!listening && now - slot.observed > 1500)) slot = {};
        slot.owner = people[i];
        if (coverage[i] == Coverage::Complete || coverage[i] == Coverage::Partial)
            slot.awaiting_live = false;
        const bool regained = !slot.complete && coverage[i] == Coverage::Complete;
        slot.complete = coverage[i] == Coverage::Complete;
        if (slot.blocked || !row || coverage[i] == Coverage::Dead) continue;
        // A dormant entity can repeat the same stale snapshot indefinitely.
        // Reapplying it would undo newer pickups and removals every frame.
        if (regained || slot.snapshot != *row) {
            if (coverage[i] == Coverage::Complete || !people[i]) slot.gear = *row;
            else Supplement(slot.gear, *row);
            slot.snapshot = *row;
        }
        if (coverage[i] == Coverage::Complete) slot.observed = now;
    }
    if (listening && !changes.overflow) {
        for (unsigned n = 0; n < std::min(changes.count, 512u); ++n) {
            const auto& change = changes.entries[n];
            if (change.action == Action::Round) {
                for (auto& slot : slots_) {
                    slot.gear = {};
                    slot.blocked = false;
                    slot.complete = false;
                    slot.awaiting_live = false;
                }
                continue;
            }
            if (change.user <= 0) continue;
            for (int i = 1; i <= 64; ++i) {
                auto& slot = slots_[i];
                if (!slot.owner || slot.owner.user != change.user) continue;
                switch (change.action) {
                case Action::Death: case Action::Leave: case Action::Spawn:
                    slot.gear = {};
                    slot.blocked = change.action != Action::Spawn;
                    slot.complete = false;
                    // Spawn and purchase events can arrive while a distant
                    // entity still carries the previous life state.
                    slot.awaiting_live = change.action == Action::Spawn &&
                        (coverage[i] == Coverage::Missing || coverage[i] == Coverage::Dead);
                    break;
                default:
                    if (!slot.blocked && (coverage[i] != Coverage::Dead || slot.awaiting_live))
                        Apply(slot.gear, change.action, change.item);
                    break;
                }
                break;
            }
        }
    }
    current.count = 0;
    for (int i = 1; i <= 64; ++i) {
        auto& gear = slots_[i].gear;
        if (!gear.count && !gear.armor && !gear.helmet && !gear.defuser) continue;
        gear.index = i;
        current.players[current.count++] = gear;
    }
}
}
