#include "fc/antiaim_targets.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <xmmintrin.h>

namespace fc {
namespace {
using Point = AntiAimPosition;
using Frame = AntiAimTargetFrame;
using Actor = AntiAimTargetActor;
using Row = AntiAimTargetRow;
using Effects = AntiAimTargetEffects;
using U = std::uint32_t;
using I = std::int32_t;
constexpr float epsilon = std::numeric_limits<float>::epsilon();
constexpr float degrees = 57.2957763671875f;

I absolute(U value) {
    return static_cast<I>(static_cast<I>(value) < 0 ? 0u - value : value);
}

I truncate(float value) {
    return _mm_cvttss_si32(_mm_set_ss(value));
}

Point add(Point a, Point b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Point sub(Point a, Point b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Point scale(Point a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}

float xy(Point p) {
    return std::sqrt(p.y * p.y + p.x * p.x);
}

float squared(Point p) {
    return p.z * p.z + (p.x * p.x + p.y * p.y);
}

float length_yzx(Point p) {
    return std::sqrt(p.y * p.y + (p.z * p.z + p.x * p.x));
}

Point shorten(Point start, Point end, float fraction) {
    if (fraction < 1.f)
        return add(scale(sub(end, start), fraction), start);
    return end;
}

float rank(const Frame& f, Point point, bool extra) {
    const auto d = sub(point, f.adjusted_eye);
    const auto norm = extra ? std::sqrt((d.z * d.z + d.y * d.y) + d.x * d.x) : std::sqrt(squared(d));
    const auto difference = sub(f.view_forward, scale(d, 1.f / (norm + epsilon)));
    const float result = std::sqrt(squared(difference));
    return std::isnan(result) ? std::numeric_limits<float>::max() : result;
}

bool valid(const AntiAimTargetEntity& entity, I maximum) {
    if (!entity.token || !entity.predicate)
        return false;
    if (entity.index <= 0 || entity.index > maximum)
        throw std::out_of_range("unsupported target entity index");
    return true;
}

std::optional<Point> extra_point(const Frame& f, const Actor& actor, Effects& effects) {
    if (actor.history.size() < 2 || f.history_gate.value_or(0) > 2 ||
        !(f.interval * .5f >= f.frame_time))
        return {};
    const auto base = actor.history.front().origin;
    const AntiAimTargetHistory* chosen = nullptr;
    float best = 0.f;
    for (const auto& item : actor.history.subspan(1)) {
        if (absolute(f.counter + f.offset - item.stamp) >= f.tick_limit / 2 ||
            item.age > f.age_limit / 2)
            break;
        const float distance = std::sqrt(squared(sub(item.origin, base)));
        if (distance >= 4.f && distance <= 250.f && distance > best) {
            best = distance;
            chosen = &item;
        }
    }
    if (!chosen)
        return {};
    const auto d = sub(chosen->origin, base);
    auto start = chosen->origin;
    start.z += chosen->eye_z;
    // The second length uses a different association from the search.
    const auto end = add(start, scale(d, 5.f / (length_yzx(d) + epsilon)));
    return shorten(start, end, effects.hull_fraction(actor.entity.token, start, end, 8.f));
}

void append_rows(std::vector<Row>& rows, const Frame& f, const Actor& actor, std::size_t slot,
                 Effects& effects) {
    const U token = actor.entity.token;
    if (token == f.local_token || actor.blocked || !actor.has_record || !actor.weapon_type)
        return;
    if (actor.dormant ? !actor.remote_origin : (!actor.has_weapon || !actor.alive))
        return;

    auto origin = actor.dormant ? *actor.remote_origin : actor.origin;
    if (!actor.dormant && !actor.history.empty()) {
        const auto ticks = static_cast<I>(f.counter + f.offset - actor.record_stamp + 2u);
        if (auto predicted = effects.predict(token, ticks))
            origin = predicted->origin;
    }
    auto point = origin;
    point.z += 46.f;
    if (actor.duck < 1.f) {
        origin.z += 64.f;
        point = shorten(point, origin, effects.hull_fraction(token, point, origin, 8.f));
    }
    const auto type = *actor.weapon_type;
    const bool eligible = type - 1u < 6u || (type == 0 && !actor.dormant);
    const bool special = !actor.dormant && actor.special_weapon;
    rows.push_back({slot, token, point, rank(f, point, false), special, false, eligible});
    if (actor.dormant || special || !eligible)
        return;
    if (auto extra = extra_point(f, actor, effects))
        rows.push_back({slot, token, *extra, rank(f, *extra, true), false, true, true});
}

// 0x412A9CE0. The trace takes a displacement. Keep the two distinct
// associations used for the lowered endpoints.
bool visible(U actor, Point from, Point eye, Effects& effects) {
    const auto clear = [&](Point delta) {
        const auto t = effects.visibility(actor, from, delta);
        return (!(t.fraction < 1.f) && !t.all_solid && !t.start_solid) || t.hit_local;
    };
    auto ray = sub(eye, from);
    if (clear(ray))
        return true;
    const auto d = sub(from, eye);
    Point side{0.f, -16.f, 0.f};
    if (d.x != 0.f || d.y != 0.f)
        side = scale({d.y * 16.f, -16.f * d.x, 0.f}, 1.f / (xy(d) + epsilon));
    ray.z = (-16.f - from.z) + eye.z;
    if (clear({ray.x + side.x, ray.y + side.y, ray.z}))
        return true;
    eye.z -= 16.f;
    return clear(sub(eye, add(from, side)));
}

bool special_pass(const Frame& f, const Actor& actor, Point point, Point eye, Effects& effects) {
    const auto d = sub(point, eye);
    const float distance = squared(d);
    const auto token = actor.entity.token;
    if (!(distance > 75625.f) && visible(token, point, eye, effects))
        return true;
    if (distance >= 1440000.f || actor.history.empty())
        return false;
    const auto& newest = actor.history.front();
    const float speed = xy(newest.velocity);
    if (!(speed > 2.f))
        return false;
    const auto v = scale(newest.velocity, 1.f / speed);
    if (!((v.y * d.y + v.x * d.x) / (xy(d) + epsilon) >= 0.f))
        return false;

    const auto ticks = [&](float t) { return static_cast<U>(truncate(t / f.interval + .5f)); };
    U future = f.tick_base + ticks(.2f);
    if (f.latency_ms)
        future += ticks(static_cast<float>(std::clamp(*f.latency_ms, 1, 1000)) * .001f);
    const U drift = f.counter + f.offset - actor.record_stamp;
    const I signed_drift = static_cast<I>(drift);
    const I age = f.age_limit < signed_drift ? f.age_limit : std::max(signed_drift, 0);
    const U remaining = future - static_cast<U>(age) - ticks(actor.record_time) - 1u;
    const I horizon = std::min(static_cast<I>(remaining), f.tick_limit);
    if (horizon <= 0)
        return false;
    auto prediction = effects.predict(token, static_cast<I>(drift + static_cast<U>(horizon)));
    if (prediction) {
        point = prediction->origin;
        point.z += prediction->view_z;
    } else {
        point = add(actor.origin, actor.view_offset);
    }
    return !(squared(sub(eye, point)) > 75625.f) && visible(token, point, eye, effects);
}

struct Sample {
    Point point;
    U kind{};
};

Point perpendicular(Point d) {
    const auto axis = scale(d, 1.f / (std::sqrt(squared(d)) + epsilon));
    if (axis.x == 0.f && axis.y == 0.f)
        return {0.f, -1.f, 0.f};
    return scale({axis.y, -axis.x, 0.f}, 1.f / (xy(axis) + epsilon));
}

std::array<Point, 2> endpoints(const AntiAimTargetHitbox& box, Point from, float lift,
                               Effects& effects) {
    const auto& m = box.bone;
    const auto rotate = [&](Point p) -> Point {
        return {(m[2] * p.z + m[0] * p.x) + m[1] * p.y, (m[6] * p.z + m[5] * p.y) + m[4] * p.x,
                m[10] * p.z + (m[9] * p.y + m[8] * p.x)};
    };
    const Point translation{m[3], m[7], m[11]};
    const auto upper = rotate(box.maximum);
    const auto lower = rotate(box.minimum);
    auto maximum = add(upper, translation);
    auto minimum = add(lower, translation);
    if (box.radius <= 0.f)
        return {maximum, minimum};

    // The capsule midpoint is transformed independently. Its span is
    // measured before translation and its lift affects only this branch.
    const auto p = scale(add(box.maximum, box.minimum), .5f);
    const Point center{(m[2] * p.z + m[3]) + (m[0] * p.x + m[1] * p.y),
                       (m[6] * p.z + m[7]) + (m[5] * p.y + m[4] * p.x),
                       ((m[10] * p.z + m[11]) + lift) + (m[9] * p.y + m[8] * p.x)};
    maximum.z += lift;
    minimum.z += lift;
    const float span = box.radius * 2.01f + std::sqrt(squared(sub(upper, lower)));
    const auto axis = perpendicular(sub(center, from));
    const Point side{span * axis.x, span * axis.y, 0.f};
    const auto first =
        effects.intersect({add(center, side), scale(side, -1.f), minimum, maximum, box.radius});
    const auto second = effects.intersect({sub(center, side), side, minimum, maximum, box.radius});
    return {first, second};
}

std::size_t sample_points(std::array<Sample, 5>& points, const Frame& f, U token, Point from,
                          Effects& effects) {
    auto first = f.local_origin;
    first.z += 6.f;
    first = add(first, f.view_offset);
    points[0] = {first, 1};
    const auto model = effects.geometry(token, from, first);
    if (!model)
        return 1;

    const auto side = perpendicular(sub(first, from));
    const auto view_z = f.local_prediction ? f.local_prediction->view_z : f.view_offset.z;
    const float lift = std::min(18.f, std::max(-18.f, view_z - model->saved_view_z));
    constexpr std::array<I, 5> ids{0, 6, 3, 11, 12};
    float high = epsilon - 1.f, low = 1.f - epsilon;
    std::size_t pair = 1;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (model->count < ids[i])
            continue;
        if (ids[i] == 11) {
            pair = 3;
            high = epsilon - 1.f;
            low = 1.f - epsilon;
        }
        const auto& box = model->hitboxes[i];
        for (auto point : endpoints(box, from, lift, effects)) {
            const auto v = sub(point, from);
            const float score = (v.y * side.y + v.x * side.x) / (xy(v) + epsilon);
            if (score > high) {
                high = score;
                points[pair] = {point, box.kind};
            }
            if (score < low) {
                low = score;
                points[pair + 1] = {point, box.kind};
            }
        }
    }
    return points.size();
}

bool regular_pass(const Frame& f, U token, Point from, Point delta, Effects& effects) {
    const auto data = effects.parameters(token);
    if (!data)
        return false;
    std::array<Sample, 5> points{};
    const auto count = sample_points(points, f, token, from, effects);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& sample = points[i];
        const Point to = i == 0 ? sample.point : add(sample.point, delta);
        const auto d = sub(to, from);
        const float distance = length_yzx(d);
        const auto direction = scale(d, 1.f / (distance + epsilon));
        const AntiAimTargetRay ray{from, to, direction, distance, sample.kind};
        auto result = effects.scalar(token, ray, *data);
        if (result.value > 0.f && result.context_c != 0x1fu)
            result.value = effects.adjust(result.value, data->f8, data->f4, sample.kind);
        if (!(result.value >= 1.f))
            continue;
        const float product = result.value * static_cast<float>(std::max(data->multiplier, 1));
        if (truncate(static_cast<float>(f.local_health) / product) < 6)
            return true;
    }
    return false;
}

} // namespace

void resolve_anti_aim_eligibility(Actor& actor, const Frame& frame,
                                  const AntiAimTargetEligibility& inputs) {
    actor.alive = actor.dormant ? inputs.resource_alive.value_or(0) != 0 : inputs.life_state == 0;
    if (!frame.local_token) {
        actor.blocked = false;
    } else if (frame.local_token == actor.entity.token) {
        actor.blocked = true;
    } else if (inputs.game_type == 6) {
        actor.blocked =
            inputs.survival.local != -1 && inputs.survival.local == inputs.survival.candidate;
    } else {
        const auto teams = actor.dormant ? inputs.resource_teams : std::optional{inputs.active};
        actor.blocked = teams && teams->local == teams->candidate && !inputs.teammates_are_enemies;
    }
}

std::optional<Row> AntiAimTargets::qualify(const Frame& f, std::span<const Actor> actors,
                                           Effects& effects, bool require_prediction) const {
    if (require_prediction && !f.local_prediction)
        return {};
    const auto origin = f.local_prediction ? f.local_prediction->origin : f.local_origin;
    const auto delta = sub(origin, f.saved_origin);
    if (squared(delta) > 90000.f)
        return {};
    auto offset = f.view_offset;
    if (f.local_prediction)
        offset.z = f.local_prediction->view_z;
    const auto eye = add(origin, offset);
    for (const auto& row : rows) {
        if (row.slot >= actors.size() || actors[row.slot].entity.token != row.token)
            throw std::invalid_argument("target actor identity changed");
        if (row.special && special_pass(f, actors[row.slot], row.point, eye, effects))
            return row;
    }
    for (const auto& row : rows)
        if (!row.special && row.eligible && regular_pass(f, row.token, row.point, delta, effects))
            return row;
    return {};
}

void AntiAimTargets::refresh(const Frame& f, std::span<const Actor> actors, Effects& effects) {
    if (stamp == f.stamp)
        return;
    rows.clear();
    stamp = f.stamp;
    for (std::size_t i = 0; i < actors.size(); ++i)
        if (valid(actors[i].entity, static_cast<I>(actors.size())))
            append_rows(rows, f, actors[i], i, effects);
    if (rows.empty())
        return;
    const auto earlier = [](const Row& a, const Row& b) {
        return a.extra != b.extra ? !a.extra : a.rank < b.rank;
    };
    // Small native runs use insertion order on ties. Large runs use an
    // unstable partition, with no secondary key for equal ranks.
    if (rows.size() <= 32)
        std::stable_sort(rows.begin(), rows.end(), earlier);
    else
        std::sort(rows.begin(), rows.end(), earlier);
    const auto publish = [&](const Row& row) {
        return AntiAimPublishedTarget{true, actors[row.slot].entity.index, row.point};
    };
    fallback = publish(rows.front());
    const auto winner = qualify(f, actors, effects, false);
    if (!winner)
        return;
    if (!f.suppress_local_cache) {
        cached_origin = f.local_origin;
        cached_counter = f.counter;
        cached_stamp = f.stamp;
    }
    primary = publish(*winner);
    last_counter = f.counter;
    last_target = static_cast<U>(primary.index);
}

void AntiAimTargets::reset() noexcept {
    primary = {};
    fallback = {};
    stamp = 0;
}

AntiAimResolvedTarget AntiAimTargets::read(I max_index, Effects& effects) const {
    const auto& selected = primary.enabled && primary.index != -1 ? primary : fallback;
    if (!selected.enabled || selected.index == -1)
        return {};
    const auto entity = effects.lookup(selected.index);
    return {valid(entity, max_index) ? entity.token : 0u, selected.point};
}

std::optional<Point> AntiAimResolvedTarget::position() const noexcept {
    if (!token)
        return {};
    return point;
}

std::optional<float> anti_aim_script_target(bool probe, const AntiAimTargetMovement& movement,
                                            AntiAimSideEffects& effects) {
    if (!probe) {
        float yaw{};
        if (!anti_aim_target_yaw(yaw, false, effects))
            return {};
        return yaw;
    }
    effects.refresh_targets();
    const auto target = effects.target();
    if (!target)
        return {};
    auto local = effects.local_origin();
    if (!(xy(movement.velocity) > 2.f) && movement.saved_counter == movement.counter &&
        !(0.f >= movement.forward_move))
        local = movement.alternate_origin;
    auto start = local;
    start.z += 46.f;
    local.z += effects.nested_active() ? 68.f : effects.view_offset_z() + 4.f;
    local = shorten(start, local, effects.hull_fraction(start, local, 2.f));
    Point direction;
    if (!anti_aim_probe_sides(local, *target, direction, nullptr, nullptr, effects))
        return {};
    if (direction.x == 0.f && direction.y == 0.f)
        return 0.f;
    return effects.radians(direction.y, direction.x) * degrees;
}

void anti_aim_recent_pose(std::span<float, 24> poses, const AntiAimRecentPoint& input,
                          AntiAimSideEffects& effects) {
    if (absolute(input.command - input.saved_command) > input.tick_limit / 8) {
        poses[12] = .5f;
        return;
    }
    const auto d = sub(input.point, input.local_reference);
    const float norm = std::sqrt((d.y * d.y + d.z * d.z) + d.x * d.x);
    const auto v = scale(d, 1.f / (norm + epsilon));
    float pitch{};
    if (v.x == 0.f && v.y == 0.f) {
        pitch = 0.f >= v.z ? 90.f : 270.f;
    } else {
        // The helper computes yaw before pitch. Its caller discards yaw.
        (void)effects.radians(v.y, v.x);
        pitch = effects.radians(-v.z, xy(v)) * degrees;
        if (!(pitch >= 0.f))
            pitch += 360.f;
    }
    const auto nonzero = [](float x) { return x < 0.f || x > 0.f; };
    const auto a = input.aim_punch;
    if (nonzero(input.punch_scale) && (nonzero(a.x) || nonzero(a.y) || nonzero(a.z)))
        pitch -= a.x * input.punch_scale;
    if (!std::isfinite(pitch))
        pitch = 0.f;
    pitch = static_cast<float>(std::fmod(static_cast<double>(pitch), 360.0));
    if (pitch > 180.f)
        pitch -= 360.f;
    if (pitch < -180.f)
        pitch += 360.f;
    pitch += input.view_punch_pitch;
    if (pitch > 180.f)
        pitch -= 360.f;
    // MAXSS selects the second operand on unordered input.
    if (!(pitch > -90.f))
        pitch = -90.f;
    if (pitch > 90.f)
        pitch = 90.f;
    poses[12] = pitch * (1.f / 180.f) + .5f;
}

} // namespace fc
