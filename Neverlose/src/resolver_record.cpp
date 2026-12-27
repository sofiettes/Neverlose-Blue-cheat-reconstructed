#include "fc/resolver_record.hpp"
#include "resolver_ring.hpp"

#include <emmintrin.h>

namespace fc {
namespace {
using namespace resolver_image;

// An isolated address space for the scorer. Aliases in the caller's
// original pointers cannot identify unrelated buffers in this view.
class RecordSamples final : public ResolverStudioSamples {
    static constexpr Word owner = 0x100000, record = 0x200000, previous = 0x300000;
    static constexpr Word actor = 0x400000, state = 0x500000, settings = 0x600000;
    static constexpr Word clock = 0x700000, client = 0x800000;
    ResolverAnimationImages& images;
    View profile;

    View source(Word address) const {
        switch (address & 0xFFF00000u) {
            case owner:
                return images.owner;
            case record:
                return images.current;
            case previous:
                return images.previous;
            case actor:
                return images.actor;
            case state:
                return images.state;
            case settings:
                return profile;
            case clock:
                return images.globals;
            default:
                throw std::out_of_range("unbound resolver sample read");
        }
    }

    Word read_word(Word address) override {
        switch (address) {
            case 0x424F639C:
                return settings;
            case 0x424F4AE8:
                return images.offsets.model;
            case 0x4223CA04:
                return clock;
            case 0x4223F428:
                return client;
            case client + 0x16C:
                return images.stamp;
            case owner:
                return actor;
            case actor + 0x9960:
                return state;
            default:
                return get(source(address), address & 0xFFFFF);
        }
    }

    std::uint8_t read_byte(Word address) override {
        const auto src = source(address);
        const auto at = address & 0xFFFFF;
        require_size(src, at, 1);
        return std::to_integer<std::uint8_t>(src[at]);
    }

    void write_word(Word address, Word value) override {
        if (address >= owner && address < record)
            put(images.owner, address - owner, value);
        else if (address == record + 0xA0)
            put(images.current, 0xA0, value);
        else
            throw std::out_of_range("unbound resolver sample write");
    }

    void write_byte(Word address, std::uint8_t value) override {
        if (address != record + 0x9D)
            throw std::out_of_range("invalid resolver marker");
        mark(images.current, 0x9D, value != 0);
    }

public:
    RecordSamples(ResolverAnimationImages& inputs, const ResolverStudioModel& model, View profile_bytes)
        : ResolverStudioSamples(get(inputs.actor, inputs.offsets.model), model), images(inputs),
          profile(profile_bytes) {}

