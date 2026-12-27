#pragma once
#include "equipment_history.hpp"

namespace scoreboard {
// Call on the game thread with GAMEEVENTSMANAGER002. Pass nullptr before
// shutting down the listener or releasing the manager. False disables history.
bool ListenEquipment(void* manager) noexcept;
void TakeEquipment(Changes& output) noexcept;
}
