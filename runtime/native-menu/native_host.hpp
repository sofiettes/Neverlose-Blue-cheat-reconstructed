#pragma once
#include <cstddef>
#include <cstdint>
#include "auto_throw.hpp"

namespace nl_supertoss { struct GameRuntime; }
namespace nl_supertoss::native_host {
using HookInstaller = bool(*)(uintptr_t, void*, void**, size_t);
using Enabled = bool(*)();
using AutoSettings = AutoThrowSettings(*)();
using Logger = void(*)(const char*);
using HudTick = void(*)(const GameRuntime&, bool scoreboard_held) noexcept;

// Called by the existing native host before its core entry point runs.
bool Start(HookInstaller, Enabled, Logger, HudTick = nullptr, AutoSettings = nullptr) noexcept;
bool Ready() noexcept;
} // namespace nl_supertoss::native_host
