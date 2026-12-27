#include "fc/antiaim_targets.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>

namespace {
using namespace fc;
using Point = AntiAimPosition;
using U = std::uint32_t;
using I = std::int32_t;
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();

int checks{};

void check(bool good, int line) {
    ++checks;
    if (!good) {
        std::fprintf(stderr, "target check failed on line %d\n", line);
        std::exit(1);
    }
}

#define CHECK(expr) check((expr), __LINE__)

AntiAimTargetActor actor(I index, float x, float y = 0.f) {
    AntiAimTargetActor a{};
    a.entity = {100u + static_cast<U>(index), true, index};
    a.origin = {x, y, 0.f};
    a.view_offset.z = 46.f;
    a.has_record = a.has_weapon = a.alive = true;
    a.weapon_type = 1u;
    a.duck = 1.f;
    a.record_stamp = 99u;
    return a;
}

struct Fixture final : AntiAimTargetEffects, AntiAimSideEffects {
    AntiAimTargets targets;
    AntiAimTargetFrame frame{};
    std::array<AntiAimTargetActor, 3> actors{};
    std::vector<I> predictions, lookups;
    std::optional<AntiAimTargetPrediction> predicted;
    std::optional<AntiAimTargetGeometry> model;
    std::vector<AntiAimTargetCapsule> capsules;
    AntiAimTargetData data{2.f, 3.f, 1};
    std::vector<U> scans;
    std::vector<AntiAimTargetRay> rays;
    std::vector<AntiAimTargetScalar> responses;
    std::vector<AntiAimTargetVisibility> traces;
    std::vector<Point> visibility_rays, visibility_starts, hulls, probes;
    float fraction{1.f}, adjustment{};
    int adjust_calls{}, refreshes{}, rotations{}, views{};
    bool missing_data{}, nested{}, tied{};

    Fixture() {
        frame.stamp = 1;
        frame.counter = 100;
        frame.tick_limit = 64;
        frame.age_limit = 16;
        frame.interval = 1.f / 64.f;
        frame.frame_time = frame.interval * .5f;
        frame.view_offset.z = frame.adjusted_eye.z = 46.f;
        frame.view_forward.x = 1.f;
        frame.local_health = 120;
        actors[0] = actor(1, 100.f);
    }

    void update() { targets.refresh(frame, actors, *this); }

    void advance() {
        ++frame.stamp;
        update();
    }

    std::optional<AntiAimTargetPrediction> predict(U, I ticks) override {
        predictions.push_back(ticks);
        return predicted;
    }

    float hull_fraction(U, Point start, Point end, float extent) override {
        CHECK(extent == 8.f);
        hulls.push_back(start);
        hulls.push_back(end);
        return fraction;
    }

    AntiAimTargetVisibility visibility(U, Point from, Point delta) override {
        const auto i = visibility_rays.size();
        visibility_rays.push_back(delta);
        visibility_starts.push_back(from);
        return i < traces.size() ? traces[i] : AntiAimTargetVisibility{};
    }

    std::optional<AntiAimTargetData> parameters(U token) override {
        scans.push_back(token);
        if (missing_data)
            return {};
        return data;
    }

    std::optional<AntiAimTargetGeometry> geometry(U, Point, Point) override { return model; }

    Point intersect(const AntiAimTargetCapsule& query) override {
        capsules.push_back(query);
        return query.start;
    }

    AntiAimTargetScalar scalar(U, const AntiAimTargetRay& ray, const AntiAimTargetData&) override {
        const auto i = rays.size();
        rays.push_back(ray);
        return i < responses.size() ? responses[i] : AntiAimTargetScalar{};
    }

    float adjust(float value, float f8, float f4, U kind) override {
        ++adjust_calls;
        CHECK(f8 == 3.f && f4 == 2.f && kind == rays.back().kind);
        return value + adjustment;
    }

    AntiAimTargetEntity lookup(I index) override {
        lookups.push_back(index);
        return actors.at(static_cast<std::size_t>(index - 1)).entity;
    }

    bool reuse_yaw() override {
        CHECK(false);
        return false;
    }

    void refresh_targets() override {
        ++refreshes;
        update();
    }

    std::optional<Point> target() override { return targets.read(3, *this).position(); }

    Point local_origin() override { return frame.local_origin; }

    bool nested_active() override { return nested; }

