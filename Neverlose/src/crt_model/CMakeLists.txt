# Standalone offline model. Link either this dispatcher or the math-only
# dispatcher in fc_runtime_math_context_composed_source into a given fixture.
add_library(fc_crt_model STATIC EXCLUDE_FROM_ALL
    context/cleanup.cpp
    context/context.cpp
    context/context_calls.cpp
    context/conversion_flags.cpp
    context/locale_connected.cpp
    context/reference_counts.cpp
    context/refresh.cpp
    context/wide_pair_connected.cpp
    context/wrapper_driver.cpp

    text/bounded.cpp
    text/byte_compare.cpp
    text/byte_name_compare.cpp
    text/byte_search.cpp
    text/character.cpp
    text/length.cpp
    text/name_compare.cpp
    text/prefix.cpp
    text/wide_ops.cpp
    text/wide_search.cpp

    streams/pushback.cpp
    streams/streamflush.cpp
    streams/streamout.cpp
    streams/widescan.cpp

    numbers/byte_entries.cpp
    numbers/byte_helpers.cpp
    numbers/byte_parse32.cpp
    numbers/byte_parse64.cpp
    numbers/decimal.cpp
    numbers/format.cpp
    numbers/integer_division.cpp
    numbers/integer_format.cpp
    numbers/number_context.cpp
    numbers/numeric_helpers.cpp
    numbers/parse.cpp
    numbers/signed_division.cpp
    numbers/wide_entries.cpp
    numbers/wide_parse64.cpp

    time/calendar.cpp
    time/daylight.cpp
    time/local_convert.cpp
    time/local_entry.cpp
    time/system_zone.cpp
    time/timezone.cpp
    time/timezone_state.cpp
    time/transition.cpp
    time/utc_convert.cpp
    time/utc_entry.cpp
    time/zone_lock.cpp
    time/zone_lookup.cpp

    encoding/backend_decode.cpp
    encoding/backend_encode.cpp
    encoding/conversion_output.cpp
    encoding/conversion_utf.cpp
    encoding/encode_buffer.cpp
    encoding/mb_case.cpp
    encoding/mb_commit.cpp
    encoding/mb_setup.cpp
    encoding/narrow_convert.cpp
    encoding/narrow_entry.cpp
    encoding/narrow_state.cpp
    encoding/unicode_decode.cpp
    encoding/unicode_encode.cpp

    environment/byte_length.cpp
    environment/byte_table.cpp
    environment/byte_value.cpp
    environment/env_block.cpp
    environment/env_clone.cpp
    environment/env_update.cpp
    environment/wide_table.cpp
    environment/wide_value.cpp

    storage/memory_fill.cpp
    storage/memory_move.cpp
    storage/resize.cpp

    locale/argument.cpp
    locale/byte_case.cpp
    locale/byte_map.cpp
    locale/callbacks.cpp
    locale/case_conversion.cpp
    locale/case_map.cpp
    locale/collation.cpp
    locale/enumeration.cpp
    locale/identifier.cpp
    locale/locale_api.cpp
    locale/lookups.cpp
    locale/names.cpp
    locale/parameter.cpp
    locale/qualification.cpp
    locale/qualifiers.cpp

    locale/categories/category_convert.cpp
    locale/categories/category_dispatch.cpp
    locale/categories/category_duplicate.cpp
    locale/categories/category_join.cpp
    locale/categories/category_set.cpp
    locale/categories/publication_entry.cpp
    locale/categories/publication_frames.cpp
    locale/categories/publication_selectors.cpp
    locale/categories/publication_state.cpp

    locale/expand/expand.cpp
    locale/expand/expand_cache.cpp
    locale/expand/expand_lookup.cpp
    locale/expand/expand_parse.cpp
    locale/expand/expand_parts.cpp
    locale/expand/expand_split.cpp
    locale/expand/expand_wide.cpp

    locale/legacy/legacy_callbacks.cpp
    locale/legacy/legacy_code.cpp
    locale/legacy/legacy_enum.cpp
    locale/legacy/legacy_helpers.cpp
    locale/legacy/legacy_qualify.cpp
)
target_include_directories(fc_crt_model PUBLIC include PRIVATE ../)
fc_report_options(fc_crt_model)

# Use the same context operations as the numeric tests. This model supplies
# its own dispatch implementation in context/context_calls.cpp.
get_target_property(context_units fc_runtime_math_context_composed_source SOURCES)
set(dispatcher src/runtime_math_error_context_composed_calls.cpp)
if(NOT dispatcher IN_LIST context_units)
    message(FATAL_ERROR "The math context dispatcher changed. Check the CRT model's context sources.")
endif()
list(REMOVE_ITEM context_units "${dispatcher}")
list(TRANSFORM context_units PREPEND "${PROJECT_SOURCE_DIR}/")
target_sources(fc_crt_model PRIVATE ${context_units})
target_link_libraries(fc_crt_model PUBLIC
    fc_runtime_math_error_code_map_native
    fc_runtime_math_context_allocation_mode_native
    fc_runtime_math_exception_frame_native)

if(BUILD_TESTING)
    add_executable(fc_crt_model_tests EXCLUDE_FROM_ALL ../../tests/crt_model_tests.cpp)
    target_link_libraries(fc_crt_model_tests PRIVATE fc_crt_model)
    fc_report_options(fc_crt_model_tests)
    add_test(NAME research.crt_model COMMAND fc_crt_model_tests)
    set_tests_properties(research.crt_model PROPERTIES LABELS "crt-model")
endif()
