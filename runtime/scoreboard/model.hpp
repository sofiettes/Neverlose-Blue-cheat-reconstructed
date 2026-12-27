#pragma once

namespace scoreboard {
struct Player {
    int index{};
    unsigned count{};
    unsigned short weapons[64]{};
    unsigned short active{};
    bool armor{}, helmet{}, defuser{};
    bool operator==(const Player&) const = default;
};
struct Roster {
    unsigned count{};
    Player players[64]{};
};
}
