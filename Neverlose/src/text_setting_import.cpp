#include "text_setting_import_detail.hpp"

#include <algorithm>
#include <utility>

namespace fc::text_import {
namespace {
using At = Observation::At;

void observe(Trace* trace, At at, const Setting& text) {
    if (trace)
        trace->push_back({at, text.stored(), text.override_value()});
}

void consume(Setting& text, Binding& bind, Trace* trace, At at) {
    // The frozen prefix is the only silent stored setter. Re-establish a child's override
    // (including a present empty one) before exposing this write; +40 owns the real clear.
    const auto overlay = text.override_value();
    text.import_value_prefix(Setting::Value{bind.old_value});
    if (overlay)
        text.write(*overlay, true, text.owner_token());
    observe(trace, at, text);
    bind.active = false;
    bind.rank = 0;
    bind.flag14 = false;
}

void consume_zero_mode(Control& control, Trace* trace, At at) {
    for (auto& bind : control.bindings) {
        if (bind.active && bind.mode == 0)
            consume(control.text, bind, trace, at);
    }
}

void sync_registry(Registry& registry, ControlId id, bool has_bindings) {
    // 412BA020 selects by vector extent, not by how many records are still active.
    if (has_bindings) {
        if (std::find(registry.members.begin(), registry.members.end(), id) == registry.members.end())
            registry.members.push_back(id);
        registry.flag51 = true;
    } else {
        std::erase(registry.members, id);
        std::erase(registry.row_owners, id); // Text slot +44 returns true.
        if (registry.members.empty())
            registry.flag51 = false;
    }
}
} // namespace

void detail::begin_rebuild(Control& control) {
    control.imported = true;
    control.bindings.clear(); // Keep capacity, but never merge with the old rows.
}

void detail::normalize_key(Binding& bind) {
    if (bind.key >= 16 && bind.key <= 18) // 41BBB010
        bind.key = 160 + 2 * (bind.key - 16);
}

void Control::import_ordinary(const Input& input, Registry& registry, const Callbacks& callbacks,
                              Trace* trace) {
    text.import_value_prefix(input.value); // Wrong type exits before 41AC86C9.
    if (input.has_field78 && callbacks.child78)
        callbacks.child78();
    if (input.has_field74 && callbacks.child74)
        callbacks.child74();
    detail::begin_rebuild(*this);
    for (const auto& source : input.bindings) {
        if (source.key <= 0)
            continue;
        auto& bind = bindings.emplace_back(source);
        bind.flag14 = false;
        bind.field18 = 1.0f;
        detail::normalize_key(bind);
    }
    detail::finish_import(*this, registry, callbacks, trace);
}

void detail::finish_import(Control& control, Registry& registry, const Callbacks& callbacks,
                           Trace* trace) {
    auto& bindings = control.bindings;
    auto& text = control.text;
    // 41AC885B: one first match per descending rank. Do not sort or deduplicate the vector.
    for (auto rank = bindings.size(); rank != 0; --rank) {
        for (auto& bind : bindings) {
            if (bind.active && bind.mode != 0 && std::cmp_equal(bind.rank, rank - 1)) {
                consume(text, bind, trace, At::ranked);
                break;
            }
        }
    }
    consume_zero_mode(control, trace, At::zero);
    observe(trace, At::sync, text);
    sync_registry(registry, control.id, !bindings.empty());
    control.notify_change(callbacks, trace);
}

void Control::notify_change(const Callbacks& callbacks, Trace* trace) {
    observe(trace, At::slot40, text);
    text.clear_override();
    const auto snapshot = text.stored();
    consume_zero_mode(*this, trace, At::zero40);
    text.import_value_prefix(Setting::Value{snapshot}); // 41A92F03: keep record edits only.
    observe(trace, At::gate, text);
    if (suppressed)
        return;
    dirty = true;
    if (callbacks.on_text)
        callbacks.on_text(text.stored());
}
} // namespace fc::text_import
