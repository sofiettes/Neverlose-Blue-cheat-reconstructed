// Exercise the real compiled adapter against stub UI callbacks only.
#include "shared_events.cpp"
#include "frame.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

namespace {
using namespace scoreboard;
int checks{}, forwarded{}, reads{};
void check(bool ok) {
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "failed shared event check %d\n", checks);
        std::exit(1);
    }
}
void* methods[9]{};
void** engine = methods;
bool bot{}, tv{}, available{true};
bool __fastcall Lookup(void* self, void*, int slot, PlayerInfo* info) {
    ++reads;
    check(self == &engine && ValidSlot(slot));
    info->xuid = 76561198000000000ull + slot;
    info->user = slot + 100;
    info->bot = bot;
    info->tv = tv;
    return available;
}
Notification expected{};
int __fastcall Original(void* self, void*, Notification note) {
    check(self == &engine && std::memcmp(&note, &expected, sizeof(note)) == 0);
    return ++forwarded;
}
void Fire(const PublicMarker* event, std::uint32_t kind = marker_event) {
    expected.kind = kind;
    expected.value = event;
    std::memset(expected.internal, 0x43, sizeof(expected.internal));
    using Invoke = int(__fastcall*)(void*, void*, Notification);
    auto callback = reinterpret_cast<Invoke>(static_cast<void*>(&DispatchShared));
    int before = forwarded;
    const int result = callback(&engine, nullptr, expected);
    check(result == before + 1 && forwarded == result);
}

void Frames() {
    SharedBadges badges;
    Markers fresh;
    std::string data, script;
    auto publish = [&](bool enabled, bool install = false) {
        CollectMarkers(enabled ? &engine : nullptr, fresh);
        badges.Frame(data, enabled, 1, fresh, &engine, ReadOccupant);
        DrawCall(script, install ? "RENDERER_EXPRESSION" : "", data, Layer::Shared);
        std::puts(script.c_str());
    };
    publish(true, true);
    EntityRef player{{}, 1};
    PublicMarker event{&player, nullptr, 1};
    Fire(&event);
    publish(true);
    event.is_nl = 0;
    Fire(&event);
    publish(true);
    available = false;
    publish(true);
    publish(false);
}
}

int main(int argc, char** argv) {
    using namespace scoreboard;
    original_dispatch = reinterpret_cast<void*>(&Original);
    methods[8] = reinterpret_cast<void*>(&Lookup);
    if (argc == 2 && !std::strcmp(argv[1], "--frames")) {
        Frames();
        return 0;
    }
    if (argc > 1) {
        // Compare pinned layout bytes as data. Never load or execute the core.
        std::ifstream input(argv[1], std::ios::binary);
        std::vector<char> image(0x720000);
        check(static_cast<bool>(input.read(image.data(), image.size())));
        auto base = reinterpret_cast<std::uintptr_t>(image.data());
        check(Compatible(base));
        image[dispatch - 0x412a0000] = 0;
        check(!Compatible(base));
    }
    Markers fresh;
    EntityRef player{};
    PublicMarker event{&player, nullptr, 1};
    Fire(&event);
    check(!reads);
    CollectMarkers(&engine, fresh);
    check(fresh == Markers{});
    Fire(nullptr);
    Fire(&event, 1);
    event.is_nl = 0;
    Fire(&event);
    event.is_nl = 2;
    Fire(&event);
    event.is_nl = 1;
    player.zero_based = -1;
    Fire(&event);
    player.zero_based = 64;
    Fire(&event);
    check(!reads);
    player.zero_based = 0;
    bot = true;
    Fire(&event);
    bot = false;
    tv = true;
    Fire(&event);
    tv = false;
    available = false;
    Fire(&event);
    available = true;
    CollectMarkers(&engine, fresh);
    check(reads == 3 && fresh == Markers{});
    for (int i = 0; i < 8192; ++i) {
        player.zero_based = i % 64;
        Fire(&event);
    }
    CollectMarkers(&engine, fresh);
    for (int slot = 1; slot <= 64; ++slot)
        check(fresh[slot] == Occupant{76561198000000000ull + slot, 100 + slot});
    CollectMarkers(&engine, fresh);
    check(fresh == Markers{});
    Fire(&event);
    CollectMarkers(nullptr, fresh);
    check(fresh == Markers{});
    Fire(&event);
    CollectMarkers(&engine, fresh);
    check(fresh == Markers{});
    std::printf("Passed %d native event checks, forwarded %d notifications\n", checks, forwarded);
}
