#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// The client uses these same float operations during sequence blending
// and IK. The core's final output matrices have a separate evaluation order.
namespace fc::resolver_studio_math {
using Vec = std::array<float, 3>;
using Quat = std::array<float, 4>;
using Matrix = std::array<Quat, 3>;

Matrix studio_transform(const Vec& position, const Quat& rotation);
Matrix studio_root(const Vec& position, const Vec& degrees);
Matrix studio_angle_transform(const Vec& position, const Quat& q);
Matrix studio_concat(const Matrix& parent, const Matrix& child);
Matrix inverse(const Matrix& m);
Quat matrix_rotation(const Matrix& m);
Quat euler(const Vec& radians);
Quat quaternion48(std::span<const std::byte> bytes, std::uint32_t offset);
Quat quaternion64(std::span<const std::byte> bytes, std::uint32_t offset);
Quat align(const Quat& reference, Quat q);
Quat slerp(Quat a, Quat b, float weight, bool fixed = false);
} // namespace fc::resolver_studio_math
