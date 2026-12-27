#include "inventory.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using namespace nl_supertoss;
using namespace scoreboard;
unsigned checks{};
void check(bool pass, const char* message) {
    ++checks;
    if (!pass) throw std::runtime_error(message);
}
struct FakePlayer {
    int health{100}, team{2}, armor{50};
    uint8_t life{}, helmet{1}, kit{1};
    uint32_t active{1}, carried[4]{1, 2, 3, 4};
};
struct FakeItem {
    uint32_t unused{};
    uint16_t def{};
};
struct Fixture {
    FakePlayer players[64]{};
    FakeItem weapons[4]{{0,7},{0,43},{0,43},{0,4}};
    unsigned connected{2}, calls{}, lookups{};
    int local{1};
    const void* denied{};
    std::vector<std::pair<uintptr_t, size_t>> valid;
    RecvProp base[3]{}, combat[2]{}, cs[3]{}, item{}, inner{}, children[4]{}, array_element{};
    RecvTable tables[6]{};
    ClientClass classes[4]{};
    template<class T> void allow(const T& v) {
        valid.emplace_back(reinterpret_cast<uintptr_t>(&v), sizeof(v));
    }
    void text(const char* label) {
        valid.emplace_back(reinterpret_cast<uintptr_t>(label), std::strlen(label) + 1);
    }
    void set(RecvProp& p, const char* label, int offset) {
        p.name = label;
        p.offset = offset;
        text(label);
    }
    Fixture() {
        allow(players); allow(weapons); allow(base); allow(combat); allow(cs);
        allow(item); allow(inner); allow(children); allow(array_element);
        allow(classes); allow(tables);
        set(base[0], "m_iHealth", offsetof(FakePlayer, health));
        set(base[1], "m_lifeState", offsetof(FakePlayer, life));
        set(base[2], "m_iTeamNum", offsetof(FakePlayer, team));
        set(cs[0], "m_ArmorValue", offsetof(FakePlayer, armor));
        set(cs[1], "m_bHasHelmet", offsetof(FakePlayer, helmet));
        set(cs[2], "m_bHasDefuser", offsetof(FakePlayer, kit));
        set(combat[0], "m_hActiveWeapon", offsetof(FakePlayer, active));
        set(combat[1], "m_hMyWeapons", offsetof(FakePlayer, carried));
        combat[1].type = 6;
        combat[1].table = &tables[4];
        set(item, "m_Item", offsetof(FakeItem, def));
        item.type = 6;
        item.table = &tables[5];
        set(inner, "m_iItemDefinitionIndex", 0);
        for (int i = 0; i < 4; ++i) children[i].offset = i * 4;
        tables[0] = {base, 3, nullptr, "DT_BasePlayer"};
        tables[1] = {combat, 2, nullptr, "DT_BaseCombatCharacter"};
        tables[2] = {cs, 3, nullptr, "DT_CSPlayer"};
        tables[3] = {&item, 1, nullptr, "DT_BaseAttributableItem"};
        tables[4] = {children, 4, nullptr, "m_hMyWeapons"};
        tables[5] = {&inner, 1, nullptr, "item"};
        for (int i = 0; i < 4; ++i) {
            text(tables[i].name);
            classes[i].table = &tables[i];
            if (i < 3) classes[i].next = &classes[i+1];
        }
        players[1].team = 3;
    }
    GameRuntime api() {
        GameRuntime a{};
        a.context = this;
        a.classes = [](void* ctx) -> const ClientClass* { return static_cast<Fixture*>(ctx)->classes; };
        a.local_player = [](void* ctx) { return static_cast<Fixture*>(ctx)->local; };
        a.entity_by_index = [](void* ctx,int i) -> const void* {
            auto& f = *static_cast<Fixture*>(ctx);
            ++f.calls;
            return i > 0 && static_cast<unsigned>(i) <= f.connected ? &f.players[i-1] : nullptr;
        };
        a.entity_by_handle = [](void* ctx,uint32_t h) -> const void* {
            auto& f = *static_cast<Fixture*>(ctx);
            ++f.lookups;
            return h && h <= 4 ? &f.weapons[h-1] : nullptr;
        };
        a.read = [](void* ctx,const void* source,void* out,size_t size) {
            auto& f = *static_cast<Fixture*>(ctx);
            if (source == f.denied) return false;
            const auto address = reinterpret_cast<uintptr_t>(source);
            for (const auto& range : f.valid) {
                if (address < range.first || address - range.first > range.second ||
                    size > range.second - (address - range.first)) continue;
                std::memcpy(out, source, size);
                return true;
            }
            return false;
        };
        return a;
    }
};

