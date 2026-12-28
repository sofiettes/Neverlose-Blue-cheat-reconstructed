#include "game_bindings.hpp"
#include <array>
#include <cmath>
#include <limits>

namespace nl_supertoss {
static_assert(sizeof(void*) == 4, "Receive metadata requires the x86 client ABI");
static_assert(sizeof(RecvProp) == 0x3C && offsetof(RecvProp, table) == 0x28);
static_assert(offsetof(RecvProp, offset) == 0x2C);
static_assert(offsetof(RecvTable, name) == 0x0C && sizeof(RecvTable) == 0x14);
static_assert(offsetof(ClientClass, table) == 0x0C && offsetof(ClientClass, next) == 0x10);

namespace {
bool finite(fc::ThrowAngles value) {
    return std::isfinite(value.pitch) && std::isfinite(value.yaw) && std::isfinite(value.roll);
}
const void* at(const void* object, size_t offset) {
    const auto address = reinterpret_cast<uintptr_t>(object);
    if (!object || offset > std::numeric_limits<uintptr_t>::max() - address) return nullptr;
    return reinterpret_cast<const void*>(address + offset);
}
}

bool GameBindings::Copy(const void* source, void* output, size_t size) const {
    return source && runtime_.read && runtime_.read(runtime_.context, source, output, size);
}

void GameBindings::Reset() noexcept { *this = {}; }

std::optional<size_t> GameBindings::Property(const char* table_name, const char* property_name) const {
    auto equal = [&](const char* actual, const char* expected) {
        for (size_t i = 0; i < 128; ++i) {
            char character{};
            if (!Copy(at(actual, i), &character, 1) || character != expected[i]) return false;
            if (!character) return true;
        }
        return false;
    };
    constexpr int data_table_type = 6; // Source DPT_DataTable
    std::array<const RecvTable*, 32> path{};
    size_t remaining = 65536;
    std::optional<size_t> found;
    // Keep an invalid branch distinct from a branch with no matches. A nested
    // conflict cannot safely be ignored when a sibling also names the field.
    auto visit = [&](auto&& recurse, const RecvTable* table, size_t base, size_t depth) -> bool {
        if (!table || depth == path.size()) return false;
        for (size_t i = 0; i < depth; ++i) if (path[i] == table) return false;
        path[depth] = table;
        RecvTable description{};
        if (!Copy(table, &description, sizeof(description)) || description.count < 0 ||
            description.count > 4096 || (description.count && !description.properties) ||
            static_cast<size_t>(description.count) > remaining) return false;
        remaining -= static_cast<size_t>(description.count);
        for (int i = 0; i < description.count; ++i) {
            RecvProp property{};
            if (!Copy(at(description.properties, static_cast<size_t>(i) * sizeof(property)),
                      &property, sizeof(property)) || property.offset < 0) return false;
            const auto displacement = static_cast<size_t>(property.offset);
            if (displacement > std::numeric_limits<size_t>::max() - base) return false;
            const size_t offset = base + displacement;
            if (equal(property.name, property_name)) {
                if (found && *found != offset) return false;
                found = offset;
            } else if (property.type == data_table_type && property.table &&
                       !recurse(recurse, property.table, offset, depth + 1)) {
                return false;
            }
        }
        return true;
    };
    const ClientClass* entry = runtime_.classes(runtime_.context);
    for (size_t count = 0; entry && count < 4096; ++count) {
        ClientClass item{};
        RecvTable table{};
        if (!Copy(entry, &item, sizeof(item))) return std::nullopt;
        entry = item.next;
        if (!item.table) continue;
        if (!Copy(item.table, &table, sizeof(table))) return std::nullopt;
        // Player fields can appear in the concrete class, its inherited
        // tables, or both. Retain one offset across all matching roots so a
        // conflicting alias leaves the optional field unavailable.
        const bool match = table_name ? equal(table.name, table_name) :
            (equal(table.name, "DT_CSPlayer") || equal(table.name, "DT_BasePlayer") ||
             equal(table.name, "DT_BaseEntity"));
        if (match) {
            if (!visit(visit, item.table, 0, 0)) return std::nullopt;
            if (table_name) return found;
        }
    }
    return entry ? std::nullopt : found;
}

bool GameBindings::Initialize(GameRuntime runtime, EntityLayout layout, const char** diagnostic) {
    Reset();
    if (diagnostic) *diagnostic = nullptr;
    const auto fail = [&](const char* reason) {
        Reset();
        if (diagnostic) *diagnostic = reason;
        return false;
    };
    if (!runtime.classes || !runtime.local_player || !runtime.entity_by_index ||
        !runtime.entity_by_handle || !runtime.weapon_info || !runtime.read)
        return fail("required player or weapon interface is missing");
    if (!runtime.get_camera || !runtime.set_camera || !runtime.third_person)
        return fail("required camera interface is missing");
    if (!layout.movement_type || !layout.absolute_velocity)
        return fail("player movement layout is missing");
    runtime_ = runtime;
    layout_ = layout;
    const auto life = Property("DT_BasePlayer", "m_lifeState");
    if (!life) return fail("could not resolve DT_BasePlayer.m_lifeState");
    const auto health = Property("DT_BasePlayer", "m_iHealth");
    if (!health) return fail("could not resolve DT_BasePlayer.m_iHealth");
    const auto weapon = Property("DT_BaseCombatCharacter", "m_hActiveWeapon");
    if (!weapon) return fail("could not resolve DT_BaseCombatCharacter.m_hActiveWeapon");
    const auto definition = Property("DT_BaseAttributableItem", "m_iItemDefinitionIndex");
    if (!definition) return fail("could not resolve DT_BaseAttributableItem.m_iItemDefinitionIndex");
    const auto strength = Property("DT_BaseCSGrenade", "m_flThrowStrength");
    if (!strength) return fail("could not resolve DT_BaseCSGrenade.m_flThrowStrength");
    const auto throw_time = Property("DT_BaseCSGrenade", "m_fThrowTime");
    if (!throw_time) return fail("could not resolve DT_BaseCSGrenade.m_fThrowTime");
    life_ = *life;
    health_ = *health;
    weapon_ = *weapon;
    definition_ = *definition;
    strength_ = *strength;
    throw_time_ = *throw_time;
    // Missing optional fields must not prevent ordinary throw prediction.
    pin_ = Property("DT_BaseCSGrenade", "m_bPinPulled");
    const auto player_field = [&](const char* name) { return Property(nullptr, name); };
    team_ = player_field("m_iTeamNum");
    immunity_ = Property("DT_CSPlayer", "m_bGunGameImmunity");
    origin_ = player_field("m_vecOrigin");
    velocity_ = player_field("m_vecVelocity[0]");
    if (!velocity_) velocity_ = player_field("m_vecVelocity");
    simulation_time_ = player_field("m_flSimulationTime");
    flags_ = player_field("m_fFlags");
    ready_ = true;
    return true;
}

const void* GameBindings::CheckedPlayer(uintptr_t player, int index) const {
    if (!ready_ || !player || index < 0 || index > 64) return nullptr;
    const int local = runtime_.local_player(runtime_.context);
    if (local < 1 || local > 64 || local == index) return nullptr;
    const auto* self = runtime_.entity_by_index(runtime_.context, local);
    if (reinterpret_cast<uintptr_t>(self) != player) return nullptr;
    if (!index) return self;
    if (!team_) return nullptr;
    const auto* other = runtime_.entity_by_index(runtime_.context, index);
    if (!other || other == self) return nullptr;
    int ours{}, theirs{};
    if (!Copy(at(self, *team_), &ours, sizeof(ours)) ||
        !Copy(at(other, *team_), &theirs, sizeof(theirs)) ||
        !((ours == 2 && theirs == 3) || (ours == 3 && theirs == 2))) return nullptr;
    const auto alive = [&](const void* entity) {
        uint8_t life{};
        int health{};
        return Copy(at(entity, life_), &life, sizeof(life)) && life == 0 &&
               Copy(at(entity, health_), &health, sizeof(health)) && health > 0;
    };
    if (!alive(self) || !alive(other)) return nullptr;
    uint8_t immune{};
    if (immunity_ && (!Copy(at(other, *immunity_), &immune, sizeof(immune)) || immune)) return nullptr;
    return other;
}

bool GameBindings::Enemy(uintptr_t player, int index) const {
    return index > 0 && CheckedPlayer(player, index) != nullptr;
}

bool GameBindings::Motion(uintptr_t player, int index, PlayerMotion& out) const {
    out = {};
    if (!origin_) return false;
    // Sample the same entity instance that passed the eligibility checks.
    const auto* subject = CheckedPlayer(player, index);
    if (!subject) return false;
    const auto vector = [&](size_t offset, float& x, float& y, float& z) {
        float values[3]{};
        if (!Copy(at(subject, offset), values, sizeof(values)) || !std::isfinite(values[0]) ||
            !std::isfinite(values[1]) || !std::isfinite(values[2])) return false;
        x = values[0];
        y = values[1];
        z = values[2];
        return true;
    };
    if (!vector(*origin_, out.x, out.y, out.z)) return false;
    out.identity = reinterpret_cast<uintptr_t>(subject);
    out.velocity_valid = velocity_ && vector(*velocity_, out.vx, out.vy, out.vz);
    float time{};
    if (simulation_time_ && Copy(at(subject, *simulation_time_), &time, sizeof(time)) &&
        std::isfinite(time) && time >= 0.f) {
        out.time_valid = true;
        out.simulation_time = time;
    }
    uint32_t flags{};
    if (flags_ && Copy(at(subject, *flags_), &flags, sizeof(flags))) {
        out.ground_known = true;
        out.grounded = (flags & 1u) != 0; // FL_ONGROUND
    }
    return true;
}

bool GameBindings::GetCamera(fc::ThrowAngles& output) const {
    fc::ThrowAngles value{};
    if (!ready_ || !runtime_.get_camera(runtime_.context, value) || !finite(value)) return false;
    output = value;
    return true;
}

bool GameBindings::SetCamera(const fc::ThrowAngles& value) const {
    return ready_ && finite(value) && runtime_.set_camera(runtime_.context, value);
}

bool GameBindings::IsThirdPerson(bool& output) const {
    bool value{};
    if (!ready_ || !runtime_.third_person(runtime_.context, value)) return false;
    output = value;
    return true;
}

std::optional<Snapshot> GameBindings::Read(fc::ThrowAngles command, fc::ThrowMovement movement,
                                           const char** diagnostic, bool command_only) const {
    if (diagnostic) *diagnostic = nullptr;
    const auto fail = [&](const char* reason) {
        if (diagnostic) *diagnostic = reason;
        return std::nullopt;
    };
    if (!ready_) return fail("game bindings are not initialized");
    if (!finite(command)) return fail("command angles are invalid");
    if (!std::isfinite(movement.forward) || !std::isfinite(movement.side))
        return fail("command movement is invalid");
    const int local = runtime_.local_player(runtime_.context);
    if (local <= 0) return fail("local player index is unavailable");
    const void* player = runtime_.entity_by_index(runtime_.context, local);
    if (!player) return fail("local player entity is unavailable");
    Snapshot snapshot{};
    snapshot.player_id = reinterpret_cast<uintptr_t>(player);
    auto& input = snapshot.input;
    input.command = command;
    input.movement = movement;
    if (command_only) {
        input.camera = command;
        input.third_person = false;
    } else {
        if (!GetCamera(input.camera)) return fail("camera angles are unavailable or invalid");
        if (!IsThirdPerson(input.third_person)) return fail("third-person state is unavailable");
    }
    uint8_t life{}, move_type{};
    int health{};
    if (!Copy(at(player, life_), &life, sizeof(life))) return fail("player life state is unreadable");
    if (!Copy(at(player, health_), &health, sizeof(health))) return fail("player health is unreadable");
    if (!Copy(at(player, *layout_.movement_type), &move_type, sizeof(move_type)))
        return fail("player movement type is unreadable");
    input.alive = life == 0 && health > 0;
    input.noclip = move_type == 8;
    if (!input.alive || input.noclip) return snapshot;
    if (!Copy(at(player, *layout_.absolute_velocity), &input.velocity, sizeof(input.velocity)) ||
        !std::isfinite(input.velocity.x) || !std::isfinite(input.velocity.y) ||
        !std::isfinite(input.velocity.z)) return fail("player velocity is unreadable or invalid");
    uint32_t handle{};
    if (!Copy(at(player, weapon_), &handle, sizeof(handle))) return fail("active weapon handle is unreadable");
    if (!handle || handle == std::numeric_limits<uint32_t>::max()) return snapshot;
    const void* weapon = runtime_.entity_by_handle(runtime_.context, handle);
    if (!weapon) return snapshot;
    snapshot.weapon_id = handle;
    uint16_t definition{};
    if (!Copy(at(weapon, definition_), &definition, sizeof(definition)))
        return fail("weapon definition is unreadable");
    const void* info = runtime_.weapon_info(runtime_.context, definition);
    if (!info) return fail("weapon information is unavailable");
    int type{};
    // Field positions are supplied by csgo_weapons.lua's CCSWeaponInfo_t.
    if (!Copy(at(info, 0xC8), &type, sizeof(type))) return fail("weapon type is unreadable");
    if (type != 9) return snapshot;
    if (!Copy(at(info, 0x114), &input.throw_velocity, sizeof(input.throw_velocity)) ||
        !std::isfinite(input.throw_velocity) || input.throw_velocity <= 0)
        return fail("grenade throw velocity is unreadable or invalid");
    if (!Copy(at(weapon, strength_), &input.strength, sizeof(input.strength)) ||
        !std::isfinite(input.strength)) return fail("grenade throw strength is unreadable or invalid");
    if (!Copy(at(weapon, throw_time_), &snapshot.throw_time, sizeof(snapshot.throw_time)) ||
        !std::isfinite(snapshot.throw_time)) return fail("grenade throw time is unreadable or invalid");
    input.holding_grenade = true;
    snapshot.grenade_id = definition;
    uint8_t pin{};
    snapshot.pin_pulled = pin_ && Copy(at(weapon, *pin_), &pin, sizeof(pin)) && pin == 1;
    uint32_t flags{};
    snapshot.airborne = flags_ && Copy(at(player, *flags_), &flags, sizeof(flags)) && !(flags & 1u);
    return snapshot;
}

} // namespace nl_supertoss
