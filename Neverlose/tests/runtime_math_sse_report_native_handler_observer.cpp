#include "runtime_math_sse_report_native_observer_common.hpp"
#define FC_RUNTIME_MATH_HANDLER_DISPATCH_TRACE(pc, cpu, fp, conditions)                                \
    (::sse_test::trace_handler(pc, cpu, fp, conditions))
#define dispatch_runtime_math_handler_42041d42_ordinary observed_sse_handler
#include "runtime_math_handler_dispatch_native.cpp"
