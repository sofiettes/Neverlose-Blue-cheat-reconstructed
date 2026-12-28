#include "auto_throw.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

namespace {
using nl_supertoss::AutoThrowSettings;
using namespace nl_supertoss::auto_throw;
int checks{};
constexpr float invalid = std::numeric_limits<float>::quiet_NaN();

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Auto Throw: %s\n", message);
        std::exit(1);
    }
    ++checks;
}

struct Throw {
    AutoThrowSettings settings{true, 30, 120};
    Input input{{1, 2, HE, -10.f, 179.5f, 1.f, 50.f, -80.f, 10.f, 100},
                Primary, 100, 1000, true};
    Prediction hit{input.aim, 980, 99, 1, 30.f};
    ReleaseGate gate;

    bool evaluate(bool enemy = true) { return gate.Evaluate(settings, input, hit, enemy); }
};

void thresholds() {
    Throw t;
    check(!EnabledFor({}, HE), "default setting enabled");
    check(!EnabledFor(t.settings, 43) && !EnabledFor(t.settings, 45) &&
          !EnabledFor(t.settings, 47), "unsupported grenade enabled");
    check(Qualifies(t.settings, t.hit), "exact HE threshold rejected");
    t.hit.value = 29.99f;
    check(!Qualifies(t.settings, t.hit), "HE below threshold accepted");
    t.hit.value = 100.f;
    t.settings.damage = 100;
    check(Qualifies(t.settings, t.hit), "maximum HE threshold rejected");
    for (int bad : {-1, 0, 101}) {
        t.settings.damage = bad;
        check(!Qualifies(t.settings, t.hit) && EnabledFor(t.settings, Molotov),
              "invalid HE threshold affected fire or enabled HE");
    }
    for (int grenade : {Molotov, Incendiary}) {
        Throw fire;
        fire.input.aim.grenade = fire.hit.aim.grenade = grenade;
        fire.hit.value = 120.f * 120.f + 1.f;
        check(!fire.evaluate(), "fire outside squared radius");
        fire.hit.value = 120.f * 120.f;
        check(fire.evaluate(), "fire at exact radius rejected");
        fire.hit.value = 0.f;
        check(Qualifies(fire.settings, fire.hit), "fire at target rejected");
        fire.settings.radius = 175;
        fire.hit.value = 175.f * 175.f - 1.f;
        check(Qualifies(fire.settings, fire.hit), "fire just within maximum radius rejected");
        fire.hit.value = 175.f * 175.f;
        check(!Qualifies(fire.settings, fire.hit), "no-target distance sentinel accepted");
        fire.hit.value = 1.f;
        for (int bad : {-1, 0, 176}) {
            fire.settings.radius = bad;
            check(!Qualifies(fire.settings, fire.hit) && EnabledFor(fire.settings, HE),
                  "invalid radius affected HE or enabled fire");
        }
    }
}

void freshness() {
    // Each rejection runs before the first successful release.
    Throw t;
    t.hit.time = 0;
    check(!t.evaluate(), "empty time");
    t.hit.time = 1001;
    check(!t.evaluate(), "future time");
    t.hit.time = 909;
    check(!t.evaluate(), "expired time");
    t.hit.time = 910;
    for (int bad : {0, 93, 101}) {
        t.hit.command = bad;
        check(!t.evaluate(), "stale or future prediction command");
    }
    t.hit.command = 94;
    check(t.evaluate(), "inclusive time and command limits rejected");

    Throw aim;
    aim.hit.aim.pitch += 1.01f;
    check(!aim.evaluate(), "stale pitch");
    aim.hit.aim.pitch = aim.input.aim.pitch + 1.f;
    aim.hit.aim.yaw = -179.45f;
    check(!aim.evaluate(), "stale yaw across seam");
    aim.hit.aim.yaw = -179.5f;
    aim.hit.aim.vx += 48.f;
    aim.hit.aim.vy += 1.f;
    check(!aim.evaluate(), "combined horizontal velocity exceeded limit");
    aim.hit.aim.vy -= 1.f;
    aim.hit.aim.vz -= 1.f;
    check(!aim.evaluate(), "vertical speed ignored");
    aim.hit.aim.vz += 1.f;
    check(aim.evaluate(), "48 unit velocity delta and wrapped one-degree yaw rejected");

    Throw stale;
    const auto original = stale.hit.aim;
    stale.hit.aim.player++;
    check(!stale.evaluate(), "another player");
    stale.hit.aim = original;
    stale.hit.aim.weapon++;
    check(!stale.evaluate(), "another weapon");
    stale.hit.aim = original;
    stale.hit.aim.grenade = Molotov;
    check(!stale.evaluate(), "another grenade type");
    stale.hit.aim = original;
    stale.hit.aim.correction--;
    check(!stale.evaluate(), "old correction setting");
    stale.hit.aim = original;
    stale.hit.aim.vz = invalid;
    check(!stale.evaluate(), "invalid velocity");
    stale.hit.aim = original;
    stale.hit.aim.pitch = invalid;
    check(!stale.evaluate(), "invalid pitch");
    stale.hit.aim = original;
    stale.hit.aim.strength = invalid;
    check(!stale.evaluate(), "invalid strength");
}

