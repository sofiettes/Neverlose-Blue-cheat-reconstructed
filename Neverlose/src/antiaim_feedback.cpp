#include "fc/antiaim_feedback.hpp"

#include "body_yaw_configuration.hpp"
#include "bruteforce_state.hpp"
#include "rotation_math.hpp"
#include <cmath>
#include <stdexcept>

namespace fc {
namespace {
namespace recovered = neverlose::recovered;
using Result = AntiAimFeedbackResult;
using Word = std::uint32_t;

// Expose exactly the two words addressed by the event. The context key is a
// local token. The recovered update blocks do their own record-index translation.
class EventData final : public recovered::BruteforceStateData {
public:
    EventData(Word index, Word& reference, Word& selected, std::optional<std::int32_t> draw)
        : reference_key_(
              recovered::bruteforce_slot(context, index, recovered::bruteforce_reference_offset)),
          selected_key_(
              recovered::bruteforce_slot(context, index, recovered::bruteforce_selected_offset)),
          reference_(reference), selected_(selected), draw_(draw) {}

    Word word(Word key) override {
        return key == recovered::bruteforce_context_global ? context : slot(key);
    }

    void write_word(Word key, Word value) override {
        slot(key) = value;
        result = key == reference_key_ ? Result::ReferenceWritten : Result::SelectedWritten;
    }

    std::int32_t random_int(std::int32_t low, std::int32_t high) override {
        if (!draw_ || *draw_ < low || *draw_ > high)
            throw std::invalid_argument("hurt update requires a RandomInt(1,2) result");
        return *draw_;
    }

    Result result{Result::Disabled};

private:
    static constexpr Word context = 0x1000;
    const Word reference_key_, selected_key_;
    Word& reference_;
    Word& selected_;
    const std::optional<std::int32_t> draw_;

    Word& slot(Word key) {
        if (key == reference_key_)
            return reference_;
        if (key == selected_key_)
            return selected_;
        throw std::logic_error("unexpected anti-aim feedback key");
    }
};

void check_entity_index(std::int32_t index, std::int32_t maximum) {
    if (index <= 0 || index > maximum)
        throw std::out_of_range("unsupported virtual entity index in anti-aim event");
}

} // namespace

std::uint32_t AntiAimFeedback::selected(std::int32_t index) const {
    return index <= 0 ? 0u : selected_.at(static_cast<Word>(index));
}

std::uint32_t AntiAimFeedback::reference(std::int32_t index) const {
    return index <= 0 ? 0u : reference_.at(static_cast<Word>(index));
}

AntiAimFeedbackResult AntiAimFeedback::bullet_fire(const AntiAimBulletFire& event) {
    constexpr auto mask = recovered::option_bit(recovered::BodyYawOption::AntiBruteforce);
    if (!event.body_yaw || (event.options & mask) == 0)
        return Result::Disabled;
    if (event.record_index >= 64)
        return Result::InvalidRecord;
    // UCOMISS/JAE rejects equality but lets an unordered distance through.
    if (std::fabs(event.segment_distance) >= 45.0f)
        return Result::OutsideSegment;
    if (!event.shooter_present || !event.shooter_predicate)
        return Result::IneligibleEntity;
    check_entity_index(event.shooter_index, event.maximum_index);
    const float pitch = recovered::normalize_rotation_pass(event.local_pitch - event.shot_pitch);
    const float yaw = recovered::normalize_rotation_pass(event.local_yaw - event.shot_yaw);
    // The native ±89 pitch clamp cannot change the ±45 decision.
    if (std::fabs(pitch) >= 45.0f || std::fabs(yaw) >= 45.0f)
        return Result::OutsideAngles;
    if (!event.parameters_present)
        return Result::MissingParameters;
    if (!(event.scalar > 0.0f))
        return Result::NonpositiveScalar;

    const auto index = event.record_index + 1u;
    EventData data(index, reference_[index], selected_[index], std::nullopt);
    std::optional<recovered::BruteforceTimingInputs> timing;
    if (event.timing) {
        const auto& t = *event.timing;
        timing.emplace(recovered::BruteforceTimingInputs{t.last_shot_time, t.interval, t.tick_base});
    }
    recovered::feedback_state_update_block(data, event.record_index, timing);
    return data.result;
}

AntiAimFeedbackResult AntiAimFeedback::player_hurt(const AntiAimPlayerHurt& event) {
    // Unlike bullet_fire, there is no local option-bit check at the hurt gate.
    if (!event.body_yaw)
        return Result::Disabled;
    if (!event.attacker || !event.victim || event.victim != event.local || !event.attacker_predicate)
        return Result::IneligibleEntity;
    check_entity_index(event.checked_index, event.maximum_index);
    // The second virtual result, not the first one, reaches 41571FB6.
    check_entity_index(event.update_index, 64);
    const auto index = static_cast<Word>(event.update_index);
    EventData data(index, reference_[index], selected_[index], event.random_draw);
    recovered::hurt_state_update_block(data, index);
    return data.result;
}

} // namespace fc
