// Authored inputs and observations for replay_antiaim_targets.py.
// Each line is a tag, input DWORDs, a separator and expected DWORDs.
#include "fc/antiaim_targets.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

namespace {
using namespace fc;
using U = std::uint32_t;
using I = std::int32_t;
using Point = AntiAimPosition;
using Words = std::vector<U>;
constexpr auto nan_value = std::numeric_limits<float>::quiet_NaN();

U bits(float x) {
    return std::bit_cast<U>(x);
}

void append(Words& words, Point p) {
    words.insert(words.end(), {bits(p.x), bits(p.y), bits(p.z)});
}

void emit(const char* tag, const Words& inputs, const Words& outputs) {
    std::printf("%s", tag);
    for (U word : inputs)
        std::printf(" %u", word);
    std::printf(" |");
    for (U word : outputs)
        std::printf(" %u", word);
    std::printf("\n");
}

struct Sides final : AntiAimSideEffects {
    Point local{11.f, 7.f, 4.f}, aim{42.f, -19.f, 80.f};
    bool present{true}, nested{}, failed{};
    U blocked{}, long_trace{}, index{};
    std::array<float, 11> values{};
    Words observed;

    bool reuse_yaw() override { throw std::logic_error("unexpected cache read"); }

    void refresh_targets() override {}

    std::optional<Point> target() override {
        if (present)
            return aim;
        return {};
    }

    Point local_origin() override { return local; }

    bool nested_active() override { return nested; }

    float view_offset_z() override { return 53.f; }

    float hull_fraction(Point start, Point end, float extent) override {
        append(observed, start);
        append(observed, end);
        observed.push_back(bits(extent));
        return 1.f;
    }

    bool prepare_probes() override { return !failed; }

    U contents(Point start) override {
        append(observed, start);
        return (blocked >> index++) & 1u;
    }

    AntiAimSideTrace trace(const AntiAimSideProbe& ray) override {
        append(observed, ray.from);
        append(observed, ray.to);
        append(observed, ray.direction);
        observed.push_back(bits(ray.distance));
        return {values.at(ray.index), (long_trace & (1u << ray.index)) ? ray.to : ray.from};
    }

