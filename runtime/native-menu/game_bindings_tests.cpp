#include "game_bindings.hpp"
#include <array>
#include <cstring>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using namespace nl_supertoss;
int checks{};
void check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
struct Fixture {
    std::array<unsigned char, 0x200> player{}, other{}, weapon{}, info{};
    RecvProp player_props[5]{}, combat_props[1]{}, item_props[1]{}, inner_props[1]{}, grenade_props[3]{};
    RecvProp entity_props[2]{}, cs_props[2]{};
    RecvTable player_table{}, combat_table{}, item_table{}, inner_table{}, grenade_table{};
    RecvTable entity_table{}, cs_table{};
    ClientClass classes[6]{};
    std::vector<std::pair<uintptr_t, size_t>> ranges;
    fc::ThrowAngles camera{4, 17, 0};
    bool third{}, camera_available{true}, third_available{true}, read_available{true};
    bool weapon_available{true}, info_available{true};
    bool throw_time_available{true};
    int local_index{1};
    int other_index{2};
    const void* unreadable{};
    int camera_writes{}, camera_reads{}, third_reads{};

    template<class T> void add(const T& value) {
        ranges.emplace_back(reinterpret_cast<uintptr_t>(&value), sizeof(value));
    }
    void text(const char* value) {
        ranges.emplace_back(reinterpret_cast<uintptr_t>(value), std::strlen(value) + 1);
    }
    template<class T, size_t N> static void store(std::array<unsigned char, N>& buffer, size_t offset, const T& value) {
        std::memcpy(buffer.data() + offset, &value, sizeof(value));
    }
    static void prop(RecvProp& value, const char* name, int offset) {
        value.name = name;
        value.offset = offset;
    }
    static void table(RecvTable& value, const char* name, RecvProp* props, int count) {
        value.name = name;
        value.properties = props;
        value.count = count;
    }
    Fixture() {
        prop(player_props[0], "m_lifeState", 8);
        prop(player_props[1], "m_iHealth", 12);
        prop(player_props[2], "m_vecVelocity[0]", 0x60);
        prop(player_props[3], "m_fFlags", 0x70);
        prop(combat_props[0], "m_hActiveWeapon", 0x18);
        prop(item_props[0], "m_Item", 0x20);
        item_props[0].type = 6;
        item_props[0].table = &inner_table;
        prop(inner_props[0], "m_iItemDefinitionIndex", 6);
        prop(grenade_props[0], "m_flThrowStrength", 0x34);
        prop(grenade_props[1], "m_fThrowTime", 0x38);
        prop(grenade_props[2], "m_bPinPulled", 0x3C);
        prop(entity_props[0], "m_iTeamNum", 0x20);
        prop(entity_props[1], "m_flSimulationTime", 0x6C);
        prop(cs_props[0], "m_bGunGameImmunity", 0x24);
        prop(cs_props[1], "m_vecOrigin", 0x50);
        table(player_table, "DT_BasePlayer", player_props, 4);
        table(combat_table, "DT_BaseCombatCharacter", combat_props, 1);
        table(item_table, "DT_BaseAttributableItem", item_props, 1);
        table(inner_table, "DT_Item", inner_props, 1);
        table(grenade_table, "DT_BaseCSGrenade", grenade_props, 3);
        table(entity_table, "DT_BaseEntity", entity_props, 2);
        table(cs_table, "DT_CSPlayer", cs_props, 2);
        classes[0].table = &player_table;
        classes[1].table = &combat_table;
        classes[2].table = &item_table;
        classes[3].table = &grenade_table;
        classes[4].table = &entity_table;
        classes[5].table = &cs_table;
        for (size_t i = 0; i + 1 < std::size(classes); ++i) classes[i].next = &classes[i + 1];
        add(player); add(other); add(weapon); add(info); add(player_props); add(combat_props);
        add(item_props); add(inner_props); add(grenade_props); add(classes);
        add(entity_props); add(cs_props);
        for (auto* value : {&player_table, &combat_table, &item_table, &inner_table, &grenade_table,
                            &entity_table, &cs_table}) {
            add(*value); text(value->name);
            for (int i = 0; i < value->count; ++i) text(value->properties[i].name);
        }
        store(player, 8, uint8_t{0});
        store(player, 12, 100);
        store(player, 0x18, uint32_t{0xABC123});
        store(player, 0x1C, uint8_t{2});
        store(player, 0x20, 2);
        store(other, 12, 100);
        store(other, 0x20, 3);
        store(player, 0x40, fc::StraightThrowInput::Velocity{15, 140, -3});
        store(weapon, 0x26, uint16_t{45});
        store(weapon, 0x34, 0.6f);
        store(info, 0xC8, 9);
        store(info, 0x114, 690.0f);
    }
    GameRuntime runtime() {
        GameRuntime result{};
        result.context = this;
        result.classes = [](void* self) -> const ClientClass* { return static_cast<Fixture*>(self)->classes; };
        result.local_player = [](void* self) { return static_cast<Fixture*>(self)->local_index; };
        result.entity_by_index = [](void* self, int index) -> const void* {
            auto& fixture = *static_cast<Fixture*>(self);
            if (index == 1) return fixture.player.data();
            return index == fixture.other_index ? fixture.other.data() : nullptr;
        };
        result.entity_by_handle = [](void* self, uint32_t handle) -> const void* {
            auto& fixture = *static_cast<Fixture*>(self);
            return handle == 0xABC123 && fixture.weapon_available ? fixture.weapon.data() : nullptr;
        };
        result.weapon_info = [](void* self, unsigned int definition) -> const void* {
            auto& fixture = *static_cast<Fixture*>(self);
            return definition == 45 && fixture.info_available ? fixture.info.data() : nullptr;
        };
        result.read = [](void* self, const void* source, void* output, size_t size) {
            auto& fixture = *static_cast<Fixture*>(self);
            if (!fixture.read_available || source == fixture.unreadable) return false;
            if (!fixture.throw_time_available && source == fixture.weapon.data() + 0x38) return false;
            const auto address = reinterpret_cast<uintptr_t>(source);
            for (const auto& range : fixture.ranges) {
                if (address >= range.first && address - range.first <= range.second &&
                    size <= range.second - (address - range.first)) {
                    std::memcpy(output, source, size);
                    return true;
                }
            }
            return false;
        };
        result.get_camera = [](void* self, fc::ThrowAngles& output) {
            auto& fixture = *static_cast<Fixture*>(self);
            ++fixture.camera_reads;
            output = fixture.camera;
            return fixture.camera_available;
        };
        result.set_camera = [](void* self, const fc::ThrowAngles& value) {
            auto& fixture = *static_cast<Fixture*>(self);
            if (!fixture.camera_available) return false;
            fixture.camera = value;
            ++fixture.camera_writes;
            return true;
        };
        result.third_person = [](void* self, bool& output) {
            auto& fixture = *static_cast<Fixture*>(self);
            ++fixture.third_reads;
            output = fixture.third;
            return fixture.third_available;
        };
        return result;
    }
    static EntityLayout layout() { return {{0x1C}, {0x40}}; }
};

