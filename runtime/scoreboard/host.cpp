#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include "host.hpp"
#include "inventory.hpp"
#include "frame.hpp"
#include "panorama.hpp"
#include "shared_events.hpp"
#include "equipment_events.hpp"

namespace scoreboard {
namespace {
std::string_view Renderer(unsigned id) noexcept {
    HMODULE module{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&Renderer), &module)) return {};
    auto resource = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    if (!resource) return {};
    auto memory = LoadResource(module, resource);
    auto bytes = memory ? static_cast<const char*>(LockResource(memory)) : nullptr;
    return bytes ? std::string_view(bytes, SizeofResource(module, resource)) : std::string_view{};
}

Panorama::Fetch Factory(const wchar_t* name) noexcept {
    const auto dll = GetModuleHandleW(name);
    const auto proc = dll ? GetProcAddress(dll, "CreateInterface") : nullptr;
    Panorama::Fetch factory{};
    static_assert(sizeof(proc) == sizeof(factory));
    std::memcpy(&factory, &proc, sizeof(factory));
    return factory;
}

struct Overlay {
    Refresh refresh;
    Panorama ui;
    std::uint64_t renew{};
    std::string data, previous, script;

    void Send(std::uint64_t now, bool enabled, Layer layer, std::string_view renderer) {
        if (renderer.empty()) return;
        bool fresh = false;
        if (!ui.Bind(Factory(L"panorama.dll")) || !ui.Resolve(fresh)) return;
        if (!refresh.Publish(now, previous != data, fresh)) return;
        // Reinstall on a new HUD, on opening or after a panel context reload.
        const bool install = fresh || refresh.opening || !refresh.displayed || now >= renew;
        DrawCall(script, install ? renderer : std::string_view{}, data, layer);
        if (ui.Display(script.c_str())) {
            if (install) renew = now + 10000;
            previous.swap(data);
            refresh.Sent(now, enabled);
        }
    }
};

struct Equipment : Overlay {
    Inventory inventory;
    Roster roster;
    EquipmentHistory history;
    Changes changes;
    CoverageMap coverage{};
    bool have_inventory{}, listening{};
    void* source{}, *engine{};
    std::uint64_t retry{}, retry_events{};

    void ResetHistory() {
        if (listening) ListenEquipment(nullptr);
        listening = false;
        history.Clear();
        retry_events = 0;
    }

    void Sample(const nl_supertoss::GameRuntime& game, std::uint64_t now) {
        const int self = game.local_player ? game.local_player(game.context) : 0;
        if (!ValidSlot(self)) {
            ResetHistory();
            roster.count = 0;
            return;
        }
        if ((!engine || !listening) && now >= retry_events) {
            retry_events = now + 2500;
            if (auto factory = Factory(L"engine.dll")) {
                engine = factory("VEngineClient014", nullptr);
                if (engine) listening = ListenEquipment(factory("GAMEEVENTSMANAGER002", nullptr));
            }
        }
        inventory.Sample(roster, &coverage);
        if (!engine) return;
        Markers people{};
        for (int i = 1; i <= 64; ++i) people[i] = ReadOccupant(engine, i);
        TakeEquipment(changes);
        history.Merge(roster, coverage, people, self, changes, now, listening);
    }

    void Update(const nl_supertoss::GameRuntime& game, std::uint64_t now, Settings settings) {
        if (game.context != source || (!settings.enabled && (listening || refresh.displayed)))
            ResetHistory();
        if (settings.enabled && (!have_inventory || game.context != source)) {
            if (now < retry) return;
            retry = now + 2000;
            source = game.context;
            have_inventory = game.classes && inventory.Initialize(game);
            if (!have_inventory) settings.enabled = false;
        }
        if (!settings.enabled && !refresh.Cleanup(now)) return;
        static const auto renderer = Renderer(301);
        if (settings.enabled) Sample(game, now);
        Encode(data, settings, roster);
        Send(now, settings.enabled, Layer::Equipment, renderer);
    }
};

struct Badges : Overlay {
    SharedBadges badges;
    void* engine{};
    bool listening{};
    void Update(const nl_supertoss::GameRuntime& game, std::uint64_t now, bool enabled) {
        if (!enabled && !listening && !refresh.displayed && !refresh.cleanup_left) return;
        if (enabled && !engine) {
            if (auto factory = Factory(L"engine.dll")) engine = factory("VEngineClient014", nullptr);
        }
        const int self = enabled && engine && game.local_player ? game.local_player(game.context) : 0;
        listening = enabled && ValidSlot(self);
        Markers fresh;
        CollectMarkers(listening ? engine : nullptr, fresh);
        const bool active = badges.Frame(data, listening, self, fresh, engine, ReadOccupant);
        if (!active && !refresh.Cleanup(now)) return;
        static const auto renderer = Renderer(302);
        Send(now, active, Layer::Shared, renderer);
    }
};

void UpdateBadges(Badges& badges, const nl_supertoss::GameRuntime& game,
                  std::uint64_t now, bool enabled) {
    static bool incompatible{};
    if (incompatible) return;
    __try { badges.Update(game, now, enabled); }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        incompatible = true;
        Markers ignored{};
        CollectMarkers(nullptr, ignored);
    }
}

void Update(const nl_supertoss::GameRuntime& game, bool held) noexcept {
    try {
        static Equipment equipment;
        static Badges badges;
        const auto now = GetTickCount64();
        const bool equipment_due = equipment.refresh.Due(now, held);
        const bool badges_due = badges.refresh.Due(now, held);
        if (!equipment_due && !badges_due) return;
        const auto settings = Published();
        if (badges_due) UpdateBadges(badges, game, now, settings.shared);
        if (equipment_due) equipment.Update(game, now, settings);
    } catch (...) {
        // A transient allocation failure must not change the player's input.
    }
}
}

void StopEquipment() noexcept {
    if (!GetModuleHandleW(L"engine.dll")) return;
    __try { ListenEquipment(nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void Tick(const nl_supertoss::GameRuntime& game, bool held) noexcept {
    static volatile LONG running{};
    if (InterlockedCompareExchange(&running, 1, 0) != 0) return;
    __try { Update(game, held); }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        // Stop this optional display on an incompatible legacy UI.
        InterlockedExchange(&running, -1);
        return;
    }
    InterlockedExchange(&running, 0);
}
}
