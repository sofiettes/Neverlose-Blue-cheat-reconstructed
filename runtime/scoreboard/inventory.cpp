#include "inventory.hpp"
#include <string_view>

namespace scoreboard {
namespace {
using namespace nl_supertoss;

// All metadata and values go through the host's read callback. No entity or
// receive-table pointer is retained across samples.
template<class T>
bool read(const GameRuntime& api, const void* object, size_t offset, T& result) {
    const auto base = reinterpret_cast<uintptr_t>(object);
    if (!object || offset > UINTPTR_MAX - base || sizeof(T) - 1 > UINTPTR_MAX - base - offset)
        return false;
    return api.read(api.context, reinterpret_cast<const void*>(base + offset), &result, sizeof(result));
}

template<class T>
T value(const GameRuntime& api, const void* object, std::optional<size_t> offset, bool& complete) {
    T result{};
    if (offset && read(api, object, *offset, result)) return result;
    complete = false;
    return {};
}

using NameBuffer = std::array<char, 64>;
std::string_view name(const GameRuntime& api, const char* text, NameBuffer& buffer) {
    for (size_t i = 0; i < buffer.size(); ++i) {
        if (!read(api, text, i, buffer[i])) break;
        if (!buffer[i]) return {buffer.data(), i};
    }
    return {};
}

constexpr int int_type = 0, array_type = 5, table_type = 6;

// Source represents handle arrays as a table of individual integer properties
// or as a count/stride descriptor. Never assume a fixed number of handles.
unsigned slots(const GameRuntime& api, const RecvProp& field, size_t base,
               std::array<size_t, 64>& result) {
    if (field.type == table_type && field.table) {
        RecvTable table{};
        if (!read(api, field.table, 0, table) || !table.properties ||
            table.count <= 0 || table.count > static_cast<int>(result.size())) return 0;
        for (int i = 0; i < table.count; ++i) {
            RecvProp element{};
            if (!read(api, table.properties, i * sizeof(element), element) ||
                element.type != int_type || element.offset < 0 ||
                static_cast<size_t>(element.offset) > SIZE_MAX - base) return 0;
            result[i] = base + element.offset;
        }
        return static_cast<unsigned>(table.count);
    }
    if ((field.type != array_type && field.type != int_type) || field.elements < 1 ||
        field.elements > static_cast<int>(result.size()) ||
        field.stride != static_cast<int>(sizeof(uint32_t))) return 0;
    if (field.array_property) {
        RecvProp element{};
        if (!read(api, field.array_property, 0, element) || element.type != int_type ||
            element.offset < 0) return 0;
        if (!field.offset) {
            if (static_cast<size_t>(element.offset) > SIZE_MAX - base) return 0;
            base += element.offset;
        }
    }
    if (static_cast<size_t>(field.elements) * sizeof(uint32_t) > SIZE_MAX - base) return 0;
    for (int i = 0; i < field.elements; ++i) result[i] = base + i * sizeof(uint32_t);
    return static_cast<unsigned>(field.elements);
}
}

bool Inventory::Initialize(nl_supertoss::GameRuntime runtime) {
    *this = {};
    if (!runtime.classes || !runtime.read || !runtime.entity_by_index || !runtime.entity_by_handle)
        return false;
    Fields fields{};
    std::array<const RecvTable*, 32> path{};
    size_t remaining = 65536;
    auto visit = [&](auto&& recurse, const RecvTable* source, size_t base, size_t depth,
                     bool item) -> bool {
        if (depth == path.size()) return false;
        for (size_t i = 0; i < depth; ++i) if (path[i] == source) return false;
        path[depth] = source;
        RecvTable table{};
        if (!read(runtime, source, 0, table) || table.count < 0 || table.count > 4096 ||
            static_cast<size_t>(table.count) > remaining) return false;
        remaining -= table.count;
        for (int i = 0; i < table.count; ++i) {
            RecvProp prop{};
            if (!read(runtime, table.properties, i * sizeof(prop), prop)) return false;
            if (prop.inside_array) continue;
            if (prop.offset < 0 || static_cast<size_t>(prop.offset) > SIZE_MAX - base) return false;
            const size_t offset = base + prop.offset;
            NameBuffer storage{};
            const auto key = name(runtime, prop.name, storage);
            if (!item && key == "m_hMyWeapons") {
                std::array<size_t, 64> decoded{};
                const auto count = slots(runtime, prop, offset, decoded);
                if (count) {
                    if (fields.slot_count && (count != fields.slot_count || decoded != fields.slots))
                        return false;
                    fields.slots = decoded;
                    fields.slot_count = count;
                }
                continue;
            }
            if (prop.type == table_type && prop.table) {
                if (!recurse(recurse, prop.table, offset, depth + 1, item)) return false;
                continue;
            }
            if (prop.type != int_type) continue;
            std::optional<size_t>* target{};
            if (item) {
                if (key == "m_iItemDefinitionIndex") target = &fields.definition;
            } else if (key == "m_lifeState") target = &fields.life;
            else if (key == "m_iHealth") target = &fields.health;
            else if (key == "m_iTeamNum") target = &fields.team;
            else if (key == "m_hActiveWeapon") target = &fields.active;
            else if (key == "m_ArmorValue") target = &fields.armor;
            else if (key == "m_bHasHelmet") target = &fields.helmet;
            else if (key == "m_bHasDefuser") target = &fields.defuser;
            if (!target) continue;
            if (*target && **target != offset) return false;
            *target = offset;
        }
        return true;
    };
    auto* entry = runtime.classes(runtime.context);
    for (unsigned i = 0; entry && i < 4096; ++i) {
        ClientClass current{};
        if (!read(runtime, entry, 0, current)) return false;
        entry = current.next;
        if (!current.table) continue;
        RecvTable table{};
        if (!read(runtime, current.table, 0, table)) return false;
        NameBuffer storage{};
        const auto key = name(runtime, table.name, storage);
        const bool item = key == "DT_BaseAttributableItem";
        if (item || key == "DT_BasePlayer" || key == "DT_BaseCombatCharacter" || key == "DT_CSPlayer")
            if (!visit(visit, current.table, 0, 0, item)) return false;
    }
    if (entry || !fields.health || !fields.life || !fields.active || !fields.definition) return false;
    runtime_ = runtime;
    fields_ = fields;
    return true;
}

void Inventory::Sample(Roster& output, CoverageMap* coverage) const {
    output = {};
    if (coverage) coverage->fill(Coverage::Missing);
    const auto& api = runtime_;
    const auto& f = fields_;
    if (!api.read || (api.local_player && api.local_player(api.context) <= 0)) return;
    for (int index = 1; index <= 64; ++index) {
        const void* entity = api.entity_by_index(api.context, index);
        uint8_t life{};
        int health{};
        if (!entity || !read(api, entity, *f.life, life)) continue;
        if (!life && !read(api, entity, *f.health, health)) continue;
        if (life || health < 0) {
            if (coverage) (*coverage)[index] = Coverage::Dead;
            continue;
        }
        if (!health && !coverage) continue;
        if (f.team) {
            int team{};
            if (!read(api, entity, *f.team, team)) continue;
            if (team == 1 && coverage) (*coverage)[index] = Coverage::Dead;
            if (team != 2 && team != 3) continue;
        }
        bool complete = f.team.has_value() && f.slot_count > 0;
        Player player{};
        player.index = index;
        player.armor = value<int>(api, entity, f.armor, complete) > 0;
        player.helmet = value<uint8_t>(api, entity, f.helmet, complete) != 0;
        player.defuser = value<uint8_t>(api, entity, f.defuser, complete) != 0;
        const auto active = value<uint32_t>(api, entity, f.active, complete);
        auto add = [&](uint32_t handle) {
            if (!handle || handle == UINT32_MAX) return;
            if (player.count >= 64) { complete = false; return; }
            const auto* weapon = api.entity_by_handle(api.context, handle);
            const auto id = value<uint16_t>(api, weapon, f.definition, complete);
            if (!id || id == UINT16_MAX) { complete = false; return; }
            if (handle == active) player.active = id;
            for (unsigned i = 0; i < player.count; ++i) if (player.weapons[i] == id) return;
            player.weapons[player.count++] = id;
        };
        add(active);
        for (unsigned slot = 0; slot < f.slot_count; ++slot) {
            const auto handle = value<uint32_t>(api, entity, f.slots[slot], complete);
            if (handle != active) add(handle);
        }
        // An unpopulated out-of-range player can have zero health, a zero
        // life state and no weapons. Keep it unknown and out of the roster.
        if (!health) {
            if (coverage && player.count) (*coverage)[index] = Coverage::Dead;
            continue;
        }
        if (coverage) (*coverage)[index] = complete && player.count ? Coverage::Complete : Coverage::Partial;
        if (player.count || player.armor || player.helmet || player.defuser)
            output.players[output.count++] = player;
    }
}
}
