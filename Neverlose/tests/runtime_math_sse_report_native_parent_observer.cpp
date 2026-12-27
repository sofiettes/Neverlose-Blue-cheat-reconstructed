#include "runtime_math_sse_report_native_observer_common.hpp"
#define FC_RUNTIME_MATH_SSE_REPORT_TRACE(pc, cpu, fp, conditions)                                      \
    (::sse_test::trace_parent(pc, cpu, fp, conditions))
#define report_runtime_math_sse_420454d7_ordinary report_runtime_math_sse_420454d7_observed
#define dispatch_runtime_math_handler_42041d42_ordinary observed_sse_handler
#include "runtime_math_sse_report_native.cpp"
