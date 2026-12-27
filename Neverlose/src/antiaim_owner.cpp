#include "fc/antiaim_owner.hpp"
#include "inverter_decision.hpp"
#include "inverter_request.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <xmmintrin.h>

namespace fc {
namespace {

using neverlose::recovered::normalize_rotation_pass;
using neverlose::recovered::wrapped_angle_difference;

constexpr std::uint32_t movement_mask = 0x618u;
constexpr std::uint32_t attacks = 0x801u;
constexpr std::uint32_t use = 0x20u;

bool extended_allowed(const AntiAimSettings& config, const AntiAimFrame& frame) {
    return config.extended && !frame.extended_blocked &&
           (frame.external_count <= 0 || frame.publication_blocked);
}

// Reuse the recovered decision tree with symbolic keys for context, settings
// and engine. Both configuration banks represent the selected snapshot.
class InverterView final : public neverlose::recovered::InverterDecisionData {
    static constexpr std::uint32_t context = 0x10000, config = 0x20000, engine = 0x40000;
    const AntiAimState& state;
    const AntiAimSettings& settings;
    const AntiAimFrame& frame;
    AntiAimOwnerEffects& effects;

    std::uint8_t byte(std::uint32_t key) override {
        switch (key) {
            case context + 0x44:
                return state.inverter_request;
            case 0x424b1c9d:
                return frame.target_valid;
            case config + 0x16e9c:
            case config + 0x17286:
            case config + 0x170a6:
            case config + 0x16fa4:
            case config + 0x16b76:
                return 0;
            case config + 0x17284:
                return settings.body_freestanding;
            case config + 0x170a4:
                return settings.freestanding;
            case config + 0x16b74:
                return settings.inverter;
            default:
                throw std::logic_error("unexpected inverter byte");
        }
    }

    std::uint32_t word(std::uint32_t key) override {
        switch (key) {
            case context:
                return state.side;
            case context + 4:
                return std::bit_cast<std::uint32_t>(state.side_yaw);
            case context + 0x10:
                return state.phase;
            case context + 0x14:
                return std::bit_cast<std::uint32_t>(state.body.maximum);
            case context + 0x20:
                return std::bit_cast<std::uint32_t>(state.body.reference);
            case context + 0x40:
                return state.inverter_stamp;
            case 0x424f4b18:
                return frame.stamp;
            case 0x424f639c:
                return config;
            case 0x4223f428:
                return engine;
            case 0x4223bef4:
                // The original checks only positivity. Our provider has 65 slots.
                if (frame.target_index > 64)
                    throw std::out_of_range("unsupported feedback slot");
                return static_cast<std::uint32_t>(frame.target_index);
            case engine + 0x4d2c:
                return frame.sequence;
            case config + 0x16e94:
            case config + 0x16e98:
                return settings.options;
            case config + 0x16f9c:
                return static_cast<std::uint32_t>(settings.body_mode);
            default:
                if (key == context + 0x1a4u + static_cast<std::uint32_t>(frame.target_index) * 4u)
                    return frame.target_entry;
                throw std::logic_error("unexpected inverter word");
        }
    }

    void random_seed(std::uint32_t seed) override { effects.seed(seed); }

    std::int32_t random_int(std::int32_t low, std::int32_t high) override {
        return effects.random_int(low, high);
    }

public:
    InverterView(const AntiAimState& s, const AntiAimSettings& c, const AntiAimFrame& f,
                 AntiAimOwnerEffects& e)
        : state(s), settings(c), frame(f), effects(e) {}

    float decide(float yaw) {
        return neverlose::recovered::inverter_decision(*this, context, yaw).value;
    }
};

// The pending comparison uses +4D2C, distinct from the override stamp.
struct VetoView final : AntiAimVetoEffects {
    AntiAimOwnerEffects& effects;
    const AntiAimFrame& frame;
    AntiAimResult& result;

    VetoView(AntiAimOwnerEffects& e, const AntiAimFrame& f, AntiAimResult& r)
        : effects(e), frame(f), result(r) {}

    std::uint32_t current_stamp() override { return frame.sequence; }

    std::uint8_t read_flag(AntiAimVetoFlag flag) override {
        if (flag == AntiAimVetoFlag::WriteBlockerC)
            return frame.publication_blocked;
        if (flag == AntiAimVetoFlag::WriteEnabled)
            return frame.writable;
        return effects.read_flag(flag);
    }

