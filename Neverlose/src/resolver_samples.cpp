#include "fc/resolver_samples.hpp"

#include <bit>
#include <emmintrin.h>
#include <limits>

namespace fc {
namespace {
using U = std::uint32_t;
using Vector = std::array<float, 3>;
constexpr float degrees = 57.2957763671875f; // 4206CEE0

float number(U value) {
    return std::bit_cast<float>(value);
}

float absolute(float value) {
    return number(std::bit_cast<U>(value) & 0x7FFFFFFFu);
}

float minimum(float a, float b) {
    return _mm_cvtss_f32(_mm_min_ss(_mm_set_ss(a), _mm_set_ss(b)));
}

float maximum(float a, float b) {
    return _mm_cvtss_f32(_mm_max_ss(_mm_set_ss(a), _mm_set_ss(b)));
}

float root(float n) {
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(n)));
}

float horizontal_squared(float x, float y) {
    return y * y + x * x;
}

float unit(float value) {
    return minimum(maximum(value, 0.0f), 1.0f);
}

// 41340570..413405CD. The two lanes are previous and current. This sequence
// estimates the lengths, masks subnormals, then adds epsilon to each length.
float direction_similarity(const Vector& old, const Vector& now) {
    const auto squared = [](const Vector& v) { return v[2] * v[2] + horizontal_squared(v[0], v[1]); };
    const auto square = _mm_set_ps(0, 0, squared(now), squared(old));
    const auto inverse = _mm_rsqrt_ps(square);
    const auto product = _mm_mul_ps(square, inverse);
    const auto adjustment = _mm_add_ps(_mm_mul_ps(product, inverse), _mm_set1_ps(-3.0f));
    const auto estimate = _mm_mul_ps(adjustment, _mm_mul_ps(product, _mm_set1_ps(-0.5f)));
    const auto valid = _mm_cmple_ps(_mm_set1_ps(std::numeric_limits<float>::min()), square);
    const auto lengths =
        _mm_add_ps(_mm_and_ps(valid, estimate), _mm_set1_ps(std::numeric_limits<float>::epsilon()));
    const float previous = _mm_cvtss_f32(lengths);
    const float current = _mm_cvtss_f32(_mm_shuffle_ps(lengths, lengths, 0x55));
    const float dot = old[2] * now[2] + (old[1] * now[1] + old[0] * now[0]);
    return dot / (current * previous);
}

class Samples {
    const ResolverSampleInputs& in;
    ResolverSampleEffects& e;

    U word(U address) { return e.read_word(address); }

    float scalar(U address) { return number(word(address)); }

    float angle(float value) {
        const auto bits = std::bit_cast<U>(value);
        if (e.classify_float_bits(bits) == 2 || e.classify_float_bits(bits) == 1)
            value = 0;
        auto result = number(e.fmod_return_bits(value, 360.0));
        if (result > 180.0f)
            result -= 360.0f;
        if (result < -180.0f)
            result += 360.0f;
        return result;
    }

    float difference(float a, float b) {
        const float first = angle(a); // 41573C40 normalizes both before subtraction.
        const float second = angle(b);
        return angle(first - second);
    }

    // 4134047D..413405F4 is only reached for matching sequence IDs with
    // current+40 >= 2 and a clear byte at +5.
    bool stable_motion() {
        const auto c = in.current, p = in.previous;
        if (!(scalar(c + 0x1E8) <= 0.0f))
            return false;
        const auto time = scalar(c + 0x6C);
        const auto elapsed = absolute(time - scalar(c + 0x4C));
        const auto interval = scalar(word(0x4223CA04u) + 0x20);
        if (elapsed >= interval)
            return false;
        const auto prior = scalar(p + 0x220);
        if (prior - scalar(c + 0x220) > interval + interval)
            return false;
        Vector now{scalar(c + 0x1C), scalar(c + 0x20), 0};
        Vector old{scalar(p + 0x1C), scalar(p + 0x20), 0};
        const auto delta = absolute(root(horizontal_squared(now[0], now[1])) -
                                    root(horizontal_squared(old[0], old[1])));
        if (scalar(c + 0x370) <= 0.001f)
            return !(delta > interval * 1280.0f);
        if (delta > interval * 320.0f)
            return false;
        now[2] = scalar(c + 0x24);
        old[2] = scalar(p + 0x24);
        return direction_similarity(old, now) > number(0x3F7FF605u);
    }

    U model_if_eligible() {
        const auto c = in.current;
        if (e.read_byte(c + 1) || in.query_13c || in.relation)
            return 0;
        const U profile = word(0x424F639Cu);
        const U option = e.read_byte(profile + 0x5EE) ? 0x5EDu : 0x5ECu;
        if (!in.previous || !e.read_byte(profile + option))
            return 0;
        if (!(e.read_byte(c + 0x38) & 1u) || !(e.read_byte(in.previous + 0x38) & 1u))
            return 0;
        const float x = scalar(c + 0x1C);
        const float y = scalar(c + 0x20);
        if (!(root(horizontal_squared(x, y)) > 1.0f))
            return 0;
        const auto object = word(in.context);
        const auto offset = word(0x424F4AE8u);
        if (!offset)
            throw UnsupportedResolverSamplePath("model property requires initialization");
        const auto model = word(object + offset);
        if (!model || 0.0005f >= scalar(c + 0x228))
            return 0;
        if (std::bit_cast<std::int32_t>(word(c + 0x40)) >= 2) {
            const auto sequence = word(c + 0x218);
            if (sequence != word(in.previous + 0x218))
                return 0;
            if (!e.read_byte(c + 5) && !stable_motion())
                return 0;
        }
        return model;
    }