void snapshots() {
    Fixture fixture;
    GameBindings bindings;
    check(bindings.Initialize(fixture.runtime(), Fixture::layout()), "valid source metadata did not initialize");
    const fc::ThrowAngles command{12, -38, 0};
    const fc::ThrowMovement movement{140, -70};
    auto sample = [&] { return bindings.Read(command, movement); };
    auto snapshot = sample();
    check(snapshot && snapshot->input.alive && !snapshot->input.noclip && snapshot->input.holding_grenade,
          "valid grenade snapshot missing");
    check(snapshot->input.command == command && snapshot->input.movement == movement &&
          snapshot->input.camera == fixture.camera, "command or camera sample changed");
    check(snapshot->input.throw_velocity == 690 && snapshot->input.strength == 0.6f &&
          snapshot->input.velocity.y == 140, "snapshot substituted weapon or movement constants");
    check(fixture.camera_writes == 0, "snapshot acquisition changed the camera");
    check(snapshot->player_id == reinterpret_cast<uintptr_t>(fixture.player.data()) &&
          snapshot->weapon_id == 0xABC123, "snapshot identity omitted handle serial");
    check(snapshot->airborne, "airborne flag missing from preview snapshot");
    fixture.unreadable = fixture.player.data() + 0x70;
    check(!sample().value().airborne, "unknown ground state enabled air smoothing");
    fixture.unreadable = nullptr;
    Fixture::store(fixture.player, 0x70, 1u);
    check(!sample().value().airborne, "grounded preview marked airborne");
    fixture.third = true;
    check(sample()->input.third_person, "third-person getter ignored");
    Fixture::store(fixture.player, 0x1C, uint8_t{8});
    check(sample()->input.noclip && !sample()->input.holding_grenade, "noclip eligibility incorrect");
    Fixture::store(fixture.player, 0x1C, uint8_t{2});
    Fixture::store(fixture.player, 8, uint8_t{1});
    check(!sample()->input.alive && !sample()->input.holding_grenade, "dead player retained grenade state");
    Fixture::store(fixture.player, 8, uint8_t{0});
    fixture.weapon_available = false;
    check(sample() && !sample()->input.holding_grenade && !sample()->weapon_id, "stale weapon handle used");
    fixture.weapon_available = true;
    Fixture::store(fixture.info, 0xC8, 1);
    check(sample() && !sample()->input.holding_grenade, "non-grenade weapon accepted");
    Fixture::store(fixture.info, 0xC8, 9);
    fixture.info_available = false;
    check(!sample(), "missing weapon information silently replaced");
    fixture.info_available = true;
    Fixture::store(fixture.info, 0x114, std::numeric_limits<float>::quiet_NaN());
    check(!sample(), "invalid throw velocity accepted");
    Fixture::store(fixture.info, 0x114, 690.0f);
    fixture.third_available = false;
    check(!sample(), "missing third-person state inferred");
    fixture.third_available = true;
    fixture.local_index = 0;
    check(!sample(), "disconnected player sampled");
    fixture.local_index = 1;
    fixture.read_available = false;
    check(!sample(), "unreadable entity memory accepted");
    fixture.read_available = true;
    check(sample().has_value(), "valid sample did not recover");
    const fc::ThrowAngles target{2, 44, 0};
    check(bindings.SetCamera(target) && fixture.camera == target && fixture.camera_writes == 1,
          "camera setter not forwarded");
    check(!bindings.SetCamera({std::numeric_limits<float>::infinity(), 0, 0}) && fixture.camera_writes == 1,
          "nonfinite camera written");
    bindings.Reset();
    check(!bindings.Ready() && !sample() && !bindings.SetCamera(target), "reset retained live source binding");
}

