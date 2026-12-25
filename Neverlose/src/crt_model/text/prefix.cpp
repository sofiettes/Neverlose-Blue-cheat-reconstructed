#include "names.hpp"

namespace {
thread_local fc::WidePairTrace* listener = nullptr;

struct Observe {
    fc::WidePairTrace* const previous = listener;

    explicit Observe(fc::WidePairTrace* next) {
        listener = next;
    }

    ~Observe() {
        listener = previous;
    }
};
}

#define FC_RUNTIME_MATH_WIDE_PREFIX_COMPARE_TRACE(pc, cpu, fp, conditions) \
    do { if (listener) listener->instruction(pc); } while (false)
#include "prefix_compare.inc"
#undef FC_RUNTIME_MATH_WIDE_PREFIX_COMPARE_TRACE

namespace fc::text_detail {
void NameEngine::compare_prefix(const Call& call) const {
    const Observe guard{trace};
    compare_runtime_math_wide_prefix_4204d9bf_ordinary(call, cpu, fp, flags);
}
} // namespace fc::text_detail
