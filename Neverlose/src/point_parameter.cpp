#include "fc/point_parameter.hpp"

#include <array>
#include <bit>
#include <emmintrin.h>

namespace fc {
namespace {
using Word = std::uint32_t;

std::int32_t signed_word(Word value) noexcept {
    return std::bit_cast<std::int32_t>(value);
}

__m128 scalar(Word value) noexcept {
    return std::bit_cast<__m128>(std::array<Word, 4>{value, 0, 0, 0});
}

Word returned_bits(Word value) noexcept {
    // FLD32 quiets a signaling NaN when the invalid exception is masked.
    if ((value & 0x7FFFFFFFu) > 0x7F800000u)
        value |= 0x00400000u;
    return value;
}

void require_initialized(PointParameterInputs& inputs, Word guard) {
    const auto epoch = signed_word(inputs.global_word(guard));
    if (epoch > signed_word(inputs.thread_epoch()))
        throw UnsupportedPointParameterPath("parameter cache requires initialization");
}

std::uint8_t actor_flags(PointParameterInputs& inputs) {
    const auto cell = inputs.global_word(0x424AFD68u);
    const auto actor = inputs.read_word(cell, 0);
    if (actor != 0 && actor <= 0x3FFFFu)
        throw UnsupportedPointParameterPath("low nonzero actor outside the ordinary parameter path");
    require_initialized(inputs, 0x424B0408u);
    const auto flags = inputs.global_word(0x424F6398u);
    return inputs.read_byte(actor, flags);
}

bool special_code(PointParameterInputs& inputs, PointScalarToken identifier) {
    require_initialized(inputs, 0x424B03B4u);
    const auto offset = inputs.global_word(0x424B0028u);
    const auto low = inputs.read_byte(identifier, offset);
    const auto high = inputs.read_byte(identifier, offset + 1u);
    return low == 0x40 && high == 0;
}
} // namespace

std::uint32_t PointParameterInputs::parameter_virtual30_return_bits(PointScalarToken) {
    throw UnsupportedPointParameterPath("missing parameter virtual +30 result");
}

std::uint32_t calculate_point_parameter_ordinary(PointScalarToken identifier,
                                                 PointScalarToken parameters, std::uint32_t option,
                                                 PointParameterInputs& inputs) {
    bool alternate = (option & 0xFFu) != 0 && inputs.read_word(parameters, 0xC8) == 5;
    if (!alternate) {
        require_initialized(inputs, 0x424FDD68u);
        const auto offset = inputs.global_word(0x42500358u);
        alternate = signed_word(inputs.read_word(identifier, offset)) > 0;
    }
    const Word column = alternate ? 4u : 0u;
    if ((actor_flags(inputs) & 1u) != 0) {
        // The second test reloads the actor and checks only bit 1.
        const bool second = (actor_flags(inputs) & 2u) != 0;
        if (special_code(inputs, identifier))
            return second ? 0x3B1F50E9u : 0x3BBF137Cu;
        return returned_bits(inputs.read_word(parameters, (second ? 0x148u : 0x150u) + column));
    }
    if (special_code(inputs, identifier))
        return 0x3D851EB8u;

    // Both fields are saved before the slot +30 call. Keep MULSS and ADDSS
    // separate, even when the host compiler supports fused operations.
    require_initialized(inputs, 0x42501004u);
    const Word base = inputs.read_word(parameters, 0x150u + column);
    const Word factor = inputs.read_word(parameters, 0x160u + column);
    const auto object = inputs.global_word(0x42500FF0u);
    const Word value = inputs.parameter_virtual30_return_bits(object);
    const auto product = _mm_mul_ss(scalar(factor), scalar(value));
    const auto result = _mm_add_ss(product, scalar(base));
    return returned_bits(std::bit_cast<Word>(_mm_cvtsi128_si32(_mm_castps_si128(result))));
}

} // namespace fc
