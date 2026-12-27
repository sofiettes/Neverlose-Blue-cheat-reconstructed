#include "equipment_history.hpp"
#include "frame.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
using namespace scoreboard;
int checks{};
void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Equipment history: %s\n", message);
        std::exit(1);
    }
    ++checks;
}

struct Test {
    EquipmentHistory history;
    Roster roster;
    CoverageMap coverage{};
    Markers people{};
    std::uint64_t time = 5000;
    bool listening = true;
    Test() {
        people[1] = {888,10};
        people[64] = {999,20};
    }
    void step(Coverage kind = Coverage::Missing, Player row = {},
              std::initializer_list<Change> events = {}, bool overflow = false) {
        roster.count = 0;
        if (row.index) roster.players[roster.count++] = row;
        coverage[64] = kind;
        Changes batch{};
        batch.overflow = overflow;
        for (auto event : events) batch.entries[batch.count++] = event;
        time += 100;
        history.Merge(roster, coverage, people, 1, batch, time, listening);
    }
    bool has(unsigned id) const {
        if (roster.count != 1 || roster.players[0].index != 64) return false;
        const auto& p = roster.players[0];
        return std::find(p.weapons,p.weapons+p.count,id) != p.weapons+p.count;
    }
    std::string icons(unsigned mask) const {
        Settings opts{};
        opts.enabled = true;
        opts.show = mask;
        std::string frame;
        Encode(frame, opts, roster);
        return frame;
    }
};

constexpr Player full{64,3,{7,4,43},7,true,true,true};
constexpr Player partial{64,1,{4},4};

void events_before_proximity() {
    Test t;
    t.step(Coverage::Missing, {}, {{Action::Acquire,20,7},{Action::Acquire,20,7},
        {Action::Equip,20,4},{Action::Acquire,20,43},{Action::Acquire,20,51},{Action::Acquire,20,55}});
    check(t.has(7) && t.has(4) && t.has(43) && t.roster.players[0].count == 3, "missing early purchase or duplicate");
    check(t.roster.players[0].active == 4 && t.roster.players[0].helmet &&
          t.roster.players[0].defuser, "early active or gear missing");
    t.time += 45000;
    t.step();
    check(t.has(7) && t.has(43), "missing snapshot removed confirmed loadout");
    const auto guns = t.icons(Primary);
    check(guns.find("'ak47'") != std::string::npos && guns.find("glock") == std::string::npos &&
          guns.find("flashbang") == std::string::npos, "cached items escaped filter");
    check(t.icons(Grenades).find("flashbang") != std::string::npos, "category change lost cache");
    t.step(Coverage::Missing, {}, {{Action::Acquire,20,9},{Action::Remove,20,7},
        {Action::Remove,20,43},{Action::Equip,20,9},{Action::Remove,20,55}});
    check(!t.has(7) && t.has(9) && !t.has(43) && t.roster.players[0].active == 9 &&
          !t.roster.players[0].defuser, "replacement or removal failed");
    t.step(Coverage::Missing, {}, {{Action::Equip,20,42}});
    check(t.has(9) && !t.roster.players[0].active, "knife kept previous highlight");
    t.step(Coverage::Complete, full);
    check(t.has(7) && !t.has(9), "fresh loadout did not supersede history");
    t.step(Coverage::Complete, full, {{Action::Remove,20,43}});
    t.step(Coverage::Complete, full);
    check(!t.has(43), "repeated stale snapshot resurrected a removed grenade");
    t.step(Coverage::Partial, partial);
    check(t.has(7) && t.has(4) && !t.has(43), "partial snapshot dropped primary");
    t.step(Coverage::Complete, partial);
    check(!t.has(7) && t.has(4), "fully observed pistol-only loadout did not replace partial data");
    t.step(Coverage::Complete, {64,1,{42},42});
    check(!t.has(4), "complete knife-only row kept previous gun");
}

void reset_checks() {
    for (auto reset : {Action::Death,Action::Leave,Action::Round,Action::Spawn}) {
        Test t;
        t.step(Coverage::Complete, full);
        t.step(Coverage::Missing, {}, {{reset,20,0}});
        check(!t.roster.count, "equipment survived a lifecycle change");
        t.step(Coverage::Missing, {}, {{Action::Spawn,20,0},{Action::Acquire,20,9}});
        check(t.has(9) && !t.has(7), "new spawn lost its loadout");
    }
    Test t;
    t.step(Coverage::Complete, full);
    t.step(Coverage::Complete, full, {{Action::Death,20,0}});
    t.step(Coverage::Complete, full);
    check(!t.roster.count, "stale snapshot restored a dead player's gear");
    t.step(Coverage::Complete, full, {{Action::Spawn,20,0}});
    t.step(Coverage::Complete, full);
    check(t.has(7), "same loadout after respawn failed");
    t.step(Coverage::Dead);
    t.step();
    check(!t.roster.count, "observed death retained equipment");
    t.step(Coverage::Dead, {}, {{Action::Spawn,20,0},{Action::Acquire,20,9}});
    t.step(Coverage::Dead);
    check(t.has(9), "previous life state erased a new purchase before proximity");
    t.step(Coverage::Partial, partial);
    check(t.has(4) && t.has(9), "first partial live snapshot erased a new purchase");
    t.step(Coverage::Dead);
    check(!t.roster.count, "new death after respawn failed to clear inventory");
    t.step(Coverage::Complete, full);
    ++t.people[64].user;
    t.step(Coverage::Missing, {}, {{Action::Acquire,20,9}});
    check(!t.roster.count, "reused slot inherited old connection's gear");
    t.step(Coverage::Complete, full);
    ++t.people[64].account;
    t.step();
    check(!t.roster.count, "account swap inherited old gear");
    t.step(Coverage::Complete, full);
    ++t.people[1].user;
    t.step();
    check(!t.roster.count, "local reconnect retained history");
    t.step(Coverage::Complete, full);
    t.step(Coverage::Missing, {}, {{Action::Acquire,21,9}}, true);
    check(!t.roster.count, "incomplete event batch applied");
    t.step(Coverage::Complete, full);
    t.history.Clear();
    t.step();
    check(!t.roster.count, "disable retained history");
    t.listening = false;
    t.step(Coverage::Complete, full);
    t.step();
    check(t.has(7), "short data gap lost inventory");
    t.time += 2000;
    t.step();
    check(!t.roster.count, "indefinite fallback without lifecycle events");
}
}

int main() {
    check(ItemId("weapon_ak47",0)==7 && ItemId("weapon_m4a1_silencer",0)==60 &&
          ItemId("deagle",64)==64 && ItemId("item_assaultsuit",0)==51 &&
          ItemId("item_defuser",0)==55 && !ItemId("bad",65537), "item normalization");
    events_before_proximity();
    reset_checks();
    std::printf("Passed %d equipment history checks\n",checks);
}
