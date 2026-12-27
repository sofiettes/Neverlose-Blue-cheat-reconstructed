#pragma once

#include "game_bindings.hpp"

namespace nl_supertoss {

namespace detail {
// Returns a failure description, or null and the validated object on success.
const char* ResolveWeaponSystem(const void* image, size_t size, void*& output) noexcept;
}

// Resolves the exported interfaces of the supported local client build.
// This adapter does not install callbacks or modify native code.
class NativeRuntime {
public:
    bool Initialize() noexcept;
    void Reset() noexcept;
    bool Ready() const noexcept { return bindings_.Ready(); }
    const char* Failure() const noexcept { return failure_; }
    std::optional<Snapshot> Read(fc::ThrowAngles command, fc::ThrowMovement movement,
                                 const char** diagnostic = nullptr, bool command_only = false) const;
    bool GetCamera(fc::ThrowAngles& output) const;
    bool SetCamera(const fc::ThrowAngles& value) const;
    bool IsThirdPerson(bool& output) const;
    bool Enemy(uintptr_t player, int index) const;
    bool Motion(uintptr_t player, int index, PlayerMotion& out) const;
    GameRuntime EquipmentApi() noexcept;
    void* ClientInterface() const noexcept { return Ready() ? client_ : nullptr; }
    void* ClientMode() const noexcept { return Ready() ? client_mode_ : nullptr; }

private:
    static const ClientClass* Classes(void* context);
    static int LocalPlayer(void* context);
    static const void* EntityByIndex(void* context, int index);
    static const void* EntityByHandle(void* context, uint32_t handle);
    static const void* WeaponInfo(void* context, unsigned int definition);
    static bool Copy(void*, const void* source, void* output, size_t size);
    static bool Camera(void* context, fc::ThrowAngles& output);
    static bool ApplyCamera(void* context, const fc::ThrowAngles& value);
    static bool ThirdPerson(void* context, bool& output);

    GameBindings bindings_;
    void* client_{};
    void* engine_{};
    void* entities_{};
    void* input_{};
    void* client_mode_{};
    void* weapons_{};
    const char* failure_{"not initialized"};
};

} // namespace nl_supertoss