    // The pair is initially {0, 180}. The alternate path derives both
    // components separately from acos(x) and acos(-x) before narrowing.
    std::array<float, 2> offsets(U state) {
        float weight = scalar(in.current + 0x220);
        if (!(weight < 1.0f))
            return {0.0f, 180.0f};
        const auto factor = scalar(in.current + 0x1E8);
        if (factor < 0 || factor > 0) {
            const auto scale = scalar(in.context + 0x84);
            if (scale < 0 || scale > 0)
                weight /= scale * maximum(1.0f - factor, 0.55f);
        }
        // 4133FE31..4133FE67. Each lane starts at one, then XORPS
        // clears it before the lower-bound test. Negative zero survives.
        const auto bounded = [](float x) {
            if (!(x <= 1.0f))
                return 1.0f;
            return x < 0.0f ? 0.0f : x;
        };
        const auto start = bounded(scalar(state + 0xF8));
        const auto end = bounded(scalar(state + 0xFC));
        const auto blend = (end - start) * scalar(state + 0xA4) + start;
        constexpr auto exponent = std::bit_cast<double>(std::uint64_t{0x3FDB902CE0000000ull});
        const auto value = unit(number(e.power_return_bits(weight / blend, exponent)));
        const auto a = e.acos_return(value);
        const auto b = e.acos_return(-value);
        return {static_cast<float>(a) * degrees, static_cast<float>(b) * degrees};
    }

    float heading(U state) {
        const auto x = scalar(state + 0xC8);
        const auto y = scalar(state + 0xCC);
        const auto yaw = number(e.atan2_return_bits(-y, -x)) * degrees;
        return yaw < 0 ? yaw + 360.0f : yaw;
    }

    float expected_length(U model, U state) {
        const auto object = word(in.context);
        const auto sequence = word(in.current + 0x218);
        const auto rate = e.sequence_41b65a10(object, model, sequence);
        const auto clock = word(0x4223CA04u);
        const auto adjustment = scalar(state + 0x11C) * -0.15f;
        float amount = scalar(clock + 0x20) * rate;
        amount *= scalar(state + 0xEC);
        amount *= adjustment + 1.0f;
        return amount / (rate * scalar(in.current + 0x228));
    }

    std::optional<U> rank(U model) {
        U count = 3;
        if (e.read_byte(in.current + 3)) {
            const auto yaw = scalar(in.current + 0x2C);
            if (absolute(difference(scalar(in.context + 0x1010), yaw)) > 35.0f)
                ++count;
        }
        const auto state = e.state_41b70930(word(in.context));
        const auto turns = offsets(state);
        const auto direction = heading(state);
        const auto channel = word(state + 0x1E4);
        const auto expected = expected_length(model, state);
        const auto sequence = word(in.current + 0x218);
        std::optional<U> chosen;
        float best = 4.0f;
        for (U index = 0; index < count; ++index) {
            if (index == 3 && !chosen)
                best = 10.0f; // 41340182..413401A0
            auto parameters = in.poses[index].parameters;
            const float delta = difference(direction, in.poses[index].yaw);
            for (float turn : turns) {
                const float relative = angle(delta - turn);
                if (channel >= parameters.size())
                    throw UnsupportedResolverSamplePath("pose channel outside saved block");
                parameters[channel] = unit(relative * number(0x3B360B61u) + 0.5f);
                Vector result{};
                e.vector_41b74940(word(in.context), model, sequence, parameters, result);
                const auto xy = result[0] * result[0] + result[1] * result[1];
                const auto residual = absolute(root(result[2] * result[2] + xy) - expected);
                if (best > residual)
                    chosen = index;
                best = minimum(residual, best);
            }
        }
        return chosen;
    }

    void publish(U chosen) {
        // 413403F3..41340478. The last field is stored before the choice.
        const auto c = in.current, context = in.context;
        e.write_word(c + 0xA0, chosen);
        e.write_byte(c + 0x9D, 1);
        const auto index = word(context + 0x1008);
        const auto cell = context + 0xF68 + (index & 7u) * 20u;
        e.write_word(cell, word(c + 0x2C));
        e.write_word(cell + 4, word(word(0x4223F428u) + 0x16C));
        e.write_word(cell + 16, word(c + 0x4C));
        e.write_word(cell + 8, chosen);
        e.write_word(cell + 12, word(context + 0xC));
        e.write_word(context + 0x1008, index + 1u);
        const auto count = word(context + 0x100C);
        if (std::bit_cast<std::int32_t>(count) <= 7)
            e.write_word(context + 0x100C, count + 1u);
    }

public:
    Samples(const ResolverSampleInputs& input, ResolverSampleEffects& effects)
        : in(input), e(effects) {}

    std::optional<U> run() {
        const auto model = model_if_eligible();
        if (!model)
            return std::nullopt;
        const auto chosen = rank(model);
        if (chosen)
            publish(*chosen);
        return chosen;
    }
};
} // namespace

std::optional<std::uint32_t> select_resolver_sample_ordinary(const ResolverSampleInputs& input,
                                                             ResolverSampleEffects& effects) {
    return Samples(input, effects).run();
}

void reset_resolver_samples_ordinary(std::uint32_t context, ResolverSampleEffects& effects) {
    for (U offset = 0xF68; offset < 0x1008; offset += 4)
        effects.write_word(context + offset, 0);
    effects.write_word(context + 0x100C, 0);
    effects.write_word(context + 0x1008, 0);
}

} // namespace fc