    std::optional<Word> score(const ResolverPoseInputs& in, const ResolverPosePlan& plan,
                              std::uint8_t query) {
        return select_resolver_sample_ordinary({owner, record, images.previous.empty() ? 0u : previous,
                                                static_cast<std::uint8_t>(in.skip_extras), query,
                                                resolver_sample_poses(in, plan)},
                                               *this);
    }
};

void initialize_objects(Image actor, const ResolverAnimationScene& scene,
                        const ResolverRecordStorage& storage) {
    const auto resolved = [&](Word handle) {
        const auto i = handle & 0xFFFF;
        return handle != 0xFFFFFFFF && i < scene.entities.size() && scene.entities[i].token &&
               scene.entities[i].serial == handle >> 16;
    };
    if (resolved(get(actor, 0x2F08)) && resolved(get(scene.active_weapon, 0x3264)) &&
        !get(scene.linked_actor, 0x2910)) {
        if (!storage.new_merge_cache)
            throw std::invalid_argument("missing resolver merge allocation token");
        put(scene.linked_actor, 0x2910, storage.new_merge_cache);
    }
    if (!get(actor, 0x2670)) {
        if (!storage.new_ik)
            throw std::invalid_argument("missing resolver IK allocation token");
        put(actor, 0x2670, storage.new_ik);
    }
}
} // namespace

ResolverRecordOutput run_resolver_record_ordinary(ResolverAnimationImages& images,
                                                  ResolverAnimationScene scene,
                                                  const ResolverAnimationPolicy& policy,
                                                  const ResolverRecordStorage& storage) {
    initialize_objects(images.actor, scene, storage);
    scene.model = storage.player.view(storage.triangular).model;
    if (storage.secondary)
        scene.linked_model = storage.secondary->view(storage.triangular).model;
    const auto inputs = prepare_resolver_pose_inputs(images, scene, policy);
    const auto plan = pack_resolver_poses(inputs, images.owner, storage.tokens.owner, images.current,
                                          storage.tokens.current);
    put(images.owner, 0x107C, 0);
    if (storage.history)
        seed_resolver_history_ordinary(images.owner, images.current, storage.older, *storage.history,
                                       inputs.skip_extras);
    const ResolverMatrixScene worker{storage.player,      storage.secondary,  scene.entities,
                                     scene.active_weapon, scene.linked_actor, storage.bone_counter,
                                     storage.triangular,  storage.actor_bank};
    const auto count = run_resolver_matrix_jobs(images.owner, images.current, images.actor, worker);
    RecordSamples samples(images, scene.model, policy.settings);
    return {plan, samples.score(inputs, plan, storage.query_13c), count};
}

std::optional<Word> publish_resolver_record_ordinary(const ResolverAnimationImages& images,
                                                     const ResolverAnimationPolicy& policy,
                                                     ResolverEntryRing ring,
                                                     const ResolverEntryClock& clock,
                                                     std::optional<float> history_window) {
    const auto actor = images.actor, owner = images.owner, current = images.current;
    const auto target = get(actor, 0x64);
    if (target > 64 || owner.empty() || !get(owner, 0xB0))
        return std::nullopt;
    const auto octet = [](View image, Word offset) {
        require_size(image, offset, 1);
        return std::to_integer<std::uint8_t>(image[offset]);
    };
    const auto value = [](View image, Word offset) { return std::bit_cast<float>(get(image, offset)); };
    const auto find = [&](Word token) {
        if (token)
            for (const auto& slot : ring.slots)
                if (slot.address == token)
                    return slot.bytes;
        throw std::out_of_range("missing resolver publication slot");
    };
    const auto h = ring.header;
    constexpr Word capacity_limit = 0x10000; // largest power of two below 11037h
    auto n = ring_size(h, capacity_limit);
    const auto at = [&](Word i) {
        const auto index = (get(h, 12) + i) & (get(h, 8) - 1);
        return find(get(ring.table, 4 * index));
    };
    if (history_window) {
        const float now =
            static_cast<float>(std::bit_cast<std::int32_t>(images.stamp)) * value(images.globals, 0x20);
        const float cutoff = static_cast<float>(_mm_cvttss_si32(_mm_set_ss(now - *history_window)));
        // 413F6F80 exits without erasing anything if the scan runs out.
        // Only a stopping entry gives the erase operation a boundary.
        Word kept = n;
        while (kept && cutoff > value(at(kept - 1), 0x94))
            --kept;
        if (kept && kept != n) {
            n = kept;
            put(h, 16, n);
        }
        if (n && value(at(0), 0x94) >= value(owner, 0x24))
            return std::nullopt;
        if (octet(current, 2))
            return std::nullopt;
    } else if (n) {
        if (get(at(0), 0x84) == get(owner, 0x4C))
            return std::nullopt;
        // 412E9E30 releases the old map. Leave the proxy at +0 alone.
        std::fill_n(h.data() + 4, 16, std::byte{});
        n = 0;
    }

    const View previous = n ? at(0) : View{};
    const auto token =
        insert_front(h, ring.table, n, ring.table_allocation, ring.allocation, capacity_limit);
    const auto entry = find(token);
    require_size(entry, 0, 0xF0C0);
    initialize_resolver_entry_ordinary(entry);
    const auto enabled = octet(policy.settings, octet(policy.settings, 0x5EE) ? 0x5ED : 0x5EC);
    const bool present = get(actor, 0x9960) != 0;
    if (present && images.state.empty())
        throw std::out_of_range("missing animation state");
    publish_resolver_entry_ordinary({target, get(actor, 0x2920), enabled != 0, octet(actor, 0x9AE0),
                                     images.stamp, value(images.globals, 0x20),
                                     present ? View(images.state) : View{}, get(actor, 0x27A4), clock},
                                    owner, current, previous, entry);
    return token;
}

} // namespace fc
