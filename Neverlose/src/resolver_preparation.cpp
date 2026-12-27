#include "fc/resolver_preparation.hpp"
#include "fc/resolver_ik.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <limits>
#include <string_view>

namespace fc {
namespace {
using namespace resolver_image;
using Vec = std::array<float, 3>;
using Index = std::int32_t;
using Inputs = ResolverPreparationInputs;
using Context = ResolverPreparationContext;
using Result = ResolverPreparationResult;

Index signed_word(Word value) {
    return std::bit_cast<Index>(value);
}

float scalar(View v, std::size_t offset) {
    return std::bit_cast<float>(get(v, offset));
}

Vec vector(View v, std::size_t at) {
    return {scalar(v, at), scalar(v, at + 4), scalar(v, at + 8)};
}

Vec translation(View bank, Word index) {
    if (index >= bank.size() / 48u)
        throw std::out_of_range("resolver correction matrix index");
    const auto at = index * 48u;
    return {scalar(bank, at + 12), scalar(bank, at + 28), scalar(bank, at + 44)};
}

bool set_bit(View v, std::size_t at, Word mask = 1u) {
    require_size(v, at, 1);
    return (std::to_integer<Word>(v[at]) & mask) != 0;
}

// 101CF8F0 -> 107E0A00. The lookup walks the studio's sorted byte
// indices. Repeated names resolve to the first equality on the search path.
Index lookup_bone(View v, Word first, Word count, std::string_view expected) {
    const auto table = get(v, 0x16C);
    Index low = 0, high = static_cast<Index>(count) - 1;
    while (low <= high) {
        const auto middle = (low + high) / 2;
        const std::size_t at = table + middle;
        require_size(v, at, 1);
        const auto index = std::to_integer<Word>(v[at]);
        if (index >= count)
            throw std::out_of_range("invalid resolver studio name index");
        const std::size_t bone = first + index * 0xD8u;
        const auto name = bone + get(v, bone);
        for (std::size_t i = 0;; ++i) {
            require_size(v, name + i, 1);
            auto b = std::to_integer<unsigned>(v[name + i]);
            if (b >= 'A' && b <= 'Z')
                b += 'a' - 'A';
            const auto c = i < expected.size() ? static_cast<unsigned>(expected[i]) : 0u;
            if (b < c) {
                low = middle + 1;
                break;
            }
            if (b > c) {
                high = middle - 1;
                break;
            }
            if (!b)
                return static_cast<Index>(index);
        }
    }
    return -1;
}

// 413341E0 and the final scan in 4135F0E0. The adjusted distance is a
// one-based upper bound. Only rows with byte +1 set can be selected.
View select_history(Image entry, const Context& c) {
    const Word tick = static_cast<Word>(
        std::max(signed_word(c.base_tick + c.offset_ticks), signed_word(c.floor_tick)));
    const Word current = get(c.owner, 0x4C);
    if (get(entry, 0xB4) == tick && get(entry, 0xB8) == current)
        return {};
    const bool retain = c.index_override.value_or(c.local_index < signed_word(get(entry, 0x3C)));
    const auto distance = signed_word(tick - current - (retain ? 0u : 1u));
    if (distance <= 0 || signed_word(get(c.owner, 0xD0C)) <= 0)
        return {};
    if (c.history.size() % 0x38u)
        throw std::invalid_argument("partial resolver history row");
    auto n = std::min<std::size_t>(static_cast<Word>(distance), c.history.size() / 0x38);
    while (n) {
        const auto row = c.history.subspan(--n * 0x38, 0x38);
        if (!set_bit(row, 1, 0xFFu))
            continue;
        // 414002CB..414002D1. A later processor error retains both keys.
        put(entry, 0xB8, current);
        put(entry, 0xB4, tick);
        return row;
    }
    return {};
}

struct State {
    bool grounded;       // byte +00
    float time, view;    // +04, +08
    float height, stamp; // +0C, +10
    Vec origin;          // +14
    float top;           // +20
    Vec angles;          // +24
};

// 41B65AC0 with option byte one, followed by the context override at
// 413F3EF7. Both paths finally replace origin and top with entry fields.
State actor_state(View entry, const Inputs& in) {
    const auto& a = in.actor;
    const bool local = a.local && !a.local_property && !a.engine_virtual174;
    State s{
        (a.flags & 1u) != 0,  in.actor_time.value_or(static_cast<float>(in.clock_tick) * in.interval),
        a.view_height,        a.previous_height,
        a.height_change_time, vector(entry, 0),
        scalar(entry, 0x38),  local ? a.local_angles : a.angles};
    if (in.context && get(in.context->owner, 0xB0)) {
        const auto& c = *in.context;
        s.grounded = set_bit(c.newest, 0x38);
        s.view = scalar(c.newest, 0x94);
        s.height = scalar(c.owner, 0xB8);
        s.stamp = scalar(c.owner, 0xB4);
        s.angles[0] = scalar(c.newest, 0x28);
        s.angles[1] = scalar(c.newest, 0x2C);
    }
    return s;
}

// The inner entry test has its own time and orientation policy. Its
// argument option byte was cleared even when the outer caller supplied time.
State history_state(View entry, const Inputs& in, View row) {
    const auto& c = *in.context;
    State s{set_bit(row, 0, 0xFFu), static_cast<float>(in.clock_tick) * in.interval,
            scalar(row, 0x24),      scalar(row, 0x34),
            scalar(row, 0x30),      vector(entry, 0),
            scalar(entry, 0x38),    {scalar(row, 0x2C), scalar(row, 0x28), in.actor.angles[2]}};
    if (c.use_entry_height || get(c.owner, 0xB0)) {
        const auto height = c.use_entry_height ? s.top : scalar(c.newest, 0x90);
        const auto previous = scalar(row, 0x20);
        if (height < previous || height > previous) {
            s.height = previous + scalar(row, 0xC);
            s.stamp = c.use_entry_height ? s.time : scalar(row, 0x1C);
        }
    }
    return s;
}

// Second output of 41574070. Each single-precision radian argument is
// widened before the two CRT calls and narrowed on return.
Vec right_vector(Vec angles) {
    const auto trig = [](float angle) {
        const double r = angle * std::bit_cast<float>(0x3C8EFA35u);
        return std::array{static_cast<float>(std::sin(r)), static_cast<float>(std::cos(r))};
    };
    const auto [sp, cp] = trig(angles[0]);
    const auto [sy, cy] = trig(angles[1]);
    const auto [sr, cr] = trig(angles[2]);
    const auto p = sp * -sr;
    return {cr * sy + p * cy, p * sy - cr * cy, -sr * cp};
}

// SSE MINSS and MAXSS keep the second operand on a tie or unordered.
float minimum(float a, float b) {
    return a < b ? a : b;
}

float maximum(float a, float b) {
    return a > b ? a : b;
}

std::optional<Vec> adjustment(Vec p, const State& s) {
    constexpr float epsilon = std::numeric_limits<float>::epsilon();
    float ceiling = s.top + s.origin[2];
    const float elapsed = s.time - s.stamp;
    if (!(elapsed >= 0.2f))
        ceiling = (ceiling - s.height) * minimum(maximum(0, elapsed * 5), 1) + s.height;

    const auto [a, b, c] = right_vector(s.angles);
    const auto [x, y, z] = p;
    const auto [ox, oy, oz] = s.origin;
    const float d = ((z * c + x * a) + b * y) - (((oz + s.view) * c + oy * b) + a * ox);
    Vec t = p;
    if (std::fabs(d) > 3.0f) {
        const auto q = std::copysign(3.0f / (std::sqrt(c * c + (b * b + a * a)) + epsilon), d);
        t = {x + (q - d) * a, (y - b * d) + q * b, (z - c * d) + q * c};
    }
    t[2] = minimum(ceiling - 4.0f, t[2]);
    const auto dx = t[0] - ox, dy = t[1] - oy;
    const auto distance = std::sqrt(dy * dy + dx * dx);
    if (distance > 11.0f) {
        const auto factor = (1.0f / (distance + epsilon)) * 11.0f;
        t[0] = factor * dx + ox;
        t[1] = factor * dy + oy;
    }
    const Vec delta{x - t[0], y - t[1], z - t[2]};
    const auto [u, v, w] = delta;
    if (std::fabs(u) <= 0.001f && std::fabs(v) <= 0.001f && !(std::fabs(w) > 0.001f))
        return {};
    if ((v * v + u * u) + w * w >= 900.0f)
        return {};
    return delta;
}

// 41B6D8FA..41B6D96F. Later matches overwrite a chain until both
// endpoints have been found. The first ankle wins when the two coincide.
using Chain = std::array<Word, 3>;

std::array<std::optional<Chain>, 2> chains(View studio, const ResolverCorrectionBones& bones) {
    std::array<std::optional<Chain>, 2> found{};
    const auto n = signed_word(get(studio, 0x11C));
    if (n <= 0)
        return found;
    std::size_t row = get(studio, 0x120);
    for (Index i = 0; i < n; ++i, row += 0x10) {
        const auto links = row + get(studio, row + 0xC);
        const auto tip = signed_word(get(studio, links + 0x38));
        if (tip != bones.ankles[0] && tip != bones.ankles[1])
            continue;
        const auto slot = tip == bones.ankles[0] ? 0 : 1;
        found[slot] = Chain{get(studio, links), get(studio, links + 0x1C), static_cast<Word>(tip)};
        if (found[0] && found[1])
            break;
    }
    return found;
}

void correct(Image bank, const State& state, const ResolverMatrixModel& model,
             const ResolverCorrectionBones& bones, Word count) {
    if (!bones.active || bones.head < 0 || model.model.studio.empty())
        return;
    const auto p = translation(bank, static_cast<Word>(bones.head));
    const auto delta = adjustment(p, state);
    if (!delta)
        return;
    const std::array<Vec, 2> targets{translation(bank, static_cast<Word>(bones.ankles[0])),
                                     translation(bank, static_cast<Word>(bones.ankles[1]))};
    const auto ik = chains(model.model.studio, bones);
    std::array<bool, 2> solve{};
    const auto low = minimum(targets[1][2], targets[0][2]);
    const auto inverse = 1.0f / (p[2] - low);
    for (Word i = 0; i < count; ++i) {
        if (i >= model.flags.size())
            throw std::out_of_range("missing correction flag");
        if (!(model.flags[i] & 0x7FF00u))
            continue;
        auto v = translation(bank, i);
        float weight = 1;
        if (state.grounded) {
            if (ik[0] && (*ik[0])[2] == i) {
                solve[0] = true;
                continue;
            }
            if (ik[1] && (*ik[1])[2] == i) {
                solve[1] = true;
                continue;
            }
            if (bones.weighted[i / 32] & (1u << (i % 32))) {
                const auto moved = v[2] - (*delta)[2];
                if (low < p[2] || low > p[2])
                    weight = minimum(maximum((moved - low) * inverse, 0), 1);
                else
                    weight = moved - p[2] >= 0 ? 1.0f : 0.0f;
            }
        }
        for (Word axis = 0; axis < 3; ++axis) {
            v[axis] -= weight * (*delta)[axis];
            put(bank, i * 48u + 12u + axis * 16u, std::bit_cast<Word>(v[axis]));
        }
    }
    for (unsigned i = 0; i < 2; ++i)
        if (solve[i])
            adjust_resolver_chain_ordinary(bank, *ik[i], targets[i]);
}

void rebuild_banks(Image entry, const State& state, const ResolverMatrixModel& model,
                   const ResolverCorrectionBones& bones) {
    const auto studio = model.model.studio;
    const auto count = studio.empty() ? 128u : std::min(get(studio, 0x9C), 128u);
    const auto copy = [&](Word source) {
        const auto size = count * 48u;
        const auto destination = source + 0x7800u;
        require_size(entry, source, size);
        require_size(entry, destination, size);
        store(entry, destination, entry.data() + source, size);
        correct(entry.subspan(destination, size), state, model, bones, count);
    };
    copy(0xC0);
    if (get(entry, 0xB0) & 0x20u) {
        copy(0x18C0);
        copy(0x30C0);
        if (get(entry, 0xB0) & 0x80u)
            copy(0x48C0);
    }
    if (get(entry, 0xB0) & 0x40u)
        copy(0x60C0);
}
} // namespace

ResolverCorrectionBones resolver_correction_bones_ordinary(const ResolverMatrixModel& model) {
    ResolverCorrectionBones result{};
    const auto studio = model.model.studio;
    if (studio.empty())
        return result;
    const auto count = get(studio, 0x9C);
    if (count > 128)
        throw std::out_of_range("resolver correction hierarchy exceeds 128 bones");
    const auto first = get(studio, 0xA0);
    result.head = lookup_bone(studio, first, count, "head_0");
    result.ankles[0] = lookup_bone(studio, first, count, "ankle_l");
    result.ankles[1] = lookup_bone(studio, first, count, "ankle_r");
    result.spine = lookup_bone(studio, first, count, "spine_3");
    if (result.spine >= 0 && !model.parents.empty()) {
        for (Word i = 0; i < count; ++i) {
            Word cursor = i;
            for (Word depth = 0;; ++depth) {
                if (cursor >= model.parents.size() || depth >= count)
                    throw std::out_of_range("invalid resolver correction parent");
                const auto parent = model.parents[cursor];
                if (parent == result.spine)
                    break;
                if (parent == -1) {
                    result.weighted[i / 32] |= 1u << (i % 32);
                    break;
                }
                cursor = static_cast<Word>(parent);
            }
        }
    }
    result.active = true;
    return result;
}

ResolverPreparationResult prepare_resolver_entry_ordinary(Image entry, const Inputs& in) {
    if (in.suppressed || get(entry, 0xB4) == 0x7FFFFFFFu)
        return Result::unchanged;
    if (get(entry, 0x3C) >= 65u)
        throw std::out_of_range("resolver entry target");
    if (!in.actor.active)
        return Result::unchanged;
    const auto row = in.context ? select_history(entry, *in.context) : View{};
    if (row.empty() && get(entry, 0xB4) != 0xFFFFFFFFu)
        return Result::unchanged;
    const auto state = row.empty() ? actor_state(entry, in) : history_state(entry, in, row);
    const auto bones = in.bones ? *in.bones : resolver_correction_bones_ordinary(in.model);
    rebuild_banks(entry, state, in.model, bones);
    if (!row.empty())
        return Result::history;
    put(entry, 0xB4, 0);
    return Result::actor;
}

void correct_resolver_shot_record_ordinary(Image entry, View record, float time, bool use_entry_height,
                                           const ResolverMatrixModel& model,
                                           const ResolverCorrectionBones& bones) {
    // 414B5458..5509. All three angles are from this record. The shot
    // retains its own origin and top even if the two heights differ.
    State s{
        set_bit(record, 0x38), time, scalar(record, 0x94), 0, 0, vector(entry, 0), scalar(entry, 0x38),
        vector(record, 0x28)};
    const auto height = scalar(record, 0x90);
    if (!use_entry_height && (height < s.top || height > s.top)) {
        s.stamp = time;
        s.height = s.top + s.origin[2];
    } else {
        s.stamp = scalar(record, 0x74);
        s.height = scalar(record, 0x78);
    }
    rebuild_banks(entry, s, model, bones);
}

} // namespace fc
