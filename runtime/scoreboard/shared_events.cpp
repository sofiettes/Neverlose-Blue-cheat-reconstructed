#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include "shared_events.hpp"
#include <atomic>
#include <cstring>

namespace scoreboard {
namespace {
// VEngineClient014::GetPlayerInfo. Never use player names or GUIDs in HUD code.
struct PlayerInfo {
    std::uint64_t version, xuid;
    char name[128];
    int user;
    char guid[33];
    std::uint32_t friends;
    char friend_name[128];
    bool bot, tv;
    std::uint32_t custom[4];
    std::uint8_t downloaded;
};
static_assert(sizeof(void*) == 4 && offsetof(PlayerInfo, user) == 144 &&
              offsetof(PlayerInfo, bot) == 316 && sizeof(PlayerInfo) >= 337);

// Only the two fields exposed by the application's event.entity and
// event.is_nl getters are used. No message content is read or retained.
struct EntityRef { std::byte unused[8]; int zero_based; };
struct PublicMarker { const EntityRef* entity; const void* unused; unsigned char is_nl; };
struct Notification {
    std::uint32_t kind;
    std::byte internal[40];
    const PublicMarker* value;
};
static_assert(offsetof(EntityRef, zero_based) == 8 && offsetof(PublicMarker, is_nl) == 8);
static_assert(offsetof(Notification, value) == 44 && sizeof(Notification) == 48);
constexpr std::uint32_t marker_event = 0xdb78e17f;
constexpr std::uintptr_t dispatch = 0x4150a570;
void* original_dispatch{};
std::atomic<void*> active_engine{};
SRWLOCK pending_lock = SRWLOCK_INIT;
Markers pending{};

void __cdecl Observe(const Notification* note) noexcept {
    auto* engine = active_engine.load(std::memory_order_acquire);
    if (!engine) return;
    int slot{};
    __try {
        if (!note || note->kind != marker_event || !note->value ||
            note->value->is_nl != 1 || !note->value->entity) return;
        const int index = note->value->entity->zero_based;
        if (index < 0 || index >= 64) return;
        slot = index + 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    const auto person = ReadOccupant(engine, slot);
    if (!person) return;
    AcquireSRWLockExclusive(&pending_lock);
    if (engine == active_engine.load(std::memory_order_relaxed)) pending[slot] = person;
    ReleaseSRWLockExclusive(&pending_lock);
}

// The dispatcher owns a by-value object with pointers into its own stack.
// Borrow its address and forward the original frame exactly once, in place.
__declspec(naked) void DispatchShared() {
    __asm {
        pushfd
        pushad
        lea eax, [esp + 40]
        push eax
        call Observe
        add esp, 4
        popad
        popfd
        jmp dword ptr [original_dispatch]
    }
}

bool Compatible(std::uintptr_t image = 0x412a0000) noexcept {
    // Pin the ABI to the supplied Win32 core, including the event constructor,
    // dispatcher frame and the application's two public property getters.
    const auto offset = image - 0x412a0000u;
    __try {
        return std::memcmp(reinterpret_cast<void*>(offset + dispatch), "\x55\x89\xe5\x53\x57\x56\x83\xec\x70", 9) == 0 &&
            std::memcmp(reinterpret_cast<void*>(offset + 0x4150a8ad), "\xc2\x30\x00", 3) == 0 &&
            std::memcmp(reinterpret_cast<void*>(offset + 0x415027ae),
                "\xc7\x00\x7f\xe1\x78\xdb\x8d\x4d\xd0\x89\x48\x2c\x89\x7d\xd0\x89\x75\xd4"
                "\x0f\xb6\x45\xf3\x88\x45\xd8\xb9\x18\xdb\x4f\x42\xe8\x9f\x7d\x00\x00", 35) == 0 &&
            std::memcmp(reinterpret_cast<void*>(offset + 0x419affd3), "\x8b\x02\x8b\x78\x08", 5) == 0 &&
            std::memcmp(reinterpret_cast<void*>(offset + 0x41940f04), "\x0f\xb6\x40\x08\xc3", 5) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}

bool InstallShared(BindCallback bind) noexcept {
    if (original_dispatch) return true;
    return bind && Compatible() &&
        bind(dispatch, reinterpret_cast<void*>(&DispatchShared), &original_dispatch, 0) &&
        original_dispatch;
}

Occupant ReadOccupant(void* engine, int index) noexcept {
    if (!engine || !ValidSlot(index)) return {};
    using Lookup = bool(__thiscall*)(void*, int, PlayerInfo*);
    __try {
        const auto method = reinterpret_cast<Lookup>((*static_cast<void***>(engine))[8]);
        PlayerInfo info{};
        if (method && method(engine, index, &info) && !info.bot && !info.tv &&
            info.user > 0 && info.xuid) return {info.xuid, info.user};
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return {};
}

void CollectMarkers(void* engine, Markers& output) noexcept {
    AcquireSRWLockExclusive(&pending_lock);
    if (engine && engine == active_engine.load(std::memory_order_relaxed)) output = pending;
    else output = {};
    pending = {};
    active_engine.store(engine, std::memory_order_release);
    ReleaseSRWLockExclusive(&pending_lock);
}
}
