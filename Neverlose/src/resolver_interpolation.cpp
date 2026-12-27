#include "fc/resolver_interpolation.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <emmintrin.h>
#include <optional>

namespace fc {
namespace {
using namespace resolver_image;
using I = std::int32_t;

float value(View v, Word at) {
    return std::bit_cast<float>(get(v, at));
}

void write(Image v, Word at, float f) {
    put(v, at, std::bit_cast<Word>(f));
}

Word ticks(float t, float interval) {
    return static_cast<Word>(_mm_cvttss_si32(_mm_set_ss(t / interval + 0.5f)));
}

// UCOMISS followed by JNE or SETNE. Unordered sets ZF along with PF.
bool different(float a, float b) {
    return a < b || a > b;
}

bool slow(View v) {
    const auto x = value(v, 0x1C), y = value(v, 0x20);
    return !(y * y + x * x >= 1);
}

bool oscillates(View c, View p) {
    if (!(get(c, 0x38) & 1) || !slow(c) || !slow(p))
        return false;
    for (Word j = 0; j < 12; j += 4)
        if (different(value(p, 0x10 + j), value(c, 0x10 + j)))
            return false;
    return (different(value(c, 0x228), 0) && different(value(p, 0x228), 0)) ||
           different(value(c, 0x6C), value(p, 0x6C));
}

constexpr Word none = 0xFFFFFFFF;

struct Event {
    Word land{none}, jump{none};
    std::optional<Word> snap;
    bool crouch{};
};

Event detect(View c, View p, float interval, const ResolverStudioModel& model) {
    const auto now = ticks(value(c, 0x4C), interval);
    Event event;
    if (get(c, 0x38) & 1) {
        if ((get(p, 0x38) & 1) || !(value(c, 0x1E8) > 0) || different(value(p, 0x1E8), 0))
            return event;
        const auto activity = resolver_sequence_activity(model, std::bit_cast<I>(get(c, 0x1E0)));
        if ((activity & ~1u) == 988)
            event.land = now - ticks(value(c, 0x1F4), interval * value(c, 0x1F0)) + 1;
        return event;
    }
    const auto cycle = value(c, 0x1BC), previous = value(p, 0x1BC);
    // 4135A66C..A67E and 4135ACA4..ACCD. An unordered pair goes to
    // the same sequence check as a tie, then passes the JAE on a change.
    if (cycle >= previous || (!different(cycle, previous) && get(c, 0x1A8) == get(p, 0x1A8)))
        return event;
    const auto seq = std::bit_cast<I>(get(c, 0x1A8));
    if (resolver_sequence_activity(model, seq) != 985)
        return event;
    event.jump = now - ticks(cycle, interval * value(c, 0x1B8)) + 1;
    const auto ref = resolver_sequence_ordinary(model, seq);
    const auto label_at = ref.offset + get(ref.studio, ref.offset + 4);
    require_size(ref.studio, label_at, 1);
    const auto text = reinterpret_cast<const char*>(ref.studio.data() + label_at);
    const auto end = static_cast<const char*>(std::memchr(text, 0, ref.studio.size() - label_at));
    if (!end)
        throw std::invalid_argument("unterminated jump sequence");
    // 4135B38C decodes the substring consumed by 4200D2F0.
    event.crouch = std::string_view(text, end - text).find("crouch") != std::string_view::npos;
    const float duck = value(c, 0x5C);
    if (event.crouch ? !(duck > 0) : duck >= 1)
        event.snap = event.jump + 1;
    return event;
}
} // namespace

Word append_resolver_interpolation_ordinary(ResolverAnimationImages& images,
                                            const ResolverStudioModel& model,
                                            const ResolverAnimationPolicy& policy, View history,
                                            Image storage) {
    const auto c = images.current, owner = images.owner;
    const auto p = images.previous;
    const Word count = get(c, 0x40);
    if (p.empty() || std::bit_cast<I>(count) < 2 || resolver_skip_extras(images, policy))
        return 0;
    const auto base = get(owner, 0x1070), used = get(owner, 0x1074) - base;
    const auto available = get(owner, 0x1078) - base;
    if (used > available || used % 40 || count > (available - used) / 40)
        throw std::out_of_range("resolver interpolation queue needs more space");
    require_size(storage, used, 40 * count);
    const auto n = static_cast<Word>(history.size() / 24);
    if (history.size() % 24 || get(owner, 0xD0) - get(owner, 0xCC) != history.size())
        throw std::invalid_argument("resolver history row extent");
    const auto interval = value(images.globals, 0x20), start = value(owner, 0x20);
    const auto events = detect(c, p, interval, model);
    const auto inverse = 1.0f / static_cast<float>(count);
    const auto first = count + 1 - n;
    const bool stationary = oscillates(c, p);
    float duck = value(p, 0x5C), alternating = 1.1f;
    const float increase = (value(c, 0x5C) - duck) * inverse;
    const bool increment = !events.snap && different(increase, 0);
    for (Word i = 1; i <= count; ++i) {
        const auto row = storage.subspan(used + 40 * (i - 1), 40);
        std::fill(row.begin(), row.end(), std::byte{});
        put(owner, 0x1074, base + used + 40 * i);
        const bool last = i == count;
        const auto copy = [&](View input, Word origin, Word velocity) {
            require_size(input, origin, 12);
            require_size(input, velocity, 12);
            store(row, 12, input.data() + origin, 12);
            store(row, 24, input.data() + velocity, 12);
        };
        if (stationary) {
            copy(c, 0x10, 0x1C);
            write(row, 24, alternating);
            put(row, 28, 0);
            put(row, 32, 0);
            alternating = -alternating;
        } else if (last)
            copy(c, 0x10, 0x1C);
        else if (n && first != none && std::bit_cast<I>(i) < std::bit_cast<I>(first))
            copy(p, 0x10, 0x1C);
        else if (n && first != none && i - first < n)
            copy(history, 24 * (i - first) + 12, 24 * (i - first));
        else {
            for (Word j = 0; j < 24; j += 4) {
                const auto old = value(p, 0x10 + j);
                const auto step = (value(c, 0x10 + j) - old) * inverse;
                write(row, 12 + j, old + step * static_cast<float>(i));
            }
        }
        if (last) {
            put(row, 0, none);
            put(row, 4, get(c, 0x4C));
            put(row, 8, get(c, 0x5C));
            row[0x24] = c[8];
            continue;
        }
        const auto time = start + interval * static_cast<float>(i);
        const auto tick = ticks(time, interval);
        write(row, 4, time);
        // 4135B850..B880 uses an independent enable byte. The two
        // tick fields can both be -1 even when a snap was scheduled.
        if (increment)
            duck = std::min(1.0f, std::max(0.0f, duck + increase));
        else if (tick == none || tick == events.snap)
            duck = value(c, 0x5C);
        float applied = duck;
        if (std::bit_cast<I>(events.jump) > std::bit_cast<I>(tick))
            applied = events.crouch ? std::max(0.55f, duck) : std::min(0.55f, duck);
        write(row, 8, applied);
        if (events.land != none || events.jump != none) {
            if (tick == events.land)
                put(row, 0, 1);
            else if (tick == events.jump - 1)
                put(row, 0, 2);
            else if (tick == events.jump)
                put(row, 0, 3);
        }
        mark(row, 0x24, c[8] != std::byte{} || c[12] != std::byte{});
    }
    images.rows = storage.first(used + 40 * count);
    return count;
}
} // namespace fc