void throw_timing() {
    Fixture fixture;
    GameBindings bindings;
    const char* reason{};
    check(bindings.Initialize(fixture.runtime(), Fixture::layout(), &reason), "throw timing metadata missing");
    auto sample = [&] { return bindings.Read({}, {}, &reason, true); };
    auto expect = [&](float time, const char* message) {
        Fixture::store(fixture.weapon, 0x38, time);
        const auto snapshot = sample();
        check(snapshot && snapshot->input.holding_grenade && snapshot->throw_time == time && !reason, message);
    };
    expect(0.0f, "idle grenade lost prediction input");
    Fixture::store(fixture.weapon, 0x34, 0.0f);
    expect(0.0f, "primed underhand grenade scheduled a throw");
    expect(10.1f, "scheduled grenade time was not sampled");
    expect(0.0f, "completed throw retained a stale timer");
    for (float invalid : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        Fixture::store(fixture.weapon, 0x38, invalid);
        check(!sample() && reason && std::strstr(reason, "throw time"), "invalid grenade timer accepted");
    }
    Fixture::store(fixture.weapon, 0x38, 12.5f);
    fixture.throw_time_available = false;
    check(!sample() && reason && std::strstr(reason, "throw time"), "unreadable grenade timer accepted");
    Fixture::store(fixture.info, 0xC8, 1);
    const auto other = sample();
    check(other && !other->input.holding_grenade && other->throw_time == 0 && !reason,
          "non-grenade depended on grenade timing");
    Fixture::store(fixture.info, 0xC8, 9);
    fixture.throw_time_available = true;
    expect(12.5f, "grenade timer did not recover");
    check(!fixture.camera_reads && !fixture.third_reads && !fixture.camera_writes,
          "timer sampling accessed camera state");
}

