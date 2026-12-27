// Input and expected output rows for the isolated late-stage comparison.
#include "fc/antiaim_owner.hpp"
#include "fc/antiaim_movement.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <xmmintrin.h>

namespace {
using U = std::uint32_t;
using I = std::int32_t;
using Byte = std::uint8_t;
using Angles = fc::AntiAimAngles;

U bits(float x) {
    return std::bit_cast<U>(x);
}

template <class... Values> void emit(Values... v) {
    ((std::cout << ' ' << +v), ...);
}

void triple(Angles a) {
    emit(bits(a.pitch), bits(a.yaw), bits(a.roll));
}

void limits() {
    constexpr float inf = std::numeric_limits<float>::infinity();
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr Angles commands[]{
        {},
        {29, 0, 0},
        {0, -29, 0},
        {0, 0, 29},
        {0, 29.000002f, 0},
        {28.999998f, 0, 0},
        {20, 20, 20},
        {-90, 179, -50},
        {89, -180, 90},
        {181, 359, -360},
        {-181, -359, 360},
        {-270, 720, 1.25f},
        {360, -360, 0},
        {540, -540, 46},
        {0, 72000, 0},
        {1234.125f, -411.25f, -65.875f},
        {inf, -inf, 0},
        {nan, 185, 0},
        {-22, nan, 10},
        {0, 0, nan},
    };
    constexpr Angles references[]{{}, {-80, 175, 30}, {87.5f, -178.75f, -43}};
    for (bool mode : {false, true}) {
        for (auto reference : references) {
            for (auto angles : commands) {
                fc::AntiAimCommand command{angles, 0xA0000801u};
                std::cout << "limit";
                emit(mode, command.buttons);
                triple(angles);
                triple(reference);
                const bool changed = fc::limit_anti_aim_angles(command, reference, mode);
                emit(changed, command.buttons);
                triple(command.angles);
                std::cout << '\n';
            }
        }
    }
}

struct Extended {
    fc::AntiAimFrame frame{};
    fc::AntiAimState state{};
    fc::AntiAimSettings settings{};
    fc::AntiAimExtendedInputs in{};

    Extended() {
        settings.extended = true;
        settings.extended_pitch = 126;
        settings.extended_roll = 39;
        in.command_yaw = 170.25f;
        in.alternate_yaw = -172.5f;
        frame.animation.absolute_yaw = 179;
        frame.writable = true;
    }

