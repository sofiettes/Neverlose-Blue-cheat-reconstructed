#include "fc/antiaim_sides.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace {
using namespace fc;
using Point = AntiAimPosition;
using Ray = AntiAimSideProbe;
constexpr auto missing = no_anti_aim_side;
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();
int checks{};

void require(bool ok, int line) {
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "failed check at line %d\n", line);
        throw std::runtime_error("anti-aim side test");
    }
}

#define CHECK(expression) require((expression), __LINE__)

bool close(float x, float y) {
    return std::fabs(x - y) < 0.0001f;
}

struct Effects : AntiAimSideEffects {
    bool cached{}, nested{}, ready{true}, fail_angle{};
    float fraction{1.0f};
    Point origin{1, 2, 3};
    std::optional<Point> selected{Point{101, 2, 67}};
    Point bottom{}, top{};
    int refreshes{}, views{}, targets{}, origins{}, angles{}, preparations{};
    std::array<std::uint32_t, 11> blocked{};
    std::array<float, 11> values{};
    std::array<float, 11> ratios{};
    std::vector<Point> samples;
    std::vector<Ray> traces;
    int fail_sample{-1};
    double angle_x{}, angle_y{};

    bool reuse_yaw() override { return cached; }

    void refresh_targets() override { ++refreshes; }

    std::optional<Point> target() override {
        ++targets;
        return selected;
    }

    Point local_origin() override {
        ++origins;
        return origin;
    }

    bool nested_active() override { return nested; }

    float view_offset_z() override {
        ++views;
        return 60.0f;
    }

    float hull_fraction(Point a, Point b, float extent) override {
        CHECK(extent == 2.0f);
        bottom = a;
        top = b;
        return fraction;
    }

    bool prepare_probes() override {
        ++preparations;
        return ready;
    }

    std::uint32_t contents(Point p) override {
        const auto i = samples.size();
        if (static_cast<int>(i) == fail_sample)
            throw i;
        samples.push_back(p);
        return blocked.at(i);
    }

    AntiAimSideTrace trace(const Ray& r) override {
        traces.push_back(r);
        const auto m = ratios.at(r.index);
        return {values.at(r.index),
                {r.from.x + (r.to.x - r.from.x) * m, r.from.y + (r.to.y - r.from.y) * m,
                 r.from.z + (r.to.z - r.from.z) * m}};
    }

    float radians(double y, double x) override {
        ++angles;
        if (fail_angle)
            throw 1;
        angle_y = y;
        angle_x = x;
        return static_cast<float>(std::atan2(y, x));
    }
};

void choices() {
    using S = AntiAimSideScore;
    const auto pick = [](S a, S b, S c, std::uint32_t wanted, std::int32_t limit) {
        std::int32_t maximum = -7;
        CHECK(choose_anti_aim_side({a, b, c}, maximum) == wanted);
        CHECK(maximum == limit);
    };
    pick({1, 1, 1}, {1, 2, 1}, {99, 0, 0}, missing, -7);
    pick({0, 8, 8}, {1, 8, 8}, {0, 0, 0}, 0, 1);
    pick({1, 8, 8}, {0, 8, 8}, {0, 0, 0}, 1, 1);
    pick({1, 4, 4}, {8, 6, 6}, {0, 4, 4}, 2, 8);
    pick({9, 8, 8}, {1, 4, 4}, {3, 5, 5}, missing, 9);
    pick({9, 8, 8}, {1, 3, 3}, {3, 5, 5}, 1, 9);
    pick({6, 0, 0}, {1, 2, 2}, {3, 1, 1}, missing, 6);
    pick({7, 0, 0}, {1, 2, 2}, {3, 1, 1}, 1, 7);
    pick({6, 0, 0}, {1, 3, 3}, {3, 1, 1}, 1, 6);
    pick({0, 4, 2}, {0, 3, 3}, {0, 2, 0}, 2, 0);
    pick({0, 3, 1}, {0, 3, 3}, {0, 3, 0}, 0, 0);
    pick({0, 4, 1}, {0, 3, 3}, {0, 3, 0}, 1, 0);
    pick({INT32_MIN, 0, 0}, {1, 0, 0}, {1, 0, 0}, missing, 1);
}