    float radians(double y, double x) override {
        observed.push_back(bits(static_cast<float>(y)));
        observed.push_back(bits(static_cast<float>(x)));
        return static_cast<float>(std::atan2(y, x));
    }
};

void poses() {
    const auto sample = [](U command, U saved, I limit, Point point, Point punch, float scale,
                           float view) {
        Sides fx;
        const AntiAimRecentPoint input{command, saved, limit, point, fx.local, punch, scale, view};
        Words in{command, saved, static_cast<U>(limit), bits(scale), bits(view)};
        append(in, point);
        append(in, fx.local);
        append(in, punch);
        std::array<float, 24> pose{};
        pose.fill(-7.f);
        anti_aim_recent_pose(pose, input, fx);
        for (auto v : pose)
            fx.observed.push_back(bits(v));
        emit("pose", in, fx.observed);
    };
    for (U cmd : {0u, 1u, 7u, 9u, 10u, 0xfffffff9u, 0xfffffff8u, 0x80000001u})
        sample(cmd, 1, 64, {13.f, -6.f, -17.f}, {3.f, 4.f, 0.f}, 2.f, 5.f);
    for (float z : {-94.f, 4.f, 100.f})
        sample(10, 10, 0, {11.f, 7.f, z}, {}, 0.f, 0.f);
    for (float view : {-360.f, -181.f, -90.f, -30.f, 89.f, 180.f, 181.f, 360.f, nan_value})
        sample(13, 10, 31, {14.f, 7.f, 4.f}, {}, 0.f, view);
    for (float punch :
         {-360.f, -180.f, 1.25f, 195.f, 545.f, nan_value, std::numeric_limits<float>::infinity()})
        sample(0, 0, 32, {17.f, -21.f, 4.5f}, {punch, 1.f, 0.f}, 2.f, 12.f);
    sample(1, 1, 64, {0.f, 0.f, 0.f}, {7.f, 8.f, 9.f}, nan_value, 0.f);
}

void yaws() {
    for (bool toward : {false, true}) {
        for (auto aim :
             std::array<Point, 5>{{{11, 7, 4}, {12, 7, 2}, {10, 7, 1}, {11, -7, 0}, {-2, -3, 5}}}) {
            Sides fx;
            fx.aim = aim;
            Words in{toward};
            append(in, fx.local);
            append(in, fx.aim);
            float yaw = 73.f;
            const auto ok = anti_aim_target_yaw(yaw, toward, fx);
            fx.observed.insert(fx.observed.end(), {ok, bits(yaw)});
            emit("yaw", in, fx.observed);
        }
    }
}

void probes() {
    for (U i = 0; i < 16; ++i) {
        Sides fx;
        if (i & 1u)
            fx.aim = {127.f, 7.f, 4.f};
        if (i == 14u)
            fx.aim = fx.local;
        if (i != 0u)
            fx.values = {0, 9.5f, 20, 0, 0, 0, 0, -1, 0, 0, 0};
        if (i == 2u)
            fx.values[5] = 11.f;
        if (i == 3u)
            fx.values[5] = 9.f;
        if (i == 4u)
            fx.values[2] = 0.f;
        if (i == 5u)
            fx.values = {10, 11, 1};
        if (i == 6u)
            fx.values = {2, 1, 0};
        if (i == 7u)
            fx.values = {20, 21, 22};
        if (i == 8u)
            fx.blocked = 0x7ff;
        if (i == 9u)
            fx.blocked = 0x7e0;
        if (i > 9u) {
            fx.long_trace = 0x07;
            fx.blocked = i == 10u ? 0x7e0u : 0x1a0u;
        }
        if (i == 11u)
            fx.values.fill(3.f);
        if (i == 12u)
            fx.values = {1, 1, 30, 0, 1};
        if (i == 13u)
            fx.values = {30, 30, 30, 1};
        const bool outputs = i != 15u;
        Words in{fx.blocked, fx.long_trace, outputs};
        append(in, fx.local);
        append(in, fx.aim);
        for (float v : fx.values)
            in.push_back(bits(v));
        I maximum = 97;
        U side = 0xFFFFFFFFu;
        Point direction{2.f, -3.f, -4.f};
        const auto ok = anti_aim_probe_sides(fx.local, fx.aim, direction, outputs ? &maximum : nullptr,
                                             outputs ? &side : nullptr, fx);
        fx.observed.insert(fx.observed.end(), {ok, side, static_cast<U>(maximum)});
        append(fx.observed, direction);
        emit("probe", in, fx.observed);
    }
}

void script() {
    for (U i = 0; i < 7; ++i) {
        Sides fx;
        fx.nested = (i & 1u) != 0;
        fx.values[1] = 7.f;
        fx.values[2] = 15.f;
        AntiAimTargetMovement m{{2.f, 0.f, 0.f}, {-11.f, 7.f, 1.f}, 7, 7, 1.f};
        if (i == 1)
            m.velocity.x = 2.01f;
        if (i == 2)
            m.counter = 8;
        if (i == 3)
            m.forward_move = 0.f;
        if (i == 4)
            m.forward_move = -1.f;
        if (i == 5)
            m.forward_move = nan_value;
        if (i == 6)
            m.velocity.y = nan_value;
        Words in{fx.nested, m.saved_counter, m.counter, bits(m.forward_move)};
        append(in, m.velocity);
        append(in, m.alternate_origin);
        append(in, fx.local);
        append(in, fx.aim);
        for (float v : fx.values)
            in.push_back(bits(v));
        const auto yaw = anti_aim_script_target(true, m, fx);
        fx.observed.push_back(bits(yaw.value()));
        emit("script", in, fx.observed);
    }
}

struct Priority final : AntiAimTargetEffects {
    Words observed;
    bool visible{}, missing{};
    I multiplier{1};
    float scalar_value{20.f}, bonus{};
    U context{};

    bool refreshing{};
    U predictions{};
    std::optional<AntiAimTargetPrediction> first, retry;

