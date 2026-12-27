#pragma once

#include "fc/shot_pair_selection.hpp"

#include <cstdint>
#include <optional>
#include <span>

namespace fc {

// Inputs to the history-producing part of 414C0A50. Addresses are tokens into
// the same 32-bit storage used by the target feedback readers. Impact spans
// represent the ordered triples passed by the pending-shot consumer.
struct ResolverHistoryInput {
    std::uint32_t shot{};
    ShotPairEntity entity{};
    std::uint32_t target_context{}; // 41343B20 result
    std::span<const ShotPairBits3> impacts{};
    bool target_hurt{};
    bool compare_impacts{}; // low byte of fourth stack argument
    std::span<const ShotPairBits3> comparison_impacts{};
};

struct ResolverHistoryResult {
    std::uint32_t entry{};  // original sequence entry
    std::uint32_t reason{}; // classifier local +7C
    std::uint32_t state{};  // entry +14
};

struct ResolverReplayMatrixCopy {
    std::uint32_t destination{}; // saved entity +2914
    std::uint32_t source{};      // selected snapshot bank
    std::uint32_t bytes{};       // fresh entity +2920 times 48
};

// Engine facts for the pre-classification pass. 41351E00 reaches the
// local-index query only when slot +08 is clear and a ring is populated.
struct ResolverReplayFeedback {
    std::optional<std::int32_t> local_index{};
    bool actor_active{true}; // 41B6FF10 on the resolved player
};

class ResolverHistoryEffects {
public:
    virtual ~ResolverHistoryEffects() = default;
    virtual std::uint32_t read_word(std::uint32_t address) = 0;
    virtual std::uint8_t read_byte(std::uint32_t address) = 0;
    virtual void write_word(std::uint32_t address, std::uint32_t value) = 0;
    virtual void write_byte(std::uint32_t address, std::uint8_t value) = 0;
    virtual std::uint32_t integer_virtual34(std::uint32_t receiver) = 0;
    // The time call at 414C1BD8, after the caller's FSTP to binary32.
    virtual std::uint32_t float_virtual30_return_bits(std::uint32_t receiver) = 0;
    virtual std::uint8_t gate_41b71c70() = 0;

    // A standalone classifier may supply an already selected and corrected
    // snapshot. The byte-region replay binding implements all three stages.
    virtual const ResolverReplayFeedback* replay_feedback() const { return nullptr; }

    virtual void save_replay_413f8ab0() {}

    virtual void copy_replay_snapshot(std::uint32_t snapshot, std::uint32_t source);
    virtual void correct_replay_record_414b53f0(std::uint32_t snapshot, std::uint32_t record,
                                                float time, bool use_entry_height);
    // Both replay paths pass the trailing one to 413FA900. The source picks
    // the angles and matrix bank. Engine effects remain in the four phases.
    virtual void begin_replay_413fa900(std::uint32_t snapshot, const ShotPairApplyInput& input) = 0;
    // 41B73790 and subsequent entity setup before the load at 413FC188.
    virtual void apply_replay_angles(ShotPairEntity entity, ShotPairBits3 angles) = 0;
    // 413F89EB prepares the snapshot before suppression and the flag reload.
    virtual void prepare_replay_history_413f3ac0(std::uint32_t snapshot) = 0;
    // 4200C9A0 and the rest of the entity updates before returning to trace.
    virtual void finish_replay(ShotPairEntity entity, ResolverReplayMatrixCopy copy) = 0;
    virtual bool environment_matches() = 0;
    virtual ShotPairTraceResult trace(const ShotPairTraceRequest& request) = 0;
    // Called at end == capacity. Enlarge the vector and insert the pair.
    virtual void grow_insert_414babe0(std::uint32_t descriptor, std::uint32_t end,
                                      ShotPairBits2 pair) = 0;
};

// No value for an absent entity/context, empty impact list or missing sequence.
// The raw-image projection assumes initialized pair tables (414B8010), valid
// storage and stable spans. It omits event reporting, final restoration
// and unrelated classifier side effects. Engine operations
// and vector allocation remain external. A failed effect retains preceding writes.
// SSE2, nearest-even, masked exceptions, gradual underflow and strict FP.
std::optional<ResolverHistoryResult> update_resolver_history_ordinary(const ResolverHistoryInput& input,
                                                                      ResolverHistoryEffects& effects);

} // namespace fc