void target_and_cache() {
    Effects e;
    auto side = 4u;
    float yaw = 17;
    e.cached = true;
    CHECK(anti_aim_freestanding(side, yaw, e));
    yaw = nan_value;
    CHECK(!anti_aim_freestanding(side, yaw, e));
    CHECK(std::isnan(yaw));
    yaw = no_anti_aim_yaw;
    CHECK(!anti_aim_freestanding(side, yaw, e));
    CHECK(side == 4 && e.targets == 0 && e.refreshes == 0);
    e.cached = false;
    e.selected.reset();
    CHECK(!anti_aim_freestanding(side, yaw, e));
    CHECK(e.refreshes == 1 && e.targets == 1 && e.origins == 0 && side == 4);
    CHECK(!anti_aim_target_yaw(yaw, true, e));
    CHECK(yaw == no_anti_aim_yaw && e.origins == 0);
    e.selected = Point{4, 6, 4};
    CHECK(anti_aim_target_yaw(yaw, true, e));
    CHECK(close(yaw, 53.1301f) && e.angle_x == 0.6f && e.angle_y == 0.8f);
    CHECK(anti_aim_target_yaw(yaw, false, e));
    CHECK(close(yaw, -126.8699f) && e.angle_x == -0.6f && e.angle_y == -0.8f);
    CHECK(e.refreshes == 1 && e.angles == 2);
    e.ready = false;
    yaw = -11;
    CHECK(!anti_aim_freestanding(side, yaw, e));
    CHECK(side == missing && yaw == -11 && e.samples.empty());
}

void geometry() {
    auto side = 7u;
    float yaw = 7;
    Effects e;
    e.fraction = 0.5f;
    e.nested = true;
    e.values[1] = 9.9f;
    e.values[5] = 11;
    e.values[2] = 29;
    e.blocked.fill(2);
    CHECK(anti_aim_freestanding(side, yaw, e));
    CHECK(e.views == 0 && e.bottom.z == 49.0f && e.top.z == 71.0f);
    CHECK(e.samples.size() == 11 && e.traces.size() == 11);
    CHECK(side == 0 && close(yaw, 90)); // First five pick 0, final eleven pick 1.
    constexpr int starts[] = {-10, 14, 2, -20, 24, -20, 24, 2, -20, 24, 2};
    constexpr int ends[] = {2, 2, 2, 2, 2, -48, -48, -48, 52, 52, 52};
    constexpr unsigned slots[] = {0, 1, 2, 0, 1, 0, 1, 2, 0, 1, 2};
    for (unsigned i = 0; i < e.traces.size(); ++i) {
        const auto& r = e.traces[i];
        CHECK(r.index == i && r.slot == slots[i]);
        CHECK(r.from.x == 1 && close(r.from.y, static_cast<float>(starts[i])) && r.from.z == 60);
        CHECK(r.to.x == 101 && close(r.to.y, static_cast<float>(ends[i])) && r.to.z == 67);
        const auto delta = static_cast<float>(ends[i] - starts[i]);
        CHECK(close(r.distance, std::sqrt(10049.0f + delta * delta)));
        CHECK(close(r.direction.y, delta / r.distance) && close(r.direction.z, 7 / r.distance));
    }
    Effects blocked;
    blocked.blocked.fill(1);
    blocked.blocked[0] = 0;
    blocked.ratios[0] = 0.5f;
    blocked.fraction = nan_value;
    CHECK(anti_aim_freestanding(side, yaw, blocked));
    CHECK(side == 1 && close(yaw, 90) && blocked.views == 1);
    CHECK(blocked.traces.size() == 3 && blocked.traces[1].index == 5 && blocked.traces[2].index == 8);
    CHECK(close(blocked.samples[5].y, -20) && close(blocked.traces[1].from.y, -8));
    CHECK(blocked.traces[1].from.z == 67);
}

