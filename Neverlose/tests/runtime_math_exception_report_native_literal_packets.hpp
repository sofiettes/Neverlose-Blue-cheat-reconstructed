#pragma once
#include <array>
#include <cstdint>
#include <string_view>

// Data-only transcription of frozen plan r4. No executable bodies.
// These literal tables were frozen before the candidate behavior run.
namespace exception27529_lit {
using U = std::uint32_t;
using W = std::uint64_t;
inline constexpr U CallerPre = 0x100000u, EntrySp = 0xFFFFCu, MainBp = 0xFFFF8u, RecordP = 0xFFFD8u;
inline constexpr U ReturnEip = 0x65027525u, OriginalBp = 0x54000004u, OriginalEsi = 0x51000001u;
inline constexpr U Selector = 0x12345678u, Payload = 0x6A000100u, RequestedCw = 0x037Fu,
                   ControlMask = 0xFFFFu;
inline constexpr U TableKeys = 0x42165300u, TablePayloads = 0x42165304u, TableEntries = 29u;

struct Formal {
    std::string_view displacement, name;
    U value;
};

inline constexpr std::array<Formal, 9> BaselineFormals{{
    {"BP+08", "code", 0x00000006u},
    {"BP+0C", "selector", 0x12345678u},
    {"BP+10", "arg1low", 0x00000000u},
    {"BP+14", "arg1high", 0x40000000u},
    {"BP+18", "arg2low", 0x00000000u},
    {"BP+1C", "arg2high", 0x40080000u},
    {"BP+20", "resultlow", 0x00000000u},
    {"BP+24", "resulthigh", 0x40100000u},
    {"BP+28", "control", 0x0000037Fu},
}};

struct RecordWord {
    U displacement, value;
};

inline constexpr std::array<RecordWord, 8> BaselineRecordWords{{
    {0x00u, 0x00000006u},
    {0x04u, 0x6A000100u},
    {0x08u, 0x00000000u},
    {0x0Cu, 0x40000000u},
    {0x10u, 0x00000000u},
    {0x14u, 0x40080000u},
    {0x18u, 0x00000000u},
    {0x1Cu, 0x40100000u},
}};

struct Scalar {
    W binary64;
    std::array<std::uint8_t, 10> extended80_le;
    std::string_view name;
};

inline constexpr std::array<Scalar, 3> ScalarValues{{
    {0x4010000000000000ull,
     {{0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u, 0x01u, 0x40u}},
     "4.0"},
    {0x4014000000000000ull,
     {{0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xA0u, 0x01u, 0x40u}},
     "5.0"},
    {0x4018000000000000ull,
     {{0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xC0u, 0x01u, 0x40u}},
     "6.0"},
}};
inline constexpr U CapturedCmpEcx = 0x12345678u, CurrentControlPushEcx = 0xDEADBEEFu,
                   CurrentControlScratchAfterWordStore = 0xDEAD037Fu;
} // namespace exception27529_lit