    void run() const {
        std::cout << "extended";
        emit(settings.extended, settings.extended_pitch, settings.extended_roll, frame.writable,
             frame.published, frame.publication_blocked, frame.extended_blocked, frame.external_count,
             frame.movement, frame.flag_40, frame.frozen, frame.class_three, frame.use_allowed,
             bits(frame.animation.absolute_yaw), bits(in.command_yaw), bits(in.alternate_yaw),
             in.alternate, in.buttons, in.use_predicate, in.clamp_pitch);
        for (const auto& opt : {state.extended_pitch, state.extended_yaw, state.extended_roll})
            emit(opt.has_value(), bits(opt.value_or(0)));
        emit(state.saved_extended.has_value());
        triple(state.saved_extended.value_or(Angles{}));
        const auto result = fc::extended_anti_aim(state, settings, frame, in);
        emit(result.has_value());
        triple(result.value_or(Angles{}));
        std::cout << '\n';
    }
};

void extended() {
    for (U mask = 0; mask < 64; ++mask) {
        Extended v;
        if (mask & 1)
            v.state.extended_pitch = -467.125f;
        if (mask & 2)
            v.state.extended_yaw = 428.5f;
        if (mask & 4)
            v.state.extended_roll = -76.5f;
        if (mask & 8)
            v.state.saved_extended = Angles{350, -541, 89};
        v.in.alternate = (mask & 16) != 0;
        v.in.clamp_pitch = (mask & 32) != 0;
        v.run();
    }
    for (U mask = 0; mask < 16; ++mask) {
        Extended v;
        v.in.use_predicate = (mask & 1) != 0;
        v.in.buttons = (mask & 2) ? 0x20 : 0x01;
        v.frame.class_three = (mask & 4) != 0;
        v.frame.use_allowed = (mask & 8) != 0;
        v.state.extended_pitch = -35.0f;
        v.run();
    }
    for (int gate = 0; gate < 10; ++gate) {
        Extended v;
        if (gate == 0)
            v.settings.extended = false;
        if (gate == 1)
            v.frame.published = 0;
        if (gate == 2) {
            v.frame.published = 0;
            v.frame.writable = false;
        }
        if (gate == 3)
            v.frame.extended_blocked = true;
        if (gate == 4)
            v.frame.external_count = 1;
        if (gate == 5) {
            v.frame.external_count = 1;
            v.frame.publication_blocked = true;
        }
        if (gate == 6)
            v.frame.movement = 8;
        if (gate == 7)
            v.frame.flag_40 = true;
        if (gate == 8)
            v.frame.frozen = true;
        if (gate == 9)
            v.frame.external_count = -1;
        v.run();
        v.state.saved_extended = Angles{1, 2, 3};
        v.run();
    }
    for (float yaw : {-900.0f, -540.0f, -180.0f, -0.0f, 0.0f, 180.0f, 540.0f, 900.0f}) {
        Extended v;
        v.in.command_yaw = yaw;
        v.frame.animation.absolute_yaw = 0;
        v.run();
        v.state.extended_yaw = -71.0f;
        v.run();
    }
}

struct Effects final : fc::AntiAimHiddenEffects {
    std::array<Angles, 4> rows{
        {{21, -178.75f, 4}, {-2, 180, 1}, {5.5f, -540, -3}, {-89, 1016.625f, 13}}};
    std::array<U, 4> stamps{};
    std::array<Byte, 4> at_lookup{};
    U present{}, finishes{}, lookups{}, writes{}, edited{};
    Byte publication{};

    void write_published_byte(Byte value) override {
        publication = value;
        ++writes;
    }

    Angles* previous(U requested) override {
        if (lookups >= rows.size())
            throw std::logic_error("unexpected history length");
        const auto i = lookups++;
        stamps[i] = requested;
        at_lookup[i] = publication;
        return (present & (1u << i)) ? &rows[i] : nullptr;
    }

    void finish(Angles, Angles& destination, bool historical) override {
        ++finishes;
        if (!historical)
            return;
        if (!lookups || &rows[lookups - 1] != &destination)
            throw std::logic_error("unexpected history edit");
        edited |= 1u << (lookups - 1);
    }
};

struct Hidden {
    fc::AntiAimState state{};
    fc::AntiAimCommand command{{-21, 179.25f, -4}, 0x801};
    fc::AntiAimSettings settings{};
    fc::AntiAimFrame frame{};
    fc::AntiAimHiddenTiming timing{99, 22, 21, 22, 102};
    U history_present{};

    Hidden() {
        settings.hidden = true;
        settings.yaw = fc::AntiAimYaw::Backward;
        state.last_stamp = frame.stamp = 122;
        frame.sequence = 121;
        frame.published = 7;
        frame.writable = true;
    }

