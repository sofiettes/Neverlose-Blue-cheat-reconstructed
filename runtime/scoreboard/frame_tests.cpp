#include "frame.hpp"
#include "panorama.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>

namespace {
using namespace scoreboard;
int checks{};
void check(bool value) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "failed frame check %d\n", checks);
        std::exit(1);
    }
}
struct Fake {
    void** methods{};
    const char* id{};
    Fake* parent{};
    bool valid{true};
};
std::array<void*, 114> api{}, engine{}, panel{};
Fake service{api.data()}, scene{engine.data()}, hud{panel.data(),"CSGOHud"};
Fake target{panel.data(),"Hud",&hud}, other{panel.data(),"CSGOMainMenu"};
Fake* focus = &target;
Fake* displayed{};
void* __cdecl factory(const char* type, int*) {
    return std::strcmp(type, "PanoramaUIEngine001") ? nullptr : &service;
}
void* __fastcall get_engine(void*, void*) { return &scene; }
bool __fastcall valid(void*, void*, Fake* p) { return p && p->valid; }
void* __fastcall current(void*, void*) { return focus; }
const char* __fastcall id(Fake* p, void*) { return p->id; }
void* __fastcall parent(Fake* p, void*) { return p->parent; }
int __fastcall render(void*, void*, Fake* p, const char* script, const char*, int, int, bool, bool) {
    check(std::strstr(script,"nlEquipmentRender") != nullptr);
    displayed = p;
    return 0;
}
}

int main(int argc, char** argv) {
    Settings s;
    Roster roster;
    roster.count = 3;
    roster.players[0] = {1,4,{7,60,44,65535},60,true,true,true};
    roster.players[1] = {64,2,{64,61},64,true,false,false};
    roster.players[2].index = 65;
    std::string data, script;
    if (argc == 2 && !std::strcmp(argv[1], "--frames")) {
        s.enabled = true;
        roster.players[1].index = 2;
        roster.players[2] = {3,5,{9,4,31,49,43},31,false,false,false};
        Encode(data, s, roster);
        DrawCall(script, "RENDERER_EXPRESSION", data);
        std::puts(script.c_str());
        s.scale = 75;
        constexpr unsigned masks[] = {Primary, Pistol, Grenades, Zeus, C4, Armor, DefuseKit,
                                      Pistol | Grenades | Armor, 0u, AllItems};
        for (const unsigned mask : masks) {
            s.show = mask;
            Encode(data, s, roster);
            DrawCall(script, {}, data);
            std::puts(script.c_str());
        }
        s.enabled = false;
        Encode(data, s, roster);
        DrawCall(script, "RENDERER_EXPRESSION", data);
        std::puts(script.c_str());
        return 0;
    }
    Encode(data, s, roster);
    check(data == "{enabled:false}" && s.show == AllItems);
    s.enabled = true;
    s.scale = 101;
    s.rgba[0] = 12;
    Encode(data,s,roster);
    check(data.find("{enabled:true,scale:100,color:'0cffff',alpha:140/255") == 0);
    check(data.find("team:") == std::string::npos && data.find("local:") == std::string::npos);
    check(data.find("active:'m4a1_silencer',weapons:['ak47','m4a1_silencer','hegrenade','armor_helmet','defuser']") != std::string::npos);
    check(data.find("index:64,active:'revolver',weapons:['revolver','usp_silencer','armor']") != std::string::npos);
    check(data.find("index:65") == std::string::npos);
    // Exhaust the selection mask. The active item must also respect the filter.
    Roster example{};
    example.count = 1;
    example.players[0] = {1,6,{9,36,83,31,49,65535},31,true,true,true};
    for (unsigned mask = 0; mask <= AllItems; ++mask) {
        s.show = mask;
        Encode(data, s, example);
        const auto contains = [&](const char* text) { return data.find(text) != std::string::npos; };
        check(contains("'awp'") == ((mask & Primary) != 0));
        check(contains("'p250'") == ((mask & Pistol) != 0));
        check(contains("'frag_grenade'") == ((mask & Grenades) != 0));
        check(contains("active:'taser'") == ((mask & Zeus) != 0));
        check(contains("active:''") == ((mask & Zeus) == 0));
        check(contains("'c4'") == ((mask & C4) != 0));
        check(contains("'armor_helmet'") == ((mask & Armor) != 0) && !contains("'armor'"));
        check(contains("'defuser'") == ((mask & DefuseKit) != 0));
        check(contains("weapons:[]") == (mask == 0));
    }
    DrawCall(script, "(function(data){})", data);
    check(script.find("p.nlEquipmentRender=(function(data){})") != std::string::npos);
    DrawCall(script, {}, data);
    check(script.find("p.nlEquipmentRender=(") == std::string::npos);
    std::string badge_script;
    DrawCall(badge_script, "(function(data){})", "{enabled:true,badges:{s1:'NL'}}", Layer::Shared);
    check(badge_script.find("p.nlSharedRender=(function(data){})") != std::string::npos);
    check(badge_script.find("nlEquipmentRender") == std::string::npos);
    DrawCall(badge_script, {}, "{enabled:false}", Layer::Shared);
    check(badge_script.find("delete p.nlSharedRender;") != std::string::npos);
    check(badge_script.find("p.nlSharedRender=(") == std::string::npos);
    Refresh refresh;
    check(refresh.Due(10,false) && !refresh.Due(11,false) && refresh.Due(12,true));
    check(refresh.opening && refresh.Publish(12,false,false));
    refresh.Sent(12,true);
    check(!refresh.Due(111,true) && refresh.Due(112,true) && !refresh.Publish(112,false,false));
    check(!refresh.opening && (refresh.Publish(112,false,true) && refresh.Publish(112,true,false)));
    check(refresh.Publish(312,false,false) && refresh.Cleanup(313));
    refresh.Sent(313,false);
    check(!refresh.Due(314,false) && refresh.Due(563,false) && refresh.Cleanup(563));
    check(refresh.Due(813,false) && refresh.Cleanup(813) && !refresh.Cleanup(1063));
    check(refresh.Due(1064,true) && refresh.opening && refresh.Publish(1064,false,false));
    refresh.Sent(1064,true);
    check(refresh.Cleanup(1164) && !refresh.Cleanup(3664));
    refresh.Sent(3665,true);
    check(refresh.Cleanup(3765));
    refresh.Sent(3800,true);
    check(refresh.cleanup_left == 0 && refresh.displayed);

    api[11] = reinterpret_cast<void*>(&get_engine);
    engine[36] = reinterpret_cast<void*>(&valid);
    engine[56] = reinterpret_cast<void*>(&current);
    engine[113] = reinterpret_cast<void*>(&render);
    panel[9] = reinterpret_cast<void*>(&id);
    panel[25] = reinterpret_cast<void*>(&parent);
    Panorama ui;
    bool fresh = false;
    check(!ui.Bind(nullptr) && !ui.Resolve(fresh) && ui.Bind(&factory));
    check(ui.Resolve(fresh) && fresh && ui.Display(script.c_str()) && displayed == &hud);
    focus = &other;
    check(ui.Resolve(fresh) && !fresh);
    hud.valid = false;
    check(!ui.Resolve(fresh) && !ui.Display(script.c_str()));
    other.parent = &other;
    check(!ui.Resolve(fresh));
    Fake next{panel.data(),"CSGOHud"};
    target.parent = &next;
    focus = &target;
    check(ui.Resolve(fresh) && fresh && ui.Display(script.c_str()) && displayed == &next);
    std::printf("Passed %d HUD frame checks\n", checks);
}
