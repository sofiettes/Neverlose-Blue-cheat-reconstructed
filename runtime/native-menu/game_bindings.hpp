#pragma once

#include "fc/straight_throw.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>

namespace nl_supertoss {

struct RecvTable;
// Source SDK receive-table metadata. These declarations describe the x86 ABI.
struct RecvProp {
    const char* name{};
    int type{}, flags{}, string_capacity{};
    bool inside_array{};
    void* extra{};
    RecvProp* array_property{};
    void* array_length{}, *proxy{}, *table_proxy{};
    const RecvTable* table{};
    int offset{}, stride{}, elements{};
    const char* array_name{};
};
struct RecvTable {
    const RecvProp* properties{};
    int count{};
    void* decoder{};
    const char* name{};
    bool initialized{}, in_main_list{};
};
struct ClientClass {
    void* create{}, *create_event{};
    const char* name{};
    const RecvTable* table{};
    const ClientClass* next{};
    int id{};
};

struct Snapshot {
    fc::StraightThrowInput input;
    uintptr_t player_id{}, weapon_id{};
    // A positive time indicates a scheduled throw. Holding a grenade can
    // still provide a valid prediction snapshot with no throw scheduled.
    float throw_time{};
    int grenade_id{};
    bool pin_pulled{};
    bool airborne{}; // Only true with a readable, clear FL_ONGROUND flag.
};

struct PlayerMotion {
    uintptr_t identity{};
    float x{}, y{}, z{}, vx{}, vy{}, vz{}, simulation_time{};
    bool velocity_valid{}, time_valid{}, grounded{}, ground_known{};
};

// These fields are not exposed as ordinary receive properties. The host must
// supply offsets established for its client, or initialization fails.
struct EntityLayout {
    std::optional<size_t> movement_type;
    std::optional<size_t> absolute_velocity;
};

// The host supplies established interface calls. No function is resolved by
// guessing a virtual index. read must report inaccessible memory as false.
struct GameRuntime {
    void* context{};
    const ClientClass* (*classes)(void*){};
    int (*local_player)(void*){};
    const void* (*entity_by_index)(void*, int){};
    const void* (*entity_by_handle)(void*, uint32_t){};
    const void* (*weapon_info)(void*, unsigned int){};
    bool (*read)(void*, const void*, void*, size_t){};
    bool (*get_camera)(void*, fc::ThrowAngles&){};
    bool (*set_camera)(void*, const fc::ThrowAngles&){};
    bool (*third_person)(void*, bool&){};
};

class GameBindings {
public:
    // Both calls clear the optional diagnostic on success, including valid
    // inactive snapshots. On failure it points to a static string literal.
    bool Initialize(GameRuntime runtime, EntityLayout layout, const char** diagnostic = nullptr);
    void Reset() noexcept;
    bool Ready() const noexcept { return ready_; }
    // Command-only samples use the command as a neutral camera and skip both
    // view getters. Only full samples are suitable for presentation.
    std::optional<Snapshot> Read(fc::ThrowAngles command, fc::ThrowMovement movement,
                                 const char** diagnostic = nullptr, bool command_only = false) const;
    bool Enemy(uintptr_t player, int index) const;
    // Zero selects the local player. Other slots must pass the enemy checks.
    bool Motion(uintptr_t player, int index, PlayerMotion& out) const;
    bool GetCamera(fc::ThrowAngles&) const;
    bool SetCamera(const fc::ThrowAngles&) const;
    bool IsThirdPerson(bool&) const;

private:
    std::optional<size_t> Property(const char* table, const char* property) const;
    const void* CheckedPlayer(uintptr_t player, int index) const;
    bool Copy(const void* source, void* output, size_t size) const;
    GameRuntime runtime_{};
    EntityLayout layout_{};
    size_t life_{}, health_{}, weapon_{}, definition_{}, strength_{}, throw_time_{};
    std::optional<size_t> pin_, team_, immunity_;
    std::optional<size_t> origin_, velocity_, simulation_time_, flags_;
    bool ready_{};
};

} // namespace nl_supertoss
