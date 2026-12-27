#pragma once
#include "shared.hpp"
#include <cstddef>

namespace scoreboard {
using BindCallback = bool (*)(std::uintptr_t, void*, void**, size_t);
bool InstallShared(BindCallback bind) noexcept;
Occupant ReadOccupant(void* engine, int index) noexcept;
// Pass nullptr to stop collecting and discard any pending events.
void CollectMarkers(void* engine, Markers& output) noexcept;
}
