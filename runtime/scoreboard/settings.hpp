#pragma once

namespace scoreboard {
enum Item : unsigned {
    Primary = 1, Pistol = 2, Grenades = 4, Zeus = 8, C4 = 16, Armor = 32, DefuseKit = 64,
    AllItems = Primary | Pistol | Grenades | Zeus | C4 | Armor | DefuseKit
};
struct Settings {
    bool enabled = false;
    unsigned show = AllItems;
    int scale = 50;
    unsigned char rgba[4]{255, 255, 255, 140};
    bool shared{};
};
}
