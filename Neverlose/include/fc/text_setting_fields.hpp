#pragma once

#include "fc/text_setting_import.hpp"
#include <json.hpp>
#include <cstddef>

namespace fc::text_import {
struct FieldCallbacks {
    using Child = std::function<void(const nlohmann::json&)>;
    Child child78;
    Child child74;
    std::function<void(const std::string&)> on_text;
};

enum class Field {
    none,
    document,
    text,
    element,
    key,
    new_value,
    mode,
    show_in_binds,
    active,
    old_value,
    rank
};
enum class Stop { returned = 0, unsupported = -1, wrong_type = 302, not_object = 305 };

struct FieldResult {
    Stop stop{Stop::returned};
    Field field{Field::none};
    // Zero-based traversal index, including skipped elements; absent outside the collection.
    std::optional<std::size_t> element;
    // Newly decoded rows only. Control::bindings may still hold old rows or a partial last row.
    std::size_t completed{};
};

// Synthetic object with unsigned-decimal field names. Keep the document immutable
// through callbacks. Stops describe the conversion site, not an exception ABI or
// a rollback guarantee. Callback exceptions propagate. Unsupported is model-only.
[[nodiscard]] FieldResult import_fields(Control&, const nlohmann::json&, Registry&,
                                        const FieldCallbacks& = {}, Trace* = nullptr);
} // namespace fc::text_import
