#pragma once

#include "fc/resolver_animation.hpp"
#include "fc/resolver_ik.hpp"

namespace fc {

// Owns the virtual tables. Studio bytes themselves are borrowed. A player
// uses the root plus one included animation set. A world weapon uses a flat
// model. No VPK lookup, entity pointers or external animation blocks.
class ResolverStudioStorage {
    using Index = std::int32_t;

    struct Tables {
        std::vector<Index> sequences, clips, poses, bones, masters;
    };

    std::array<Tables, 2> tables_;
    std::array<ResolverStudioGroup, 2> groups_;
    std::array<std::span<const Index>, 2> local_, master_;
    std::vector<ResolverStudioIndex> sequences_, clips_, poses_;
    std::vector<Index> parents_;
    std::vector<std::uint32_t> flags_;
    std::vector<std::uint16_t> autoplay_;
    bool included_;

public:
    ResolverStudioStorage(std::span<const std::byte> root, std::span<const std::byte> included = {});
    ResolverStudioStorage(const ResolverStudioStorage&) = delete;
    ResolverStudioStorage& operator=(const ResolverStudioStorage&) = delete;
    ResolverMatrixModel view(bool triangular = true) const;

    std::span<const std::uint16_t> autoplay() const { return autoplay_; }
};

struct ResolverMatrixScene {
    const ResolverStudioStorage& player;
    const ResolverStudioStorage* secondary{};
    std::span<const ResolverAnimationEntity> entities{};
    std::span<const std::byte> weapon{}, world_model{};
    std::uint32_t counter{}; // **42241C50
    bool triangular{true};
    std::span<std::byte> actor_bank{}; // resolved actor +26A8 destination at 4134A9C5
};

// Consume every job enabled by pack_resolver_poses. A null actor model or
// unavailable virtual model leaves its destination bank and actor cache as
// they were. Returns the number of completed banks.
std::uint32_t run_resolver_matrix_jobs(std::span<std::byte> owner, std::span<const std::byte> record,
                                       std::span<std::byte> actor, const ResolverMatrixScene& scene);

} // namespace fc
