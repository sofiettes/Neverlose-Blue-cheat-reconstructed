#include "fc/resolver_studio.hpp"
#include "fc/resolver_trace.hpp"
#include "resolver_studio_fixture.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using U = std::uint32_t;
using Vec = std::array<float, 3>;
int checks;

void expect(bool success, const char* message) {
    ++checks;
    if (!success)
        throw std::runtime_error(message);
}

U value(const TrialStudio& m, U at) {
    U v;
    std::memcpy(&v, m.bytes.data() + at, 4);
    return v;
}

void verify() {
    TrialStudio player, child, owner, actor, record;
    setup_trial_skeleton(player, false);
    setup_trial_skeleton(child, true);
    fc::ResolverStudioStorage storage(player.bytes, child.bytes);
    const auto model = storage.view();
    expect(model.model.sequences.size() == 2 && model.model.animations.size() == 4, "group map");
    expect(model.flags[0] == 0x100 && model.local_bones[1][0] == 0, "flags and bone name");
    std::array<float, 24> params{};
    expect(fc::resolver_sequence_rate_ordinary(model.model, 0, params) == 1, "mapped rate");
    // Two local records share the name of the one master bone. Weight
    // lookup uses the last alias, while either alias can supply a sample.
    TrialStudio duplicate = child;
    duplicate.put(0x9C, 2);
    duplicate.put(0xC00, 0x1100 - 0xC00);
    duplicate.put(0xCD8, 0x1100 - 0xCD8);
    duplicate.put(0x1100, 'a');
    duplicate.f(0xCD8 + 0x38, 1);
    duplicate.f(duplicate.seq + 0x1C0, 0);
    duplicate.f(duplicate.seq + 0x1C4, 1);
    duplicate.put(0xF00, 0x100);
    duplicate.put(0xF04, 0x4000); // raw half-float x = 2, local index zero
    fc::ResolverStudioStorage aliases(player.bytes, duplicate.bytes);
    const auto joined = aliases.view();
    expect(joined.local_bones[1][0] == 1, "last alias is the weight index");
    expect(joined.master_bone(1, 0) == 0 && joined.master_bone(1, 1) == 0,
           "both aliases resolve to one parent model bone");
    std::array<Vec, 1> local{};
    std::array<std::array<float, 4>, 1> rotations{};
    fc::initialize_resolver_bones(joined, 0x100, {local, rotations});
    fc::accumulate_resolver_sequence_ordinary(joined, 0x100, params, 0, 0, 1, 0, {local, rotations});
    expect(local[0][0] == 2, "first alias can supply the clip record");
    duplicate.put(0xF00, 0xC0100);
    duplicate.put(0xF0C, 0x101);
    duplicate.put(0xF10, 0x4400); // x = 4, local index one
    fc::accumulate_resolver_sequence_ordinary(joined, 0x100, params, 0, 0, 1, 0, {local, rotations});
    expect(local[0][0] == 4, "later alias overwrites earlier clip data");
    owner.bytes.assign(0x8D70, std::byte{});
    actor.bytes.assign(0x9A00, std::byte{});
    record.bytes.assign(0x400, std::byte{});
    owner.put(0, 0x1234);
    record.f(0x4C, 5);
    actor.put(0x2950, 42);
    actor.put(0x2670, 7);
    actor.put(0x26AC, 4);
    fc::ResolverPoseInputs poses{};
    poses.snapshots[1].yaw = 90;
    poses.snapshots[2].yaw = -90;
    poses.flag6 = true;
    const auto plan = fc::pack_resolver_poses(poses, owner.bytes, 0x10000, record.bytes, 0x30000);
    expect(plan.available.sides && plan.available.alternative, "job gates");
    fc::ResolverStudioStorage unavailable(player.bytes);
    expect(fc::run_resolver_matrix_jobs(owner.bytes, record.bytes, actor.bytes, {unavailable}) == 0,
           "missing group");
    expect(value(actor, 0x26AC) == 4 && value(owner, 0x1570) == 0, "unchanged on model failure");
    fc::ResolverMatrixScene scene{storage};
    scene.counter = 78;
    expect(fc::run_resolver_matrix_jobs(owner.bytes, record.bytes, actor.bytes, scene) == 4,
           "complete both sides and alternate");
    expect(value(actor, 0x26AC) == 0x7FF04 && value(actor, 0x26B0) == 0x7FF00 &&
               value(actor, 0x2690) == 78 && value(actor, 0x2928) == value(record, 0x4C),
           "worker cache");
    std::vector<std::byte> entry(0xF0C0);
    fc::publish_resolver_pose_banks(owner.bytes, entry, 1, true, plan.collapsed, plan.available);
    const auto trace = [&](U offset, Vec delta) {
        fc::ShotPairTraceRequest request;
        request.expected_entity = 0x1234;
        request.ray.swept = 1;
        request.ray.delta = std::bit_cast<fc::ShotPairBits3>(delta);
        return fc::trace_resolver_player_ordinary(request,
                                                  {player.bytes, std::span(entry).subspan(offset, 48)});
    };
    expect(trace(0xC0, {12, 0, 0}).auxiliary_word == 5, "baseline contact");
    expect(!trace(0x30C0, {12, 0, 0}).entity, "side misses forward ray");
    expect(trace(0x30C0, {0, 12, 0}).entity == 0x1234, "side one");
    expect(trace(0x18C0, {0, -12, 0}).entity == 0x1234, "side two");
    expect(trace(0x60C0, {12, 0, 0}).entity == 0x1234, "alternate");
    actor.put(0x2950, 0);
    expect(fc::run_resolver_matrix_jobs(owner.bytes, record.bytes, actor.bytes, scene) == 0,
           "null model");
}
} // namespace

int main() {
    verify();
    std::cout << checks << " resolver studio checks passed\n";
}
