#include "fc/resolver_world.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fc;
using V = ResolverHullVector;

int checks;

void check(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
    ++checks;
}

void near(float a, float b, const char* message) {
    check(std::abs(a - b) < 0.000002f, message);
}

constexpr V down{0, 0, -1}, up{0, 0, 1};
constexpr V left{-1, 0, 0}, right{1, 0, 0};
constexpr ResolverWorldPlane floor_sides[] = {{up, 0, 6},     {down, 20, 3},       {left, 20, 1},
                                              {right, 20, 4}, {{0, -1, 0}, 20, 2}, {{0, 1, 0}, 20, 5}};
constexpr ResolverWorldBox floor_box{{-20, -20, -20}, {20, 20, 0}, {1, 2, 3, 4, 5, 6}};
constexpr ResolverWorldBrush convex{1, floor_sides};
constexpr ResolverWorldBrush packed{1, floor_box};

ResolverHullSweep request(V start, V end) {
    return {0x4146B723u, 42, start, end, {-1, -1, 0}, {1, 1, 2}};
}

void floor_contacts(const ResolverWorldBrush& brush) {
    ResolverBrushWorld world({&brush, 1}, {});
    auto hit = world.sweep_virtual14(request({0, 1, 10}, {0, 1, -10}));
    check(!hit.all_solid && !hit.start_solid, "outside flags");
    near(hit.fraction, (10 - 0.03125f) / 20, "entry bias");
    check(hit.normal == up && hit.surface == 6, "upper face");
    near(hit.end[2], 0.03125f, "uncentered result");

    hit = world.sweep_virtual14(request({0, 0, -32}, {0, 0, -12}));
    check(hit.normal == down && hit.surface == 3, "lower face");
    near(hit.end[2], -22.03125f, "leading hull top");
    hit = world.sweep_virtual14(request({0, 0, -6}, {0, 0, -2}));
    check(hit.all_solid && hit.start_solid && hit.fraction == 0, "inside entire sweep");
    check(hit.end == V{0, 0, -6} && hit.surface == 0, "inside reset");
    hit = world.sweep_virtual14(request({0, 0, -6}, {0, 0, 2}));
    check(!hit.all_solid && hit.start_solid && hit.fraction == 1, "can leave brush");
    check(hit.end == V{0, 0, 2}, "escaped origin");
    hit = world.sweep_virtual14(request({0, 0, 0}, {0, 0, 0}));
    check(hit.all_solid && hit.start_solid && hit.fraction == 0, "stationary tangent");
    hit = world.sweep_virtual14(request({0, 0, 0.01f}, {0, 0, 0.01f}));
    check(!hit.start_solid && hit.fraction == 1, "stationary separated");
    hit = world.sweep_virtual14(request({0, 0, 0.01f}, {0, 0, -10}));
    check(!hit.start_solid && hit.fraction == 0, "clamped biased entry");
    hit = world.sweep_virtual14(request({0, 0, 0.01f}, {0, 2, 0.01f}));
    check(hit.fraction == 1 && hit.surface == 0, "parallel miss");
    hit = world.sweep_virtual14(request({-31, 0, -3}, {-11, 0, 7}));
    check(hit.fraction == 1 && !hit.start_solid, "non-overlapping intervals");
}

void order() {
    const ResolverWorldPlane sides[] = {{left, 20, 1}, {down, 20, 3}};
    const ResolverWorldBrush wedge{1, sides};
    ResolverBrushWorld a({&wedge, 1}, {}), b({&packed, 1}, {});
    auto crossing = request({-31, 0, -32}, {-11, 0, -12});
    auto hit = a.sweep_virtual14(crossing);
    check(hit.normal == left && hit.surface == 1, "first side on equal times");
    hit = b.sweep_virtual14(crossing);
    check(hit.normal == down && hit.surface == 3, "packed box prefers Z on tie");

    const ResolverWorldBox wall{{3, -8, -8}, {8, 8, 8}, {7}};
    const ResolverWorldBox inside{{-2, -8, -8}, {5, 8, 8}};
    const ResolverWorldPlane same[] = {{left, -3, 5}};
    const ResolverWorldPlane overlaps[] = {{right, 5, 6}};
    const ResolverWorldBrush brushes[] = {
        {0x80, inside}, {0x10000, wall}, {1, same}, {1, inside}, {1, overlaps}};
    crossing = request({}, {10, 0, 0});
    ResolverBrushWorld first({brushes, 3}, {});
    hit = first.sweep_virtual14(crossing);
    near(hit.fraction, 0.196875f, "masked brush ignored");
    check(hit.surface == 7 && !hit.start_solid, "first brush on tie");
    crossing.mask = 1;
    hit = first.sweep_virtual14(crossing);
    check(hit.surface == 5, "mask intersection");
    crossing.mask = 0x0201400Bu;
    for (auto index : {3, 4}) {
        ResolverWorldBrush pair[] = {brushes[1], brushes[index]};
        ResolverBrushWorld later(pair, {});
        hit = later.sweep_virtual14(crossing);
        check(hit.start_solid && !hit.all_solid && hit.fraction == 1, "exit clears prior hit");
        check(hit.surface == 0 && hit.normal == left, "default surface, retained plane");
        std::swap(pair[0], pair[1]);
        hit = later.sweep_virtual14(crossing);
        check(hit.start_solid && hit.surface == 7, "later hull entry after exit");
    }
}

