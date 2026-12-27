#pragma once
#include "inventory.hpp"
#include "shared.hpp"
#include <string_view>

namespace scoreboard {
enum class Action { Round, Spawn, Death, Leave, Acquire, Equip, Remove };
struct Change {
    Action action{};
    int user{};
    unsigned short item{};
};
struct Changes {
    std::array<Change,512> entries{};
    unsigned count{};
    bool overflow{};
};
unsigned short ItemId(std::string_view name, int definition) noexcept;

class EquipmentHistory {
public:
    void Clear() noexcept;
    void Merge(Roster& current, const CoverageMap& coverage, const Markers& people,
               int self, const Changes& changes, std::uint64_t now, bool listening) noexcept;
private:
    struct Slot {
        Occupant owner{};
        Player gear{}, snapshot{};
        std::uint64_t observed{};
        bool blocked{}, complete{}, awaiting_live{};
    };
    std::array<Slot,65> slots_{};
    Occupant local_{};
};
}