void snapshots() {
    Fixture f;
    Inventory inventory;
    Roster out{};
    out.count = 1;
    inventory.Sample(out);
    check(!out.count, "uninitialized roster retained data");
    check(inventory.Initialize(f.api()), "valid metadata failed");
    inventory.Sample(out);
    check(out.count == 2 && out.players[0].index == 1 && out.players[1].index == 2, "wrong team filtering");
    const auto& p = out.players[0];
    check(p.count == 3 && p.weapons[0] == 7 && p.weapons[1] == 43 && p.weapons[2] == 4,
          "duplicate or missing equipment");
    check(p.active == 7 && p.armor && p.helmet && p.defuser, "equipment flags");
    check(f.calls == 64 && f.lookups == 8, "redundant entity reads");
    auto& local = f.players[0];
    local.active = 4;
    local.carried[0] = UINT32_MAX;
    local.carried[1] = 0;
    local.carried[2] = 17000;
    local.kit = local.helmet = 0;
    f.players[1].health = 0;
    inventory.Sample(out);
    check(out.count == 1 && p.index == 1 && p.count == 1 && p.active == 4 && p.armor &&
          !p.helmet && !p.defuser && !out.players[1].count, "stale item or dead row");
    f.denied = &f.weapons[3].def;
    inventory.Sample(out);
    check(out.count == 1 && p.armor && !p.active && !p.count, "unreadable weapon retained");
    f.denied = &local.life;
    inventory.Sample(out);
    check(!out.count && !p.armor, "unreadable player retained");
    f.denied = nullptr;
    local.life = 1;
    inventory.Sample(out);
    check(!out.count, "dying player retained");
    local.life = 0;
    local.team = 1;
    inventory.Sample(out);
    check(!out.count, "spectator row retained");
    local.team = 2;
    f.players[1].health = 100;
    f.connected = 64;
    inventory.Sample(out);
    check(out.count == 64 && out.players[63].index == 64, "full roster truncated");
    f.local = -1;
    inventory.Sample(out);
    check(!out.count && !out.players[63].count, "disconnect cleanup");
    f.local = 1;
    f.connected = 0;
    inventory.Sample(out);
    check(!out.count, "no players");
}
void coverage_states() {
    Fixture f;
    Inventory inv;
    Roster out{};
    CoverageMap coverage{};
    coverage.fill(Coverage::Complete);
    inv.Sample(out, &coverage);
    check(coverage == CoverageMap{} && !out.count, "uninitialized coverage retained old rows");
    check(inv.Initialize(f.api()), "coverage fixture failed");
    auto sample = [&] { inv.Sample(out, &coverage); return coverage[1]; };
    check(sample() == Coverage::Complete && coverage[2] == Coverage::Complete &&
          coverage[0] == Coverage::Missing && coverage[3] == Coverage::Missing &&
          out.count == 2 && f.calls == 64 && f.lookups == 8, "coverage changed normal sampling");
    auto& p = f.players[0];
    for (const void* field : std::array<const void*,3>{&p.life, &p.health, &p.team}) {
        f.denied = field;
        check(sample() == Coverage::Missing && out.count == 1 && out.players[0].index == 2 &&
              coverage[2] == Coverage::Complete, "an unreadable player was treated as dead");
    }
    f.denied = nullptr;
    p.health = 0;
    check(sample() == Coverage::Dead && out.count == 1, "zero-health player with weapons was retained");
    p.active = 0;
    p.carried[0] = p.carried[1] = 0;
    p.carried[2] = p.carried[3] = UINT32_MAX;
    p.armor = 0;
    p.helmet = p.kit = 0;
    check(sample() == Coverage::Missing && out.count == 1, "unpopulated player was treated as dead");
    p.life = 1;
    check(sample() == Coverage::Dead && out.count == 1, "explicit death lost without an inventory");
    p.life = 0;
    p.team = 1;
    check(sample() == Coverage::Dead && out.count == 1, "spectator retained a previous inventory");
    p.team = 2;
    p.health = 100;
    check(sample() == Coverage::Partial && out.count == 1, "missing weapons reported as a complete roster");
    p.armor = 50;
    check(sample() == Coverage::Partial && out.count == 2 && out.players[0].armor,
          "armor alone confirmed a full inventory");
    f.weapons[0].def = 42; // Only the knife is known, all other slots are genuinely empty.
    p.carried[0] = 1;
    check(sample() == Coverage::Complete && !out.players[0].active && out.players[0].count == 1 &&
          out.players[0].weapons[0] == 42, "a readable knife-only array looked incomplete");
    p.active = 1;
    check(sample() == Coverage::Complete && out.players[0].active == 42, "empty sentinel slots counted as lost");
    f.connected = 64;
    check(sample() == Coverage::Complete && coverage[64] == Coverage::Complete, "last player lost coverage");
    f.local = 0;
    inv.Sample(out, &coverage);
    check(coverage == CoverageMap{} && !out.count, "disconnection retained previous coverage");
}

