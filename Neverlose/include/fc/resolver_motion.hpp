#pragma once

#include "fc/resolver_samples.hpp"

#include <cstddef>
#include <span>

namespace fc {

// Views of loaded studio headers. A single-header model needs only studio.
// In an included model, groups[0] denotes the root. The per-group arrays
// are the virtual group's local-to-master maps at +2C, +40 and +68.
struct ResolverStudioGroup {
    std::span<const std::byte> studio;
    std::span<const std::int32_t> sequences, animations, poses;
};

struct ResolverStudioIndex {
    std::uint32_t group;
    std::int32_t index;
};

struct ResolverStudioModel {
    std::span<const std::byte> studio;
    std::span<const ResolverStudioGroup> groups{};
    std::span<const ResolverStudioIndex> sequences{}, animations{}, poses{};
};

struct ResolverStudioRef {
    std::span<const std::byte> studio;
    std::uint32_t group;
    std::int32_t index;
    std::uint32_t offset;
};

struct ResolverBlendClip : ResolverStudioRef {
    float weight;
};

struct ResolverStudioAxis {
    std::int32_t index;
    float fraction;
};

using ResolverStudioPose = std::span<const float, 24>;

ResolverStudioRef resolver_sequence_ordinary(const ResolverStudioModel& model, std::int32_t sequence);
ResolverStudioAxis resolver_blend_axis_ordinary(const ResolverStudioModel& model, std::int32_t sequence,
                                                ResolverStudioPose pose, std::uint32_t dimension);
std::array<ResolverBlendClip, 4> resolver_sequence_blend_ordinary(const ResolverStudioModel& model,
                                                                  std::int32_t sequence,
                                                                  ResolverStudioPose pose);

// Client +378 uses the actor's current +2778 parameters. Linear movement
// uses the mutable per-trial scratch block at the two 41B74940 call sites.
float resolver_sequence_rate_ordinary(const ResolverStudioModel& model, std::int32_t sequence,
                                      ResolverStudioPose actor_pose);
std::array<float, 3> resolver_sequence_motion_ordinary(const ResolverStudioModel& model,
                                                       std::int32_t sequence,
                                                       ResolverStudioPose trial_pose);

// A concrete binding for select_resolver_sample_ordinary on a loaded model.
// External storage is still supplied by the caller. The state pointer,
// sequence rate, trial displacements and numeric calls are implemented here.
class ResolverStudioSamples : public ResolverSampleEffects {
    std::uint32_t token_;
    ResolverStudioModel model_;

public:
    ResolverStudioSamples(std::uint32_t model_token, const ResolverStudioModel& model);
    std::uint32_t state_41b70930(std::uint32_t actor) final;
    float sequence_41b65a10(std::uint32_t actor, std::uint32_t model, std::uint32_t sequence) final;
    void vector_41b74940(std::uint32_t actor, std::uint32_t model, std::uint32_t sequence,
                         std::array<float, 24>& parameters, std::array<float, 3>& output) final;
    std::uint16_t classify_float_bits(std::uint32_t value) final;
    std::uint32_t fmod_return_bits(double value, double modulus) final;
    std::uint32_t atan2_return_bits(double y, double x) final;
    std::uint32_t power_return_bits(double base, double exponent) final;
    double acos_return(double value) final;
};

} // namespace fc
