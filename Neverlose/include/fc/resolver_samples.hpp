#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace fc {

// Each trial starts from the saved yaw at frame+C48 and the next 24
// binary32 cells. Subsequent saved poses are 6E4h bytes apart.
struct ResolverSamplePose {
    float yaw{};
    std::array<float, 24> parameters{};
};

struct ResolverSampleInputs {
    std::uint32_t context{}, current{}, previous{};
    std::uint8_t relation{}, query_13c{}; // saved AL at 4133D11B and frame+29FC
    std::array<ResolverSamplePose, 4> poses{};
};

class UnsupportedResolverSamplePath final : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Tokens identify supplied storage, including the initialized model offset
// at 424F4AE8. Reads preserve storage. Missing reached cells must fail.
// The engine and CRT calls may throw or change later inputs. The vector
// effect receives a mutable trial block and three zeroed output components.
// No effect supplies a score, choice or history record.
class ResolverSampleEffects {
public:
    virtual ~ResolverSampleEffects() = default;
    virtual std::uint32_t read_word(std::uint32_t address) = 0;
    virtual std::uint8_t read_byte(std::uint32_t address) = 0;
    virtual void write_word(std::uint32_t address, std::uint32_t value) = 0;
    virtual void write_byte(std::uint32_t address, std::uint8_t value) = 0;

    virtual std::uint32_t state_41b70930(std::uint32_t object) = 0;
    virtual float sequence_41b65a10(std::uint32_t object, std::uint32_t model,
                                    std::uint32_t sequence) = 0;
    virtual void vector_41b74940(std::uint32_t object, std::uint32_t model, std::uint32_t sequence,
                                 std::array<float, 24>& parameters, std::array<float, 3>& output) = 0;

    // Historical ST0 after the caller's store (binary64 only for acos).
    virtual std::uint16_t classify_float_bits(std::uint32_t value) = 0;
    virtual std::uint32_t fmod_return_bits(double value, double modulus) = 0;
    virtual std::uint32_t atan2_return_bits(double y, double x) = 0;
    virtual std::uint32_t power_return_bits(double base, double exponent) = 0;
    virtual double acos_return(double value) = 0;
};

// Ordinary 4133F758..413405F4 of 4133CB50, after the owner has cleared
// current+9D at 4133D072 and prepared the pose blocks. A disengaged result
// leaves the sample stores untouched. Index zero is a valid winner.
// Requires a warm property, nonaliased private frame, SSE2 nearest/even,
// masked exceptions and gradual underflow. No physical ABI, fault or unwind
// model. The packed reciprocal estimate depends on the processor.
[[nodiscard]] std::optional<std::uint32_t>
select_resolver_sample_ordinary(const ResolverSampleInputs& input, ResolverSampleEffects& effects);

// The sample-only part of the changed-context reset at 413537E5..4135383F.
// Requires writable storage. Models the final DWORD contents of ten wide
// stores and the subsequent count/index clears.
void reset_resolver_samples_ordinary(std::uint32_t context, ResolverSampleEffects& effects);

} // namespace fc
