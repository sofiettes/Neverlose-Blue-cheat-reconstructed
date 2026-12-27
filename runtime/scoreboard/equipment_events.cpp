#include "equipment_events.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string_view>

namespace scoreboard {
namespace equipment_events {
// Prefixes of the CS:GO SDK interfaces, through the last method used here.
// https://github.com/alliedmodders/hl2sdk/blob/csgo/public/igameevents.h
struct Event {
    virtual ~Event() = default;
    virtual const char* GetName() const = 0;
    virtual bool IsReliable() const = 0;
    virtual bool IsLocal() const = 0;
    virtual bool IsEmpty(const char*) = 0;
    virtual bool GetBool(const char*, bool) = 0;
    virtual int GetInt(const char*, int) = 0;
    virtual std::uint64_t GetUint64(const char*, std::uint64_t) = 0;
    virtual float GetFloat(const char*, float) = 0;
    virtual const char* GetString(const char*, const char*) = 0;
};

struct Listener {
    virtual ~Listener() = default;
    virtual void FireGameEvent(Event*) = 0;
    virtual int GetEventDebugID() = 0;
};

struct Manager {
    virtual ~Manager() = default;
    virtual int LoadEventsFromFile(const char*) = 0;
    virtual void Reset() = 0;
    virtual bool AddListener(Listener*, const char*, bool) = 0;
    virtual bool FindListener(Listener*, const char*) = 0;
    virtual void RemoveListener(Listener*) = 0;
};

namespace {
bool Decode(Event& event, Change& out) {
    const char* name = event.GetName();
    if (!name) return false;
    const std::string_view kind(name);
    if (kind == "round_prestart" || kind == "round_start" || kind == "game_newmap" ||
        kind == "cs_game_disconnected") {
        out = {Action::Round, 0, 0};
        return true;
    }

    const int user = event.GetInt("userid", 0);
    if (user <= 0) return false;
    if (kind == "player_death") out = {Action::Death, user, 0};
    else if (kind == "player_spawn" || kind == "player_spawned") out = {Action::Spawn, user, 0};
    else if (kind == "player_disconnect" || kind == "player_team") out = {Action::Leave, user, 0};
    else if (kind == "bomb_pickup") out = {Action::Acquire, user, 49};
    else if (kind == "bomb_dropped" || kind == "bomb_planted") out = {Action::Remove, user, 49};
    else {
        const bool purchase = kind == "item_purchase";
        if (!purchase && kind != "item_pickup" && kind != "item_equip" && kind != "item_remove")
            return false;
        const int definition = purchase ? 0 : event.GetInt("defindex", 0);
        const char* item = event.GetString(purchase ? "weapon" : "item", "");
        const auto id = ItemId(item ? item : "", definition);
        if (!id) return false;
        const Action action = kind == "item_remove" ? Action::Remove :
                              kind == "item_equip" ? Action::Equip : Action::Acquire;
        out = {action, user, id};
    }
    return true;
}

class Collector final : public Listener {
    // Odd generations are active. Never hold the queue lock across SDK calls.
    std::atomic<unsigned> generation_{};
    std::mutex lock_;
    Changes queue_{};
public:
    int GetEventDebugID() override { return 42; } // EVENT_DEBUG_ID_INIT

    void FireGameEvent(Event* event) noexcept override {
        const unsigned before = generation_.load();
        if (!event || !(before & 1u)) return;
        Change change{};
        if (!Decode(*event, change)) return;
        std::lock_guard guard(lock_);
        if (generation_.load() != before || queue_.overflow) return;
        if (queue_.count == queue_.entries.size()) {
            // A missed lifecycle event invalidates the entire batch.
            queue_.count = 0;
            queue_.overflow = true;
            return;
        }
        queue_.entries[queue_.count++] = change;
    }

    void Activate() noexcept { ++generation_; }
    void Stop() noexcept {
        std::lock_guard guard(lock_);
        ++generation_;
        queue_ = {};
    }
    void Drain(Changes& output) noexcept {
        std::lock_guard guard(lock_);
        output = queue_;
        queue_ = {};
    }
};

Collector collector;
Manager* current{};

bool Subscribe(Manager& manager) {
    const auto add = [&manager](const char* name) {
        return manager.AddListener(&collector, name, false);
    };
    // Prefer a single reset before spawn and pickup events. Older event sets
    // may only offer round_start or player_spawned.
    if (!(add("round_prestart") || add("round_start")) || !add("game_newmap") ||
        !(add("player_spawn") || add("player_spawned")) || !add("player_death") ||
        !add("player_disconnect") || !add("player_team") || !add("item_remove")) return false;
    const bool purchases = add("item_purchase");
    const bool pickups = add("item_pickup");
    const bool equips = add("item_equip");
    if (!purchases && !pickups && !equips) return false;
    add("cs_game_disconnected");
    if (add("bomb_dropped") && add("bomb_planted")) add("bomb_pickup");
    return true;
}
}
}

bool ListenEquipment(void* manager) noexcept {
    using namespace equipment_events;
    auto* next = static_cast<Manager*>(manager);
    if (current == next) return current != nullptr;
    if (current) {
        collector.Stop();
        current->RemoveListener(&collector);
        current = nullptr;
    }
    if (!next) return false;
    if (!Subscribe(*next)) {
        next->RemoveListener(&collector);
        return false;
    }
    current = next;
    collector.Activate();
    return true;
}

void TakeEquipment(Changes& output) noexcept {
    equipment_events::collector.Drain(output);
}
}