void release_strength() {
    constexpr unsigned moving = 1u << 3;
    for (float tick : {1.f/64, 1.f/128}) {
        const float step = 1.3f * tick;
        check(ReleaseStrength(.5f, Primary | moving, tick) == .5f + step, "primary ramp");
        check(ReleaseStrength(.5f, Secondary | moving, tick) == .5f - step, "secondary ramp");
        check(ReleaseStrength(.25f, Attacks, tick) == .25f + step, "mixed ramp from below");
        check(ReleaseStrength(.75f, Attacks, tick) == .75f - step, "mixed ramp from above");
        check(ReleaseStrength(.995f, Primary, tick) == 1.f, "primary overshoot");
        check(ReleaseStrength(.005f, Secondary, tick) == 0.f, "secondary overshoot");
        check(ReleaseStrength(.505f, Attacks, tick) == .5f, "mixed overshoot");
        check(ReleaseStrength(.25f, moving, tick) == .25f, "unpressed throw changed strength");
    }
    for (float bad : {invalid, 0.f, -.01f, .1f, std::numeric_limits<float>::infinity()})
        check(ReleaseStrength(.25f, Primary, bad) == .25f, "invalid tick changed strength");
    for (float bad : {invalid, -.01f, 1.01f, std::numeric_limits<float>::infinity()})
        check(std::isnan(ReleaseStrength(bad, Primary, 1.f/64)), "invalid strength authorized a launch");
}

void target_and_power() {
    Throw t;
    check(!t.evaluate(false), "ineligible enemy");
    for (int target : {-1, 0, 65}) {
        t.hit.target = target;
        check(!t.evaluate(), "out-of-range target");
    }
    t.hit.target = 64;
    for (float bad : {-1.f, invalid, std::numeric_limits<float>::infinity()}) {
        t.hit.value = bad;
        check(!t.evaluate(), "malformed predicted value");
    }
    t.hit.value = 30.f;
    check(t.evaluate(), "last valid target slot");
    constexpr unsigned moving = 1u << 3;
    for (unsigned attack : {Primary, Secondary, Attacks}) {
        Throw x;
        x.input.buttons = moving;
        check(!x.evaluate(), "movement alone released a grenade");
        x.input.buttons |= attack;
        const float power = attack == Primary ? 1.f : attack == Secondary ? 0.f : 0.5f;
        const float delta = power == 1.f ? -1.f : 1.f;
        x.input.aim.strength = x.hit.aim.strength = power + delta * 0.05f;
        check(!x.evaluate(), "unsettled throw strength");
        x.input.aim.strength = power;
        x.hit.aim.strength = power + delta * 0.03f;
        check(!x.evaluate(), "stale strength");
        x.hit.aim.strength = power + delta * 0.02f;
        check(x.evaluate() && x.input.buttons == (attack | moving), "settled power or input preservation");
    }
}

void lifetime() {
    for (bool helper : {false, true}) {
        Throw t;
        t.input.excluded = !helper;
        t.settings.helper_override = helper;
        check(!t.evaluate(), "excluded throw released");
        t.input.excluded = t.settings.helper_override = false;
        ++t.input.command;
        check(!t.evaluate(), "partial helper throw became eligible");
        t.input.pin = false;
        check(!t.evaluate(), "missing pin");
        t.input.pin = true;
        check(t.evaluate(), "new pin retained exclusion");
    }
    Throw t;
    check(t.evaluate(), "first release");
    t.hit = {};
    check(t.evaluate(false), "replayed command lost release");
    ++t.input.command;
    check(t.evaluate(false), "release changed before scheduling");
    t.input.scheduled = true;
    check(!t.evaluate(), "scheduled release repeated");
    t.input.scheduled = false;
    check(!t.evaluate(), "new throw inherited release");
    for (int reset = 0; reset < 5; ++reset) {
        Throw x;
        check(x.evaluate(), "reset precondition");
        x.hit = {};
        if (reset == 0) ++x.input.aim.weapon;
        if (reset == 1) ++x.input.aim.player;
        if (reset == 2) --x.input.command;
        if (reset == 3) x.input.pin = false;
        if (reset == 4) x.settings.enabled = false;
        check(!x.evaluate(), "release survived a reset");
        x.input.pin = x.settings.enabled = true;
        check(!x.evaluate(), "old release reappeared after reset");
    }
}
}

int main() {
    thresholds();
    freshness();
    release_strength();
    target_and_power();
    lifetime();
    std::printf("Passed %d Auto Throw checks\n", checks);
}
