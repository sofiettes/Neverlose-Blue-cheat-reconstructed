#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include "native_runtime.hpp"
#include <cmath>
#include <cstring>
#include <limits>

namespace nl_supertoss {
namespace {
static_assert(sizeof(void*) == 4 && sizeof(fc::ThrowAngles) == 12);

struct Module {
    uintptr_t base{};
    size_t size{};
    bool Contains(uintptr_t address, size_t count = 1) const noexcept {
        return address >= base && count <= size && address - base <= size - count;
    }
};

bool copy(const void* source, void* output, size_t size) noexcept {
    if (!source || !output || !size) return false;
    __try { std::memcpy(output, source, size); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

template<class T> bool load(uintptr_t address, T& output) noexcept {
    return copy(reinterpret_cast<const void*>(address), &output, sizeof(output));
}

bool module(const char* name, DWORD timestamp, DWORD size, Module& output) noexcept {
    Module value;
    value.base = reinterpret_cast<uintptr_t>(GetModuleHandleA(name));
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS32 headers{};
    if (!value.base || !load(value.base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < static_cast<LONG>(sizeof(dos)) || dos.e_lfanew > 0x1000 ||
        !load(value.base + static_cast<size_t>(dos.e_lfanew), headers) ||
        headers.Signature != IMAGE_NT_SIGNATURE ||
        headers.FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        headers.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        headers.FileHeader.TimeDateStamp != timestamp ||
        headers.OptionalHeader.SizeOfImage != size) return false;
    value.size = size;
    output = value;
    return true;
}

uintptr_t method(const void* object, size_t slot) noexcept {
    uintptr_t table{}, function{};
    if (!copy(object, &table, sizeof(table)) || slot > 255 ||
        table > std::numeric_limits<uintptr_t>::max() - slot * sizeof(uintptr_t) ||
        !load(table + slot * sizeof(uintptr_t), function)) return 0;
    return function;
}

void* interface_object(const Module& image, const char* version) noexcept {
    using Factory = void*(__cdecl*)(const char*, int*);
    const auto factory = reinterpret_cast<Factory>(GetProcAddress(
        reinterpret_cast<HMODULE>(image.base), "CreateInterface"));
    if (!factory) return nullptr;
    __try { return factory(version, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

} // namespace

const char* detail::ResolveWeaponSystem(const void* image, size_t size, void*& output) noexcept {
    output = nullptr;
    const Module client{reinterpret_cast<uintptr_t>(image), size};
    constexpr auto invalid = "invalid weapon information section layout";
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS32 headers{};
    if (!image || size > std::numeric_limits<uintptr_t>::max() - client.base ||
        size < sizeof(dos) || !load(client.base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < static_cast<LONG>(sizeof(dos)) || dos.e_lfanew > 0x1000 ||
        !client.Contains(client.base + dos.e_lfanew, sizeof(headers)) ||
        !load(client.base + dos.e_lfanew, headers) || headers.Signature != IMAGE_NT_SIGNATURE ||
        headers.FileHeader.NumberOfSections > 32 ||
        headers.FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER32)) return invalid;
    const uintptr_t sections = client.base + static_cast<size_t>(dos.e_lfanew) +
        sizeof(headers);
    if (!client.Contains(sections, headers.FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER)))
        return invalid;
    uintptr_t object{};
    for (size_t section = 0; section < headers.FileHeader.NumberOfSections; ++section) {
        IMAGE_SECTION_HEADER description{};
        if (!load(sections + section * sizeof(description), description)) return invalid;
        if (!(description.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uintptr_t start = client.base + description.VirtualAddress;
        const size_t count = description.Misc.VirtualSize;
        if (!client.Contains(start, count) || count > 32u * 1024u * 1024u) return invalid;
        __try {
            const auto* bytes = reinterpret_cast<const unsigned char*>(start);
            for (size_t i = 0; i + 20 <= count; ++i) {
                if (bytes[i] != 0x8B || bytes[i + 1] != 0x35 || bytes[i + 6] != 0xFF ||
                    bytes[i + 7] != 0x10 || bytes[i + 8] != 0x0F ||
                    bytes[i + 9] != 0xB7 || bytes[i + 10] != 0xC0 || bytes[i + 11] != 0xB9 ||
                    bytes[i + 16] != 0x50 || bytes[i + 17] != 0xFF ||
                    bytes[i + 18] != 0x56 || bytes[i + 19] != 0x08) continue;
                // The client loads the vtable from [object] but passes object itself
                // as 'this'. The supplied Lua library likewise reads the operand once.
                uintptr_t candidate{}, receiver{};
                std::memcpy(&candidate, bytes + i + 2, sizeof(candidate));
                std::memcpy(&receiver, bytes + i + 12, sizeof(receiver));
                if (candidate != receiver || !client.Contains(candidate, sizeof(uintptr_t)))
                    return "invalid weapon information receiver";
                if (object && object != candidate) return "conflicting weapon information receivers";
                object = candidate;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { return "weapon information section unreadable"; }
    }
    if (!object) return "weapon information call site missing";
    uintptr_t table{}, getter{};
    if (!load(object, table) || !client.Contains(table, 3 * sizeof(uintptr_t)))
        return "weapon information table unavailable";
    if (!load(table + 2 * sizeof(uintptr_t), getter) || !client.Contains(getter))
        return "weapon information getter unavailable";
    output = reinterpret_cast<void*>(object);
    return nullptr;
}

void NativeRuntime::Reset() noexcept {
    bindings_.Reset();
    client_ = engine_ = entities_ = input_ = client_mode_ = weapons_ = nullptr;
    failure_ = "not initialized";
}

bool NativeRuntime::Initialize() noexcept {
    Reset();
    Module client, engine;
    if (!module("client.dll", 0x65272025, 0x5509000, client)) {
        failure_ = "unsupported or unloaded client.dll";
        return false;
    }
    if (!module("engine.dll", 0x64EE7E86, 0x39C0000, engine)) {
        failure_ = "unsupported or unloaded engine.dll";
        return false;
    }
    client_ = interface_object(client, "VClient018");
    engine_ = interface_object(engine, "VEngineClient014");
    entities_ = interface_object(client, "VClientEntityList003");
    if (!client_ || !engine_ || !entities_ ||
        method(client_, 8) != client.base + 0x260A50 ||
        method(engine_, 12) != engine.base + 0xB6800 ||
        method(engine_, 18) != engine.base + 0xB6940 ||
        method(engine_, 19) != engine.base + 0xB69A0 ||
        method(entities_, 3) != client.base + 0x26D970 ||
        method(entities_, 4) != client.base + 0x26DA50) {
        failure_ = "native interface layout does not match supported client";
        return false;
    }
    const uintptr_t input_accessor = method(client_, 16), mode_accessor = method(client_, 10);
    unsigned char input_prefix{}, mode_prefix[5]{};
    uintptr_t input{}, mode_cell{}, mode{};
    const unsigned char expected_mode[] = {0x55, 0x8B, 0xEC, 0x8B, 0x0D};
    if (input_accessor != client.base + 0x260A60 || mode_accessor != client.base + 0x260730 ||
        !load(input_accessor, input_prefix) || input_prefix != 0xA1 ||
        !copy(reinterpret_cast<void*>(mode_accessor), mode_prefix, sizeof(mode_prefix)) ||
        std::memcmp(mode_prefix, expected_mode, sizeof(mode_prefix)) != 0 ||
        !load(input_accessor + 1, input) || !client.Contains(input, sizeof(uintptr_t)) ||
        !load(mode_accessor + 5, mode_cell) || !client.Contains(mode_cell, sizeof(uintptr_t)) ||
        !load(mode_cell, mode) || !mode ||
        method(reinterpret_cast<void*>(input), 32) != client.base + 0x2F8940) {
        failure_ = "input or client-mode interface is unavailable";
        return false;
    }
    input_ = reinterpret_cast<void*>(input);
    client_mode_ = reinterpret_cast<void*>(mode);
    failure_ = detail::ResolveWeaponSystem(reinterpret_cast<void*>(client.base), client.size, weapons_);
    if (failure_) return false;
    GameRuntime runtime{this, &Classes, &LocalPlayer, &EntityByIndex, &EntityByHandle,
                        &WeaponInfo, &Copy, &Camera, &ApplyCamera, &ThirdPerson};
    if (!bindings_.Initialize(runtime, EntityLayout{0x25C, 0x94}, &failure_)) {
        if (!failure_) failure_ = "required player or grenade receive properties are unavailable";
        return false;
    }
    failure_ = nullptr;
    return true;
}

GameRuntime NativeRuntime::EquipmentApi() noexcept {
    if (!Ready()) return {};
    return {this, &Classes, &LocalPlayer, &EntityByIndex, &EntityByHandle, nullptr, &Copy};
}

const ClientClass* NativeRuntime::Classes(void* context) {
    auto* self = static_cast<NativeRuntime*>(context);
    using Fn = const ClientClass*(__thiscall*)(void*);
    __try { return reinterpret_cast<Fn>(method(self->client_, 8))(self->client_); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

int NativeRuntime::LocalPlayer(void* context) {
    auto* self = static_cast<NativeRuntime*>(context);
    using Fn = int(__thiscall*)(void*);
    __try { return reinterpret_cast<Fn>(method(self->engine_, 12))(self->engine_); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

const void* NativeRuntime::EntityByIndex(void* context, int index) {
    auto* self = static_cast<NativeRuntime*>(context);
    using Fn = void*(__thiscall*)(void*, int);
    __try { return reinterpret_cast<Fn>(method(self->entities_, 3))(self->entities_, index); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

const void* NativeRuntime::EntityByHandle(void* context, uint32_t handle) {
    auto* self = static_cast<NativeRuntime*>(context);
    using Fn = void*(__thiscall*)(void*, uint32_t);
    __try { return reinterpret_cast<Fn>(method(self->entities_, 4))(self->entities_, handle); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

const void* NativeRuntime::WeaponInfo(void* context, unsigned int definition) {
    auto* self = static_cast<NativeRuntime*>(context);
    using Fn = void*(__thiscall*)(void*, unsigned int);
    __try { return reinterpret_cast<Fn>(method(self->weapons_, 2))(self->weapons_, definition); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

bool NativeRuntime::Copy(void*, const void* source, void* output, size_t size) {
    return copy(source, output, size);
}

bool NativeRuntime::Camera(void* context, fc::ThrowAngles& output) {
    auto* self = static_cast<NativeRuntime*>(context);
    using Fn = void(__thiscall*)(void*, fc::ThrowAngles&);
    output = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::quiet_NaN(),
              std::numeric_limits<float>::quiet_NaN()};
    __try {
        reinterpret_cast<Fn>(method(self->engine_, 18))(self->engine_, output);
        return std::isfinite(output.pitch) && std::isfinite(output.yaw) && std::isfinite(output.roll);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool NativeRuntime::ApplyCamera(void* context, const fc::ThrowAngles& value) {
    auto* self = static_cast<NativeRuntime*>(context);
    using Fn = void(__thiscall*)(void*, const fc::ThrowAngles&);
    __try {
        reinterpret_cast<Fn>(method(self->engine_, 19))(self->engine_, value);
        fc::ThrowAngles observed{};
        return Camera(context, observed) && std::abs(observed.pitch - value.pitch) <= 0.001f &&
            std::abs(std::remainder(static_cast<double>(observed.yaw) - value.yaw, 360.0)) <= 0.001 &&
            std::abs(observed.roll - value.roll) <= 0.001f;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool NativeRuntime::ThirdPerson(void* context, bool& output) {
    auto* self = static_cast<NativeRuntime*>(context);
    using Fn = int(__thiscall*)(void*, int);
    __try { output = reinterpret_cast<Fn>(method(self->input_, 32))(self->input_, 0) != 0; return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

std::optional<Snapshot> NativeRuntime::Read(fc::ThrowAngles command, fc::ThrowMovement movement,
                                             const char** diagnostic, bool command_only) const {
    return bindings_.Read(command, movement, diagnostic, command_only);
}
bool NativeRuntime::GetCamera(fc::ThrowAngles& output) const { return bindings_.GetCamera(output); }
bool NativeRuntime::SetCamera(const fc::ThrowAngles& value) const { return bindings_.SetCamera(value); }
bool NativeRuntime::IsThirdPerson(bool& output) const { return bindings_.IsThirdPerson(output); }
bool NativeRuntime::Enemy(uintptr_t player, int index) const { return bindings_.Enemy(player, index); }
bool NativeRuntime::Motion(uintptr_t player, int index, PlayerMotion& out) const {
    return bindings_.Motion(player, index, out);
}

} // namespace nl_supertoss