    std::optional<AntiAimTargetPrediction> predict(U token, I ticks) override {
        observed.insert(observed.end(), {token, static_cast<U>(ticks)});
        return predictions++ == 0 ? first : retry;
    }

    float hull_fraction(U token, Point start, Point end, float extent) override {
        observed.push_back(token);
        append(observed, start);
        append(observed, end);
        observed.push_back(bits(extent));
        return 1.f;
    }

    AntiAimTargetVisibility visibility(U token, Point start, Point delta) override {
        observed.push_back(token);
        append(observed, start);
        append(observed, delta);
        return {visible ? 1.f : 0.f};
    }

    std::optional<AntiAimTargetData> parameters(U token) override {
        observed.push_back(token);
        if (missing)
            return {};
        return AntiAimTargetData{2.f, 3.f, multiplier};
    }

    std::optional<AntiAimTargetGeometry> geometry(U, Point, Point) override { return {}; }

    Point intersect(const AntiAimTargetCapsule&) override {
        throw std::logic_error("unexpected capsule");
    }

    AntiAimTargetScalar scalar(U, const AntiAimTargetRay& ray, const AntiAimTargetData&) override {
        append(observed, ray.from);
        append(observed, ray.to);
        append(observed, ray.direction);
        observed.push_back(bits(ray.distance));
        return {refreshing && ray.from.x < 300.f ? 0.f : scalar_value, context};
    }

    float adjust(float value, float f8, float f4, U kind) override {
        observed.insert(observed.end(), {bits(value), bits(f8), bits(f4), kind});
        return value + bonus;
    }