    float view_offset_z() override {
        ++views;
        return frame.view_offset.z;
    }

    float hull_fraction(Point from, Point to, float extent) override {
        CHECK(extent == 2.f);
        hulls.push_back(from);
        hulls.push_back(to);
        return fraction;
    }

    bool prepare_probes() override { return true; }

    U contents(Point) override { return 0; }

    AntiAimSideTrace trace(const AntiAimSideProbe& ray) override {
        probes.push_back(ray.from);
        return {tied || ray.slot == 0 ? 0.f : 10.f, ray.from};
    }

    float radians(double y, double x) override {
        ++rotations;
        return static_cast<float>(std::atan2(y, x));
    }
};

void publication() {
    Fixture t;
    t.actors[1] = actor(2, 1.f, 2.f);
    t.actors[2] = actor(3, 5.f);
    t.responses = {{20.f, 31}, {21.f, 0}};
    t.update();
    CHECK(t.targets.fallback.index == 1 && t.targets.primary.index == 3);
    CHECK(t.scans.size() == 2 && t.scans[1] == 103u && t.adjust_calls == 1);
    CHECK(t.targets.last_target == 3 && t.targets.last_counter == 100);
    CHECK(t.targets.cached_stamp == 1 && t.targets.cached_counter == 100);
    CHECK(t.targets.rows[0].rank == 0.f && t.targets.rows[1].rank == 0.f);
    t.update();
    CHECK(t.scans.size() == 2);
    t.actors[2].entity.predicate = false;
    const auto expired = t.targets.read(3, t);
    CHECK(expired.token == 0 && !expired.position() && expired.point.x == 5.f);
    CHECK(t.lookups.size() == 1 && t.lookups[0] == 3);
    t.actors[0].blocked = true;
    t.advance();
    CHECK(t.targets.primary.index == 3 && t.targets.fallback.index == 2);
    t.actors[1].has_record = false;
    t.advance();
    CHECK(t.targets.rows.empty() && t.targets.fallback.index == 2);
    t.targets.primary.index = -1;
    CHECK(t.target()->y == 2.f);
    t.actors[1].has_record = true;
    t.advance();
    t.targets.reset();
    CHECK(t.targets.stamp == 0 && !t.targets.primary.enabled && !t.targets.fallback.enabled);
    CHECK(t.targets.rows.size() == 1 && t.targets.last_target == 3);
    CHECK(t.targets.fallback.index == -1 && !t.target());
    t.actors[1].entity.index = 4;
    bool caught = false;
    try {
        t.advance();
    } catch (const std::out_of_range&) {
        caught = true;
    }
    CHECK(caught && t.targets.stamp == t.frame.stamp);
}

void eligibility() {
    Fixture t;
    auto& a = t.actors[0];
    AntiAimTargetEligibility input{};
    const auto resolve = [&] { resolve_anti_aim_eligibility(a, t.frame, input); };
    t.frame.local_token = 0;
    resolve();
    CHECK(!a.blocked && a.alive);
    t.frame.local_token = a.entity.token;
    input.teammates_are_enemies = 1;
    resolve();
    CHECK(a.blocked);
    t.frame.local_token = 500;
    input.game_type = 6;
    input.survival = {-1, -1};
    resolve();
    CHECK(!a.blocked);
    input.survival = {2, 2};
    resolve();
    CHECK(a.blocked);
    input.survival.candidate = 1;
    resolve();
    CHECK(!a.blocked);
    input.game_type = 0;
    input.active = {3, 3};
    resolve();
    CHECK(!a.blocked);
    input.teammates_are_enemies = 0;
    resolve();
    CHECK(a.blocked);
    input.active = {2, 3};
    input.life_state = 2;
    resolve();
    t.update();
    CHECK(!a.alive && !a.blocked && t.targets.rows.empty());
    a.dormant = true;
    a.remote_origin = Point{200.f, 0.f, 0.f};
    resolve();
    t.advance();
    CHECK(!a.alive && !a.blocked && t.targets.rows.size() == 1);
    input.resource_teams = AntiAimTeamPair{3, 3};
    input.resource_alive = std::uint8_t{0x80};
    resolve();
    t.advance();
    CHECK(a.alive && a.blocked && t.targets.rows.empty());
    input.teammates_are_enemies = -1;
    input.resource_alive = std::uint8_t{0};
    resolve();
    CHECK(!a.alive && !a.blocked);
}

void admission() {
    for (U type = 0; type < 9; ++type) {
        for (bool dormant : {false, true}) {
            Fixture t;
            auto& a = t.actors[0];
            a.dormant = dormant;
            a.has_weapon = !dormant;
            a.weapon_type = type;
            a.remote_origin = Point{200.f, 0.f, 0.f};
            t.update();
            CHECK(t.targets.rows.size() == 1);
            const auto& row = t.targets.rows[0];
            CHECK(row.point.x == (dormant ? 200.f : 100.f));
            CHECK(row.eligible == (type <= 6 && (!dormant || type != 0)));
            CHECK(t.scans.empty() != row.eligible);
        }
    }
    Fixture t;
    t.actors[0].dormant = true;
    t.actors[1] = actor(2, 10.f);
    t.actors[1].alive = false;
    t.actors[2] = actor(3, 12.f);
    t.frame.local_token = 103;
    t.update();
    CHECK(t.targets.rows.empty());
    t.actors[0].dormant = false;
    t.actors[0].duck = .99f;
    t.fraction = .5f;
    t.advance();
    CHECK(t.targets.fallback.point.z == 55.f);
    CHECK(t.hulls[0].z == 46.f && t.hulls[1].z == 64.f);
    t.actors[0].duck = nan_value;
    t.frame.view_forward.x = nan_value;
    t.advance();
    CHECK(t.hulls.size() == 2 && t.targets.rows[0].rank == std::numeric_limits<float>::max());
}

void history() {
    Fixture t;
    std::array<AntiAimTargetHistory, 7> items{};
    const std::array<float, 7> x{0.f, 3.f, 251.f, 4.f, 250.f, -250.f, 8.f};
    for (std::size_t i = 0; i < items.size(); ++i) {
        items[i].origin.x = x[i];
        items[i].stamp = 69;
        items[i].age = 8;
        items[i].eye_z = 46.f;
    }
    t.actors[0].history = items;
    t.actors[1] = actor(2, -2.f);
    t.predicted = AntiAimTargetPrediction{{150.f, 0.f, 0.f}, 20.f};
    t.responses = {{}, {}, {42.f, 31}};
    t.update();
    CHECK(t.predictions[0] == 3 && t.targets.fallback.point.x == 150.f);
    CHECK(t.targets.rows.size() == 3 && t.targets.rows[2].extra);
    CHECK(t.targets.rows[2].point.x == 255.f && t.targets.primary.point.x == 255.f);
    CHECK(t.hulls[0].z == 46.f && t.hulls[0].x == 250.f && t.hulls[1].x == 255.f);
    items[4].stamp = 68;
    t.advance();
    CHECK(t.targets.rows.back().point.x == 9.f);
    items[3].age = 9;
    t.advance();
    CHECK(t.targets.rows.size() == 2);
    items[3].age = 0;
    t.frame.history_gate = 3;
    t.advance();
    CHECK(t.targets.rows.size() == 2);
    t.frame.history_gate = 2;
    t.frame.frame_time = t.frame.interval;
    t.advance();
    CHECK(t.targets.rows.size() == 2);
}

void priority() {
    Fixture t;
    t.actors[1] = actor(2, 0.f, 275.f);
    t.actors[1].special_weapon = true;
    t.actors[1].weapon_type = 8;
    t.traces = {{1.f, true}, {.99f}, {0.f, true, true, true}};
    t.update();
    CHECK(t.targets.fallback.index == 1 && t.targets.primary.index == 2);
    CHECK(t.scans.empty() && t.visibility_rays.size() == 3);
    CHECK(t.visibility_rays[0].y == -275.f && t.visibility_rays[0].z == 0.f);
    CHECK(t.visibility_rays[1].x == 16.f && t.visibility_rays[1].z == -16.f);
    CHECK(t.visibility_rays[2].x == -16.f && t.visibility_rays[2].z == -16.f);

    Fixture p;
    auto& a = p.actors[0];
    a.origin.x = 300.f;
    a.record_time = 3.f * p.frame.interval;
    a.special_weapon = true;
    std::array<AntiAimTargetHistory, 1> items{};
    items[0].velocity.x = 2.f;
    a.history = items;
    p.frame.latency_ms = 31;
    p.frame.tick_base = 8;
    p.traces = {{1.f}};
    p.update();
    CHECK(p.predictions.size() == 1 && !p.targets.primary.enabled);
    items[0].velocity.x = -3.f;
    p.advance();
    CHECK(p.predictions.size() == 2 && !p.targets.primary.enabled);
    items[0].velocity.x = 3.f;
    p.predicted = AntiAimTargetPrediction{{280.f, 0.f, 0.f}, 46.f};
    p.advance();
    CHECK(p.predictions.size() == 4 && p.predictions.back() == 19);
    CHECK(p.visibility_rays.empty());
    p.predicted = AntiAimTargetPrediction{{275.f, 0.f, -1.f}, 47.f};
    p.advance();
    CHECK(p.predictions.size() == 6 && p.targets.primary.enabled);
    CHECK(p.visibility_starts[0].z == 46.f && p.targets.primary.point.z == 45.f);
    p.predicted = AntiAimTargetPrediction{{1200.f, 0.f, 0.f}, 46.f};
    p.advance();
    CHECK(p.predictions.size() == 7 && p.visibility_rays.size() == 1);
}

void regular() {
    Fixture t;
    t.frame.local_prediction = AntiAimTargetPrediction{{301.f, 0.f, 0.f}, 80.f};
    t.update();
    CHECK(t.targets.fallback.enabled && t.rays.empty());
    t.frame.local_prediction->origin.x = 300.f;
    t.frame.suppress_local_cache = true;
    t.model.emplace();
    t.model->count = 12;
    auto& boxes = t.model->hitboxes;
    U kind = 1;
    for (auto& box : boxes) {
        box.kind = kind++;
        box.maximum = {50.f, 1.f, 0.f};
        box.minimum = {50.f, -1.f, 0.f};
    }
    boxes[1].maximum.y = 4.f;
    boxes[2].minimum.y = -9.f;
    boxes[4].minimum.y = -2.f;
    t.responses = {{nan_value}, {0.f}, {.99f, 31}, {10.f, 31}, {10.f}};
    t.data.multiplier = 2;
    t.adjustment = .5f;
    t.advance();
    CHECK(t.targets.primary.enabled && t.targets.cached_stamp == 0 && t.targets.last_counter == 100);
    CHECK(t.rays.size() == 5 && t.adjust_calls == 1);
    CHECK(t.rays[0].to.x == 0.f && t.rays[0].to.z == 52.f && t.rays[0].kind == 1);
    CHECK(t.rays[0].distance == std::sqrt(10036.f) && t.rays[0].direction.x < -.99f);
    CHECK(t.rays[1].to.x == 350.f && t.rays[1].to.y == 4.f && t.rays[1].kind == 2);
    CHECK(t.rays[2].to.y == -9.f && t.rays[2].kind == 3);
    CHECK(t.rays[3].to.y == 1.f && t.rays[3].kind == 4);
    CHECK(t.rays[4].to.y == -2.f && t.rays[4].kind == 5);
    t.targets.reset();
    t.missing_data = true;
    t.advance();
    CHECK(t.rays.size() == 5 && !t.targets.primary.enabled);
    t.frame.local_prediction.reset();
    t.missing_data = false;
    t.responses.push_back({30.f, 31});
    CHECK(!t.targets.qualify(t.frame, t.actors, t, true) && t.rays.size() == 5);
    t.frame.local_prediction.emplace();
    const auto found = t.targets.qualify(t.frame, t.actors, t, true);
    CHECK(found && found->token == 101 && t.rays.size() == 6);
    CHECK(!t.targets.primary.enabled);
    ++t.actors[0].entity.token;
    bool caught = false;
    try {
        t.targets.qualify(t.frame, t.actors, t, true);
    } catch (const std::invalid_argument&) {
        caught = true;
    }
    CHECK(caught);
}

void capsules() {
    Fixture t;
    t.model.emplace();
    auto& box = t.model->hitboxes[0];
    box.radius = 2.f;
    box.maximum.z = 5.f;
    box.minimum.z = 1.f;
    box.bone = {1, 0, 0, 15, 0, 1, 0, 0, 0, 0, 1, 10};
    t.update();
    CHECK(t.capsules.size() == 2 && t.rays.size() == 5);
    auto a = t.capsules.front();
    CHECK(a.maximum.z == 33.f && a.minimum.z == 29.f && a.start.z == 31.f);
    CHECK(a.start.x == 15.f && std::abs(a.start.y - 8.02f) < .001f);
    CHECK(a.delta.y == -a.start.y && a.delta.y == t.capsules.back().start.y);
    CHECK(t.rays[1].to.y == a.start.y && t.rays[2].to.y == a.delta.y);
    CHECK(t.rays[3].to.x == 0.f && t.rays[4].kind == 0);
    t.frame.local_prediction = AntiAimTargetPrediction{{}, 1.f};
    t.model->saved_view_z = 21.f;
    t.advance();
    CHECK(t.capsules.size() == 4 && t.capsules[2].start.z == -5.f);
    box.radius = 0.f;
    t.advance();
    CHECK(t.capsules.size() == 4 && t.rays[11].to.z == 15.f);
}

void script() {
    Fixture t;
    AntiAimTargetMovement m{};
    m.alternate_origin = {15.f, 0.f, 1.f};
    m.velocity.x = 2.f;
    m.forward_move = 1.f;
    CHECK(!anti_aim_script_target(false, m, t) && !t.refreshes);
    t.fraction = .5f;
    auto yaw = anti_aim_script_target(true, m, t);
    CHECK(yaw && std::abs(*yaw + 90.f) < .001f);
    CHECK(t.probes.size() == 11 && t.refreshes == 1 && t.views == 1);
    CHECK(t.hulls[0].x == 15.f && t.hulls[0].z == 47.f && t.hulls[1].z == 51.f);
    CHECK(t.probes[0].z == 49.f);
    yaw = anti_aim_script_target(false, m, t);
    CHECK(yaw && std::abs(*yaw - 180.f) < .001f && t.refreshes == 1);
    t.nested = true;
    t.tied = true;
    m.velocity.x = 2.01f;
    CHECK(!anti_aim_script_target(true, m, t));
    CHECK(t.hulls.back().x == 0.f && t.hulls.back().z == 68.f && t.views == 1);
    m.velocity.x = nan_value;
    m.forward_move = nan_value;
    CHECK(!anti_aim_script_target(true, m, t) && t.hulls.back().x == 15.f);
    ++m.counter;
    CHECK(!anti_aim_script_target(true, m, t) && t.hulls.back().x == 0.f);
    m.counter = 0;
    m.forward_move = 0;
    CHECK(!anti_aim_script_target(true, m, t) && t.hulls.back().x == 0.f);
    t.actors[0].entity = {};
    CHECK(!anti_aim_script_target(true, m, t) && t.hulls.size() == 10);
}

void recent_pose() {
    Fixture t;
    AntiAimRecentPoint p{};
    p.tick_limit = 64;
    p.saved_command = 1;
    p.command = 10;
    p.point.z = 100.f;
    std::array<float, 24> poses{};
    poses.fill(2.f);
    const auto sample = [&] {
        anti_aim_recent_pose(poses, p, t);
        return poses[12];
    };
    CHECK(sample() == .5f && t.rotations == 0);
    p.command = 9;
    CHECK(sample() == 0.f && t.rotations == 0);
    p.point.z = -1.f;
    CHECK(sample() == 1.f);
    p.point = {};
    CHECK(sample() == 1.f);
    p.command = 0xffffffffu;
    p.point = {1.f, 0.f, 1.f};
    CHECK(std::abs(sample() - .25f) < .00001f && t.rotations == 2);
    p.point.z = 0.f;
    p.aim_punch.x = 195.f;
    p.punch_scale = 2.f;
    p.view_punch_pitch = -15.f;
    CHECK(std::abs(sample() - .25f) < .00001f);
    p.punch_scale = nan_value;
    p.view_punch_pitch = -225.f;
    CHECK(sample() == 0.f);
    p.view_punch_pitch = 181.f;
    CHECK(sample() == 0.f);
    p.aim_punch.x = std::numeric_limits<float>::infinity();
    p.punch_scale = 1.f;
    p.view_punch_pitch = 0.f;
    CHECK(sample() == .5f);
    p.view_punch_pitch = nan_value;
    CHECK(sample() == 0.f);
    for (std::size_t i = 0; i < poses.size(); ++i)
        if (i != 12)
            CHECK(poses[i] == 2.f);
}

} // namespace

int main() {
    publication();
    eligibility();
    admission();
    history();
    priority();
    regular();
    capsules();
    script();
    recent_pose();
    std::printf("anti-aim target checks: %d\n", checks);
}
