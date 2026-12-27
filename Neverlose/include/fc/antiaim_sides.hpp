#pragma once

#include "fc/point_scalar.hpp"
#include <array>
#include <cstdint>
#include <limits>
#include <optional>

namespace fc {

struct AntiAimPosition {
    float x{}, y{}, z{};
};

struct AntiAimSideProbe {
    AntiAimPosition from, to;
    AntiAimPosition direction;
    float distance{};
    std::uint32_t slot{}; // 0 and 1 are opposing lateral directions, 2 is axial.
    std::uint32_t index{};
};

struct AntiAimSideTrace {
    float scalar{};      // Narrowed return from 0x4136DF20.
    AntiAimPosition end; // Three trace result lanes read after that call.
};

// The by-value target option has only its low byte initialized at this site.
// The caller supplies incoming upper bits separately from the external tokens.
struct AntiAimSideScalarInputs {
    PointScalarToken target_entity{}, local_entity{}, parameters{}, filter{};
    std::uint32_t incoming_option{};
};

AntiAimSideTrace trace_anti_aim_probe(const AntiAimSideProbe& probe,
                                      const AntiAimSideScalarInputs& inputs,
                                      PointScalarEffects& effects);

struct AntiAimSideScore {
    std::int32_t total{}, sum{}, peak{};
};

using AntiAimSideScores = std::array<AntiAimSideScore, 3>;
inline constexpr std::uint32_t no_anti_aim_side = 0xFFFFFFFFu;
inline constexpr float no_anti_aim_yaw = std::numeric_limits<float>::max();

// Exposed for testing the two reductions in 0x41365040. An equal lateral
// total/peak pair leaves the supplied maximum untouched, even if slot 2 differs.
std::uint32_t choose_anti_aim_side(const AntiAimSideScores& scores, std::int32_t& maximum) noexcept;

// One session per call. The target getter includes the entity checks and
// primary/fallback position lookup. All tokens and engine state are external.
// The probe callbacks own their trace session. Only bit zero of contents is used.
class AntiAimSideEffects {
public:
    virtual ~AntiAimSideEffects() = default;
    virtual bool reuse_yaw() = 0;                        // 0x425009CC.
    virtual void refresh_targets() = 0;                  // 0x412EA9C0.
    virtual std::optional<AntiAimPosition> target() = 0; // 0x413127E0.
    virtual AntiAimPosition local_origin() = 0;
    virtual bool nested_active() = 0; // 0x425009E9.
    virtual float view_offset_z() = 0;
    virtual float hull_fraction(AntiAimPosition start, AntiAimPosition end, float extent) = 0;
    // Target/weapon validation, parameter source and filter preparation.
    virtual bool prepare_probes() = 0;
    virtual std::uint32_t contents(AntiAimPosition point) = 0;
    virtual AntiAimSideTrace trace(const AntiAimSideProbe& probe) = 0;
    // Supplied double-argument atan2 with a binary32 result (0x4202F7D0).
    virtual float radians(double y, double x) = 0;
};

// 0x413605B0. The ordinary owner passes true. Missing targets preserve yaw.
bool anti_aim_target_yaw(float& yaw, bool toward, AntiAimSideEffects& effects);

// 0x41365040. Optional outputs model the two different direct call sites.
// The five-probe side and the eleven-probe direction can disagree.
bool anti_aim_probe_sides(AntiAimPosition local, AntiAimPosition target, AntiAimPosition& direction,
                          std::int32_t* maximum, std::uint32_t* side, AntiAimSideEffects& effects);

// 0x413646F0 as invoked by the owner at 0x4136811D. side and cached_yaw
// alias the owner's first two DWORDs. Effects may throw, retaining prior writes.
bool anti_aim_freestanding(std::uint32_t& side, float& cached_yaw, AntiAimSideEffects& effects);
// The command owner has already resolved 425009CC in this invocation.
bool anti_aim_freestanding(std::uint32_t& side, float& cached_yaw, bool reuse_yaw,
                           AntiAimSideEffects& effects);

} // namespace fc
