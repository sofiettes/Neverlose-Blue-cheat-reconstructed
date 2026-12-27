#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace scoreboard {
// A slot can be reused. A player can also reconnect to the same slot with
// the same account and a different server user ID.
struct Occupant {
    std::uint64_t account{};
    int user{};
    explicit operator bool() const noexcept { return account && user > 0; }
    bool operator==(const Occupant&) const = default;
};
using Markers = std::array<Occupant, 65>;
constexpr bool ValidSlot(int index) noexcept { return index >= 1 && index <= 64; }

class SharedBadges {
    Markers known_{};
    Occupant local_{};
public:
    using Lookup = Occupant (*)(void*, int) noexcept;
    // Called on the HUD thread. Fresh positives are already tied to the
    // occupant at event time. No slot-only match is allowed for another player.
    bool Frame(std::string& data, bool enabled, int self, const Markers& fresh,
               void* context, Lookup lookup);
};
}
