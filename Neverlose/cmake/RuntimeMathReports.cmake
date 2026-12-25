# All reporter models use the same checked floating-point contract.
# Targets stay explicit so each fixture can also be built on its own.
function(fc_report_options target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /permissive- /EHsc /Zi /fp:strict /arch:SSE2)
    endif()
endfunction()

function(fc_add_reporter name)
    set(target "fc_runtime_math_${name}_native")
    add_library(${target} STATIC "src/runtime_math_${name}_native.cpp")
    target_include_directories(${target} PUBLIC include)
    target_link_libraries(${target} PUBLIC ${ARGN})
    fc_report_options(${target})
endfunction()

fc_add_reporter(status
    fc_candidate_native_fp_state)
fc_add_reporter(status_clear
    fc_candidate_native_fp_state)
fc_add_reporter(record_report
    fc_runtime_math_status_native
    fc_runtime_math_status_clear_native)
fc_add_reporter(frame_report
    fc_candidate_native_fp_state
    fc_runtime_math_record_report_native)
fc_add_reporter(report
    fc_runtime_math_handle_native
    fc_runtime_math_native
    fc_runtime_math_handler_enabled_native
    fc_runtime_math_handler_dispatch_native
    fc_runtime_math_context_composed_source
    fc_candidate_native_cookie_shared
    fc_runtime_math_frame_report_native)
fc_add_reporter(report_code
    fc_candidate_native_fp_state)
fc_add_reporter(sse_report
    fc_runtime_math_handler_dispatch_native
    fc_runtime_math_context_composed_source)
fc_add_reporter(exception_report
    fc_runtime_math_native
    fc_runtime_math_handler_dispatch_native
    fc_runtime_math_context_composed_source)

if(NOT BUILD_TESTING)
    return()
endif()

function(fc_add_report_test name library)
    set(target "fc_${name}_tests")
    add_executable(${target} ${ARGN})
    target_include_directories(${target} PRIVATE src)
    target_link_libraries(${target} PRIVATE ${library})
    fc_report_options(${target})
    add_test(NAME "research.${name}" COMMAND ${target})
    set_tests_properties("research.${name}" PROPERTIES LABELS "crt-report")
    add_dependencies(fc_crt_report_tests ${target})
endfunction()

add_custom_target(fc_crt_report_tests DEPENDS fc_runtime_math_context_composed_source_tests)
set_tests_properties(research.runtime_math_context_composed_source PROPERTIES LABELS "crt-report")

fc_add_report_test(runtime_math_status_native fc_runtime_math_status_native
    tests/runtime_math_status_native_tests.cpp
    tests/runtime_math_status_observer.cpp
    tests/native_fmod_x87_fixture.cpp)

fc_add_report_test(runtime_math_report_native fc_runtime_math_report_native
    tests/runtime_math_report_native_tests.cpp
    tests/runtime_math_report_observer.cpp
    tests/native_fmod_x87_fixture.cpp
    tests/native_report_x87_fixture.cpp)

fc_add_report_test(candidate_native_fnclex fc_candidate_native_fp_state
    tests/candidate_native_fnclex_tests.cpp)

fc_add_report_test(runtime_math_status_clear_native fc_runtime_math_status_clear_native
    tests/runtime_math_status_clear_native_tests.cpp
    tests/runtime_math_status_clear_observer.cpp)

fc_add_report_test(runtime_math_frame_report_native fc_runtime_math_frame_report_native
    tests/runtime_math_frame_report_native_tests.cpp
    tests/runtime_math_frame_report_observer.cpp)

fc_add_report_test(runtime_math_record_report_native fc_runtime_math_record_report_native
    tests/runtime_math_record_report_native_tests.cpp
    tests/runtime_math_record_report_observer.cpp
    tests/native_fld32_fixture.cpp
    tests/native_fmod_x87_fixture.cpp)

fc_add_report_test(runtime_math_report_source_join fc_runtime_math_report_native
    tests/runtime_math_report_source_join_tests.cpp
    tests/runtime_math_report_source_join_parent_observer.cpp
    tests/runtime_math_report_source_join_wrapper_observer.cpp
    tests/runtime_math_report_source_join_lower_observer.cpp
    tests/native_fld32_fixture.cpp
    tests/native_fmod_x87_fixture.cpp
    tests/native_report_x87_fixture.cpp)

fc_add_report_test(runtime_math_report_code_native fc_runtime_math_report_code_native
    tests/runtime_math_report_code_native_tests.cpp)

fc_add_report_test(runtime_math_sse_report_native fc_runtime_math_sse_report_native
    tests/runtime_math_sse_report_native_main_tests.cpp
    tests/runtime_math_sse_report_native_parent_observer.cpp
    tests/runtime_math_sse_report_native_handler_observer.cpp
    tests/runtime_math_sse_report_native_slot_observer.cpp
    tests/runtime_math_sse_report_native_getter_observer.cpp
    tests/runtime_math_sse_report_native_calls_observer.cpp
    tests/native_fmod_x87_fixture.cpp
    tests/native_pow_x87_fixture.cpp)

fc_add_report_test(runtime_math_exception_report_native fc_runtime_math_exception_report_native
    tests/runtime_math_exception_report_native_main_tests.cpp
    tests/runtime_math_exception_report_native_parent_observer.cpp
    tests/runtime_math_exception_report_native_control_observer.cpp
    tests/runtime_math_exception_report_native_handler_observer.cpp
    tests/runtime_math_exception_report_native_slot_observer.cpp
    tests/runtime_math_exception_report_native_getter_observer.cpp
    tests/runtime_math_exception_report_native_calls_observer.cpp
    tests/native_fmod_x87_fixture.cpp)

# Reuse the same vendored JSON header as the context fixture.
target_include_directories(fc_runtime_math_exception_report_native_tests SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/neverlose")
if(MSVC)
    target_link_options(fc_runtime_math_exception_report_native_tests PRIVATE
        "/MAP:${CMAKE_CURRENT_BINARY_DIR}/exception-report.map")
endif()
