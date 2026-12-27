#pragma once

#include "settings.hpp"
#if __has_include("../supertoss/supplied/nl_controls.h")
#include "../supertoss/supplied/nl_controls.h"
#else
#include "../native-menu/supplied/nl_controls.h"
#endif

namespace scoreboard {

// Keep each sidebar's native switch independent during profile changes.
// The host already serializes sidebar creation, access and destruction.
class Controls {
public:
    Controls() = default;
    Controls(const Controls&) = delete;
    Controls& operator=(const Controls&) = delete;
    ~Controls();
    bool Register(nl_menu::Node* root);
    void Destroy(nl_menu::Node* root);
    static const char* Text(uint32_t hash) noexcept;
    Settings Read(const nl_menu::Node* root) const noexcept;

private:
    struct Root;
    Root* roots_{};
};

} // namespace scoreboard
