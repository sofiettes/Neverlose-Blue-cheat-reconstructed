#pragma once

#include "fc/resolver_animation.hpp"

namespace fc {

// 4135A532..4135BA11. Current velocity and duration have already been
// resolved. history is the owner +CC..+D0 span of 18h-byte velocity/origin
// pairs. Storage backs the queue at owner +1070, including spare capacity.
// Appends to the existing rows, publishing the new end and borrowed view.
std::uint32_t append_resolver_interpolation_ordinary(ResolverAnimationImages& images,
                                                     const ResolverStudioModel& model,
                                                     const ResolverAnimationPolicy& policy,
                                                     std::span<const std::byte> history,
                                                     std::span<std::byte> storage);

} // namespace fc
