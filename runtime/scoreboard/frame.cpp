#include "frame.hpp"
#include <algorithm>
#include <cstdio>

namespace scoreboard {
const char* Icon(unsigned id, unsigned show) noexcept {
    const auto selected = [show](Item category, const char* name) {
        return (show & category) ? name : nullptr;
    };
    switch (id) {
    case 1: return selected(Pistol, "deagle");
    case 2: return selected(Pistol, "elite");
    case 3: return selected(Pistol, "fiveseven");
    case 4: return selected(Pistol, "glock");
    case 7: return selected(Primary, "ak47");
    case 8: return selected(Primary, "aug");
    case 9: return selected(Primary, "awp");
    case 10: return selected(Primary, "famas");
    case 11: return selected(Primary, "g3sg1");
    case 13: return selected(Primary, "galilar");
    case 14: return selected(Primary, "m249");
    case 16: return selected(Primary, "m4a1");
    case 17: return selected(Primary, "mac10");
    case 19: return selected(Primary, "p90");
    case 23: return selected(Primary, "mp5sd");
    case 24: return selected(Primary, "ump45");
    case 25: return selected(Primary, "xm1014");
    case 26: return selected(Primary, "bizon");
    case 27: return selected(Primary, "mag7");
    case 28: return selected(Primary, "negev");
    case 29: return selected(Primary, "sawedoff");
    case 30: return selected(Pistol, "tec9");
    case 31: return selected(Zeus, "taser");
    case 32: return selected(Pistol, "hkp2000");
    case 33: return selected(Primary, "mp7");
    case 34: return selected(Primary, "mp9");
    case 35: return selected(Primary, "nova");
    case 36: return selected(Pistol, "p250");
    case 38: return selected(Primary, "scar20");
    case 39: return selected(Primary, "sg556");
    case 40: return selected(Primary, "ssg08");
    case 43: return selected(Grenades, "flashbang");
    case 44: return selected(Grenades, "hegrenade");
    case 45: return selected(Grenades, "smokegrenade");
    case 46: return selected(Grenades, "molotov");
    case 47: return selected(Grenades, "decoy");
    case 48: return selected(Grenades, "incgrenade");
    case 49: return selected(C4, "c4");
    case 60: return selected(Primary, "m4a1_silencer");
    case 61: return selected(Pistol, "usp_silencer");
    case 63: return selected(Pistol, "cz75a");
    case 64: return selected(Pistol, "revolver");
    case 83: return selected(Grenades, "frag_grenade");
    default: return nullptr;
    }
}

void Encode(std::string& out, const Settings& s, const Roster& roster) {
    if (!s.enabled) { out = "{enabled:false}"; return; }
    char start[160]{};
    std::snprintf(start, sizeof(start),
        "{enabled:true,scale:%d,color:'%02x%02x%02x',alpha:%u/255,players:[",
        std::clamp(s.scale, 10, 100),
        unsigned(s.rgba[0]), unsigned(s.rgba[1]), unsigned(s.rgba[2]), unsigned(s.rgba[3]));
    out.assign(start);
    bool first = true;
    for (unsigned i = 0; i < std::min(roster.count, 64u); ++i) {
        const auto& player = roster.players[i];
        if (player.index < 1 || player.index > 64) continue;
        if (!first) out += ',';
        first = false;
        out += "{index:";
        out += std::to_string(player.index);
        out += ",active:'";
        if (auto* active = Icon(player.active, s.show)) out += active;
        out += "',weapons:[";
        auto add = [&](const char* icon) {
            if (!icon) return;
            if (out.back() != '[') out += ',';
            out += '\'';
            out += icon;
            out += '\'';
        };
        for (unsigned n = 0; n < std::min(player.count, 64u); ++n)
            add(Icon(player.weapons[n], s.show));
        if (s.show & Armor) {
            if (player.helmet) add("armor_helmet");
            else if (player.armor) add("armor");
        }
        if ((s.show & DefuseKit) && player.defuser) add("defuser");
        out += "]}";
    }
    out += "]}";
}

void DrawCall(std::string& out, std::string_view renderer, const std::string& data, Layer layer) {
    const auto* name = layer == Layer::Shared ? "p.nlSharedRender" : "p.nlEquipmentRender";
    out = "(function(p,d){if(!p)return;";
    if (!renderer.empty()) {
        out += name;
        out += '=';
        out.append(renderer);
        out += ";";
    }
    out += "if(typeof ";
    out += name;
    out += "==='function'&&";
    out += name;
    out += "(d)&&!d.enabled)delete ";
    out += name;
    out += ";})($.GetContextPanel(),";
    out += data;
    out += ");";
}

bool Refresh::Due(std::uint64_t now, bool score) {
    opening = score && !held;
    held = score;
    if (opening) heartbeat = 0;
    if (!opening && now < next) return false;
    next = now + (score ? 100 : 500);
    return true;
}
bool Refresh::Cleanup(std::uint64_t now) {
    // The native panel can still exist while its scoreboard child is being
    // rebuilt. A successful script dispatch alone cannot confirm removal.
    if (displayed) {
        displayed = false;
        cleanup_left = 3;
        cleanup_until = now + 1500;
    }
    if (!cleanup_left || now >= cleanup_until) return false;
    --cleanup_left;
    next = now + 250;
    return true;
}
bool Refresh::Publish(std::uint64_t now, bool changed, bool new_panel) const {
    return !displayed || changed || new_panel || now >= heartbeat;
}
void Refresh::Sent(std::uint64_t now, bool enabled) {
    displayed = enabled;
    if (enabled) cleanup_left = 0;
    heartbeat = now + (held ? 300 : 1000);
}
}
