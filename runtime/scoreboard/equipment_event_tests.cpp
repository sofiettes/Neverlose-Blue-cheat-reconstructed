// Offline SDK fakes. This translation unit includes the adapter exactly once.
#include "equipment_events.cpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace {
using namespace scoreboard;
using namespace scoreboard::equipment_events;
using std::string_view;
int checks{};

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Equipment events: %s\n", message);
        std::exit(1);
    }
    ++checks;
}

struct FakeEvent final : Event {
    const char* name;
    int user;
    const char* item;
    int definition;
    const char* weapon{};
    void (*during_read)(){};
    FakeEvent(const char* type, int id = 0, const char* value = "", int index = 0)
        : name(type), user(id), item(value), definition(index) {}
    const char* GetName() const override { return name; }
    bool IsReliable() const override { return true; }
    bool IsLocal() const override { return false; }
    bool IsEmpty(const char*) override { return false; }
    bool GetBool(const char*, bool fallback) override { return fallback; }
    int GetInt(const char* key, int fallback) override {
        if (during_read) during_read();
        if (string_view(key) == "userid") return user;
        if (string_view(key) == "defindex") return definition;
        return fallback;
    }
    std::uint64_t GetUint64(const char*, std::uint64_t fallback) override { return fallback; }
    float GetFloat(const char*, float fallback) override { return fallback; }
    const char* GetString(const char* key, const char* fallback) override {
        if (string_view(key) == "weapon") return weapon;
        if (string_view(key) == "item") return item;
        return fallback;
    }
};

struct FakeManager final : Manager {
    Listener* receiver{};
    unsigned removes{};
    std::vector<string_view> unavailable, names;

    int LoadEventsFromFile(const char*) override { std::abort(); }
    void Reset() override { std::abort(); }
    bool FindListener(Listener*, const char*) override { std::abort(); }
    bool AddListener(Listener* listener, const char* name, bool server) override {
        check(!server && listener && listener->GetEventDebugID() == 42, "wrong subscription type");
        check(!receiver || receiver == listener, "more than one listener");
        check(!has(name), "duplicate subscription");
        receiver = listener;
        for (auto missing : unavailable) if (missing == name) return false;
        names.emplace_back(name);
        return true;
    }
    void RemoveListener(Listener* listener) override {
        check(receiver == listener, "removed a different listener");
        ++removes;
        receiver = nullptr;
        names.clear();
    }
    bool has(string_view key) const {
        for (auto name : names) if (name == key) return true;
        return false;
    }
    void emit(FakeEvent event) const {
        check(receiver && has(event.name), "unregistered event");
        receiver->FireGameEvent(&event);
    }
};

void delivery() {
    FakeManager manager;
    check(ListenEquipment(&manager) && ListenEquipment(&manager), "registration failed");
    check(!manager.has("round_start"), "late duplicate round reset");
    manager.emit({"round_prestart"});
    manager.emit({"player_spawn", 312});
    FakeEvent purchase("item_purchase", 312, "wrong_key");
    purchase.weapon = "weapon_ak47";
    manager.emit(purchase);
    manager.emit({"item_pickup", 312, "flashbang"});
    manager.emit({"item_equip", 312, nullptr, 7});
    manager.emit({"item_remove", 312, "ak47", 7});
    manager.emit({"bomb_pickup", 312});
    manager.emit({"bomb_dropped", 312});
    manager.emit({"bomb_planted", 577});
    manager.emit({"player_death", 312});
    manager.emit({"player_team", 577});
    manager.emit({"player_disconnect", 312});
    manager.emit({"game_newmap"});
    manager.emit({"cs_game_disconnected"});
    manager.emit({"item_pickup", -1, "ak47"});
    manager.emit({"item_remove", 42, "invalid_item"});
    manager.emit({"player_death"});
    manager.receiver->FireGameEvent(nullptr);
    FakeEvent missing(nullptr, 42);
    manager.receiver->FireGameEvent(&missing);

    Changes batch;
    TakeEquipment(batch);
    constexpr Change expected[]{
        {Action::Round}, {Action::Spawn,312}, {Action::Acquire,312,7},
        {Action::Acquire,312,43}, {Action::Equip,312,7}, {Action::Remove,312,7},
        {Action::Acquire,312,49}, {Action::Remove,312,49}, {Action::Remove,577,49},
        {Action::Death,312}, {Action::Leave,577}, {Action::Leave,312},
        {Action::Round}, {Action::Round}
    };
    check(!batch.overflow && batch.count == std::size(expected), "incorrect event count");
    for (unsigned i = 0; i < batch.count; ++i) {
        const auto& a = batch.entries[i];
        const auto& b = expected[i];
        check(a.action == b.action && a.user == b.user && a.item == b.item, "event fields or order");
    }
    TakeEquipment(batch);
    check(!batch.count && !batch.overflow, "events delivered twice");
    manager.emit({"player_death", 7});
    check(!ListenEquipment(nullptr) && !ListenEquipment(nullptr), "unsubscribe failed");
    TakeEquipment(batch);
    check(!batch.count && !batch.overflow && manager.removes == 1, "unsubscribe leaked state");
}

