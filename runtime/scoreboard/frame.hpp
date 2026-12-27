#pragma once
#include "settings.hpp"
#include "model.hpp"
#include <cstdint>
#include <string>
#include <string_view>

namespace scoreboard {
const char* Icon(unsigned id, unsigned show) noexcept;
// A frame contains only indices, bounded display preferences, and known item
// names. No network-supplied strings or player names go into the UI script.
void Encode(std::string& output, const Settings& settings, const Roster& roster);
enum class Layer { Equipment, Shared };
void DrawCall(std::string& output, std::string_view renderer, const std::string& data,
              Layer layer = Layer::Equipment);

struct Refresh {
    bool held{}, displayed{}, opening{};
    unsigned cleanup_left{};
    std::uint64_t cleanup_until{};
    std::uint64_t next{}, heartbeat{};
    bool Due(std::uint64_t now, bool score);
    bool Cleanup(std::uint64_t now);
    bool Publish(std::uint64_t now, bool changed, bool new_panel) const;
    void Sent(std::uint64_t now, bool enabled);
};
}
