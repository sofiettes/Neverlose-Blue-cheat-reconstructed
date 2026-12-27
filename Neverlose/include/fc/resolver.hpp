#pragma once

#include "fc/candidate_feedback.hpp"
#include "fc/resolver_poses.hpp"
#include "fc/resolver_samples.hpp"

namespace fc {

// Ordinary x86 projections. Images are disjoint, little endian, and stable
// across each operation. Missing reached storage raises std::out_of_range.
// SSE2 nearest/even, masked exceptions, gradual underflow and strict FP.
// The comparison suites and their limits are in research-tools/offline-results.

struct ResolverRecordRef {
    std::uint32_t owner, current;
};

// 4133D00F..4133D06F. Consume a pending target once. The result of
// 41B6FF10 and the ring are stable across the admission check.
std::optional<ResolverRecordRef> take_resolver_record_ordinary(std::uint32_t target, bool actor_active,
                                                               ResolverSampleEffects& effects);

struct ResolverPass {
    std::uint32_t mode;
    std::array<std::uint32_t, 5> state80;
    std::optional<float> seed; // value on reaching 41336EAB
};

struct ResolverPasses {
    std::array<ResolverPass, 4> order;
    std::size_t count;
};

// 4133D050..4133E187. Clear the winner marker and prepare the saved
// animation state for each pass of the admitted record. The studio
// animation update supplies the resulting snapshots, indexed by mode.
ResolverPasses begin_resolver_record_ordinary(std::span<std::byte> owner, std::span<std::byte> record,
                                              bool third_pass, bool has_previous);

struct ResolverCycle {
    std::uint32_t movement; // record +48
    std::uint32_t sequence; // +1A8
    float cycle;            // +1BC
};

struct ResolverCycleInputs {
    ResolverCycle current;
    std::optional<ResolverCycle> previous;
    std::uint32_t flags38;
    float rate;               // current +1B8
    float interval;           // globals +20
    bool animation_and_model; // 4133EA06, 4133EF3C and 4133EF46
    std::uint32_t activity;   // 4133EF8A return
    bool parameter_enabled;   // animation +228
    std::uint32_t parameter;  // animation +22C
};

// 4133E986..4133F073. Returns the animation +110 write when reached.
// Apply before packing. The same parameter is adjusted in all four snapshots.
std::optional<float> correct_resolver_cycle_ordinary(const ResolverCycleInputs& in,
                                                     std::array<ResolverPoseSnapshot, 4>& snapshots);

// The ranking loop consumes the first 24 parameters of each ordered
// snapshot, including the same side swap used by the pose jobs.
std::array<ResolverSamplePose, 4> resolver_sample_poses(const ResolverPoseInputs& in,
                                                        const ResolverPosePlan& plan);

struct ResolverEntryClock {
    std::uint32_t base{};                          // [4223F428]+170
    std::int32_t tick_rate{};                      // 4223DC24
    std::optional<std::int32_t> first{}, second{}; // *424F4B74, *42503684
};

struct ResolverEntryInputs {
    std::uint32_t target;
    std::uint32_t matrix_count;
    bool profile_enabled;
    std::uint8_t movement_property; // byte queried above speed 10 on flag 1
    std::uint32_t stamp;            // [4223F428]+16C, stable across both reads
    float interval;
    std::span<const std::byte> state{}; // actor +9960, empty for the null-state branch
    std::uint32_t pose11_bits{};        // m_flPoseParameter[11], actor +27A4
    ResolverEntryClock clock{};
};

// 413F8942..413F8996 after obtaining a ring slot. The constructor leaves
// holes, including the previous reason at +58. Run before publication.
void initialize_resolver_entry_ordinary(std::span<std::byte> entry);

// Publication of an admitted entry, 413F70D0..413F762D.
// Supply an empty previous span for an empty ring. Completed pose matrices
// must be in owner. Run initialization separately on fresh or reused storage.
// Inactive conditional fields retain the constructor's bytes.
void publish_resolver_entry_ordinary(const ResolverEntryInputs& in, std::span<const std::byte> owner,
                                     std::span<std::byte> record, std::span<const std::byte> previous,
                                     std::span<std::byte> entry);

struct ResolverChoice {
    std::uint32_t side;    // frame +BC
    std::uint32_t compact; // frame +AC, only exactly 1 takes the alternate
};

struct ResolverReadInputs {
    std::uint32_t object;
    std::uint32_t target;     // first virtual +28 result
    std::uint32_t ring_index; // second virtual +28 result
    bool actor_active;        // 41B6FF10 result
    std::uint32_t reference;  // token of reference populated at 4134EBF5
};

// Ordinary bindings for the reader's 41343B20 and 413353E0 calls.
std::uint32_t resolver_context_ordinary(std::uint32_t target, TargetFeedbackReaderEffects& effects);
bool resolver_time_gate_ordinary(std::uint32_t owner, TargetFeedbackReaderEffects& effects);

// 4134EA8C..4134EC6F. The effects must expose the same published owner
// and ring images, with stable engine inputs. An absent context returns
// no choice. An inactive actor or empty ring still reaches the default.
std::optional<ResolverChoice> read_resolver_choice_ordinary(const ResolverReadInputs& in,
                                                            CandidateFeedbackEffects& effects);

// 4134EC7F..4134F377 with 413506F2 and 41575580. Matrices are 48 bytes.
// The output span defines the stable matrix count. A cache hit leaves the
// output untouched and returns no slot. Origin is the virtual +28 vector,
// record_origin the current record +10. They are distinct from the cache.
std::optional<std::uint32_t> apply_resolver_choice_ordinary(ResolverChoice choice,
                                                            std::span<std::byte> owner,
                                                            const std::array<float, 3>& origin,
                                                            const std::array<float, 3>& record_origin,
                                                            std::span<const std::uint32_t> bone_flags,
                                                            std::span<std::byte> output);

struct ResolverShotInputs {
    std::uint32_t target;
    std::uint32_t sequence;
    std::uint32_t stamp; // shot +24
    std::array<float, 2> local_origin;
    std::array<float, 3> shot_origin;
    std::array<float, 3> destination;
};

// 414816F8..414817AB, 414B8A10 and 414BA255..414BA76E. Capture the resolver
// fields of a new pending shot and initialize its 48h-byte feedback row.
// The caller owns slot allocation, ring bookkeeping, later changes to
// command/timing fields (+20/+2C/+94/+95), and unrelated shot fields.
void capture_resolver_shot_ordinary(const ResolverShotInputs& in,
                                    const CandidateResultRecord& candidate,
                                    std::span<const std::byte> entry, std::span<std::byte> shot,
                                    std::span<std::byte> sequence_row);

} // namespace fc
