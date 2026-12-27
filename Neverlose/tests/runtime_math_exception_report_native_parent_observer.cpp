#include "runtime_math_exception_report_native_observer_common.hpp"
#define FC_RUNTIME_MATH_EXCEPTION_REPORT_TRACE(pc, cpu, fp, conditions)                                \
    (::exception_test::trace_parent(pc, cpu, fp, conditions))
#define report_runtime_math_exception_42027529_ordinary report_runtime_math_exception_42027529_observed
#define update_runtime_math_control_42044935_ordinary observed_exception_control
#define dispatch_runtime_math_handler_42041d42_ordinary observed_exception_handler
#include "runtime_math_exception_report_native.cpp"
