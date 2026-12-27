#pragma once

#include "fc/point_scalar_context.hpp"

#include <stdexcept>

namespace fc {

class UnsupportedPointParameterPath final : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Supplied, initialized storage only. A token identifies bytes in the fixture.
// The two bytes of a WORD must stay coherent. The virtual call may change later inputs.
class PointParameterInputs {
public:
    virtual ~PointParameterInputs() = default;
    virtual std::uint32_t global_word(std::uint32_t address) = 0;
    virtual std::uint32_t thread_epoch() = 0;
    virtual std::uint32_t read_word(PointScalarToken object, std::uint32_t offset) = 0;
    virtual std::uint8_t read_byte(PointScalarToken object, std::uint32_t offset) = 0;
    // The slot +30 call at 4139CE23 after its ST0 result narrows to binary32.
    virtual std::uint32_t parameter_virtual30_return_bits(PointScalarToken object);
};

// Ordinary 4139CBE0 for initialized caches, masked FP exceptions and SSE2
// round-to-nearest-even with gradual underflow. Returns the bits after
// FLD32 and a caller's FSTP32.
// No exception unwinding, runtime initialization or alternate control modes.
std::uint32_t calculate_point_parameter_ordinary(PointScalarToken identifier,
                                                 PointScalarToken parameters, std::uint32_t option,
                                                 PointParameterInputs& inputs);

} // namespace fc