void optional_grenade_fields() {
    Fixture fixture;
    GameBindings bindings;
    const char* reason{};
    auto initialize = [&] { return bindings.Initialize(fixture.runtime(), Fixture::layout(), &reason); };
    auto expect = [&](bool pulled) {
        const auto snapshot = bindings.Read({}, {}, &reason, true);
        check(snapshot && snapshot->input.holding_grenade && snapshot->grenade_id == 45 &&
              snapshot->pin_pulled == pulled && !reason, "optional pin read disrupted grenade prediction");
    };
    check(initialize(), "could not initialize pin sample");
    expect(false);
    Fixture::store(fixture.weapon, 0x3C, uint8_t{1});
    expect(true);
    fixture.unreadable = fixture.weapon.data() + 0x3C;
    expect(false);
    fixture.unreadable = nullptr;
    Fixture::store(fixture.weapon, 0x3C, uint8_t{2});
    expect(false);
    Fixture::store(fixture.weapon, 0x3C, uint8_t{1});
    Fixture::store(fixture.info, 0xC8, 1);
    const auto other = bindings.Read({}, {}, &reason, true);
    check(other && !other->input.holding_grenade && !other->grenade_id && !other->pin_pulled,
          "non-grenade retained grenade details");
    Fixture::store(fixture.info, 0xC8, 9);
    fixture.grenade_table.count = 2;
    check(initialize(), "missing pin field prevented initialization");
    expect(false);
}

void enemy_eligibility() {
    Fixture fixture;
    GameBindings bindings;
    const auto self = reinterpret_cast<uintptr_t>(fixture.player.data());
    auto initialize = [&] { return bindings.Initialize(fixture.runtime(), Fixture::layout()); };
    auto enemy = [&] { return bindings.Enemy(self, fixture.other_index); };
    check(!enemy() && initialize() && enemy(), "live opponent eligibility failed");
    check(!bindings.Enemy(0, 2) && !bindings.Enemy(self + 1, 2) &&
          !bindings.Enemy(self, 1) && !bindings.Enemy(self, 3), "stale player or self accepted");
    for (int invalid : {-1, 0, 65}) {
        fixture.other_index = invalid;
        check(!enemy(), "out-of-range opponent accepted");
    }
    fixture.other_index = 64;
    check(enemy(), "last valid slot rejected");
    fixture.local_index = 0;
    check(!enemy(), "missing local player accepted");
    fixture.local_index = 1;
    for (int team : {0, 1, 2, 4}) {
        Fixture::store(fixture.other, 0x20, team);
        check(!enemy(), "invalid or friendly team accepted");
    }
    Fixture::store(fixture.other, 0x20, 2);
    Fixture::store(fixture.player, 0x20, 1);
    check(!enemy(), "spectator had an opponent");
    Fixture::store(fixture.player, 0x20, 3);
    check(enemy(), "reverse team pairing ignored");
    for (auto* subject : {&fixture.player, &fixture.other}) {
        Fixture::store(*subject, 8, uint8_t{1});
        check(!enemy(), "invalid life state accepted");
        Fixture::store(*subject, 8, uint8_t{0});
        Fixture::store(*subject, 12, 0);
        check(!enemy(), "zero health accepted");
        Fixture::store(*subject, 12, 100);
        for (int offset : {8, 12, 0x20}) {
            fixture.unreadable = subject->data() + offset;
            check(!enemy(), "unreadable player field accepted");
        }
        fixture.unreadable = nullptr;
    }
    fixture.unreadable = fixture.other.data() + 0x24;
    check(!enemy(), "unreadable immunity accepted");
    fixture.unreadable = nullptr;
    Fixture::store(fixture.other, 0x24, uint8_t{1});
    check(!enemy(), "immune opponent accepted");
    fixture.cs_table.count = 0;
    check(initialize() && enemy(), "absent optional immunity blocked a live opponent");
    fixture.entity_table.count = 0;
    check(initialize() && !enemy(), "missing teams must disable opponent selection only");
    const auto sample = bindings.Read({}, {}, nullptr, true);
    check(sample && sample->input.holding_grenade && !fixture.camera_reads && !fixture.third_reads &&
          !fixture.camera_writes, "opponent checks interfered with the ordinary command snapshot");
}

