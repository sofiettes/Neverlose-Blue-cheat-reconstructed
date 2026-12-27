#pragma once
#include "settings.hpp"
namespace nl_supertoss { struct GameRuntime; }
namespace scoreboard {
Settings Published() noexcept;
void Tick(const nl_supertoss::GameRuntime& game, bool score_held) noexcept;
void StopEquipment() noexcept;
}
