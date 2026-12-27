#pragma once

namespace nl_supertoss::command_bridge {

using Before = void(__cdecl*)() noexcept;
// True suppresses only the original Boolean AL return. This lets a host keep
// its camera when an after-callback deliberately changes command angles.
using After = bool(__cdecl*)(void* command) noexcept;

// The original entry receives a float, command pointer and caller-owned saved
// register slot on its stack and removes those three arguments on return.
// Incoming ECX, EDX and EBX are forwarded without changing their values.
// A false after-callback result preserves the original return value in full.
// Helpers run with an empty default x87 environment and default MXCSR. The
// original x87/SSE machine state, flags and registers are restored afterwards.
// Configure while no calls can occur and retain every supplied function until
// the host has stopped all calls. A rejected configuration leaves state intact.
bool Configure(void* original, Before before = nullptr, After after = nullptr) noexcept;
bool Ready() noexcept;
void* EntryAddress() noexcept;

} // namespace nl_supertoss::command_bridge
