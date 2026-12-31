#pragma once

#include "text_setting.hpp"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace fc::text_import {
using Setting = neverlose::recovered::TextSetting;
using ControlId = std::uint32_t; // Fixture identity, independent of the override owner.

// Typed fields in traversal order, not a native layout or a JSON / FCFG reader.
struct Binding {
    std::int32_t key{};
    std::int32_t mode{};
    bool show_in_binds{};
    std::string new_value;
    bool active{};
    std::string old_value;
    std::int32_t rank{}; // Name describes the comparison, not a recovered field name.
    bool flag14{};       // Runtime-only; reset on insertion.
    float field18{1.0f};

    bool operator==(const Binding&) const = default;
};

struct Input {
    std::optional<Setting::Value> value;
    bool has_field78{};
    bool has_field74{};
    std::vector<Binding> bindings;
};

// Only identity is relevant to the two manager collections on this path.
struct Registry {
    std::vector<ControlId> members;
    std::vector<ControlId> row_owners;
    bool flag51{};
};

struct Callbacks {
    // A supplied child owns its synthetic payload. Presence in Input is independent.
    Setting::Boundary child78;
    Setting::Boundary child74;
    std::function<void(const std::string&)> on_text;
};

// Optional, append-only test observations. These are not extra native callbacks.
struct Observation {
    enum class At { ranked, zero, sync, slot40, zero40, gate } at;
    std::string stored;
    std::optional<std::string> override_value;

    bool operator==(const Observation&) const = default;
};

using Trace = std::vector<Observation>;

struct Control {
    ControlId id{};
    Setting text;
    std::vector<Binding> bindings;
    bool imported{};   // +7F
    bool dirty{};      // +7E
    bool suppressed{}; // +60

    void import_ordinary(const Input&, Registry&, const Callbacks& = {}, Trace* = nullptr);
    // Slot +40 can also be entered independently.
    void notify_change(const Callbacks& = {}, Trace* = nullptr);
};
} // namespace fc::text_import
