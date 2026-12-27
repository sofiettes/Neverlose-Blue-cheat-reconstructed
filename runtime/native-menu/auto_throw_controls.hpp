#pragma once

#include "auto_throw.hpp"
#include "supplied/nl_controls.h"

namespace nl_supertoss {

// The host serializes these operations with its existing sidebar lifetime lock.
class AutoThrowControls {
public:
    AutoThrowControls() = default;
    ~AutoThrowControls();
    AutoThrowControls(const AutoThrowControls&) = delete;
    AutoThrowControls& operator=(const AutoThrowControls&) = delete;
    bool Register(nl_menu::Node* root);
    void Destroy(nl_menu::Node* root);
    static const char* Text(uint32_t hash) noexcept;
    AutoThrowSettings Read(const nl_menu::Node* root) const noexcept;

private:
    struct Root;
    Root* roots_{};
};

} // namespace nl_supertoss