    AntiAimTargetEntity lookup(I) override { throw std::logic_error("unexpected lookup"); }
};

void refreshes() {
    for (U i = 0; i < 24; ++i) {
        Priority fx;
        fx.visible = fx.refreshing = true;
        fx.scalar_value = 22.f;
        fx.context = 31;
        AntiAimTargets targets;
        targets.primary = {true, 2, {7, 8, 9}};
        targets.fallback = {true, 1, {11, 12, 13}};
        AntiAimTargetFrame frame{};
        frame.local_health = 120;
        frame.local_token = 99;
        frame.view_offset.z = frame.adjusted_eye.z = 46.f;
        frame.view_forward.x = 1.f;
        frame.stamp = i == 0 ? 0 : 7;
        frame.tick_limit = 64;
        frame.age_limit = 16;
        frame.tick_base = i == 21 ? 123 : 8;
        frame.counter = 100;
        frame.offset = 1;
        frame.interval = 1.f / 64.f;
        frame.frame_time = frame.interval * (i == 9 ? 1.f : .5f);
        frame.suppress_local_cache = i == 10;
        if (i == 8)
            frame.history_gate = 3;
        std::array<AntiAimTargetActor, 2> actors{};
        for (U n = 0; n < 2; ++n) {
            auto& actor = actors[n];
            actor.entity = {i == 1 ? 0u : n + 1, true, static_cast<I>(n + 1)};
            actor.has_record = actor.has_weapon = actor.alive = true;
            actor.weapon_type = 1;
            actor.duck = 1.f;
            actor.view_offset.z = 46.f;
        }
        auto& a = actors[0];
        actors[1].origin.x = 165.f;
        a.special_weapon = i >= 14;
        a.origin = {a.special_weapon ? 300.f : 100.f, 25.f, 0.f};
        a.record_stamp = i == 20 ? 105u : i == 21 ? 70u : 99u;
        a.record_time = frame.interval * (i == 19 ? 32.f : 3.f);
        a.duck = i == 2 ? .5f : 1.f;
        if (i == 11)
            a.weapon_type = 7;
        if (i == 12)
            a.weapon_type = 0;
        if (i == 13)
            fx.first = AntiAimTargetPrediction{{77, 3, 5}, 46.f};
        if (a.special_weapon && i != 18)
            fx.retry = AntiAimTargetPrediction{{i == 17 ? 280.f : 240.f, 0, 0}, 46.f};
        std::array<AntiAimTargetHistory, 4> history{};
        for (auto& sample : history) {
            sample.eye_z = 46.f;
            sample.age = 8;
            sample.stamp = 70;
        }
        history[0].origin.x = 100.f;
        history[0].velocity.x = i == 15 ? 2.f : i == 16 ? -3.f : 3.f;
        history[1].origin.x = 104.f;
        history[2].origin.x = i == 5 ? 351.f : 350.f;
        history[2].age = i == 6 ? 9 : 8;
        history[2].stamp = i == 7 ? 69 : 70;
        history[3].origin.x = -150.f;
        if (i != 3)
            a.history = history;
        if (i == 22)
            a.origin.x = 1200.f;
        if (i == 23)
            a.origin.x = 200.f;

        const Words inputs{frame.stamp,
                           a.entity.token,
                           a.special_weapon,
                           bits(a.origin.x),
                           bits(a.duck),
                           *a.weapon_type,
                           a.record_stamp,
                           bits(a.record_time),
                           frame.tick_base,
                           bits(frame.frame_time),
                           frame.suppress_local_cache,
                           static_cast<U>(frame.history_gate.value_or(0)),
                           static_cast<U>(a.history.size()),
                           bits(history[0].velocity.x),
                           bits(history[2].origin.x),
                           static_cast<U>(history[2].age),
                           history[2].stamp,
                           fx.first.has_value(),
                           fx.retry ? bits(fx.retry->origin.x) : 0u};
        targets.refresh(frame, actors, fx);
        auto& out = fx.observed;
        out.insert(out.end(), {targets.stamp, static_cast<U>(targets.rows.size())});
        for (const auto& row : targets.rows) {
            out.push_back(row.token);
            append(out, row.point);
            out.insert(out.end(), {bits(row.rank), row.special, row.extra, row.eligible});
        }
        for (const auto& item : {targets.fallback, targets.primary}) {
            out.insert(out.end(), {item.enabled, static_cast<U>(item.index)});
            append(out, item.point);
        }
        append(out, targets.cached_origin);
        out.insert(out.end(), {targets.cached_counter, targets.cached_stamp, targets.last_counter,
                               targets.last_target});
        emit("refresh", inputs, out);
    }
}

void priorities() {
    for (U i = 0; i < 16; ++i) {
        Priority fx;
        AntiAimTargets targets;
        const bool require_prediction = i == 2 || i == 3;
        const bool has_prediction = i == 3 || i == 4 || i == 5;
        const float distance = i == 4 ? 301.f : i == 5 ? 300.f : 0.f;
        const float special_x = i == 7 ? 275.01f : i == 8 ? 1200.f : 275.f;
        fx.visible = i >= 5 && i <= 8;
        fx.missing = i == 9;
        if (i == 1)
            fx.bonus = .5f;
        if (i == 10)
            fx.scalar_value = -1.f;
        if (i == 11)
            fx.scalar_value = nan_value;
        if (i == 12)
            fx.scalar_value = .99f;
        if (i == 13)
            fx.multiplier = 2;
        if (i == 14)
            fx.multiplier = -1;
        if (i == 15) {
            fx.bonus = 1.f;
            fx.context = 31;
        }
        AntiAimTargetFrame frame{};
        frame.local_health = 120;
        frame.view_offset.z = 46.f;
        if (has_prediction)
            frame.local_prediction = AntiAimTargetPrediction{{distance, 0, 0}, 46.f};
        std::array<AntiAimTargetActor, 2> actors{};
        actors[0].entity = {1, true, 1};
        actors[1].entity = {2, true, 2};
        targets.rows = {{0, 1, {200, -19, 51}, 0, false, false, true},
                        {1, 2, {special_x, 0, 46}, 1, true, false, true}};
        const auto row = targets.qualify(frame, actors, fx, require_prediction);
        fx.observed.push_back(row ? row->token : 0);
        emit("priority",
             {require_prediction, has_prediction, bits(distance), bits(special_x), fx.visible,
              fx.missing, static_cast<U>(fx.multiplier), bits(fx.scalar_value), bits(fx.bonus),
              fx.context},
             fx.observed);
    }
}
} // namespace

int main() {
    poses();
    yaws();
    probes();
    script();
    priorities();
    refreshes();
}
