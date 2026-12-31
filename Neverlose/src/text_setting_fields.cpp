#include "fc/text_setting_fields.hpp"
#include "text_setting_import_detail.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace fc::text_import {
namespace {
using Json = nlohmann::json;

const Json* lookup(const Json& object, std::uint32_t id) {
    const auto it = object.find(std::to_string(id));
    return it == object.end() ? nullptr : &*it;
}

// 412BB70E: booleans, low 32 integer bits, or CVTTSD2SI (masked invalid).
bool read_integer(const Json& node, std::int32_t& value) {
    if (node.is_boolean())
        value = node.get<bool>() ? 1 : 0;
    else if (node.is_number_unsigned())
        value = static_cast<std::int32_t>(node.get<Json::number_unsigned_t>());
    else if (node.is_number_integer())
        value = static_cast<std::int32_t>(node.get<Json::number_integer_t>());
    else if (node.is_number_float()) {
        using Range = std::numeric_limits<std::int32_t>;
        const auto n = std::trunc(node.get<double>());
        value = n >= Range::min() && n <= Range::max() ? static_cast<std::int32_t>(n) : Range::min();
    } else
        return false;
    return true;
}

FieldResult read_rows(Control& control, const Json& nodes) {
    FieldResult result;
    std::size_t index = 0;
    // json iterates array elements, object values in key order, null zero
    // times and other primitives once. A required missing key is unconfirmed.
    for (const auto& row : nodes) {
        const auto fail = [&](Field field, Stop why = Stop::wrong_type) {
            return FieldResult{why, field, index, result.completed};
        };
        if (!row.is_object())
            return fail(Field::element, Stop::not_object);
        const auto* key = lookup(row, 0x0B88878E);
        if (!key)
            return fail(Field::key, Stop::unsupported);
        std::int32_t raw_key{};
        if (!read_integer(*key, raw_key))
            return fail(Field::key);
        if (raw_key > 0) {
            // 41AC8CAC: the slot is already visible; do not stage a whole
            // row and commit on success. The typed fixture defaults +18 to 1.
            auto& bind = control.bindings.emplace_back();
            bind.field18 = 0.0f;
            const auto* next = lookup(row, 0x0B7E3EB1);
            if (!next)
                return fail(Field::new_value, Stop::unsupported);
            if (!next->is_string())
                return fail(Field::new_value);
            bind.new_value = next->get_ref<const std::string&>();
            bind.key = raw_key; // Same immutable node as the prefilter.

            const auto* mode = lookup(row, 0x7C9ABA4A);
            if (!mode)
                return fail(Field::mode, Stop::unsupported);
            if (!read_integer(*mode, bind.mode))
                return fail(Field::mode);
            const auto* show = lookup(row, 0xC51DDBCB);
            if (!show)
                return fail(Field::show_in_binds, Stop::unsupported);
            if (!show->is_boolean())
                return fail(Field::show_in_binds);
            bind.show_in_binds = show->get<bool>();
            bind.field18 = 1.0f;

            if (const auto* active = lookup(row, 0x551B59DC)) {
                if (!active->is_boolean())
                    return fail(Field::active);
                bind.active = active->get<bool>();
            }
            if (const auto* old = lookup(row, 0x6774C646)) {
                if (!old->is_string())
                    return fail(Field::old_value);
                bind.old_value = old->get_ref<const std::string&>();
            }
            if (const auto* rank = lookup(row, 0x8F049009); rank && !read_integer(*rank, bind.rank))
                return fail(Field::rank);

            detail::normalize_key(bind);
            ++result.completed;
        }
        ++index;
    }
    return result;
}
} // namespace

FieldResult import_fields(Control& control, const Json& doc, Registry& registry,
                          const FieldCallbacks& callbacks, Trace* trace) {
    if (!doc.is_object())
        return {Stop::unsupported, Field::document, std::nullopt, 0};

    std::optional<Setting::Value> value;
    if (const auto* node = lookup(doc, 0x108D5742)) {
        value.emplace(); // Present non-string: submit a monostate, not a missing field.
        if (node->is_string())
            *value = node->get_ref<const std::string&>();
    }
    try {
        control.text.import_value_prefix(value);
    } catch (const std::invalid_argument&) {
        return {Stop::wrong_type, Field::text, std::nullopt, 0};
    }

    // Resolve each callback at its turn: a child can change the next registration.
    if (const auto* child = lookup(doc, 0xF16D73E6); child && callbacks.child78)
        callbacks.child78(*child);
    if (const auto* child = lookup(doc, 0x0F3D3244); child && callbacks.child74)
        callbacks.child74(*child);
    detail::begin_rebuild(control);
    FieldResult result;
    if (const auto* rows = lookup(doc, 0x0F27D695)) {
        result = read_rows(control, *rows);
        if (result.stop != Stop::returned)
            return result;
    }
    Callbacks hooks;
    if (callbacks.on_text)
        hooks.on_text = std::cref(callbacks.on_text);
    detail::finish_import(control, registry, hooks, trace);
    return result;
}
} // namespace fc::text_import