    void run() const {
        auto after = state;
        auto out = command;
        Effects effects;
        effects.present = history_present;
        effects.publication = frame.published;
        std::cout << "hidden";
        emit(static_cast<int>(settings.yaw), settings.hidden, state.veto.stale_marker,
             state.interaction, state.last_stamp, frame.stamp, command.buttons, timing.tick_base,
             timing.counter, timing.first, timing.second, timing.boundary, frame.writable,
             frame.publication_blocked, frame.published, frame.sequence, frame.count, history_present,
             state.hidden_index, state.hidden_yaw.has_value(), bits(state.hidden_yaw.value_or(0)),
             state.hidden_pitch.has_value(), bits(state.hidden_pitch.value_or(0)));
        triple(command.angles);
        for (auto row : effects.rows)
            triple(row);
        const bool changed = fc::hidden_anti_aim(after, out, settings, frame, timing, effects);
        emit(changed, after.hidden_index, after.hidden_yaw.has_value(), after.hidden_pitch.has_value(),
             effects.publication, effects.writes, effects.lookups, effects.finishes, effects.edited);
        triple(out.angles);
        for (U i = 0; i < effects.rows.size(); ++i) {
            emit(effects.stamps[i], effects.at_lookup[i]);
            triple(effects.rows[i]);
        }
        std::cout << '\n';
    }
};

void hidden() {
    for (U index = 0; index < 15; ++index) {
        for (int mode = 0; mode < 4; ++mode) {
            Hidden v;
            v.state.hidden_index = index;
            if (mode & 1)
                v.state.hidden_yaw = 589.75f;
            if (mode & 2)
                v.state.hidden_pitch = -478.5f;
            v.run();
        }
    }
    for (int gate = 0; gate < 12; ++gate) {
        Hidden v;
        v.state.hidden_yaw = 73.0f;
        v.state.hidden_pitch = 270.0f;
        if (gate == 0)
            v.settings.yaw = fc::AntiAimYaw::Disabled;
        if (gate == 1)
            v.settings.hidden = false;
        if (gate == 2)
            v.state.veto.stale_marker = 1;
        if (gate == 3)
            v.state.interaction = true;
        if (gate == 4)
            ++v.state.last_stamp;
        if (gate == 5)
            v.command.buttons = 0x20;
        if (gate == 6)
            v.timing.boundary = 100;
        if (gate == 7) {
            v.timing.first = 23;
            v.timing.boundary = 101;
        }
        if (gate == 8) {
            v.timing.second = 23;
            v.timing.boundary = 101;
        }
        if (gate == 9)
            v.timing.boundary = 101;
        if (gate == 10)
            v.timing.tick_base = 0x7FFFFFFFu;
        if (gate == 11)
            v.frame.count = -1;
        v.run();
    }
    for (U mask = 0; mask < 32; ++mask) {
        Hidden v;
        v.frame.count = 1;
        v.frame.writable = (mask & 1) != 0;
        v.frame.publication_blocked = (mask & 2) != 0;
        v.history_present = (mask & 4) != 0;
        if (mask & 8)
            v.frame.sequence = 0xFFFFFFFFu;
        if (mask & 16)
            v.state.hidden_pitch = 387.0f;
        v.state.hidden_index = 2;
        v.run();
    }
    for (U present = 0; present < 16; ++present) {
        for (int gate = 0; gate < 4; ++gate) {
            Hidden v;
            v.frame.count = 4;
            v.history_present = present;
            v.frame.sequence = (gate & 1) ? 0xFFFFFFFDu : 0x7FFFFFFEu;
            v.frame.writable = gate != 1;
            v.frame.publication_blocked = gate == 2;
            v.state.hidden_index = 11;
            if (gate == 3) {
                v.state.hidden_yaw = 540.0f;
                v.state.hidden_pitch = -478.5f;
            }
            v.run();
        }
    }
}

struct WalkEffects final : fc::AntiAimMovementEffects {
    std::optional<fc::AntiAimSpeedLimits> limits{};
    int queries{}, floors{};
    float phase{};

    std::optional<fc::AntiAimSpeedLimits> speed_limits() override {
        ++queries;
        return limits;
    }

