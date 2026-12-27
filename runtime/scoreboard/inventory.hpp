#pragma once

#include "model.hpp"
#if __has_include("../supertoss/game_bindings.hpp")
#include "../supertoss/game_bindings.hpp"
#else
#include "../native-menu/game_bindings.hpp"
#endif

#include <array>

namespace scoreboard {
// Indexed by player slot, independently of the packed output roster.
enum class Coverage { Missing, Dead, Partial, Complete };
using CoverageMap = std::array<Coverage, 65>;

class Inventory {
public:
    bool Initialize(nl_supertoss::GameRuntime runtime);
    void Sample(Roster& output, CoverageMap* coverage = nullptr) const;

private:
    struct Fields {
        std::optional<size_t> life, health, team, active, definition, armor, helmet, defuser;
        std::array<size_t, 64> slots{};
        unsigned slot_count{};
    };
    nl_supertoss::GameRuntime runtime_{};
    Fields fields_{};
};
}
