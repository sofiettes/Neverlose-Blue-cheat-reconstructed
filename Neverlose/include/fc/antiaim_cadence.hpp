#pragma once

#include <array>
#include <cstdint>

namespace fc {

using CadenceVector = std::array<float, 3>;
using CadencePair = std::array<CadenceVector, 2>;

// Selected fields of the object from 424FDD5C. The byte behind +2C is
// caller-owned and is passed by reference to each stage that can write it.
struct AntiAimCadenceState {
    std::int32_t reduction{};        // +00
    std::uint32_t seed{};            // +04
    std::int32_t countdown{};        // +08
    std::int32_t target{};           // +0C
    float speed_delta{};             // +10
    std::uint8_t active{};           // +14
    std::uint8_t full_limit{};       // +15
    CadenceVector origin{};          // +18
    std::uint32_t last_transition{}; // +24
    std::uint8_t pending{};          // +28
    std::uint8_t initial{};          // +29
    std::uint8_t blocker{};          // +30
    std::uint32_t consecutive{};     // +34
};

struct CadenceWeapon {
    bool present{};                  // 413130E0 returned nonzero
    std::uint16_t code{};            // field indexed by 424B0028
    std::int32_t count{};            // 42500928
    bool has_info{};                 // 41B68FE0 returned nonzero
    std::int32_t capacity{};         // that result's +14
    std::int32_t reserve{};          // 4250187C
    bool selected_differs{};         // virtual +0C result differs from weapon
};

// Ordinary-path snapshots. Each stage may receive different inputs. Within
// one call the resolved properties, selected banks and external flags must
// remain stable. No live object access, TLS initialization or ABI is implied.
struct AntiAimCadenceInputs {
    std::int32_t current{};           // [4223F428]+4D30
    std::int32_t hard_limit{};        // 4223E328
    std::int32_t limit{};             // 4223FE20
    std::int32_t previous{};          // 425018E0
    std::uint8_t override_byte{};     // 425018D9
    bool override_countdown{};        // 425018D8
    bool blocked{};                   // 424B1C9C
    bool enabled{};                   // 425007F0
    bool duck{};                      // 425009E9
    bool alternate{};                 // 425009BC
    bool force{};                     // 425009D4
    bool fake_lag{};                  // selected +1775C or +1775D
    std::int32_t configured{};        // +1784C indexed by raw +17854
    std::int32_t variability{};       // +17964 indexed by raw +1796C
    std::uint8_t body_yaw{};          // selected +16A84 or +16A85
    std::uint32_t seed{};             // command +40
    std::uint32_t buttons{};          // command +30
    std::int32_t selection{};         // command +38
    CadenceWeapon weapon{};
    std::uint32_t flags{};            // actor field indexed by 424F6398
    std::uint8_t movement{};          // byte returned through 41B70940
    bool freeze{};                    // 41B6ABD0
    bool actor_flag{};                // actor byte indexed by 425009D0
    std::int32_t tick_base{};         // actor field indexed by 424B03D4
    std::uint32_t stamp{};            // 424F4B18
    std::uint32_t reference{};        // 424B0014
    std::uint32_t counter{};          // 424F4B7C
    std::int32_t rate{};              // 4223DC24
    float interval{};                 // [4223CA04]+20
    CadenceVector origin{};
    CadenceVector saved_origin{};     // [424B040C]+214
    CadenceVector velocity{};
    CadenceVector saved_velocity{};   // [424B040C]+208
};

struct CadenceTrace {
    bool enabled{};                   // virtual +34
    bool has_subject{};               // 413127E0 output
    CadencePair local{};              // 41B75200 output
    CadencePair subject{};            // 41B68500 output
    bool has_vector{};                // 41B73700 result
    CadenceVector vector{};
    float scale{};                    // narrowed virtual +30 result
};

struct AntiAimCadenceEffects {
    virtual ~AntiAimCadenceEffects() = default;
    virtual void random_seed(std::uint32_t seed) = 0;
    virtual std::int32_t random_int(std::int32_t low, std::int32_t high) = 0;
    virtual CadenceTrace trace_inputs() = 0;
    virtual bool test_pair(const CadencePair& local, const CadencePair& subject,
                           const CadenceVector& offset) = 0;
};

// 414F12A0. The two m_bIsValveDS calls are independent snapshots. Missing
// rules give false. Queue properties come from 41B69220 on the first path.
void resolve_anti_aim_limits(AntiAimCadenceInputs& inputs, bool first_valve,
    std::int32_t queue_mode, bool queued, std::int32_t external, bool second_valve);

// 413C0C60 clears these fields except +29. The caller owns the +2C binding.
void reset_anti_aim_cadence(AntiAimCadenceState& state);

// 413C0CE0 runs after duck preparation. 413C0960 includes 413C1050 and
// refreshes speed_delta afterwards. Both can preserve the incoming byte.
// The FP domain is SSE2, nearest/even, masked exceptions, gradual underflow.
// RSQRT estimates are host dependent. Failures propagate without rollback.
void precheck_anti_aim_cadence(const AntiAimCadenceState& state,
    const AntiAimCadenceInputs& inputs, std::uint8_t& published);
void update_anti_aim_cadence(AntiAimCadenceState& state,
    const AntiAimCadenceInputs& inputs, std::uint8_t& published, AntiAimCadenceEffects& effects);

// Separate branches in the later command update, with other calls between
// them. The caller chooses whether each branch is reached.
void limit_anti_aim_cadence(const AntiAimCadenceInputs& inputs,
    bool force_flag, std::uint8_t& published); // 41596AF3
void override_anti_aim_cadence(AntiAimCadenceState& state,
    const AntiAimCadenceInputs& inputs, std::uint8_t local_byte,
    bool external_flag, std::int32_t allowance, std::uint8_t& published); // 415D9862
void finish_anti_aim_cadence(AntiAimCadenceState& state,
    const AntiAimCadenceInputs& inputs, std::uint8_t published,
    std::int32_t& previous); // receiver and count effects at 4159711D

} // namespace fc