void player_motion() {
    Fixture f;
    GameBindings bindings;
    const auto self = reinterpret_cast<uintptr_t>(f.player.data());
    const auto opponent = reinterpret_cast<uintptr_t>(f.other.data());
    const auto initialize = [&] { return bindings.Initialize(f.runtime(), Fixture::layout()); };
    using Vector = std::array<float, 3>;
    Fixture::store(f.player, 0x50, Vector{5, 6, -7});
    Fixture::store(f.player, 0x60, Vector{10, 11, 12});
    Fixture::store(f.player, 0x6C, 41.5f);
    Fixture::store(f.player, 0x70, uint32_t{5});
    Fixture::store(f.other, 0x50, Vector{100, 200, 300});
    Fixture::store(f.other, 0x60, Vector{1, -2, 3});
    Fixture::store(f.other, 0x6C, 41.25f);
    Fixture::store(f.other, 0x70, uint32_t{2});
    PlayerMotion out;
    const auto sample = [&](int slot = 2) { return bindings.Motion(self, slot, out); };
    check(!sample() && initialize(), "motion read did not respect initialization");
    check(sample(0) && out.identity == self && out.x == 5 && out.y == 6 && out.z == -7 &&
          out.velocity_valid && out.vx == 10 && out.vy == 11 && out.vz == 12 &&
          out.time_valid && out.simulation_time == 41.5f && out.ground_known && out.grounded,
          "local motion did not use the received vector and flags");
    check(sample() && out.identity == opponent && out.x == 100 && out.y == 200 && out.z == 300 &&
          out.velocity_valid && out.vx == 1 && out.vy == -2 && out.vz == 3 &&
          out.time_valid && out.simulation_time == 41.25f && out.ground_known && !out.grounded,
          "opponent motion did not use the selected entity");
    check(!bindings.Motion(self + 1, 0, out) && !out.identity && !out.velocity_valid && !out.time_valid &&
          !out.ground_known && !out.x && !out.vx, "stale local pointer retained a previous sample");
    check(!bindings.Motion(self + 1, 2, out) && !sample(-1) && !sample(1) && !sample(3) && !sample(65),
          "motion accepted a stale owner, self, empty slot or invalid index");
    Fixture::store(f.other, 0x20, 2);
    check(!sample(), "friendly motion was exposed");
    Fixture::store(f.other, 0x20, 3);
    Fixture::store(f.other, 0x24, uint8_t{1});
    check(!sample(), "immune motion was exposed");
    Fixture::store(f.other, 0x24, uint8_t{0});
    Fixture::store(f.other, 12, 0);
    check(!sample(), "dead player motion was exposed");
    Fixture::store(f.other, 12, 100);
    f.unreadable = f.other.data() + 0x60;
    check(sample() && !out.velocity_valid && !out.vx && out.time_valid, "velocity read was mandatory");
    f.unreadable = f.other.data() + 0x6C;
    check(sample() && !out.time_valid && !out.simulation_time && out.velocity_valid, "time read was mandatory");
    f.unreadable = f.other.data() + 0x70;
    check(sample() && !out.ground_known && !out.grounded, "missing flags inferred ground contact");
    f.unreadable = f.other.data() + 0x50;
    check(!sample() && !out.identity, "missing origin accepted");
    f.unreadable = nullptr;
    Fixture::store(f.other, 0x64, std::numeric_limits<float>::quiet_NaN());
    Fixture::store(f.other, 0x6C, std::numeric_limits<float>::infinity());
    check(sample() && !out.velocity_valid && !out.time_valid && !out.vy && !out.simulation_time,
          "nonfinite optional motion entered the output");
    Fixture::store(f.other, 0x58, std::numeric_limits<float>::infinity());
    check(!sample(), "nonfinite origin accepted");
    check(!f.camera_reads && !f.camera_writes && !f.third_reads, "motion sample accessed camera state");
}

