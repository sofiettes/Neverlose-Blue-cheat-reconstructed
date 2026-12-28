#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_host.hpp"
#include "correction_strength.hpp"
#include "native_runtime.hpp"
#include "command_bridge.hpp"
#include <Windows.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

namespace nl_supertoss::native_host {
namespace {
constexpr uintptr_t CommandAddress = 0x41595380;
constexpr uintptr_t PredictionAddress = 0x413E8FF0;
constexpr uintptr_t ResultAddress = 0x413D24C0;
const void* clock_slot = reinterpret_cast<const void*>(0x4223CA04);
constexpr unsigned char CommandPrefix[] = {0x55,0x89,0xE5,0x53,0x57};
struct Command {
    void* vtable;
    int number, tick;
    fc::ThrowAngles angles, direction;
    float forward, side, up;
};
static_assert(sizeof(Command) == 0x30);
static_assert(offsetof(Command, angles) == 0x0C && offsetof(Command, forward) == 0x24);
static_assert(sizeof(fc::ThrowAngles) == 12);

// The original routine copies the input angles, runs grenade_override_view,
// traces the release point and returns the velocity used to draw the path.
using Prediction = void(__thiscall*)(void*, void*, const fc::ThrowAngles*, const void*, void*);
NativeRuntime runtime;
SRWLOCK state_lock = SRWLOCK_INIT;
std::atomic<bool> armed{}, ready{};
Enabled enabled{};
Logger logger{};
HudTick hud_tick{};
void* original_command{};
void* original_prediction{};
void* original_result{};
AutoSettings auto_settings{};
struct AutoState {
    auto_throw::Input command;
    auto_throw::Prediction preview, result;
    void* predictor{};
    auto_throw::ReleaseGate gate;
} automatic;
ULONGLONG next_attempt{}, last_command_time{};
struct Release {
    uintptr_t player{}, weapon{};
    fc::StraightThrowInput input{};
    fc::ThrowAngles solved{};
    int number{}, tick{};
    float throw_time{};
    fc::ThrowMovement axes{};
    bool range_adjusted{}, airborne{};
} release;
fc::HeldTrajectory held_line;

double PresentationTime() noexcept {
    using Clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

void Log(const char* message) noexcept { if (logger) logger(message); }
// No file work during a hold, prediction, or release. Flush aggregate
// decisions after switching away, without names, positions or player IDs.
struct AutoReport {
    int kind{}, threshold{};
    bool enabled{};
    unsigned held{}, pins{}, previews{}, results{}, scheduled{}, fallback{};
    unsigned reasons[static_cast<unsigned>(auto_throw::Decision::Count)]{};
    unsigned invalid_paths{};
    std::uint64_t primed{}, qualified{};
    int pin_ms{-1}, qualified_ms{-1}, qualified_wait_ms{-1}, correction_pct{-1};
    float lateral_speed{-1.f}, target_speed{-1.f};
    float peak_lateral_speed{-1.f}, peak_target_speed{-1.f};
    unsigned eligible_ticks{}, streak{}, longest{};
    int observed_command{};
    int preview_age_ms{-1};
    float first_value{-1.f}, last_value{-1.f};

    void Observe(const auto_throw::Input& input, bool eligible, const auto_throw::ReleaseGate& gate,
                 const auto_throw::MotionFrame& frame, float score = -1.f,
                 std::uint64_t completed = 0) noexcept {
        const auto decision = gate.Last();
        ++reasons[static_cast<unsigned>(decision)];
        if (pin_ms >= 0) return; // Freeze the first release, including its speeds.
        if (!primed) primed = input.time;
        if (input.command != observed_command) {
            if (!eligible || input.command - observed_command != 1) streak = 0;
            observed_command = input.command;
            if (eligible) {
                ++eligible_ticks;
                ++streak;
                if (streak > longest) longest = streak;
            }
        }
        if (eligible && score >= 0.f && std::isfinite(score)) {
            preview_age_ms = completed && completed <= input.time
                ? static_cast<int>(input.time - completed) : -1;
            last_value = kind == auto_throw::HE ? score : std::sqrt(score);
            if (first_value < 0.f) first_value = last_value;
        }
        // Until the first eligible preview we only have local movement.
        // Once it arrives, keep peaks specific to qualifying commands.
        if (eligible && qualified_wait_ms < 0) {
            qualified = input.time;
            qualified_wait_ms = 0;
            peak_lateral_speed = -1.f;
        }
        if (qualified_wait_ms >= 0) {
            qualified_wait_ms = static_cast<int>(input.time - qualified);
            if (!eligible) return;
        }

        const auto& a = input.aim;
        const auto valid = [](float x, float y, float z) {
            return std::abs(x) <= 2000.f && std::abs(y) <= 2000.f && std::abs(z) <= 2000.f;
        };
        lateral_speed = target_speed = -1.f;
        if (std::isfinite(a.yaw) && valid(a.vx, a.vy, a.vz)) {
            const float yaw = a.yaw * (std::numbers::pi_v<float> / 180.f);
            lateral_speed = std::abs(a.vy * std::cos(yaw) - a.vx * std::sin(yaw));
        }
        // Motion and launch rejections can occur before the tracker updates.
        // Its default zero does not establish that the target was stationary.
        const auto& v = frame.velocity;
        if (eligible && frame.identity && frame.velocity_known && valid(v.x, v.y, v.z))
            target_speed = std::sqrt(v.x*v.x + v.y*v.y);
        if (decision == auto_throw::Decision::Release) {
            pin_ms = static_cast<int>(input.time - primed);
            qualified_ms = qualified_wait_ms;
            // The release gate can also validate motion from position samples.
            const float speed = gate.TargetSpeed();
            if (frame.identity && std::isfinite(speed) && speed >= 0.f) target_speed = speed;
        }
        correction_pct = a.correction >= 0 && a.correction <= 100 ? a.correction : -1;
        if (lateral_speed > peak_lateral_speed) peak_lateral_speed = lateral_speed;
        if (target_speed > peak_target_speed) peak_target_speed = target_speed;
    }

    void Finish() noexcept {
        if (!held) return;
        using D = auto_throw::Decision;
        auto count = [&](D reason) { return reasons[static_cast<unsigned>(reason)]; };
        char line[1024]{};
        _snprintf_s(line, sizeof(line), _TRUNCATE,
            "Auto Throw summary kind=%d enabled=%d threshold=%d held=%u pin=%u previews=%u results=%u "
            "no_attack=%u helper=%u waiting=%u no_target=%u below_threshold=%u ineligible=%u "
            "stale=%u power=%u view=%u motion=%u confirm=%u path=%u launch=%u tracking=%u forecast=%u "
            "camera_fallback=%u release_ticks=%u scheduled=%u origin=%u age=%u acceleration=%u "
            "invalid_paths=%u pin_ms=%d qualified_ms=%d qualified_wait_ms=%d speed_source=%s "
            "lateral_speed=%.1f target_speed=%.1f correction_pct=%d peak_lateral_speed=%.1f peak_target_speed=%.1f "
            "eligible_ticks=%u longest_streak=%u first_value=%.1f last_value=%.1f preview_age_ms=%d",
            kind, int(enabled), threshold, held, pins, previews, results,
            count(D::Idle), count(D::Helper), count(D::Waiting), count(D::NoTarget),
            count(D::Threshold), count(D::Enemy), count(D::Stale), count(D::Power),
            count(D::View), count(D::Motion), count(D::Confirm), count(D::Path), count(D::Launch),
            count(D::Tracking), count(D::Forecast), fallback, count(D::Release), scheduled,
            count(D::Origin), count(D::Age), count(D::Acceleration), invalid_paths,
            pin_ms, qualified_ms, qualified_wait_ms,
            pin_ms >= 0 ? "release" : qualified_wait_ms >= 0 ? "last_eligible" :
                primed ? "last_primed" : "none",
            lateral_speed, target_speed, correction_pct, peak_lateral_speed, peak_target_speed,
            eligible_ticks, longest, first_value, last_value, preview_age_ms);
        Log(line);
        *this = {};
    }
} auto_report;
// The host logger opens a file synchronously. A milestone only publishes a
// static string here, even when called outside the command lock by prediction.
enum class Event : unsigned {
    Command, ValidCommand, Grenade, Held, Scheduled, Corrected, Prediction, Applied, Completed,
    CommandError, CallbackError, Count
};
struct Milestone {
    std::atomic<const char*> message{};
    bool flushed{}; // read and written only while holding state_lock
};
Milestone milestones[static_cast<unsigned>(Event::Count)]{};
void Once(Event event, const char* message) noexcept {
    auto& slot = milestones[static_cast<unsigned>(event)].message;
    if (slot.load(std::memory_order_relaxed)) return;
    const char* empty = nullptr;
    slot.compare_exchange_strong(empty, message, std::memory_order_relaxed);
}
struct Counts {
    unsigned commands{}, grenades{}, held{}, scheduled{}, corrected{};
    unsigned predictions{}, applied{}, reused{}, recalculated{};
    unsigned paired{}, aligned{}, edited{};
    unsigned unchanged{}, underhand{}, underhand_side{}, blended{}, replays{}, already_solved{};
    ULONGLONG next_report{};
    int last_setting{-1};
    const char* command_state{"waiting"};
    const char* prediction_state{"waiting"};
} counts;

char pending_activation[288]{};
void FlushActivationLocked() noexcept {
    if (!pending_activation[0]) return;
    Log(pending_activation);
    pending_activation[0] = '\0';
}
bool FlushMilestonesLocked() noexcept {
    char batch[960]{};
    size_t used{};
    for (auto& marker : milestones) {
        if (marker.flushed) continue;
        const auto* message = marker.message.load(std::memory_order_relaxed);
        if (!message) continue;
        const size_t length = std::strlen(message);
        if (used && used + 3 + length >= sizeof(batch)) {
            Log(batch);
            used = 0;
        }
        if (used) {
            std::memcpy(batch + used, " | ", 3);
            used += 3;
        }
        strncpy_s(batch + used, sizeof(batch) - used, message, _TRUNCATE);
        used += std::strlen(batch + used);
        marker.flushed = true;
    }
    if (used) Log(batch);
    return used != 0;
}

void ReportLocked(bool active, bool safe_to_flush = false) {
    static bool pending_on{};
    const auto now = GetTickCount64();
    const bool changed = counts.last_setting != static_cast<int>(active);
    if (changed) {
        counts.last_setting = active;
        counts.next_report = now + 3000;
        if (active) pending_on = true;
    }
    // Hold even overdue periodic reports until the player changes weapons
    // or disables the feature. Retain both switch transitions on a short hold.
    if (active ? !safe_to_flush : !changed) return;
    FlushActivationLocked();
    if (pending_on) {
        Log("SuperToss switch observed ON in command callback");
        pending_on = false;
    }
    if (!active) Log("SuperToss switch observed OFF or menu not yet published");
    const bool new_markers = FlushMilestonesLocked();
    if (active && now < counts.next_report && !(new_markers && counts.grenades)) return;
    counts.next_report = now + 30000;
    char text[768]{};
    _snprintf_s(text, sizeof(text), _TRUNCATE,
        "SuperToss totals commands=%u grenades=%u held_unchanged=%u scheduled=%u corrected=%u predictions=%u "
        "trajectory_updates=%u matched_commands=%u refreshed=%u no_change=%u underhand=%u "
        "underhand_strafe=%u smoothed=%u repeats=%u solved_previews=%u correction_pct=%d "
        "paired=%u aligned=%u edited=%u | command=%s | prediction=%s",
        counts.commands, counts.grenades, counts.held, counts.scheduled, counts.corrected, counts.predictions,
        counts.applied, counts.reused, counts.recalculated, counts.unchanged, counts.underhand,
        counts.underhand_side, counts.blended, counts.replays, counts.already_solved,
        correction::Get(), counts.paired, counts.aligned, counts.edited,
        counts.command_state, counts.prediction_state);
    Log(text);
}

void ActivationStatus(const char* message) noexcept {
    static char previous[256]{};
    if (!message || !std::strcmp(message, previous)) return;
    strncpy_s(previous, message, _TRUNCATE);
    _snprintf_s(pending_activation, sizeof(pending_activation), _TRUNCATE, "SuperToss %s", previous);
}
void ResetLocked() noexcept {
    last_command_time = 0;
    release = {};
    held_line.reset();
}
using LockedWork = void(*)(void*);
bool Locked(LockedWork work, void* context) noexcept {
    bool completed = false;
    AcquireSRWLockExclusive(&state_lock);
    __try {
        __try { work(context); completed = true; }
        __except(EXCEPTION_EXECUTE_HANDLER) {
            ResetLocked();
            automatic = {};
            Once(Event::CallbackError, "SuperToss native callback failed during a runtime operation");
        }
    }
    __finally { ReleaseSRWLockExclusive(&state_lock); }
    return completed;
}

bool Read(const void* address, void* output, size_t count) noexcept {
    __try { std::memcpy(output, address, count); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}

template<size_t N>
bool Matches(uintptr_t address, const unsigned char (&expected)[N]) noexcept {
    unsigned char bytes[N]{};
    return Read(reinterpret_cast<void*>(address), bytes, N) && !std::memcmp(bytes, expected, N);
}

// Pin the ordinary gameplay ABI to the supplied core. If any role changes,
// leave the native prediction untouched and keep the command path available.
bool PredictionLayout(uintptr_t entry) noexcept {
    const unsigned char prefix[]{0x55,0x89,0xE5,0x53,0x57,0x56,0x83,0xE4,0xF0};
    const unsigned char angles[]{0x8B,0x45,0x0C,0x8B,0x48,0x08,0x89,0x8E,0xC0,0x00,0x00,0x00,
                                 0xF2,0x0F,0x10,0x00,0xF2,0x0F,0x11,0x86,0xB8,0x00,0x00,0x00};
    // The host's ordinary event-name hash for "grenade_override_view".
    const unsigned char event[]{0xC7,0x00,0x94,0x86,0x91,0xF9};
    const unsigned char result[]{0x8B,0x45,0x08,0x0F,0x13,0x00,0xF3,0x0F,0x11,0x50,0x08};
    const unsigned char finish[]{0x5D,0xC2,0x10,0x00};
    return Matches(entry, prefix) && Matches(entry + 0x407, angles) &&
        Matches(entry + 0x74D, event) && Matches(entry + 0xA96, result) && Matches(entry + 0xAB3, finish);
}

bool ResultLayout(uintptr_t image) noexcept {
    // The local trajectory builder calculates damage and distance after
    // launch. Only use the matching completed-result layout.
    const unsigned char result[]{0x55,0x89,0xe5,0x53,0x57,0x56,0x83,0xe4,0xf0,0x83,0xec,0x60};
    const unsigned char order[]{0x89,0xf9,0x57,0xe8,0x45,0x24,0xff,0xff,0x89,0xf9,0xe8,0x1e,0x12,0xff,0xff};
    const unsigned char damage[]{0xf3,0x0f,0x11,0x46,0x68,0x88,0x4e,0x6c};
    const unsigned char target[]{0x89,0x46,0x70};
    const unsigned char fire[]{0x83,0xf8,0x30,0x74,0x09,0x83,0xf8,0x2e};
    const unsigned char interval[]{0xa1,0x04,0xca,0x23,0x42,0xf3,0x0f,0x10,0x40,0x20};
    const unsigned char ticks[]{0x8b,0x44,0x24,0x40,0x89,0x46,0x60};
    return Matches(image + ResultAddress - 0x412A0000, result) &&
           Matches(image + 0x141293, order) && Matches(image + 0x13445b, damage) &&
           Matches(image + 0x134484, target) && Matches(image + 0x133da9, fire) &&
           Matches(image + 0x13b859, interval) && Matches(image + 0x13ba4d, ticks);
}

bool EnsureRuntimeLocked() {
    if (ready.load(std::memory_order_acquire)) return true;
    const auto now = GetTickCount64();
    if (now < next_attempt) return false;
    next_attempt = now + 1000;
    if (!runtime.Initialize()) {
        ActivationStatus(runtime.Failure());
        return false;
    }
    ready.store(true, std::memory_order_release);
    ActivationStatus("weapon and player bindings ready");
    return true;
}

struct CommandWork { Command copy; void* address; bool suppress_camera{}; GameRuntime equipment{}; };

auto_throw::Point Launch(const fc::StraightThrowInput& input, fc::ThrowAngles applied) {
    const auto v = fc::launch_velocity(input, applied);
    return {v.x, v.y, v.z};
}

bool CurrentMotion(const Snapshot& sample, const auto_throw::Input& command,
                   const auto_throw::Prediction& hit, auto_throw::MotionFrame& frame) {
    PlayerMotion local{}, other{};
    if (!runtime.Motion(sample.player_id, hit.target, other)) return false;
    frame.identity = other.identity;
    frame.target = {other.x,other.y,other.z};
    frame.velocity = {other.vx,other.vy,other.vz};
    frame.velocity_known = other.velocity_valid;
    frame.time_known = other.time_valid;
    frame.simulation = other.simulation_time;
    frame.airborne = other.ground_known && !other.grounded;
    frame.origin_known = runtime.Motion(sample.player_id, 0, local);
    frame.origin = {local.x,local.y,local.z};
    // Predict the next command's power independently of held-line smoothing.
    const auto& aim = command.aim;
    auto exact = sample.input;
    exact.strength = auto_throw::ReleaseStrength(exact.strength, command.buttons, hit.flight.interval);
    exact.command = exact.camera = {aim.pitch, aim.yaw, 0};
    exact.correction_percent = aim.correction;
    const auto solved = held_line.solve(exact, PresentationTime(), sample.airborne);
    if (!solved) return false;
    frame.launch = Launch(exact, solved->command);
    return true;
}

void AutoCommand(CommandWork& work, const AutoThrowSettings& settings, const Snapshot& sample,
                 bool correction_active) {
    const auto& input = sample.input;
    if (!input.holding_grenade || !input.alive || input.noclip || !sample.pin_pulled ||
        !std::isfinite(sample.throw_time) || sample.throw_time > 0.f ||
        !auto_throw::EnabledFor(settings, sample.grenade_id)) {
        automatic = {};
        return;
    }
    auto* address = static_cast<unsigned char*>(work.address) + sizeof(Command);
    unsigned buttons{};
    if (!Read(address, &buttons, sizeof(buttons))) { automatic = {}; return; }
    const auto& velocity = input.velocity;
    // The local trajectory is built from the engine view. A command may
    // already contain a different angle even while the screen is stationary.
    // Compare the same coordinate source on both sides. Never write the view.
    fc::ThrowAngles aim = work.copy.angles;
    if (!runtime.GetCamera(aim)) {
        ++auto_report.fallback;
        aim = work.copy.angles;
    }
    automatic.command = {
        {sample.player_id, sample.weapon_id, sample.grenade_id, aim.pitch, aim.yaw,
         input.strength, velocity.x, velocity.y, velocity.z, correction_active ? correction::Get() : 0},
        buttons, work.copy.number, GetTickCount64(), true, false, settings.helper_override
    };
    const auto& hit = automatic.result;
    auto_throw::MotionFrame frame{};
    const bool enemy = (buttons & auto_throw::Attacks) && auto_throw::Qualifies(settings, hit) &&
        CurrentMotion(sample, automatic.command, hit, frame);
    if (automatic.gate.Evaluate(settings, automatic.command, hit, enemy, &frame)) {
        buttons &= ~auto_throw::Attacks;
        std::memcpy(address, &buttons, sizeof(buttons));
    }
    auto_report.Observe(automatic.command, enemy, automatic.gate, frame, hit.value, hit.completed);
    if (settings.helper_override || !(buttons & auto_throw::Attacks)) {
        automatic.predictor = nullptr;
        automatic.result = {};
        automatic.command = {};
    }
}

void AfterCommandLocked(void* context_pointer) {
    auto& work = *static_cast<CommandWork*>(context_pointer);
    const auto& copy = work.copy;
    if (hud_tick && EnsureRuntimeLocked()) work.equipment = runtime.EquipmentApi();
    ++counts.commands;
    const bool active = enabled && enabled();
    const auto settings = auto_settings ? auto_settings() : AutoThrowSettings{};
    ReportLocked(active);
    if ((!active && !settings.enabled) || !EnsureRuntimeLocked()) {
        auto_report.Finish();
        automatic = {};
        ResetLocked();
        return;
    }
    const char* reason{};
    auto snapshot = runtime.Read(copy.angles, {copy.forward, copy.side}, &reason, true);
    if (!snapshot) {
        automatic = {};
        ResetLocked();
        counts.command_state = reason ? reason : "snapshot unavailable";
        return;
    }
    const int kind = snapshot->grenade_id;
    if (!snapshot->input.holding_grenade || !snapshot->input.alive) {
        auto_report.Finish();
    } else if (auto_settings && (kind == auto_throw::HE || kind == auto_throw::Molotov ||
                                 kind == auto_throw::Incendiary)) {
        if (kind != auto_report.kind) auto_report = {};
        auto_report.kind = kind;
        auto_report.threshold = kind == auto_throw::HE ? settings.damage : settings.radius;
        auto_report.enabled |= settings.enabled;
        ++auto_report.held;
        auto_report.pins += snapshot->pin_pulled;
        auto_report.scheduled += snapshot->throw_time > 0.f;
    }
    const auto now = GetTickCount64();
    const double seconds = PresentationTime();
    snapshot->input.correction_percent = correction::Get();
    const auto& input = snapshot->input;
    if (!last_command_time || now - last_command_time > 200 ||
        release.player != snapshot->player_id || release.weapon != snapshot->weapon_id ||
        copy.number < release.number ||
        (release.throw_time > 0 && snapshot->throw_time != release.throw_time)) ResetLocked();
    // Sample the movement once per command. A throw timer may remain
    // positive for several commands. Keep the same history through them.
    const bool same_release = snapshot->throw_time > 0 && !release.throw_time &&
        release.airborne == snapshot->airborne && now - last_command_time <= 32 &&
        input.velocity.x == release.input.velocity.x &&
        input.velocity.y == release.input.velocity.y &&
        input.velocity.z == release.input.velocity.z;
    if (active && !same_release && (!last_command_time || copy.number != release.number) &&
        std::isfinite(snapshot->throw_time) && snapshot->throw_time >= 0)
        held_line.observe_command(input, seconds, snapshot->airborne);
    if (settings.enabled) AutoCommand(work, settings, *snapshot, active);
    else automatic = {};
    if (!active) {
        ResetLocked();
        return;
    }
    if (!input.holding_grenade || !input.alive || input.noclip) {
        ResetLocked();
        counts.command_state = !input.alive ? "dead" : input.noclip ? "noclip" :
            snapshot->weapon_id ? "other weapon" : "no active weapon";
        ReportLocked(true, true);
        return;
    }
    // A re-run can receive the output of this very command. Leave that
    // command intact, but still process a replay restored to its raw inputs.
    if (release.throw_time > 0 && snapshot->throw_time == release.throw_time &&
        copy.number == release.number && copy.tick == release.tick &&
        copy.angles == release.solved && release.solved != release.input.command &&
        copy.forward == release.axes.forward && copy.side == release.axes.side) {
        ++counts.replays;
        work.suppress_camera = true;
        return;
    }
    ++counts.grenades;
    Once(Event::Grenade, "SuperToss grenade data received in command callback");
    const auto result = held_line.solve(input, seconds, snapshot->airborne);
    if (!result) {
        ResetLocked();
        counts.command_state = "invalid throw input";
        return;
    }
    release = {snapshot->player_id, snapshot->weapon_id, input, result->command,
               copy.number, copy.tick, snapshot->throw_time, result->movement,
               result->range_adjusted, snapshot->airborne};
    last_command_time = now;
    // The preview needs a solution while carrying or priming a grenade.
    // Only the game's scheduled throw needs a command change. In particular,
    // a jump, attack button or pin state alone cannot authorize an angle or
    // movement write, or suppression of the original camera-copy decision.
    if (!std::isfinite(snapshot->throw_time) || snapshot->throw_time <= 0.0f) {
        ++counts.held;
        counts.command_state = "holding, input unchanged";
        Once(Event::Held, "SuperToss held grenade, original movement and angles preserved");
        return;
    }
    ++counts.scheduled;
    if (input.strength <= 0.05f) {
        ++counts.underhand;
        const double yaw = input.command.yaw * (std::numbers::pi / 180.0);
        if (std::abs(input.velocity.y * std::cos(yaw) - input.velocity.x * std::sin(yaw)) > 1.0)
            ++counts.underhand_side;
    }
    Once(Event::Scheduled, "SuperToss grenade release scheduled");
    if (result->command == copy.angles) {
        ++counts.unchanged;
        counts.command_state = "no correction needed";
        return;
    }
    auto* command = static_cast<Command*>(work.address);
    command->angles = result->command;
    if (result->command.yaw != copy.angles.yaw) {
        command->forward = result->movement.forward;
        command->side = result->movement.side;
    }
    work.suppress_camera = true;
    ++counts.corrected;
    counts.command_state = "corrected";
    Once(Event::Corrected, "SuperToss movement correction applied to grenade command");
}

bool AfterCommand(void* command) noexcept {
    __try {
        Once(Event::Command, "SuperToss command callback entered");
        CommandWork work{};
        work.address = command;
        if (!command || !Read(command, &work.copy, sizeof(work.copy)) || work.copy.number <= 0) return false;
        Once(Event::ValidCommand, "SuperToss valid player command received");
        const bool suppress = Locked(&AfterCommandLocked, &work) && work.suppress_camera;
        // The HUD runs after releasing the command lock and receives no writable command.
        constexpr unsigned in_score = 1u << 16;
        if (hud_tick) {
            unsigned buttons{};
            if (Read(static_cast<const unsigned char*>(command) + sizeof(Command), &buttons, sizeof(buttons)))
                hud_tick(work.equipment, (buttons & in_score) != 0);
        }
        return suppress;
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { Once(Event::CommandError, "SuperToss command callback failed"); }
    return false;
}

bool SameLaunch(const fc::StraightThrowInput& a, const fc::StraightThrowInput& b) noexcept {
    // Movement buttons do not enter the launch calculation. Actual velocity,
    // throw strength, weapon speed and aim do. Roll belongs to the current view.
    return a.command.pitch == b.command.pitch && a.command.yaw == b.command.yaw &&
        a.correction_percent == b.correction_percent &&
        a.strength == b.strength && a.throw_velocity == b.throw_velocity &&
        a.velocity.x == b.velocity.x && a.velocity.y == b.velocity.y && a.velocity.z == b.velocity.z;
}

struct PredictionWork {
    const fc::ThrowAngles* camera;
    const void* player;
    fc::ThrowAngles solved{};
    bool changed{};
    void* predictor{};
    void* velocity{};
    auto_throw::Point expected{};
    std::optional<fc::StraightThrowInput::Velocity> display_launch;
    int command_number{};
    bool held_pair{};
};

// Associate the result with what was actually sent to this trajectory
// invocation, including the displayed angle and refreshed launch velocity.
void ArmPreview(const PredictionWork& work, const Snapshot& sample,
                fc::ThrowAngles displayed, int percent) {
    const auto& current = automatic.command;
    if (!work.predictor || !current.command || sample.player_id != current.aim.player ||
        sample.weapon_id != current.aim.weapon || sample.grenade_id != current.aim.grenade ||
        !sample.input.alive || sample.input.noclip || !sample.input.holding_grenade ||
        sample.throw_time > 0 || current.aim.correction != percent) return;
    auto& preview = automatic.preview;
    preview = {current.aim, current.time, current.command};
    preview.aim.pitch = work.camera->pitch;
    preview.aim.yaw = work.camera->yaw;
    preview.aim.strength = sample.input.strength;
    preview.aim.vx = sample.input.velocity.x;
    preview.aim.vy = sample.input.velocity.y;
    preview.aim.vz = sample.input.velocity.z;
    preview.flight.launch = Launch(sample.input, displayed);
    PlayerMotion local{};
    preview.flight.origin_known = runtime.Motion(sample.player_id, 0, local);
    preview.flight.origin = {local.x,local.y,local.z};
    automatic.predictor = work.predictor;
    ++auto_report.previews;
}

void PreparePrediction(void* pointer) {
    auto& work = *static_cast<PredictionWork*>(pointer);
    ++counts.predictions;
    const auto& current = automatic.command;
    const bool local = work.predictor && current.command > 0 &&
        current.aim.player == reinterpret_cast<uintptr_t>(work.player) && GetTickCount64() - current.time <= 90;
    if (local) {
        automatic.predictor = nullptr;
        automatic.result = {};
    }
    if (!enabled || !enabled()) {
        if (local) {
            const auto snapshot = runtime.Read(*work.camera, {}, nullptr, true);
            if (snapshot) ArmPreview(work, *snapshot, *work.camera, 0);
        }
        ResetLocked();
        counts.prediction_state = "off";
        return;
    }
    if (!last_command_time || GetTickCount64() - last_command_time > 200) {
        held_line.reset();
        counts.prediction_state = "waiting for current grenade command";
        return;
    }
    if (release.player != reinterpret_cast<uintptr_t>(work.player)) {
        counts.prediction_state = "different player";
        return;
    }
    const auto camera = *work.camera;
    const char* reason{};
    auto snapshot = runtime.Read(camera, {}, &reason, true);
    if (!snapshot || snapshot->player_id != release.player || snapshot->weapon_id != release.weapon ||
        !snapshot->input.holding_grenade || !snapshot->input.alive || snapshot->input.noclip) {
        counts.prediction_state = reason ? reason : "player or weapon changed";
        ResetLocked();
        return;
    }
    // The local path can be drawn after a mouse or movement update. If
    // this is still the very same scheduled throw, use its command snapshot
    // for both the release trace and launch. Never reuse a previous throw.
    const bool scheduled = release.throw_time > 0 && release.throw_time == snapshot->throw_time;
    if (scheduled && work.predictor && release.input.correction_percent > 0 &&
        GetTickCount64() - last_command_time <= 32 && std::isfinite(camera.roll)) {
        work.solved = release.solved;
        work.solved.roll = camera.roll;
        work.changed = work.solved != camera;
        if (work.changed) {
            ++counts.applied;
            ++counts.reused;
        } else if (release.solved != release.input.command) {
            ++counts.already_solved;
        }
        work.expected = Launch(snapshot->input, work.solved);
        const auto actual = fc::launch_velocity(release.input, release.solved);
        if (actual.x != work.expected.x || actual.y != work.expected.y || actual.z != work.expected.z) {
            work.display_launch = actual;
            work.command_number = release.number;
        }
        counts.prediction_state = "scheduled command";
        return;
    }
    // Some views already contain this scheduled command's corrected aim.
    // Applying a second solution would pull the trajectory sharply sideways.
    if (scheduled &&
        release.solved != release.input.command && camera.pitch == release.solved.pitch &&
        camera.yaw == release.solved.yaw) {
        ++counts.already_solved;
        counts.prediction_state = "already corrected";
        return;
    }
    // Let a held preview respond immediately to edits. Once a throw is
    // scheduled, keep the exact setting the command actually used.
    snapshot->input.correction_percent = release.throw_time > 0
        ? release.input.correction_percent : correction::Get();
    // The timer can become positive between the last held command and
    // the first scheduled one. Do not drop the preview for that frame.
    const bool held = release.throw_time == 0 && (snapshot->throw_time == 0 ||
        (snapshot->throw_time > 0 && GetTickCount64() - last_command_time <= 32));
    const double seconds = PresentationTime();
    auto display = snapshot->input;
    if (held && std::isfinite(camera.roll)) {
        if (const auto motion = held_line.preview_motion(display,seconds,snapshot->airborne)) {
            display.velocity = *motion;
            work.held_pair = true;
            ++counts.paired;
        }
    }
    const bool match = (!held || release.airborne == snapshot->airborne) &&
                       SameLaunch(display, release.input);
    if (match) {
        work.solved = release.solved;
        work.solved.roll = camera.roll;
        if (held && release.range_adjusted) ++counts.blended;
    } else {
        // A second pass for this player can have a different state object.
        // Use the same angle and source for both. Only the local pass may
        // submit a result to Auto Throw.
        const auto result = held ? held_line.solve(display, seconds, snapshot->airborne)
                                 : fc::calculate_straight_throw(display);
        if (!result) {
            held_line.reset();
            counts.prediction_state = "invalid launch input";
            return;
        }
        work.solved = result->command;
        if (result->range_adjusted) ++counts.blended;
    }
    if (work.held_pair) {
        work.expected = Launch(snapshot->input,work.solved);
        work.display_launch = fc::launch_velocity(display,work.solved);
        work.command_number = release.number;
    }
    if (local && std::isfinite(camera.roll))
        ArmPreview(work, *snapshot, work.solved, snapshot->input.correction_percent);
    if (!std::isfinite(camera.roll) || work.solved == camera) {
        counts.prediction_state = "no correction needed";
        return;
    }
    work.changed = true;
    ++counts.applied;
    if (match) ++counts.reused;
    else ++counts.recalculated;
    counts.prediction_state = match ? "matched command" : "refreshed inputs";
}

// The native trace uses the supplied angle but adds the player's render
// velocity. Match that term to the same movement used for the launch point.
void FinishPrediction(void* pointer) {
    const auto& work = *static_cast<const PredictionWork*>(pointer);
    auto_throw::Point actual{};
    if (!Read(work.velocity, &actual, sizeof(actual))) return;
    const auto error = actual - work.expected;
    const auto& v = *work.display_launch;
    if (work.command_number != release.number ||
        (work.held_pair ? release.throw_time != 0 : release.throw_time <= 0) ||
        release.player != reinterpret_cast<uintptr_t>(work.player) ||
        !std::isfinite(std::hypot(v.x, v.y, v.z))) return;
    if (!(std::hypot(error.x,error.y,error.z) < .125f)) {
        ++counts.edited;
        return;
    }
    std::memcpy(work.velocity, &v, sizeof(v));
    if (work.held_pair) {
        ++counts.aligned;
        if (work.predictor && automatic.predictor == work.predictor &&
            automatic.preview.command == work.command_number)
            automatic.preview.flight.launch = {v.x,v.y,v.z};
    }
}

void __fastcall OnPrediction(void* self, void*, void* velocity, const fc::ThrowAngles* camera,
                             const void* player, void* state) {
    Once(Event::Prediction, "SuperToss native grenade prediction entered");
    PredictionWork work{camera, player};
    work.velocity = velocity;
    if (self == state) work.predictor = self;
    const bool prepared = self && velocity && camera && player && state &&
                          Locked(&PreparePrediction, &work);
    const bool changed = prepared && work.changed;
    if (changed) Once(Event::Applied, "SuperToss corrected launch angle supplied to native trajectory");
    // Run the original exactly once, outside the state lock. It may dispatch
    // script events. The temporary input exists only for this invocation.
    reinterpret_cast<Prediction>(original_prediction)(self, velocity,
        changed ? &work.solved : camera, player, state);
    if (prepared && work.display_launch) Locked(&FinishPrediction, &work);
    if (changed) Once(Event::Completed, "SuperToss native trajectory returned after angle correction");
}

void CaptureResult(void* self) {
    if (!self || automatic.predictor != self) return;
    automatic.predictor = nullptr;
    auto result = automatic.preview;
    // Only a matching, finished local path can authorize release.
    automatic.result = {};
    auto* data = static_cast<const unsigned char*>(self);
    std::uint16_t grenade{};
    std::uintptr_t path[2]{};
    // The local path stores 16-byte entries. An empty preview or a single
    // untraced point is not a landing prediction. Never retain path pointers.
    if (!Read(data + 0x0c, &grenade, sizeof(grenade)) || grenade != result.aim.grenade ||
        !Read(data + 0x10, &path, sizeof(path)) || !path[0] || path[1] < path[0] ||
        path[1] - path[0] < 32 || (path[1] - path[0]) % 16 || path[1] - path[0] > 65536 ||
        !Read(data + 0x68, &result.value, sizeof(result.value)) ||
        !Read(data + 0x70, &result.target, sizeof(result.target))) return;
    struct PathPoint { int tick; auto_throw::Point position; };
    static_assert(sizeof(PathPoint) == 16);
    PathPoint terminal{};
    int ticks{};
    const unsigned char* clock{};
    std::uintptr_t collisions[2]{};
    // The final ground adjustment for fire can repeat the last tick.
    // The number of rendered points is not the duration of the throw.
    if (!Read(reinterpret_cast<const void*>(path[1] - sizeof(terminal)), &terminal, sizeof(terminal)) ||
        !Read(data + 0x60, &ticks, sizeof(ticks)) || ticks < 1 || ticks > 999 ||
        terminal.tick != ticks || !Read(clock_slot, &clock, sizeof(clock)) || !clock ||
        !Read(clock + 0x20, &result.flight.interval, sizeof(float)) ||
        !Read(data + 0x1c, &collisions, sizeof(collisions)) || collisions[1] < collisions[0] ||
        (collisions[1] - collisions[0]) % 12 || collisions[1] - collisions[0] > 12288) {
        ++auto_report.invalid_paths;
        return;
    }
    result.flight.endpoint = terminal.position;
    result.flight.seconds = ticks * result.flight.interval;
    result.flight.collisions = static_cast<int>((collisions[1] - collisions[0]) / 12);
    ++auto_report.results;
    result.completed = GetTickCount64();
    automatic.result = result;
}

void __fastcall OnResult(void* self, void*) {
    // This is the first display step after the local target calculation.
    // Forward it unchanged, including on invalid or unsupported predictions.
    Locked(&CaptureResult, self);
    using Display = void(__thiscall*)(void*);
    reinterpret_cast<Display>(original_result)(self);
}
} // namespace

bool Start(HookInstaller installer, Enabled setting, Logger log, HudTick tick, AutoSettings options) noexcept {
    if (armed.load(std::memory_order_acquire)) return true;
    if (!installer || !setting || !Matches(CommandAddress, CommandPrefix)) return false;
    HMODULE lifetime{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&Start), &lifetime)) return false;
    enabled = setting;
    logger = log;
    hud_tick = tick;
    (void)EnsureRuntimeLocked();
    FlushActivationLocked();
    if (!command_bridge::Configure(reinterpret_cast<void*>(CommandAddress), nullptr, &AfterCommand)) return false;
    if (!installer(CommandAddress, command_bridge::EntryAddress(), &original_command, 0)) return false;
    if (!command_bridge::Configure(original_command, nullptr, &AfterCommand)) return false;
    armed.store(true, std::memory_order_release);
    Log("SuperToss command callback installed, waiting for first command");
    if (!PredictionLayout(PredictionAddress)) {
        Log("SuperToss native prediction layout mismatch, keeping original trajectory");
    } else if (!installer(PredictionAddress, reinterpret_cast<void*>(&OnPrediction), &original_prediction, 0)
               || !original_prediction) {
        Log("SuperToss native prediction registration failed, command correction remains active");
    } else {
        Log("SuperToss native grenade prediction callback installed");
        if (options && ResultLayout(0x412A0000) &&
            installer(ResultAddress, reinterpret_cast<void*>(&OnResult), &original_result, 0) &&
            original_result) {
            auto_settings = options;
            Log("Auto Throw native prediction results ready");
        } else if (options) {
            Log("Auto Throw unavailable, original grenade inputs retained");
        }
    }
    return true;
}
bool Ready() noexcept { return armed.load(std::memory_order_acquire) && ready.load(std::memory_order_acquire); }
} // namespace nl_supertoss::native_host
