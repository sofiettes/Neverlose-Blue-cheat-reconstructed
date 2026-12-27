#pragma once
#include <atomic>
#include <algorithm>

namespace nl_supertoss::correction {
// The UI owns persistence. Gameplay only samples a bounded value in memory.
inline std::atomic<int> percent{100};

inline int Get() noexcept {
    return percent.load(std::memory_order_relaxed);
}
inline void Set(int value) noexcept {
    percent.store(std::clamp(value, 0, 100), std::memory_order_relaxed);
}
} // namespace nl_supertoss::correction