void motion_metadata() {
    Fixture f;
    GameBindings bindings;
    const auto self = reinterpret_cast<uintptr_t>(f.player.data());
    const auto initialize = [&] { return bindings.Initialize(f.runtime(), Fixture::layout()); };
    PlayerMotion out;
    const auto sample = [&] { return bindings.Motion(self, 2, out); };
    f.player_props[2].name = "m_vecVelocity";
    f.text(f.player_props[2].name);
    Fixture::store(f.other, 0x60, 39.f);
    f.player_props[4] = f.cs_props[1];
    f.player_table.count = 5;
    f.cs_table.count = 1;
    check(initialize() && sample() && out.velocity_valid && out.vx == 39,
          "base player origin or vector velocity alias was missed");
    f.entity_props[1] = f.cs_props[1];
    f.player_props[4] = f.entity_props[0];
    f.entity_props[0].name = nullptr;
    check(initialize() && sample() && !out.time_valid, "base entity origin or inherited team was missed");
    f.entity_props[0] = f.player_props[4];
    check(initialize() && sample(), "identical team aliases were rejected");
    f.player_props[4].offset += 4;
    check(initialize() && !sample() && !bindings.Enemy(self, 2), "ambiguous team field was accepted");
    f.player_table.count = 2;
    check(initialize() && sample() && !out.velocity_valid && !out.time_valid && !out.ground_known,
          "optional motion metadata blocked a usable origin");
    f.entity_table.count = 1;
    check(initialize() && !sample() && !bindings.Motion(self, 0, out) && bindings.Enemy(self, 2) &&
          bindings.Read({}, {}, nullptr, true).has_value(), "missing origin affected ordinary snapshots");
}

void metadata_failures() {
    Fixture fixture;
    GameBindings bindings;
    auto runtime = fixture.runtime();
    runtime.third_person = nullptr;
    check(!bindings.Initialize(runtime, Fixture::layout()), "missing getter initialized");
    check(!bindings.Initialize(fixture.runtime(), {}), "unverified entity layout initialized");
    fixture.grenade_table.name = "DT_Missing";
    fixture.text(fixture.grenade_table.name);
    check(!bindings.Initialize(fixture.runtime(), Fixture::layout()), "missing named receive table accepted");
    fixture.grenade_table.name = "DT_BaseCSGrenade";
    fixture.text(fixture.grenade_table.name);
    fixture.item_props[0].table = &fixture.item_table;
    check(!bindings.Initialize(fixture.runtime(), Fixture::layout()), "cyclic metadata initialized");
    fixture.item_props[0].table = &fixture.inner_table;
    fixture.player_table.count = 5000;
    check(!bindings.Initialize(fixture.runtime(), Fixture::layout()), "unbounded property count accepted");
    fixture.player_table.count = 2;
    check(bindings.Initialize(fixture.runtime(), Fixture::layout()), "initialization did not recover");
}