void slope() {
    const ResolverWorldPlane sides[] = {{{-0.6f, 0, 0.8f}, 0, 2}};
    const ResolverWorldBrush brushes[] = {{1, sides}};
    ResolverBrushWorld world(brushes, {});
    auto hit = world.sweep_virtual14(request({0, 0, 10}, {0, 0, -10}));
    check(hit.normal == sides[0].normal && hit.surface == 2, "slope normal");
    near(hit.fraction, (7.4f - 0.03125f) / 16, "projected extent");
    hit = world.sweep_virtual14(request({0, 0, 0.5f}, {0, 0, 0.5f}));
    check(hit.all_solid, "stationary on slope");
    hit = world.sweep_virtual14(request({0, 0, 1}, {0, 0, 1}));
    check(hit.fraction == 1, "stationary above slope");
}

void entity_order() {
    const ResolverWorldBrush wall{1, ResolverWorldBox{{9, -5, -5}, {11, 5, 5}, {9}}};
    ResolverEntityBox boxes[] = {{{12, 0, 0}, {-1, -1, -1}, {1, 1, 1}, ResolverBoxStudio{1, 12}},
                                 {{7, 0, 0}, {-1, -1, -1}, {1, 1, 1}, ResolverBoxStudio{1, 7}},
                                 {{5, 0, 0}, {-1, -1, -1}, {1, 1, 1}, ResolverBoxStudio{1, 5}},
                                 {{5, 0, 0}, {-1, -1, -1}, {1, 1, 1}, ResolverBoxStudio{1, 6}},
                                 {{4, 0, 0}, {-1, -1, -1}, {1, 1, 1}, ResolverBoxStudio{0x80, 4}},
                                 {{3, 0, 0}, {-1, -1, -1}, {1, 1, 1}, ResolverBoxStudio{1, 3}, false}};
    auto query = request({}, {20, 0, 0});
    ResolverBrushWorld behind({&wall, 1}, {}, {boxes, 1});
    auto hit = behind.sweep_virtual14(query);
    check(hit.surface == 9 && hit.normal == left, "world blocks farther box");
    near(hit.fraction, 7.96875f / 20, "world fraction retained");
    ResolverBrushWorld world({&wall, 1}, {}, boxes);
    hit = world.sweep_virtual14(query);
    check(hit.surface == 5 && hit.normal == left, "nearest box with tie and filters");
    near(hit.fraction, 2.96875f / 20, "rescaled entity fraction");
    near(hit.end[0], 2.96875f, "shortened contact position");
    boxes[5].static_prop = true;
    hit = world.sweep_virtual14(query);
    check(hit.surface == 3, "type zero static prop bypasses filter");
    boxes[5].studio.reset();
    hit = world.sweep_virtual14(query);
    check(hit.surface == 0, "ordinary box has default surface");
    near(hit.end[0], 0.96875f, "local bounds translated by origin");
}

