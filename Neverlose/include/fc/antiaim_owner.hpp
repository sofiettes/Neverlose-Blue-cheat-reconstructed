#pragma once

#include "fc/antiaim_sides.hpp"
#include "fc/antiaim_veto.hpp"
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

namespace fc {

// Offline projections of selected ordinary paths. All addresses in the notes
// identify evidence. These types have no ABI or process-memory interpretation.
struct AntiAimAngles {
    float pitch{}, yaw{}, roll{};
};

struct AntiAimCommand {
    AntiAimAngles angles{};
    std::uint32_t buttons{};
};

struct AntiAimUseTarget {
    bool present{}, active{}; // Valid entry, m_bBombTicking.
    float x{}, y{};
};

// 41B705A0. Project the list at 42515CB8 to its valid prefix.
bool anti_aim_use_near(float x, float y, std::span<const AntiAimUseTarget> targets);

// 414134A0. Results of the five separate +34 calls, in address order.
struct AntiAimModeInputs {
    std::int32_t first{}, second{}, third{}, fourth{}, fifth{};
    bool rules_flag{}; // m_bIsValveDS.
};

bool anti_aim_angle_mode(const AntiAimModeInputs& inputs);

// 41412FE0 after the owner. Assumes the same command across all three
// pointer reads. The mode result is a fresh check for this stage.
bool limit_anti_aim_angles(AntiAimCommand& command, AntiAimAngles reference, bool mode);

enum class AntiAimPitch { Disabled, Down, FakeDown, FakeUp };
enum class AntiAimYaw { Disabled, Backward, Static };
enum class AntiAimModifier { Disabled, Center, Offset, Random, Spin, ThreeWay, FiveWay };

struct AntiAimSettings {
    bool enabled{};
    AntiAimPitch pitch{};
    AntiAimYaw yaw{};
    bool at_target{};
    std::int32_t yaw_offset{};
    bool avoid_backstab{}, hidden{};
    AntiAimModifier modifier{};
    std::int32_t amount{};
    bool body{}, inverter{};
    std::int32_t left{60}, right{60};
    std::uint32_t options{}; // Avoid overlap, jitter, randomize, anti-bruteforce
    std::int32_t body_mode{};
    bool freestanding{}, disable_modifiers{}, body_freestanding{}, extended{};
    std::int32_t extended_pitch{89}, extended_roll{45};
};

struct AntiAimRequest {
    std::uint32_t stamp{0xffffffffu};
    float value{};
};

struct AntiAimBody {
    float maximum{}, minimum{}, speed{}, reference{}, time{}; // +14..+24
};

struct AntiAimState {
    std::uint32_t side{0xffffffffu};
    float side_yaw{std::numeric_limits<float>::max()};
    float saved_yaw{};
    std::uint32_t phase{}; // +10. Distinct from preparation's phase byte.
    AntiAimBody body{};
    std::uint32_t inverter_stamp{0xffffffffu};
    bool inverter_request{};
    // +50/+54 have constructor writes only in the reviewed paths.
    AntiAimRequest limit{}, modifier{}, pitch{}; // +48, +58, +60
    std::optional<float> extended_pitch, extended_yaw, extended_roll;
    std::optional<float> hidden_yaw, hidden_pitch;
    std::optional<AntiAimAngles> saved_extended;
    float published_yaw{no_anti_aim_yaw}; // +2A8, separate from +08
    std::uint32_t last_stamp{0xffffffffu};
    AntiAimVetoState veto{};
    bool inverter_active{};
    // Globals projected per fixture rather than shared between test sessions.
    bool interaction{};
    std::uint32_t random_stamp{0xffffffffu};
    float random_offset{};
    std::uint32_t hidden_index{};
};

struct AntiAimAnimation {
    std::array<float, 3> prior_velocity{}, velocity{};
    float duck{}, duck_extra{}, duck_amount{}, walk_run{};
    float yaw_min{}, yaw_max{};
    std::optional<float> weapon_speed;
    float time{}, eye_yaw{}, lower_body_yaw{}, absolute_yaw{};
};

// Values at already-resolved property and helper boundaries. All fields are
// stable for one invocation. count and maximum are signed +4D30 and [4223FE20].
struct AntiAimFrame {
    std::uint32_t stamp{}, sequence{}, original_buttons{}; // 424F4B18, +4D2C, 424F4B10
    std::int32_t count{}, maximum{};
    float interval{};
    bool command_present{true}, disabled{}, flag_40{}, frozen{}, animation_present{true};
    std::uint8_t movement{};
    std::uint32_t clock_base{}, clock_offset{};
    std::int32_t clock_rate{};
    float freeze_end{};                            // m_fRoundStartTime
    bool interaction_property{}, rules_property{}; // m_bIsDefusing, m_bBombPlanted
    bool class_three{}, local_blocked{};           // team 3, m_bInNoDefuseArea
    bool convar_nonzero{}, use_allowed{};          // mp_c4_cannot_be_defused, proximity test
    bool item_49{}, item_use{}, restrict_angles{}, body_mode_blocked{}, extended_blocked{};
    std::uint8_t published{1};
    bool publication_blocked{}, writable{}, forced{};
    std::int32_t external_count{};
    bool paired_block{};
    float initial_reference{}, initial_time{}, pitch_adjustment{},
        original_yaw{}; // adjustment = m_flThirdpersonRecoil
    bool target_valid{};
    std::int32_t target_index{};
    std::uint32_t target_entry{}; // Caller resolves +1A4 + 4*index.
    std::optional<std::array<float, 2>> backstab_delta;
    AntiAimAnimation animation{};
};

struct AntiAimHistoryRow {
    std::uint32_t stamp{0xffffffffu};
    float time{};
    bool marked{};
};

// Only the category-nine path consults this ring. Slots are addressed by
// nonnegative command number modulo 150. A missing weapon skips attack tests.
struct AntiAimWeapon {
    bool present{}, data_present{true}, category_nine{};
    std::span<const AntiAimHistoryRow> history{};
    // Admission for the earlier history time comparison, 41366EDD..6F39.
    bool timing_enabled{}, timing_blocked{}, ignore_stamp{}, timing_busy{}, timing_allowed{};
    std::uint32_t timing_stamp{};
    std::int32_t predicted_tick{}, timed_result{};
    // Resolved properties on the ordinary, stable actor / weapon path.
    bool secondary_accepted{}, item_64{}, item_31{}, pitch_shift_enabled{};
    std::int32_t count{}, timed_count{}, actor_count{}; // clip, remaining burst, shots fired
    std::int32_t tick_base{}, attack_tick{};
    bool timed_byte{}, actor_block{}, actor_busy{},
        helper_block{};                          // burst mode, wait, player state, reload
    bool category_zero{}, info_ec{}, state_d0{}; // m_Activity == 0xD0
    float timed_time{}, actor_time{}, primary_time{}, secondary_time{}, ready_time{};
};

class AntiAimOwnerEffects {
public:
    virtual ~AntiAimOwnerEffects() = default;
    virtual std::uint8_t read_flag(AntiAimVetoFlag flag) = 0; // Blockers A and B
    virtual void write_published_byte(std::uint8_t value) = 0;
    virtual bool environment_matches() = 0;
    virtual void command(std::string_view value) = 0;
    virtual void seed(std::uint32_t value) = 0;
    virtual std::int32_t random_int(std::int32_t low, std::int32_t high) = 0;
    virtual float random_float(float low, float high) = 0;
    virtual AntiAimSideEffects& sides() = 0;
};

enum class AntiAimExit {
    Disabled,
    PendingDrop,
    Blocked,
    Weapon,
    Attack,
    Movement,
    Use,
    SavedYaw,
    Angles
};

struct AntiAimResult {
    AntiAimExit exit{};
    bool body_decision{}, body_write{}, forced{};
    std::uint8_t published{};
};

// 415A4C60 and 415DBE40. The three virtual queries have distinct receivers.
struct AntiAimDropInputs {
    bool actor{}, weapon{}, item_49{}, first_query{}, second_query{};
    bool data_present{}, category_zero{}, third_query{};
};

// True consumes the text and records the pending +4D2C value. False forwards
// to the external caller. The supplied text ends at its first NUL, if present.
bool record_anti_aim_drop(AntiAimState& state, const AntiAimFrame& frame,
                          const AntiAimDropInputs& inputs, std::string_view text);

struct AntiAimYawEffects {
    virtual ~AntiAimYawEffects() = default;
    virtual AntiAimAngles& actor_angles() = 0;
    virtual void invoke() = 0;
};

// 415971CB uses the final frame and command, after intervening changes.
void save_anti_aim_yaw(AntiAimState& state, const AntiAimFrame& frame, const AntiAimCommand& cmd);
void with_anti_aim_yaw(const AntiAimState& state, AntiAimYawEffects& effects);

// 41361E20 and 41575490. Fields omitted from the original animation object
// are resolved inputs. No entity reads, clocks or RNG sources are implicit.
void update_anti_aim_body(AntiAimBody& body, const AntiAimAnimation& animation, float interval);

// 41364BF0, with the window produced by prepare_anti_aim_nested. An empty
// result preserves the caller's Z value. The other position lanes never change.
std::optional<float> anti_aim_duck_height(float& saved_amount, bool active, float duck_amount,
                                          std::uint32_t window_bits, float origin_z);

// 41367250. The output publication byte and forced flag are separate from
// the later command caller's decisions. No transport is performed.
AntiAimResult anti_aim_owner(AntiAimState& state, AntiAimCommand& command,
                             const AntiAimSettings& settings, const AntiAimFrame& frame,
                             const AntiAimWeapon& weapon, AntiAimOwnerEffects& effects);

// Separate consumers, invoked by the caller only at the corresponding stage.
void reset_anti_aim_session(AntiAimState& state); // 415DED83, projected fields only.
void reset_anti_aim_overrides(AntiAimState& state, std::int32_t count);

struct AntiAimExtendedInputs {
    float command_yaw{}, alternate_yaw{}; // Command +10 or 424F2D98 at source selection.
    bool alternate{};                     // 424FDD54
    std::uint32_t buttons{};              // Read again at the use gate.
    bool use_predicate{}, clamp_pitch{};  // 41B6FD20, 41B6CF80
};

std::optional<AntiAimAngles> extended_anti_aim(const AntiAimState& state,
                                               const AntiAimSettings& settings,
                                               const AntiAimFrame& frame,
                                               const AntiAimExtendedInputs& inputs);

struct AntiAimHiddenTiming {
    std::uint32_t tick_base{};      // Actor field at offset from 424B03D4
    std::int32_t counter{};         // +4D3C
    std::int32_t first{}, second{}; // 425007F8, 42506F2C
    std::int32_t boundary{};        // 4250367C
};

struct AntiAimHiddenEffects {
    virtual ~AntiAimHiddenEffects() = default;
    // A caller can skip missing historical commands. The native caller also
    // fixes movement and stores a separate verified copy after each yaw edit.
    virtual void write_published_byte(std::uint8_t value) = 0;
    virtual AntiAimAngles* previous(std::uint32_t stamp) = 0;
    virtual void finish(AntiAimAngles before, AntiAimAngles& after, bool historical) = 0;
};

// Begins at 414E576F after the separate caller gates.
bool hidden_anti_aim(AntiAimState& state, AntiAimCommand& command, const AntiAimSettings& settings,
                     const AntiAimFrame& frame, const AntiAimHiddenTiming& timing,
                     AntiAimHiddenEffects& effects);

} // namespace fc