    void write_published_byte(std::uint8_t value) override {
        effects.write_published_byte(value);
        result.published = value;
    }

    bool environment_matches() override { return effects.environment_matches(); }

    void command(std::string_view value) override { effects.command(value); }

    void publish(bool value) {
        if (!frame.publication_blocked && frame.writable)
            write_published_byte(value);
    }
};

bool freeze_timer(const AntiAimFrame& f) {
    if (!f.frozen || !std::isfinite(f.freeze_end))
        return false;
    const auto clock = f.clock_base + f.clock_offset + static_cast<std::uint32_t>(f.clock_rate / 2);
    return std::bit_cast<std::int32_t>(clock) <
           _mm_cvttss_si32(_mm_set_ss(f.freeze_end / f.interval + 0.5f));
}

// 41366D60. The two interleaved searches inspect stamps -1,-2,...,-150.
// An ordinary ring index requires a nonnegative dividend.
bool history_gate(const AntiAimWeapon& w, AntiAimCommand& cmd, VetoView& view) {
    const auto& f = view.frame;
    if (w.history.size() != 150)
        throw std::invalid_argument("expected 150 history slots");
    const AntiAimHistoryRow* row = nullptr;
    for (std::uint32_t i = 1; i <= 150; ++i) {
        const auto stamp = f.stamp - i;
        if (std::bit_cast<std::int32_t>(stamp) < 0)
            throw std::out_of_range("negative history index domain");
        if (w.history[stamp % 150].stamp == stamp) {
            row = &w.history[stamp % 150];
            break;
        }
    }
    if (!row)
        return false;
    const bool ready = w.timing_enabled && !f.publication_blocked && f.external_count > 0 &&
                       !w.timing_blocked && (w.ignore_stamp || w.timing_stamp == f.stamp) &&
                       !w.timing_busy && w.timing_allowed;
    if (row->marked) {
        if (!(cmd.buttons & attacks) && ready) {
            view.publish(true);
            view.result.forced = true;
        }
        return false;
    }
    if (0.0f >= row->time)
        return false;
    const auto ticks =
        static_cast<std::uint32_t>(w.predicted_tick) + static_cast<std::uint32_t>(f.count) - 1u;
    if (ready && static_cast<float>(std::bit_cast<std::int32_t>(ticks)) * f.interval > row->time) {
        if (f.count != 0) {
            view.publish(true);
            view.result.forced = true;
            return false;
        }
        cmd.buttons &= ~attacks;
        view.publish(true);
        return true;
    }
    if (w.timed_result != 1)
        return false;
    if (f.count < f.maximum && !f.publication_blocked && f.writable) {
        view.publish(false);
        view.result.forced = true;
    }
    return true;
}

bool attack_ready(const AntiAimWeapon& w, std::uint32_t buttons, const AntiAimFrame& f) {
    // The timer at 413677F4 can enter the adjustment even without an attack bit.
    if (w.count > 0 && w.timed_byte && w.timed_count > 0 &&
        f.interval * static_cast<float>(w.tick_base) >= w.timed_time)
        return true;
    const bool primary = (buttons & 1u) != 0;
    if (!primary && (!(buttons & 0x800u) || !(w.secondary_accepted || w.item_64)))
        return false;
    if (f.paired_block || w.actor_block || w.actor_busy || f.interaction_property || f.flag_40 ||
        f.frozen || w.helper_block)
        return false;
    if (w.count <= 0 && (w.item_31 || !w.category_zero))
        return false;
    const float time = static_cast<float>(w.attack_tick) * f.interval;
    if (!(time >= w.actor_time))
        return false;
    if (!primary) {
        return time >= w.secondary_time && (!w.item_64 || (w.actor_count <= 0 && !w.state_d0));
    }
    if (!(time >= w.primary_time))
        return false;
    if (w.item_64)
        return w.state_d0 && time > w.ready_time;
    return w.actor_count <= 0 || (w.info_ec && !w.timed_byte);
}

bool attack_gate(const AntiAimWeapon& w, AntiAimCommand& cmd, const AntiAimFrame& f) {
    if (!attack_ready(w, cmd.buttons, f))
        return false;
    if (w.pitch_shift_enabled && !f.restrict_angles) {
        cmd.angles.yaw = normalize_rotation_pass(cmd.angles.yaw);
        cmd.angles.pitch += -720.0f;
    }
    return true;
}

// The flat image contains lexicographically ordered permutations. Generate
// the selected row instead of embedding either proprietary data table.
template <std::size_t N> std::size_t permutation(std::uint32_t phase, AntiAimOwnerEffects& effects) {
    const auto count = std::bit_cast<std::int32_t>(phase);
    if (count < 0)
        throw std::out_of_range("negative permutation index domain");
    constexpr int width = static_cast<int>(N);
    constexpr int rows = N == 3 ? 6 : 120;
    effects.seed(static_cast<std::uint32_t>(count / width));
    const auto row = effects.random_int(0, rows - 1);
    if (row < 0 || row >= rows)
        throw std::out_of_range("invalid random permutation");
    std::array<std::size_t, N> values{};
    for (std::size_t i = 0; i < N; ++i)
        values[i] = i;
    for (int i = 0; i < row; ++i)
        std::next_permutation(values.begin(), values.end());
    return values[phase % N];
}

float random_offset(AntiAimState& state, float amount, std::uint32_t sequence,
                    AntiAimOwnerEffects& effects) {
    if (state.random_stamp != sequence) {
        state.random_stamp = sequence;
        effects.seed(sequence);
        float selected = 0;
        if (effects.random_int(0, 100) >= 5) {
            float best = std::numeric_limits<float>::lowest();
            for (int i = 0; i < 6; ++i) {
                const float sample = effects.random_float(-std::fabs(amount), std::fabs(amount));
                const float score = std::fabs(wrapped_angle_difference(state.random_offset, sample));
                if (score > best) {
                    selected = sample;
                    best = score;
                }
            }
        }
        state.random_offset = selected;
    }
    return state.random_offset;
}

void modify_yaw(float& yaw, AntiAimState& state, const AntiAimSettings& c, const AntiAimFrame& f,
                AntiAimOwnerEffects& effects) {
    if (state.modifier.stamp == f.stamp) {
        yaw += state.modifier.value;
        return;
    }
    if (!c.amount)
        return;
    const float amount = static_cast<float>(c.amount);
    const bool odd = (state.phase & 1u) != 0;
    switch (c.modifier) {
        case AntiAimModifier::Center:
            yaw += amount * (odd ? -0.5f : 0.5f);
            break;
        case AntiAimModifier::Offset:
            if (!odd)
                yaw += amount;
            break;
        case AntiAimModifier::Random:
            yaw += random_offset(state, amount, f.sequence, effects);
            break;
        case AntiAimModifier::Spin: {
            const float turn =
                (f.interval * 180.0f) * static_cast<float>(std::bit_cast<std::int32_t>(state.phase));
            const float offset =
                static_cast<float>(std::fmod(static_cast<double>(turn), static_cast<double>(amount)));
            const bool flip = state.inverter_stamp == f.stamp ? state.inverter_request : c.inverter;
            yaw += flip ? -offset : offset;
            break;
        }
        case AntiAimModifier::ThreeWay: {
            const auto index = permutation<3>(state.phase, effects);
            if (index != 1)
                yaw += index == 0 ? amount * 0.5f : amount * -0.5f;
            break;
        }
        case AntiAimModifier::FiveWay: {
            const auto index = permutation<5>(state.phase, effects);
            if (index != 2)
                yaw += static_cast<float>(2 - static_cast<int>(index)) * 0.25f * amount;
            break;
        }
        default:
            break;
    }
}

void apply_body(float& yaw, AntiAimState& state, const AntiAimSettings& c, InverterView& inverter,
                VetoView& view) {
    const auto& f = view.frame;
    update_anti_aim_body(state.body, f.animation, f.interval);
    if (!f.count)
        view.publish(false);
    view.result.body_decision = true;
    const auto& body = state.body;
    const bool requested = state.limit.stamp == f.stamp;
    const float left = requested ? state.limit.value : static_cast<float>(c.left);
    const float right = requested ? state.limit.value : static_cast<float>(c.right);
    const float lower = body.minimum > -left ? body.minimum : -left;
    const float upper = right < body.maximum ? right : body.maximum;
    const float decision = inverter.decide(yaw);
    // Upper wins first on overflow, even for reversed bounds.
    const float clipped = upper < decision ? upper : (lower > decision ? lower : decision);
    const float size = std::fabs(clipped);
    const float extent = clipped < 0 ? std::fabs(body.minimum) : body.maximum;
    const float count = static_cast<float>(f.count);
    const float minimum = f.interval * 120.0f;
    const float maximum = 320.0f * f.interval;
    const float tolerance = maximum < count ? maximum : (minimum > count ? minimum : count);

    float candidate = normalize_rotation_pass((clipped < 0 ? size : -size) + yaw);
    const float actual = normalize_rotation_pass(f.animation.absolute_yaw);
    const float delta = normalize_rotation_pass(actual - candidate);
    const float error = std::fabs(delta);
    if (!(extent > size && error < tolerance)) {
        if (!(error > 180.0f - (tolerance + extent))) {
            candidate = delta > 0 ? candidate - extent : candidate + extent;
        }
        bool clear = true;
        if (!(extent > size)) {
            const float distance = normalize_rotation_pass(actual - yaw);
            if (clipped < 0) {
                if (distance >= size && distance < 179.0f) {
                    clear = false;
                    if (distance > 0)
                        candidate = (179.0f - extent) + yaw;
                } else if (distance > 0 && distance < 179.0f) {
                    candidate = (yaw + 179.0f) - std::fabs(body.minimum);
                }
            } else if (distance <= -size && distance > -179.0f) {
                clear = false;
                if (distance < 0)
                    candidate = yaw - (179.0f - extent);
            } else if (distance < 0 && distance > -179.0f) {
                candidate = (yaw + -179.0f) + body.maximum;
            }
        }
        if (clear)
            view.publish(false);
    }
    if (f.writable && !view.result.published) {
        yaw = normalize_rotation_pass(candidate);
        view.result.body_write = true;
    }
}

void base_yaw(float& yaw, AntiAimState& state, const AntiAimSettings& c, const AntiAimFrame& f,
              AntiAimOwnerEffects& effects) {
    if (c.freestanding || (c.body && c.body_mode != 0)) {
        anti_aim_freestanding(state.side, state.side_yaw, state.interaction, effects.sides());
    } else {
        state.side = no_anti_aim_side;
        state.side_yaw = no_anti_aim_yaw;
    }
    const bool enabled = c.yaw != AntiAimYaw::Disabled;
    if (enabled && c.avoid_backstab && f.target_valid && f.backstab_delta) {
        const auto& xy = *f.backstab_delta;
        const float radians = effects.sides().radians(xy[1], xy[0]);
        yaw = radians * 57.2957763671875f;
    } else if (c.freestanding && state.side_yaw != no_anti_aim_yaw && !std::isnan(state.side_yaw)) {
        yaw = state.side_yaw;
        if (c.disable_modifiers)
            return;
    } else if (c.yaw == AntiAimYaw::Static) {
        yaw = static_cast<float>(c.yaw_offset);
    } else {
        // At Target can still replace the base when only pitch/body is on.
        if (c.at_target)
            anti_aim_target_yaw(yaw, true, effects.sides());
        if (c.yaw == AntiAimYaw::Backward) {
            yaw += 180.0f;
            yaw = static_cast<float>(c.yaw_offset) + yaw;
        }
    }
    if (enabled)
        modify_yaw(yaw, state, c, f, effects);
}

} // namespace

bool record_anti_aim_drop(AntiAimState& state, const AntiAimFrame& f, const AntiAimDropInputs& in,
                          std::string_view text) {
    if (!in.actor || state.last_stamp != f.stamp ||
        text.substr(0, text.find('\0')).find("drop") == std::string_view::npos)
        return false;
    const bool accepted = !in.weapon || ((in.item_49 ? in.first_query : in.second_query) &&
                                         (!in.data_present || !in.category_zero || in.third_query));
    if (state.veto.stale_marker || !accepted) {
        state.veto.stale_marker = 0;
        return false;
    }
    state.veto.pending_stamp = f.sequence;
    return true;
}

void save_anti_aim_yaw(AntiAimState& state, const AntiAimFrame& f, const AntiAimCommand& cmd) {
    if (!f.writable || f.published)
        state.published_yaw = cmd.angles.yaw;
}

void with_anti_aim_yaw(const AntiAimState& state, AntiAimYawEffects& effects) {
    if (state.published_yaw == no_anti_aim_yaw || std::isnan(state.published_yaw)) {
        effects.invoke();
        return;
    }
    auto& destination = effects.actor_angles();
    const auto saved = destination;
    const float yaw = state.published_yaw;
    effects.actor_angles() = {0, yaw, 0};
    effects.invoke();
    destination = saved;
}

AntiAimResult anti_aim_owner(AntiAimState& state, AntiAimCommand& cmd, const AntiAimSettings& c,
                             const AntiAimFrame& f, const AntiAimWeapon& w,
                             AntiAimOwnerEffects& effects) {
    AntiAimResult result{};
    result.published = f.published;
    result.forced = f.forced;
    VetoView view(effects, f, result);
    const auto finish = [&](AntiAimExit exit) {
        result.exit = exit;
        return result;
    };
    const bool pitch_on = c.pitch != AntiAimPitch::Disabled;
    if (!f.command_present || f.disabled || !c.enabled ||
        !(pitch_on || c.yaw != AntiAimYaw::Disabled || c.freestanding || c.body))
        return finish(AntiAimExit::Disabled);
    if (pending_drop_veto(state.veto, view))
        return finish(AntiAimExit::PendingDrop);
    if (!f.count) {
        state.body.reference = f.initial_reference;
        state.body.time = f.initial_time;
    }
    if (f.movement == 8 || f.flag_40 || freeze_timer(f) || !f.animation_present)
        return finish(AntiAimExit::Blocked);
    if (w.present) {
        if (!w.data_present)
            return finish(AntiAimExit::Weapon);
        if (w.category_nine) {
            if (history_gate(w, cmd, view))
                return finish(AntiAimExit::Weapon);
        } else if (attack_gate(w, cmd, f))
            return finish(AntiAimExit::Attack);
    }
    if (f.movement == 9 && (cmd.buttons & movement_mask)) {
        if (!pitch_on || result.forced || f.maximum < 4)
            return finish(AntiAimExit::Movement);
        if (f.count < f.maximum) {
            view.publish(false);
            return finish(AntiAimExit::Movement);
        }
        cmd.buttons &= ~movement_mask;
    }
    const bool previous = state.interaction;
    const bool held = (cmd.buttons & use) != 0;
    const bool special = f.class_three && !f.local_blocked && !f.convar_nonzero && f.use_allowed;
    state.interaction = f.interaction_property || (f.rules_property && held && special);
    if (held && !(w.present && f.item_49 && f.item_use) && !special)
        return finish(AntiAimExit::Use);

    state.last_stamp = f.stamp;
    if (!f.count)
        ++state.phase;
    if (!state.interaction && (f.original_buttons & movement_mask)) {
        state.side = no_anti_aim_side;
        state.side_yaw = no_anti_aim_yaw;
    }
    auto& angles = cmd.angles;
    if (held && static_cast<int>(c.pitch) > 0 && special)
        angles.pitch = 89;
    else if (state.pitch.stamp == f.stamp)
        angles.pitch = state.pitch.value;
    else if (c.pitch == AntiAimPitch::Down)
        angles.pitch = 89;
    else if (c.pitch == AntiAimPitch::FakeDown)
        angles.pitch = f.restrict_angles ? 89.0f : -540.0f - f.pitch_adjustment;
    else if (c.pitch == AntiAimPitch::FakeUp)
        angles.pitch = f.restrict_angles ? -89.0f : 540.0f - f.pitch_adjustment;

    const bool extended = extended_allowed(c, f);
    if (previous && state.interaction) {
        if (!extended) {
            angles.yaw = state.saved_yaw;
            return finish(AntiAimExit::SavedYaw);
        }
        state.saved_extended =
            AntiAimAngles{pitch_on ? 89.0f : angles.pitch, state.saved_yaw, angles.roll};
    }

    base_yaw(angles.yaw, state, c, f, effects);
    const float before_body = angles.yaw;
    InverterView inverter(state, c, f, effects);
    if (!f.body_mode_blocked && (!state.interaction || extended) && f.count < f.maximum &&
        !result.forced && !f.paired_block && c.body) {
        apply_body(angles.yaw, state, c, inverter, view);
    }
    const float decision = inverter.decide(normalize_rotation_pass(before_body));
    state.inverter_active = neverlose::recovered::inverter_active_from_result_block(decision) != 0;
    if (f.original_yaw != angles.yaw && !std::isunordered(f.original_yaw, angles.yaw))
        angles.yaw = normalize_rotation_pass(angles.yaw);
    if (!previous && state.interaction)
        state.saved_yaw = angles.yaw;
    return finish(AntiAimExit::Angles);
}

void reset_anti_aim_session(AntiAimState& state) {
    state.veto = {};
    state.last_stamp = 0xffffffffu;
    state.side = no_anti_aim_side;
    state.side_yaw = no_anti_aim_yaw;
    state.saved_yaw = 0;
    state.saved_extended.reset();
    state.phase = 0;
    state.hidden_yaw.reset();
    state.hidden_pitch.reset();
    state.published_yaw = no_anti_aim_yaw;
}

void reset_anti_aim_overrides(AntiAimState& state, std::int32_t count) {
    if (count)
        return;
    state.hidden_pitch.reset();
    state.hidden_yaw.reset();
    state.extended_pitch.reset();
    state.extended_yaw.reset();
    state.extended_roll.reset();
    state.saved_extended.reset();
}

std::optional<AntiAimAngles> extended_anti_aim(const AntiAimState& state, const AntiAimSettings& c,
                                               const AntiAimFrame& f,
                                               const AntiAimExtendedInputs& inputs) {
    if ((f.writable && !f.published) || !extended_allowed(c, f) || f.movement == 8 || f.flag_40 ||
        f.frozen)
        return std::nullopt;
    if (state.saved_extended)
        return state.saved_extended;
    const auto source_yaw = inputs.alternate ? inputs.alternate_yaw : inputs.command_yaw;
    const bool use_pitch =
        inputs.use_predicate && (inputs.buttons & use) && f.class_three && f.use_allowed;
    AntiAimAngles out{};
    out.pitch = use_pitch ? 89.0f : state.extended_pitch.value_or(static_cast<float>(c.extended_pitch));
    if (!use_pitch && inputs.clamp_pitch)
        out.pitch = std::clamp(normalize_rotation_pass(out.pitch), -89.0f, 89.0f);
    out.yaw = state.extended_yaw ? normalize_rotation_pass(*state.extended_yaw) : source_yaw;
    const float roll = static_cast<float>(c.extended_roll);
    // The sign input remains the source yaw even when the yaw override wins.
    out.roll = state.extended_roll.value_or(
        wrapped_angle_difference(source_yaw, f.animation.absolute_yaw) > 0 ? roll : -roll);
    return out;
}

bool hidden_anti_aim(AntiAimState& state, AntiAimCommand& cmd, const AntiAimSettings& c,
                     const AntiAimFrame& f, const AntiAimHiddenTiming& timing,
                     AntiAimHiddenEffects& effects) {
    if (c.yaw == AntiAimYaw::Disabled || !c.hidden || state.veto.stale_marker || state.interaction ||
        state.last_stamp != f.stamp || (cmd.buttons & use))
        return false;
    const auto margin = timing.counter >= timing.first && timing.counter >= timing.second ? 1u : 2u;
    if (std::bit_cast<std::int32_t>(timing.tick_base + margin) >= timing.boundary)
        return false;
    float offset;
    if (state.hidden_yaw) {
        offset = *state.hidden_yaw;
        state.hidden_yaw.reset();
    } else {
        if (std::bit_cast<std::int32_t>(state.hidden_index) < 0)
            throw std::out_of_range("negative hidden offset index domain");
        constexpr float offsets[]{0, 45, 90, 180, -135, -90, -45};
        offset = offsets[state.hidden_index++ % 7];
    }
    const bool publish = f.writable && !f.publication_blocked;
    for (std::int32_t i = 0; i < f.count; ++i) {
        if (publish)
            effects.write_published_byte(0);
        if (auto* prior = effects.previous(f.sequence + static_cast<std::uint32_t>(i) + 1u)) {
            const auto before = *prior;
            prior->yaw = normalize_rotation_pass(before.yaw - offset);
            effects.finish(before, *prior, true);
        }
    }
    if (publish)
        effects.write_published_byte(f.published);
    const auto before = cmd.angles;
    cmd.angles.yaw = normalize_rotation_pass(before.yaw - offset);
    if (state.hidden_pitch) {
        cmd.angles.pitch = normalize_rotation_pass(*state.hidden_pitch);
        state.hidden_pitch.reset();
    }
    effects.finish(before, cmd.angles, false);
    return true;
}

} // namespace fc
