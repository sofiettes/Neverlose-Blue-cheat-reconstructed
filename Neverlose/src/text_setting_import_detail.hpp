#pragma once
#include "fc/text_setting_import.hpp"

namespace fc::text_import::detail {
// Shared by the pretyped and field-level paths. No JSON dependency here.
void begin_rebuild(Control&);
void normalize_key(Binding&);
void finish_import(Control&, Registry&, const Callbacks&, Trace*);
} // namespace fc::text_import::detail