void movement_filter() {
    ResolverEntityBox box{{5, 0, 0}, {-1, -1, -1}, {1, 1, 1}};
    ResolverBrushWorld world({}, {}, {&box, 1}, 84);
    auto query = request({}, {10, 0, 0});
    const auto accepted = [&] { return world.sweep_virtual14(query).fraction < 1; };
    box.token = 42;
    check(!accepted(), "exclude movement actor");
    box.token = 84;
    check(!accepted(), "exclude owner of actor");
    box.token = 45;
    box.owner = 42;
    check(!accepted(), "exclude box owned by actor");
    query.actor = 0;
    check(accepted(), "null pass entity");
    query.actor = 42;
    box.owner = 84;
    check(accepted(), "shared owner alone does not exclude");
    box.has_entity = false;
    check(!accepted(), "missing client entity");
    box.has_entity = true;
    constexpr bool admitted[] = {true,  false, false, false, true,  true,  true,  true,
                                 true,  true,  false, false, false, false, false, true,
                                 false, false, true,  true,  true,  false, true};
    box.collision_group = 0;
    for (bool allowed : admitted) {
        check(accepted() == allowed, "movement group 8 pair");
        ++box.collision_group;
    }
    box.collision_group = 5;
    box.move_type = 7;
    box.translucency_type = 1;
    check(accepted(), "ordinary movement mask admits both modes");
    for (auto bit : {2u, 0x4000u, 0x02000000u}) {
        query.mask = 0x0201400Bu & ~bit;
        check(!accepted(), "standard entity contents gate");
    }
    box.static_prop = true;
    box.collision_group = 11;
    box.token = query.actor;
    check(accepted(), "type zero prop skips simple filter");
    box.studio = ResolverBoxStudio{0x80, 8};
    check(!accepted(), "prop still applies studio contents");
}

void entity_overlap() {
    ResolverEntityBox boxes[] = {{{5, 0, 0}, {-1, -1, -1}, {1, 1, 1}, ResolverBoxStudio{1, 5}},
                                 {{}, {-1, -1, -1}, {1, 1, 1}, ResolverBoxStudio{1, 2}},
                                 {{}, {-4, -4, -4}, {4, 4, 4}, ResolverBoxStudio{1, 4}},
                                 {{}, {-5, -5, -5}, {5, 5, 5}, ResolverBoxStudio{1, 8}}};
    auto query = request({}, {20, 0, 0});
    ResolverBrushWorld leaving({}, {}, {boxes, 2});
    auto hit = leaving.sweep_virtual14(query);
    check(hit.start_solid && !hit.all_solid && hit.fraction == 0, "entity escape fraction");
    check(hit.surface == 2 && hit.end == V{} && hit.normal == V{}, "overlap replaces entry");
    ResolverBrushWorld all({}, {}, boxes);
    hit = all.sweep_virtual14(query);
    check(hit.surface == 8 && !hit.all_solid, "later start-solid replaces earlier");
    hit = all.sweep_virtual14(request({}, {4, 0, 0}));
    check(hit.surface == 4 && hit.all_solid, "first all-solid terminates");
    hit = all.sweep_virtual14(request({}, {}));
    check(hit.surface == 2 && hit.all_solid, "stationary entity overlap");
    ResolverWorldBrush wall{1, ResolverWorldBox{{-1, -8, -8}, {2, 8, 8}}};
    ResolverBrushWorld mixed({&wall, 1}, {}, boxes);
    hit = mixed.sweep_virtual14(query);
    check(hit.start_solid && hit.fraction == 1 && hit.surface == 0, "world escape skips entities");
    wall.shape = ResolverWorldBox{{1.01f, -8, -8}, {2, 8, 8}};
    hit = mixed.sweep_virtual14(query);
    check(hit.all_solid && hit.surface == 2 && hit.fraction == 0, "zero world fraction still clips");
}

void materials() {
    std::array<float, 129> friction{};
    friction[0] = 0.8f;
    friction[127] = 1.2f;
    friction[128] = 1.5f;
    ResolverBrushWorld world({}, friction);
    check(world.friction_virtual10(-1) == 0.8f, "negative index");
    check(world.friction_virtual10(-4096) == 0.8f, "sign extended F000");
    check(world.friction_virtual10(127) == 1.2f, "raw friction");
    check(world.friction_virtual10(128) == 0.8f, "surface index cap");
    ResolverBrushWorld sparse({}, {friction.data(), 3});
    check(sparse.friction_virtual10(3) == 0.8f, "absent record");
    auto query = request({}, {10, 0, 0});
    query.mins = query.maxs = {};
    bool rejected = false;
    try {
        world.sweep_virtual14(query);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    check(rejected, "point ray requires separate clipping");
}
} // namespace

int main() {
    try {
        floor_contacts(convex);
        floor_contacts(packed);
        order();
        slope();
        entity_order();
        movement_filter();
        entity_overlap();
        materials();
        std::printf("resolver world: %d checks passed\n", checks);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "resolver world after %d checks: %s\n", checks, e.what());
        return 1;
    }
}