void lifetime() {
    FakeManager first, second;
    for (const char* required : {"player_death", "player_disconnect", "player_team",
                                  "game_newmap", "item_remove"}) {
        first.unavailable = {required};
        check(!ListenEquipment(&first) && !first.receiver, "missing lifecycle subscription");
    }
    first.unavailable = {"round_prestart", "round_start"};
    check(!ListenEquipment(&first) && !first.receiver, "missing round reset");
    first.unavailable = {"player_spawn", "player_spawned"};
    check(!ListenEquipment(&first) && !first.receiver, "missing spawn reset");
    first.unavailable = {"item_equip", "item_pickup", "item_purchase"};
    check(!ListenEquipment(&first) && !first.receiver, "no inventory events available");
    first.unavailable = {"round_prestart", "player_spawn", "item_equip", "bomb_dropped"};
    check(ListenEquipment(&first) && !first.has("bomb_pickup"), "registration retry failed");
    first.emit({"round_start"});
    first.emit({"player_spawned", 90});
    Changes batch;
    TakeEquipment(batch);
    check(batch.count == 2 && batch.entries[0].action == Action::Round &&
          batch.entries[1].action == Action::Spawn, "fallback event names");
    first.emit({"item_pickup", 90, "ak47"});
    check(ListenEquipment(&second) && !first.receiver && second.receiver, "replacement failed");
    TakeEquipment(batch);
    check(batch.count == 0, "old manager leaked equipment");
    FakeEvent in_flight("player_death", 90);
    in_flight.during_read = [] { ListenEquipment(nullptr); };
    second.emit(in_flight);
    TakeEquipment(batch);
    check(!second.receiver && !batch.count, "late callback survived unsubscribe");
}

void bounded_queue() {
    FakeManager manager;
    check(ListenEquipment(&manager), "buffer setup failed");
    Changes batch;
    FakeEvent event("player_death", 10);
    auto* receiver = manager.receiver;
    for (unsigned i = 0; i < batch.entries.size(); ++i) receiver->FireGameEvent(&event);
    TakeEquipment(batch);
    check(!batch.overflow && batch.count == batch.entries.size(), "capacity boundary");
    for (unsigned i = 0; i <= batch.entries.size(); ++i) receiver->FireGameEvent(&event);
    receiver->FireGameEvent(&event);
    TakeEquipment(batch);
    check(batch.overflow && batch.count == 0, "partial batch after overflow");

    std::array<std::thread, 4> senders;
    for (int i = 0; i < 4; ++i) {
        senders[i] = std::thread([receiver, i] {
            FakeEvent spawn("player_spawn", i + 1);
            for (int n = 0; n < 64; ++n) receiver->FireGameEvent(&spawn);
        });
    }
    for (auto& sender : senders) sender.join();
    TakeEquipment(batch);
    check(!batch.overflow && batch.count == 256, "concurrent callbacks dropped events");
    int seen[4]{};
    for (unsigned i = 0; i < batch.count; ++i) {
        const auto& e = batch.entries[i];
        check(e.action == Action::Spawn && e.user >= 1 && e.user <= 4, "corrupt concurrent event");
        ++seen[e.user - 1];
    }
    for (int n : seen) check(n == 64, "incorrect per-user count");
    ListenEquipment(nullptr);
}
}

int main() {
    delivery();
    lifetime();
    bounded_queue();
    std::printf("Passed %d equipment event checks\n", checks);
}
