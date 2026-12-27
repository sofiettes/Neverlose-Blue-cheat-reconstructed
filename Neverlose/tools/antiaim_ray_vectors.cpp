// Standalone target geometry and capsule vectors. The only actor is a fixture token.
#include "fc/antiaim_targets.hpp"
#include "fc/client_capsule_geometry.hpp"

#include <bit>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace {
using namespace fc;
using U = std::uint32_t;
using Point = AntiAimPosition;
using Bone = std::array<float, 12>;
using Bits = PointScalarBits3;

Bits words(Point p) {
    return std::bit_cast<Bits>(p);
}

void print(float x) {
    std::printf(" %u", std::bit_cast<U>(x));
}

void print(Point p) {
    print(p.x);
    print(p.y);
    print(p.z);
}

Point transform(const Bone& m, Point p) {
    // The box controls use axis permutations and translations only.
    const auto row = [&](int i) { return m[i] * p.x + m[i + 1] * p.y + m[i + 2] * p.z + m[i + 3]; };
    return {row(0), row(4), row(8)};
}

struct Effects final : AntiAimTargetEffects {
    AntiAimTargetGeometry model{}; // Count zero visits ID 0 alone.
    Point from{};
    std::array<Bits, 2> samples{};
    unsigned intersections{}, sampled{};

    std::optional<AntiAimTargetData> parameters(U) override { return AntiAimTargetData{}; }

    std::optional<AntiAimTargetGeometry> geometry(U, Point source, Point) override {
        from = source;
        return model;
    }

    Point intersect(const AntiAimTargetCapsule& q) override {
        ++intersections;
        print(q.start);
        print(q.delta);
        print(q.minimum);
        print(q.maximum);
        print(q.radius);
        const auto a = words(q.minimum), b = words(q.maximum);
        ClientCapsuleResult result{};
        result[2] = 0x80;
        result[3] = 0x3F; // Initial fraction 1.
        trace_client_capsule_ordinary(result, words(q.start), words(q.delta),
                                      {a[0], a[1], a[2], b[0], b[1], b[2]}, std::bit_cast<U>(q.radius));
        std::putchar(' ');
        for (auto v : result)
            std::printf("%02X", static_cast<unsigned>(v));
        Bits xyz{};
        std::memcpy(xyz.data(), result.data() + 4, sizeof(xyz));
        return std::bit_cast<Point>(xyz);
    }

    AntiAimTargetScalar scalar(U, const AntiAimTargetRay& ray, const AntiAimTargetData&) override {
        if (ray.kind == 7)
            samples.at(sampled++) = words(ray.to);
        return {};
    }

    std::optional<AntiAimTargetPrediction> predict(U, int) override {
        throw std::logic_error("prediction");
    }

    float hull_fraction(U, Point, Point, float) override { throw std::logic_error("hull"); }

    AntiAimTargetVisibility visibility(U, Point, Point) override {
        throw std::logic_error("visibility");
    }

    float adjust(float, float, float, U) override { throw std::logic_error("adjust"); }

    AntiAimTargetEntity lookup(int) override { throw std::logic_error("lookup"); }
};

void emit(Point from, float lift, const Bone& m, float radius, bool symmetric) {
    Effects fx;
    fx.model.saved_view_z = -lift;
    auto& box = fx.model.hitboxes[0];
    box = {7, {-1, -2, -3}, symmetric ? Point{1, 2, 3} : Point{3.5f, 4, 8}, radius, m};
    std::printf("ray");
    print(from);
    print(lift);
    print(box.minimum);
    print(box.maximum);
    print(radius);
    for (float v : m)
        print(v);
    std::printf(" |");

    std::array<AntiAimTargetActor, 1> actors{};
    actors[0].entity = {1, true, 1};
    AntiAimTargets targets;
    targets.rows.push_back({0, 1, from, 0, false, false, true});
    targets.qualify({}, actors, fx, false);
    if (words(fx.from) != words(from) || fx.intersections != (radius > 0 ? 2u : 0u))
        throw std::logic_error("wrong target geometry calls");
    if (radius <= 0) {
        const auto high = transform(m, box.maximum), low = transform(m, box.minimum);
        // The scalar pass ranks the two endpoints. Check their unranked pair.
        if (fx.sampled != 2 || !((fx.samples[0] == words(high) && fx.samples[1] == words(low)) ||
                                 (fx.samples[0] == words(low) && fx.samples[1] == words(high))))
            throw std::logic_error("box samples");
        std::printf(" box");
        print(high);
        print(low);
    }
    std::putchar('\n');
}
} // namespace

int main() {
    constexpr Bone identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    constexpr Bone quarter{0, -1, 0, 16, 1, 0, 0, -24, 0, 0, 1, 38};
    constexpr Bone tilted{.8f, -.36f, .48f, 32, .6f, .48f, -.64f, -21, 0, .8f, .6f, 4};
    constexpr Point origin{-14, 9, 23};
    for (const auto& m : {identity, quarter, tilted})
        for (float radius : {.25f, 1.f, 4.f})
            for (float lift : {-18.f, 0.f, 2.5f, 18.f}) {
                emit(origin, lift, m, radius, false);
                emit({101.5f, -36, 15}, lift, m, radius, true);
                emit({m[3], m[7], m[11] + 32}, lift, m, radius, true);
            }
    for (const auto& m : {identity, quarter})
        for (float radius : {0.f, -1.f})
            for (float lift : {-18.f, 18.f})
                emit(origin, lift, m, radius, false);
}