void publication() {
    auto side = 9u;
    float yaw = 23;
    Effects e;
    e.values[0] = 10.1f;
    e.values[1] = 10.9f;
    e.values[3] = nan_value;
    e.values[4] = -9.0f;
    CHECK(!anti_aim_freestanding(side, yaw, e));
    CHECK(side == missing && yaw == 23);
    e = Effects{};
    e.values[0] = 10;
    e.values[6] = 10;
    CHECK(!anti_aim_freestanding(side, yaw, e));
    CHECK(side == 1 && yaw == no_anti_aim_yaw); // Tied final pair retains earlier maximum.
    e = Effects{};
    e.values[1] = 7;
    e.fail_sample = 5;
    try {
        anti_aim_freestanding(side, yaw, e);
        CHECK(false);
    } catch (std::size_t sample) {
        CHECK(sample == 5);
    }
    CHECK(side == 0 && yaw == no_anti_aim_yaw);
    e = Effects{};
    e.values[0] = 7;
    e.fail_angle = true;
    try {
        anti_aim_freestanding(side, yaw, e);
        CHECK(false);
    } catch (int) {
        CHECK(side == 1 && yaw == 0);
    }
    e = Effects{};
    e.values[0] = 1;
    e.values[1] = 3;
    e.selected = Point{1, 2, 67};
    CHECK(anti_aim_freestanding(side, yaw, e));
    CHECK(side == 2 && yaw == 0 && e.angles == 0);
    CHECK(e.traces.at(0).from.y == -10.0f && e.traces.at(2).distance == 0);
    e = Effects{};
    e.values[1] = 10;
    Point out{};
    CHECK(anti_aim_probe_sides(e.origin, *e.selected, out, nullptr, nullptr, e));
    CHECK(close(out.y, -1.0f) && e.angles == 0);
    e = Effects{};
    e.values[1] = 10;
    e.values[5] = 10;
    std::int32_t maximum = -37;
    CHECK(!anti_aim_probe_sides(e.origin, *e.selected, out, &maximum, nullptr, e));
    CHECK(maximum == -37 && close(out.y, -1.0f));
}

// Use the actual 0x4136DF20 source controller and stop at its target gate.
struct Scalar : PointScalarEffects {
    using U = std::uint32_t;
    using C = PointScalarContext;
    using V = PointScalarBits3;
    int calls{};

    U read_word(U object, U offset) override {
        CHECK(object == 3 && (offset == 0xF0 || offset == 0x10C));
        return offset == 0xF0 ? 11 : 0x42C80000u;
    }

    void trace_primary(C& c, V& end, U mask, U filter) override {
        using namespace point_scalar_detail;
        CHECK(filter == 4 && mask == 0x0600400Bu);
        CHECK(word(c, 0) == 1 && word(c, 4) == 2 && word(c, 8) == 3);
        CHECK(word(c, 0x18) == 0x01000001u && word(c, 0x24) == 0x3F7D70A4u);
        CHECK(word(c, 0x28) == 0x41200000 && word(c, 0x70) == 0x3F800000);
        CHECK(word(c, 0x2C) == 0x3F800000 && word(c, 0x38) == 0x3F800000);
        CHECK(std::bit_cast<float>(end[0]) == 101);
        store_vector(c, 0x50, {0x40400000, 0x40800000, 0x40A00000});
        ++calls;
    }

    bool target_gate(C&, V& start, V&, U accumulated, U remaining,
                     const PointScalarTarget& t) override {
        CHECK(calls == 1 && accumulated == 0 && remaining == 0x42C80000);
        CHECK(start[0] == 0x3F800000 && start[1] == 0 && start[2] == 0);
        CHECK(t[0] == 0x41300000 && t[1] == 0 && t[2] == 0 && t[3] == 0xABCDEF01);
        ++calls;
        return true;
    }

    PointScalarBits2 read_pair(U, U) override { throw 1; }

    void trace_without_target(C&, V&, U, U) override { throw 1; }

    int entity_index(U) override { throw 1; }

    int maximum_entity_index() override { throw 1; }

    U pow_return_bits(double, double) override { throw 1; }

    bool environment_matches(PointScalarEnvironment) override { throw 1; }

    U surface_data(int) override { throw 1; }

    bool apply_loss(C&, U) override { throw 1; }

    U bounds_offset() override { throw 1; }

    U origin_offset() override { throw 1; }

    PointScalarTraceBytes trace_actor(const PointScalarActorRay&, U, U) override { throw 1; }

    U factor_return_bits(U, U, U) override { throw 1; }

    U adjust_return_bits(U, U, U, U) override { throw 1; }
};

void connected_scalar() {
    Scalar scalar;
    const Ray ray{{1, 0, 0}, {11, 0, 0}, {1, 0, 0}, 10, 2, 2};
    const auto t = trace_anti_aim_probe(ray, {1, 2, 3, 4, 0xABCDEFFEu}, scalar);
    CHECK(scalar.calls == 2 && t.scalar == 11);
    CHECK(t.end.x == 3 && t.end.y == 4 && t.end.z == 5);
}
} // namespace

int main() {
    choices();
    target_and_cache();
    geometry();
    publication();
    connected_scalar();
    std::printf("anti-aim sides passed %d checks\n", checks);
}
