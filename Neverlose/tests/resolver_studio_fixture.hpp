#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

// Independently constructed in-memory model with a 2 by 2 sequence and
// a second one-clip sequence. No external files or cached trial vectors.
struct TrialStudio {
    using U = std::uint32_t;
    static constexpr U seq = 0x200, anim = 0x400, param = 0x600, motion = 0x800;
    std::vector<std::byte> bytes;

    void put(U offset, U x) { std::memcpy(bytes.data() + offset, &x, 4); }

    void f(U offset, float x) { put(offset, std::bit_cast<U>(x)); }

    TrialStudio() : bytes(0xC00) {
        put(0xBC, 2);
        put(0xC0, seq);
        put(0xB4, 4);
        put(0xB8, anim);
        put(0x12C, 2);
        put(0x130, param);
        f(param + 12, 1);
        f(param + 32, 1);
        put(seq + 0x3C, 0x1B0);
        put(seq + 0x1B0, 0x10000);
        put(seq + 0x1B4, 0x30002);
        put(seq + 0x44, 2);
        put(seq + 0x48, 2);
        put(seq + 0x50, 1);
        f(seq + 0x5C, 1);
        f(seq + 0x60, 1);
        put(seq + 0x9C, 0x1C0);
        f(seq + 0x1C0, 1);
        const auto second = seq + 212;
        put(second + 0x3C, seq + 0x1B6 - second);
        put(second + 0x44, 1);
        put(second + 0x48, 1);
        put(second + 0x4C, 0xFFFFFFFFu);
        put(second + 0x50, 0xFFFFFFFFu);
        for (U i = 0; i < 4; ++i) {
            const auto clip = anim + i * 100;
            const auto segment = motion + i * 88;
            const float length = static_cast<float>(i + 1);
            f(clip + 8, 10 * length);
            put(clip + 16, 11);
            put(clip + 20, 1);
            put(clip + 24, segment - clip);
            put(segment, 10);
            f(segment + 8, length - 1);
            f(segment + 12, length + 1);
            f(segment + 20, 1);
            f(segment + 32, 999); // inactive when frame == segment end
        }
    }
};

inline void setup_trial_skeleton(TrialStudio& h, bool child) {
    h.bytes.resize(0x1400);
    h.put(0x9C, 1);
    h.put(0xA0, 0xC00);
    h.put(0xC00, 0x100);
    h.put(0xC04, 0xFFFFFFFFu);
    h.f(0xC20, 6);
    h.f(0xC38, 1);
    h.put(0xCA0, child ? 0x100 : 0);
    h.put(0xCB4, 0x40000000);
    h.put(0xD00, child ? 'A' : 'a');
    h.put(0xB0, 0xE00);
    h.put(0xAC, 1);
    h.put(0xE04, 1);
    h.put(0xE08, 12);
    h.put(0xE10, 5);
    for (TrialStudio::U j = 0; j < 3; ++j) {
        h.f(0xE14 + j * 4, -1);
        h.f(0xE20 + j * 4, 1);
    }
    if (!child) {
        h.put(0x150, 1);
        h.put(0xBC, 0);
        h.put(0xB4, 0);
        h.put(0x12C, 0);
        return;
    }
    for (TrialStudio::U i = 0; i < 4; ++i) {
        const auto clip = h.anim + i * 100;
        h.put(clip + 0x38, 0xF00 - clip);
    }
    h.put(0xF00, 255);
}

// One bone, one hitbox, four movement samples. The moving actor, the
// unmodified clip and the lateral yaw hypotheses all share this studio.
struct MovingTrialStudio : TrialStudio {
    MovingTrialStudio() {
        setup_trial_skeleton(*this, true);
        put(0xBC, 1);
        put(seq + 4, 0x1000 - seq);
        std::memcpy(bytes.data() + 0x1000, "move", 5);
        put(param, 0x1010 - param);
        put(param + 20, 0x1020 - (param + 20));
        std::memcpy(bytes.data() + 0x1010, "move_yaw", 9);
        std::memcpy(bytes.data() + 0x1020, "body_yaw", 9);
        constexpr char metadata[] = "mdlkeyvalue\n{\nanimset_version 2\n}";
        put(0x138, 0x1040);
        put(0x13C, sizeof(metadata));
        std::memcpy(bytes.data() + 0x1040, metadata, sizeof(metadata));
        f(param + 8, -180);
        f(param + 12, 180);
        f(param + 28, -60);
        f(param + 32, 60);
        f(seq + 0x54, -180);
        f(seq + 0x58, -60);
        f(seq + 0x5C, 180);
        f(seq + 0x60, 60);
    }
};
