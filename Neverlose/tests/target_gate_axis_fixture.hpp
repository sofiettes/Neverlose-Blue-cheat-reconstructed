#pragma once

#include <bit>
#include <cstdint>
#include <xmmintrin.h>

namespace target_gate_fixture {

// Positive, finite coordinates near one, with Y, Z and origin zero.
// This isolates the packed correction. Estimate words vary by CPU.
inline float axis_length(std::uint32_t coordinate) {
    const auto x = _mm_set1_ps(std::bit_cast<float>(coordinate));
    const auto q = _mm_mul_ps(x, x);
    const auto r = _mm_rsqrt_ps(q);
    const auto p = _mm_mul_ps(q, r);
    const auto correction = _mm_add_ps(_mm_mul_ps(p, r), _mm_set1_ps(-3.0f));
    return _mm_cvtss_f32(_mm_mul_ps(correction, _mm_mul_ps(_mm_set1_ps(-0.5f), p)));
}

} // namespace target_gate_fixture