    double floor_phase(double value) override {
        ++floors;
        phase = static_cast<float>(value);
        return AntiAimMovementEffects::floor_phase(value);
    }
};

void admission() {
    for (U mask = 0; mask < 32; ++mask) {
        for (int gate = 0; gate < 4; ++gate) {
            WalkEffects effects;
            fc::AntiAimSpeedLimits limits{250, 133.5f};
            if (gate >= 2)
                effects.limits = limits;
            fc::AntiAimSlowWalkInputs in{197.875f,        -23.25f,         60.5f,
                                         gate != 0,       gate == 3,       (mask & 1) ? -3 : 0,
                                         (mask & 2) != 0, (mask & 4) != 0, (mask & 8) != 0};
            fc::AntiAimMovementCommand cmd{10, -20, (mask & 16) ? 0xA0020015u : 0xA0020011u};
            std::cout << "admission";
            emit(bits(in.actor_speed), bits(in.velocity_x), bits(in.velocity_y), in.object_present,
                 in.alternate_limit, in.mode, in.duck, in.duck_blocked, in.slow_walk,
                 effects.limits.has_value(), bits(limits.primary), bits(limits.alternate), cmd.buttons,
                 bits(cmd.forward), bits(cmd.side));
            const auto state = fc::admit_anti_aim_slow_walk(cmd, in, effects);
            emit(effects.queries, bits(state.speed), bits(state.velocity_length), bits(state.requested),
                 state.fallback, cmd.buttons, bits(cmd.forward), bits(cmd.side));
            std::cout << '\n';
        }
    }
}

void rescale() {
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr fc::AntiAimMovementCommand pairs[]{
        {}, {nan, 2}, {100, -80}, {3, -4}, {0, 60.25f}, {-280.25f, 0, 0x20000u},
    };
    for (U mask = 0; mask < 32; ++mask) {
        for (auto cmd : pairs) {
            WalkEffects effects;
            const bool zero = cmd.forward == 0;
            const fc::AntiAimSlowWalkState state{110, 0, zero ? 0.0f : 71.375f, (mask & 16) != 0};
            fc::AntiAimRescaleInputs in{(mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0,
                                        (mask & 8) != 0, -10001,          0.0625f};
            if (zero) {
                in.stamp = 8;
                in.interval = 0.0625f;
            }
            if (cmd.buttons) {
                in.stamp = 73137;
                in.interval = 0.015625f;
            }
            std::cout << "rescale";
            emit(bits(state.speed), bits(state.requested), state.fallback, in.periodic, in.blocked,
                 in.paired_block, in.body_yaw, in.stamp, bits(in.interval), cmd.buttons,
                 bits(cmd.forward), bits(cmd.side));
            const auto path = fc::rescale_anti_aim_movement(cmd, state, in, effects);
            emit(effects.floors, bits(effects.phase), static_cast<int>(path), cmd.buttons,
                 bits(cmd.forward), bits(cmd.side));
            std::cout << '\n';
        }
    }
}

// Separate operand-only mode. The comparison runner asks the host CPU for
// the two approximate SSE primitives using actual guest input bits.
int estimates() {
    char op{};
    U value{};
    while (std::cin >> op >> value) {
        if (op != 's' && op != 'r')
            return 1;
        const auto v = _mm_set_ss(std::bit_cast<float>(value));
        const auto seed = op == 's' ? _mm_rsqrt_ss(v) : _mm_rcp_ss(v);
        std::cout << bits(_mm_cvtss_f32(seed)) << '\n';
    }
    return std::cin.eof() && std::cout ? 0 : 1;
}

void correction() {
    using A = std::array<float, 3>;

    struct Pair {
        A source, destination;
    };

    constexpr Pair angles[]{
        {{}, {}},
        {{}, {0, 90, 0}},
        {{0, 45, 0}, {}},
        {{15, -90, 0}, {15, -90, -23.5f}},
        {{}, {89, 0, 0}},
        {{-73, -181, 27}, {89, 11, -56}},
        {{10, -548, 220}, {-450, 470, 72}},
        {{45.25f, 151.625f, 40}, {-13, 87.5f, 15}},
    };
    constexpr fc::AntiAimMovementCommand movement[]{
        {}, {450, 0}, {0, -900}, {512, -512}, {70.125f, -23.5f}, {-198.5f, 410.75f},
    };
    for (auto a : angles) {
        for (auto command : movement) {
            for (int gate = 0; gate < 4; ++gate) {
                fc::AntiAimCorrectionInputs in{a.source, a.destination};
                if (gate == 1)
                    in.first_mode = 8;
                if (gate == 2)
                    in.second_mode = 9;
                if (gate == 3) {
                    in.first_mode = 9;
                    in.second_mode = 8;
                }
                in.source_basis = fc::anti_aim_movement_basis(a.source);
                in.destination_basis = fc::anti_aim_movement_basis(a.destination);
                auto out = command;
                const bool changed = fc::correct_anti_aim_movement(out, in);
                std::cout << "correction";
                for (float f : a.source)
                    emit(bits(f));
                for (float f : a.destination)
                    emit(bits(f));
                emit(in.first_mode, in.second_mode, bits(command.forward), bits(command.side), changed,
                     bits(out.forward), bits(out.side));
                for (auto b : {in.source_basis, in.destination_basis})
                    emit(bits(b.forward_x), bits(b.forward_y), bits(b.right_x), bits(b.right_y));
                std::cout << '\n';
            }
        }
    }
}

void legs() {
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr fc::AntiAimMovementCommand movement[]{
        {}, {20, 0}, {0, -15}, {-10, 25}, {20, -8}, {nan, nan},
    };
    for (I mode : {0, 1, 2, -1}) {
        for (auto pair : movement) {
            for (int gate = 0; gate < 8; ++gate) {
                fc::AntiAimLegInputs in{gate != 0, 0, mode, 1, true, false};
                if (gate == 1)
                    in.movement = 9;
                if (gate == 2)
                    in.movement = 8;
                if (gate == 3)
                    in.enabled = false;
                if (gate == 4)
                    in.published = true;
                if (gate == 5) {
                    in.count = -1;
                    in.published = true;
                }
                if (gate == 6) {
                    in.count = 0;
                    in.enabled = false;
                }
                auto command = pair;
                command.buttons = 0xA0020619u;
                std::cout << "legs";
                emit(in.actor_present, in.movement, mode, in.count, in.enabled, in.published,
                     command.buttons, bits(command.forward), bits(command.side));
                fc::update_anti_aim_legs(command, in);
                emit(command.buttons, bits(command.forward), bits(command.side));
                std::cout << '\n';
            }
        }
    }
}

struct YawEffects final : fc::AntiAimYawEffects {
    fc::AntiAimState state{};
    Angles first{15, 30, -45}, second{-17, -34, 51}, during_first{}, during_second{};
    bool move{}, refresh{};
    U lookups{}, invokes{};

    Angles& actor_angles() override {
        if (++lookups == 1 && refresh)
            state.published_yaw = 17.625f;
        return lookups == 2 && move ? second : first;
    }

    void invoke() override {
        ++invokes;
        during_first = first;
        during_second = second;
        first = {2, 4, 6};
        second = {-2, -4, -6};
    }
};

void yaw() {
    constexpr float samples[]{
        0.0f,
        -0.0f,
        170.25f,
        -544.5f,
        fc::no_anti_aim_yaw,
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
    };
    for (float sample : samples) {
        for (U mask = 0; mask < 16; ++mask) {
            YawEffects effects;
            fc::AntiAimFrame frame{};
            frame.writable = (mask & 1) != 0;
            frame.published = (mask & 2) != 0 ? 7 : 0;
            effects.move = (mask & 4) != 0;
            effects.refresh = (mask & 8) != 0;
            effects.state.published_yaw = -123.125f;
            const fc::AntiAimCommand command{{0, sample, 0}, 0};
            std::cout << "yaw";
            emit(frame.writable, frame.published, effects.move, effects.refresh,
                 bits(effects.state.published_yaw), bits(sample));
            triple(effects.first);
            triple(effects.second);
            fc::save_anti_aim_yaw(effects.state, frame, command);
            emit(bits(effects.state.published_yaw));
            fc::with_anti_aim_yaw(effects.state, effects);
            emit(effects.lookups, effects.invokes, bits(effects.state.published_yaw));
            triple(effects.during_first);
            triple(effects.during_second);
            triple(effects.first);
            triple(effects.second);
            std::cout << '\n';
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--estimates")
        return estimates();
    if (argc != 1)
        return 1;
    admission();
    rescale();
    limits();
    extended();
    hidden();
    correction();
    legs();
    yaw();
    return std::cout ? 0 : 1;
}