void diagnostics_and_command_reads() {
    Fixture fixture;
    GameBindings bindings;
    const fc::ThrowAngles command{12, -38, 0};
    const fc::ThrowMovement movement{140, -70};
    const char* reason = "stale";
    auto mentions = [&](const char* text) { return reason && std::strstr(reason, text); };
    auto sample = [&](bool command_only = false) { return bindings.Read(command, movement, &reason, command_only); };
    check(!sample(true) && mentions("initialized"), "missing bindings were not diagnosed");
    auto runtime = fixture.runtime();
    runtime.get_camera = nullptr;
    check(!bindings.Initialize(runtime, Fixture::layout(), &reason) && mentions("camera"),
          "command mode weakened initialization");
    check(bindings.Initialize(fixture.runtime(), Fixture::layout(), &reason) && !reason,
          "successful initialization retained a failure");
    fixture.third = true;
    fixture.camera_available = fixture.third_available = false;
    check(!sample() && mentions("camera angles"), "missing camera was not diagnosed");
    const auto command_sample = sample(true);
    check(command_sample && command_sample->input.holding_grenade && command_sample->input.camera == command &&
          !command_sample->input.third_person && command_sample->input.movement == movement && !reason,
          "command-only sample depends on presentation");
    check(fixture.camera_reads == 1 && fixture.third_reads == 0 && !fixture.camera_writes,
          "command-only sample touched the camera");
    fixture.camera_available = true;
    check(!sample() && mentions("third-person"), "missing third-person state was not diagnosed");
    check(sample(true).has_value() && !reason && fixture.camera_reads == 2 && fixture.third_reads == 1,
          "command-only sample attempted a view read");
    fixture.third_available = true;
    const auto complete = sample();
    check(complete && complete->input.camera == fixture.camera && complete->input.third_person && !reason,
          "full sample failed to recover after command-only reads");
    fixture.info_available = false;
    check(!sample(true) && mentions("weapon information"), "missing weapon data was not diagnosed");
    fixture.info_available = true;
    Fixture::store(fixture.info, 0x114, 0.0f);
    check(!sample(true) && mentions("throw velocity"), "invalid grenade speed was not diagnosed");
    Fixture::store(fixture.info, 0x114, 690.0f);
    Fixture::store(fixture.weapon, 0x34, std::numeric_limits<float>::quiet_NaN());
    check(!sample() && mentions("throw strength"), "invalid strength was not diagnosed");
    fixture.weapon_available = false;
    check(sample().has_value() && !reason, "inactive snapshot retained an unrelated failure");
    fixture.local_index = 0;
    check(!sample(true) && mentions("local player index"), "missing player was not diagnosed");
    fixture.local_index = 1;
    check(!bindings.Read({0, std::numeric_limits<float>::infinity(), 0}, movement, &reason, true) &&
          mentions("command angles"), "command-only mode accepted invalid angles");
}

void metadata_diagnostics() {
    Fixture fixture;
    GameBindings bindings;
    const char* reason{};
    auto initialize = [&] { return bindings.Initialize(fixture.runtime(), Fixture::layout(), &reason); };
    auto unresolved = [&](const char* name) {
        return !initialize() && !bindings.Ready() && reason && std::strstr(reason, name);
    };
    for (auto* property : {&fixture.player_props[0], &fixture.player_props[1], &fixture.combat_props[0],
                           &fixture.inner_props[0], &fixture.grenade_props[0], &fixture.grenade_props[1]}) {
        const char* name = property->name;
        property->name = nullptr;
        check(unresolved(name), "failed property was not identified");
        property->name = name;
    }
    ClientClass empty{};
    fixture.add(empty);
    empty.next = &fixture.classes[1];
    fixture.classes[0].next = &empty;
    check(initialize() && !reason, "entry without a receive table hid later classes");

    // Both branches contain the item definition. Conflicting nested matches
    // must not disappear as an apparent miss while the sibling is accepted.
    RecvProp nested[]{fixture.inner_props[0], fixture.inner_props[0]};
    nested[1].offset += 2;
    RecvProp item[]{fixture.item_props[0], fixture.inner_props[0]};
    item[1].offset += fixture.item_props[0].offset;
    fixture.add(nested);
    fixture.add(item);
    fixture.inner_table.properties = nested;
    fixture.inner_table.count = 2;
    fixture.item_table.properties = item;
    fixture.item_table.count = 2;
    check(unresolved("m_iItemDefinitionIndex"), "ambiguous nested field silently fell back to its sibling");
    nested[1].offset = nested[0].offset;
    check(initialize() && !reason, "aliases for a single field prevented recovery");
    const auto snapshot = bindings.Read({}, {}, &reason, true);
    check(snapshot && snapshot->input.holding_grenade && !reason, "nested field displacement was lost");
}
}

int main() {
    try {
        snapshots(); throw_timing(); optional_grenade_fields(); enemy_eligibility();
        player_motion(); motion_metadata();
        metadata_failures(); diagnostics_and_command_reads(); metadata_diagnostics();
        std::cout << "Passed " << checks << " source snapshot checks\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