void coverage_gaps() {
    Fixture f;
    Inventory inv;
    Roster out{};
    CoverageMap coverage{};
    auto sample = [&] { inv.Sample(out, &coverage); return coverage[1]; };
    auto& p = f.players[0];
    check(inv.Initialize(f.api()), "missing inventory metadata fixture");
    const void* denied[]{&p.active, &p.armor, &p.helmet, &p.kit, &p.carried[0], &p.carried[1],
                         &f.weapons[3].def};
    for (const auto* field : denied) {
        f.denied = field;
        check(sample() == Coverage::Partial && out.players[0].count > 0, "inventory read loss went undetected");
    }
    f.denied = nullptr;
    p.carried[3] = 900;
    check(sample() == Coverage::Partial && out.players[0].count == 2 && out.players[0].active == 7,
          "unresolved slot handle removed other valid items");
    p.carried[3] = 4;
    p.active = 900;
    check(sample() == Coverage::Partial && !out.players[0].active && out.players[0].count == 3,
          "unresolved active handle hid the remaining slots");
    p.active = 1;
    for (uint16_t invalid : {uint16_t{0}, uint16_t{UINT16_MAX}}) {
        f.weapons[3].def = invalid;
        check(sample() == Coverage::Partial && out.players[0].count == 2, "invalid definition marked complete");
    }
    f.weapons[3].def = 4;
    check(sample() == Coverage::Complete && out.players[0].count == 3, "recovered slots remained incomplete");
    f.tables[1].count = 1;
    check(inv.Initialize(f.api()) && sample() == Coverage::Partial && out.players[0].active == 7,
          "missing weapon array marked complete");
    f.tables[1].count = 2;
    f.tables[2].count = 2;
    check(inv.Initialize(f.api()) && sample() == Coverage::Partial && !out.players[0].defuser,
          "missing defuser field marked complete");
    f.tables[2].count = 3;
    f.tables[0].count = 2;
    check(inv.Initialize(f.api()) && sample() == Coverage::Partial && out.count == 2,
          "missing team field was treated as a verified team");
}

void metadata() {
    Fixture f;
    Inventory inv;
    Roster rows{};
    f.combat[1].type = 5;
    f.combat[1].stride = 4;
    f.combat[1].elements = 4;
    check(inv.Initialize(f.api()), "array missing");
    inv.Sample(rows);
    check(rows.players[0].count == 3, "array properties ignored");
    f.combat[1].offset = 0;
    f.combat[1].array_property = &f.array_element;
    f.array_element.offset = offsetof(FakePlayer, carried);
    check(inv.Initialize(f.api()), "element offset initialization");
    inv.Sample(rows);
    check(rows.players[0].count == 3, "element offset ignored");
    for (int count : {-1, 0, 65, 8000}) {
        f.combat[1].elements = count;
        check(inv.Initialize(f.api()), "malformed optional array invalidated primary");
        inv.Sample(rows);
        check(rows.players[0].count == 1 && rows.players[0].active == 7, "malformed array used");
    }
    f.combat[1].elements = 4;
    f.combat[1].stride = 1;
    check(inv.Initialize(f.api()), "bad stride invalidated primary");
    inv.Sample(rows);
    check(rows.players[0].count == 1, "bad stride accepted");
    f.tables[2].count = 0;
    check(inv.Initialize(f.api()), "missing optional metadata");
    inv.Sample(rows);
    check(!rows.players[0].armor && !rows.players[0].helmet && !rows.players[0].defuser, "stale equipment fields");
    f.denied = &f.inner;
    check(!inv.Initialize(f.api()), "missing definition accepted");
    inv.Sample(rows);
    check(!rows.count, "reinitialize did not clear invalid metadata");
    f.denied = nullptr;
    f.item.table = &f.tables[3];
    check(!inv.Initialize(f.api()), "table cycle accepted");
    f.item.table = &f.tables[5];
    f.tables[2].count = 1;
    f.set(f.cs[0], "m_iHealth", 96);
    check(!inv.Initialize(f.api()), "conflicting metadata accepted");
    f.tables[2].count = 0;
    f.classes[3].next = f.classes;
    check(!inv.Initialize(f.api()), "class cycle accepted");
    f.classes[3].next = nullptr;
    auto api = f.api();
    api.read = nullptr;
    check(!inv.Initialize(api), "missing callback accepted");
}
}
int main() {
    try {
        snapshots();
        coverage_states();
        coverage_gaps();
        metadata();
        std::cout << "Passed " << checks << " scoreboard inventory checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
