#include "fc/resolver_history.hpp"
#include "fc/shot_result_geometry.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <stdexcept>
#include <emmintrin.h>

namespace fc {

void ResolverHistoryEffects::copy_replay_snapshot(std::uint32_t snapshot, std::uint32_t source) {
    for (std::uint32_t i = 0; i < 0xF0C0u; i += 4)
        write_word(snapshot + i, read_word(source + i));
}

void ResolverHistoryEffects::correct_replay_record_414b53f0(std::uint32_t, std::uint32_t, float, bool) {
    throw std::invalid_argument("missing resolver record correction storage");
}

namespace {

using Word = std::uint32_t;
using Triple = ShotPairBits3;
using Pair = ShotPairBits2;

float as_float(Word value) {
    return std::bit_cast<float>(value);
}

ShotResultGeometryVector3 point(Triple v) {
    return {as_float(v[0]), as_float(v[1]), as_float(v[2])};
}

__m128 lanes(Triple v) {
    return _mm_setr_ps(as_float(v[0]), as_float(v[1]), as_float(v[2]), 0.0f);
}

__m128 lane_y(__m128 v) {
    return _mm_shuffle_ps(v, v, 0x55);
}

__m128 lane_z(__m128 v) {
    return _mm_shuffle_ps(v, v, 0xAA);
}

// UCOMISS/JNE skips a row only for an ordered difference (414C0F27).
bool matching_impact(const ResolverHistoryInput& in) {
    if (!in.compare_impacts)
        return false;
    for (const auto& a : in.impacts) {
        for (const auto& b : in.comparison_impacts) {
            const auto x = lanes(a), y = lanes(b);
            const auto different = _mm_and_ps(_mm_cmpneq_ps(x, y), _mm_cmpord_ps(x, y));
            if (!_mm_movemask_ps(different))
                return true;
        }
    }
    return false;
}

// 414C21C0..2231. A tied or unordered distance replaces the earlier impact.
Triple nearest_impact(std::span<const Triple> impacts, Triple reference) {
    Triple selected{};
    auto best = _mm_set_ss(std::numeric_limits<float>::max());
    for (const auto& impact : impacts) {
        const auto d = _mm_sub_ps(lanes(impact), lanes(reference));
        const auto q = _mm_mul_ps(d, d);
        const auto length = _mm_sqrt_ss(_mm_add_ss(lane_z(q), _mm_add_ss(q, lane_y(q))));
        if (_mm_ucomigt_ss(length, best))
            continue;
        selected = impact;
        best = length;
    }
    return selected;
}

// 414C2662 and 414C2B0D. Lane zero holds shot+0C, lane one the last
// impact. The original applies one RSQRTPS refinement to both distances.
bool excess_distance(Triple origin, Triple destination, Triple impact) {
    const auto delta = [&](std::size_t i) {
        return _mm_sub_ps(_mm_setr_ps(as_float(destination[i]), as_float(impact[i]), 0, 0),
                          _mm_setr_ps(as_float(origin[i]), as_float(origin[i]), 0, 0));
    };
    const auto x = delta(0), y = delta(1), z = delta(2);
    const auto q = _mm_add_ps(_mm_mul_ps(z, z), _mm_add_ps(_mm_mul_ps(y, y), _mm_mul_ps(x, x)));
    const auto inverse = _mm_rsqrt_ps(q);
    const auto product = _mm_mul_ps(q, inverse);
    const auto correction = _mm_add_ps(_mm_mul_ps(product, inverse), _mm_set1_ps(-3.0f));
    const auto refined = _mm_mul_ps(correction, _mm_mul_ps(_mm_set1_ps(-0.5f), product));
    const auto absolute = _mm_andnot_ps(_mm_set1_ps(-0.0f), q);
    const auto use = _mm_cmple_ps(_mm_set1_ps(std::numeric_limits<float>::min()), absolute);
    const auto lengths = _mm_and_ps(use, refined);
    return _mm_ucomigt_ss(_mm_sub_ss(lengths, lane_y(lengths)), _mm_set_ss(16.0f)) != 0;
}

// 414C0E45..0ED2. This lookup snapshots the array and mask once. The later
// collector follows the same ring but has its own reload and filtering rules.
std::optional<Word> find_entry(Word shot, ResolverHistoryEffects& e) {
    const auto owner = e.read_word(0x424B1C98u);
    const auto slot = owner + e.read_word(shot + 0x18u) * 0x44u;
    auto count = e.read_word(slot + 0x30u);
    if (count == 0)
        return {};
    const auto cell = e.read_word(slot + 0x20u);
    auto cursor = e.read_word(slot + 0x2Cu);
    const auto descriptor = e.read_word(cell);
    const auto array = e.read_word(descriptor + 4u);
    const auto mask = e.read_word(descriptor + 8u) - 1u;
    const auto sequence = e.read_word(shot + 0x1Cu);
    for (; count; --count, ++cursor) {
        const auto entry = e.read_word(array + 4u * (cursor & mask));
        if (e.read_word(entry + 8u) == sequence)
            return entry;
    }
    return {};
}

std::int32_t signed_word(Word word) {
    return std::bit_cast<std::int32_t>(word);
}

// 4133AA00 visits the context ring in reverse. The first row is accepted
// unconditionally. Only a subsequent row above the signed limit stops the
// scan with the preceding result, even if the first row was already above it.
Word context_row(Word context, Word limit, ResolverHistoryEffects& e) {
    const auto cell = e.read_word(context + 0xA0u);
    const auto first = e.read_word(context + 0xACu);
    auto cursor = first + e.read_word(context + 0xB0u);
    Word accepted{};
    while (cursor != first) {
        const auto descriptor = e.read_word(cell);
        const auto array = e.read_word(descriptor + 4u);
        const auto mask = e.read_word(descriptor + 8u) - 1u;
        const auto row = e.read_word(array + 4u * (--cursor & mask));
        const auto tick = e.read_word(row + 0x44u);
        if (accepted && signed_word(tick) > signed_word(limit))
            break;
        accepted = row;
        if (tick == limit)
            break;
    }
    return accepted;
}

// 414C1A66..1B2C scans a separate forward ring. The reference moves after
// each in-window sample, including unordered comparisons. The two sides of
// the tick window have different actions (skip above, stop below).
bool displaced(Word history, Word reference, Word shot, ResolverHistoryEffects& e) {
    auto count = e.read_word(history + 0x10u);
    if (!count)
        return false;
    auto cursor = e.read_word(history + 0xCu);
    const auto cell = e.read_word(history);
    const auto position = [&e](Word address) {
        const auto z = e.read_word(address + 8u);
        return lanes({e.read_word(address), e.read_word(address + 4u), z});
    };
    auto previous = position(reference + 0x10u);
    const auto descriptor = e.read_word(cell);
    const auto array = e.read_word(descriptor + 4u);
    const auto mask = e.read_word(descriptor + 8u) - 1u;
    const auto upper = signed_word(e.read_word(shot + 0x2Cu));
    const auto lower = signed_word(e.read_word(shot + 0x154u));
    for (; count; --count, ++cursor) {
        const auto row = e.read_word(array + 4u * (cursor & mask));
        const auto tick = signed_word(e.read_word(row + 0x84u));
        if (tick >= upper)
            continue;
        if (tick <= lower)
            break;
        const auto current = position(row);
        const auto d = _mm_sub_ps(current, previous);
        const auto q = _mm_mul_ps(d, d);
        const auto distance_sq = _mm_add_ss(lane_y(q), _mm_add_ss(lane_z(q), q));
        if (_mm_ucomigt_ss(distance_sq, _mm_set_ss(4096.0f)))
            return true;
        previous = current;
    }
    return false;
}

bool history_enabled(ResolverHistoryEffects& e) {
    // 413F6DB0: a nonzero virtual result skips the global read.
    const auto receiver = e.read_word(0x42501CA4u);
    return (receiver && e.integer_virtual34(receiver)) || e.read_word(0x42241C4Cu);
}

// 414C1A0A..1C0F. The timing call remains observable when the displacement
// gate was already set. CVTTPS2DQ and CVTDQ2PS precede the inclusive test.
bool history_excludes_replay(const ResolverHistoryInput& in, Word history, Word row,
                             ResolverHistoryEffects& e) {
    if (!history_enabled(e) || !row)
        return false;
    const bool moved = displaced(history, row, in.shot, e);
    if (!e.environment_matches())
        throw std::runtime_error("resolver history timing gate unsupported");
    const auto offset = _mm_set_ss(as_float(e.float_virtual30_return_bits(0x2E18D9F8u)));
    const auto tick = _mm_cvtsi32_ss(_mm_setzero_ps(), signed_word(e.read_word(in.shot + 0x2Cu)));
    const auto interval = _mm_set_ss(as_float(e.read_word(e.read_word(0x4223CA04u) + 0x20u)));
    const auto elapsed = _mm_sub_ss(_mm_mul_ss(tick, interval), offset);
    const auto truncated = _mm_cvtepi32_ps(_mm_cvttps_epi32(elapsed));
    const auto threshold = _mm_set_ss(as_float(e.read_word(in.shot + 0x164u)));
    const bool timed = (_mm_movemask_ps(_mm_cmple_ss(threshold, truncated)) & 1) != 0;
    return moved || timed;
}

// 414C1C15..1F9B. Both paths replace all F0C0h bytes, including selectors,
// banks and the +B4 preparation marker. The signed-tick path can choose
// the penultimate row. The time path chooses the newer row only past half.
void replace_snapshot(const ResolverHistoryInput& in, Word history, Word reference,
                      const ResolverReplayFeedback& facts, ResolverHistoryEffects& e) {
    const auto enabled = history_enabled(e);
    if (enabled && !e.read_byte(in.shot + 0x175u))
        return;
    const auto count = e.read_word(history + 0x10u);
    if (!count)
        return;
    const auto cursor = e.read_word(history + 0xCu);
    const auto descriptor = e.read_word(e.read_word(history));
    const auto array = e.read_word(descriptor + 4u);
    const auto mask = e.read_word(descriptor + 8u) - 1u;
    const auto row = [&](Word i) { return e.read_word(array + 4u * ((cursor + i) & mask)); };
    const auto copy = [&](Word source) { e.copy_replay_snapshot(in.shot + 0xD0u, source); };
    if (!enabled) {
        const auto target = e.read_word(in.shot + 0x18u);
        const auto slot = e.read_word(0x424B1C98u) + target * 0x44u;
        bool retain;
        if (e.read_byte(slot + 8))
            retain = e.read_byte(slot + 9) != 0;
        else {
            if (!facts.local_index)
                throw std::invalid_argument("missing resolver local index");
            retain = *facts.local_index < signed_word(target);
        }
        const auto limit = signed_word(e.read_word(in.shot + 0x2Cu) - (retain ? 0u : 1u));
        Word previous{};
        for (Word i = 0; i < count; ++i) {
            const auto next = row(i);
            if (previous && signed_word(e.read_word(previous + 0x84u)) <= limit &&
                signed_word(e.read_word(next + 0x84u)) < limit)
                break;
            previous = next;
        }
        if (previous)
            copy(previous);
        return;
    }

    if (!reference)
        throw std::invalid_argument("missing timed resolver reference");
    const auto scalar = [&](Word a) { return as_float(e.read_word(a)); };
    const auto offset = scalar(e.read_word(0x424B004Cu) + 0x435940u);
    const auto interval = scalar(e.read_word(0x4223CA04u) + 0x20u);
    const auto ticks =
        _mm_cvttss_si32(_mm_set_ss((scalar(in.shot + 0x164u) + offset) / interval + 0.5f));
    const auto time =
        static_cast<float>(std::min(ticks, signed_word(e.read_word(in.shot + 0x90u) + 8u))) * interval -
        offset;
    Word previous{}, next{}, position = reference + 0x10u;
    for (Word i = 0; i < count; ++i) {
        previous = next;
        next = row(i);
        const auto x = scalar(next) - scalar(position);
        const auto y = scalar(next + 4) - scalar(position + 4);
        const auto z = scalar(next + 8) - scalar(position + 8);
        if (y * y + (z * z + x * x) > 4096.0f) {
            // 414C1E45 uses the inline ring instead of its proxy.
            const auto index = cursor & (e.read_word(history + 8u) - 1u);
            copy(e.read_word(e.read_word(history + 4u) + index * 4u));
            return;
        }
        if (time >= scalar(next + 0x94u))
            break;
        position = next;
    }
    if (previous && time > scalar(next + 0x94u)) {
        const auto a = scalar(next + 0x94u), b = scalar(previous + 0x94u);
        if (!(a >= b) && (time - a) / (b - a) > 0.5f)
            next = previous;
    }
    copy(next);
}

// Shared by the yaw branch at 413FAA45..77 and both switches in 413F89C0.
// Selector three falls back to two when only bit 20 is set.
Word replay_variant(Word selector, Word flags) {
    if (!(flags & 0x20u) || selector > 3)
        return 0;
    return selector == 3 && !(flags & 0x80u) ? 2u : selector;
}

Word replay_bank(Word snapshot, Pair pair, ResolverHistoryEffects& e) {
    // 413F89C0..8AA6. The selector captures both words before preparation.
    // 41B8AD90 may call a virtual getter. Snapshot flags are read after it.
    e.prepare_replay_history_413f3ac0(snapshot);
    const auto receiver = e.read_word(0x42508430u);
    const bool suppressed = receiver && e.integer_virtual34(receiver);
    const auto flags = e.read_word(snapshot + 0xB0u);
    // Tables 42074878 and 42074888. The physical banks for 1 and 2
    // are reversed. Option one can override even an out-of-range selector.
    constexpr std::array<Word, 4> offsets{0xC0u, 0x30C0u, 0x18C0u, 0x48C0u};
    const auto offset =
        (pair[1] == 1 && (flags & 0x40u)) ? 0x60C0u : offsets[replay_variant(pair[0], flags)];
    return snapshot + (suppressed ? 0u : 0x7800u) + offset;
}

class Replay final : public ShotPairSelectionEffects {
    const ResolverHistoryInput& in;
    ResolverHistoryEffects& e;
    Triple selected_impact{};

    Word shot(Word offset) { return e.read_word(in.shot + offset); }

    Word shot_flags180() override { return shot(0x180u); }

    Word shot_origin_z_bits() override { return shot(8); }

    Pair shot_origin_xy_bits() override { return {shot(0), shot(4)}; }

    Word impact_z_bits() override { return selected_impact[2]; }

    Pair impact_xy_bits() override { return {selected_impact[0], selected_impact[1]}; }

    Word impact_x_bits() override { return selected_impact[0]; }

    Pair impact_yz_bits() override { return {selected_impact[1], selected_impact[2]}; }

    Word shot_auxiliary_match_word() override { return shot(0xA4u); }

    void apply_pair(const ShotPairApplyInput& a) override {
        const auto snapshot = in.shot + 0xD0u;
        const auto entity = a.expected_entity;
        e.begin_replay_413fa900(snapshot, a);
        const auto variant = replay_variant(a.pair[0], e.read_word(snapshot + 0xB0u));
        const auto yaw = e.read_word(snapshot + 0x70u + 4u * variant);
        e.apply_replay_angles(entity, {0, yaw, 0});
        // 413FC188..C1B2: the bank call separates the destination and size reads.
        const auto destination = e.read_word(entity + 0x2914u);
        const auto source = replay_bank(snapshot, a.pair, e);
        const auto bytes = e.read_word(entity + 0x2920u) * 48u;
        e.finish_replay(entity, {destination, source, bytes});
    }

    bool environment_matches() override { return e.environment_matches(); }

    ShotPairTraceResult trace(const ShotPairTraceRequest& r) override { return e.trace(r); }

public:
    Replay(const ResolverHistoryInput& input, ResolverHistoryEffects& effects)
        : in(input), e(effects) {}

    Triple origin() { return {shot(0), shot(4), shot(8)}; }

    bool beyond() {
        const Triple destination{shot(12), shot(16), shot(20)};
        return excess_distance(origin(), destination, in.impacts.back());
    }

    ShotPairTraceResult probe(Pair choice, Triple impact, bool compare_records = false) {
        apply_pair({in.entity, choice, 1});
        ShotPairTraceRequest request{};
        request.expected_entity = in.entity;
        request.ray.start = origin();
        const auto d = _mm_sub_ps(lanes(impact), lanes(request.ray.start));
        const auto bits = std::bit_cast<std::array<Word, 4>>(d);
        request.ray.delta = {bits[0], bits[1], bits[2]};
        const auto q = _mm_mul_ps(d, d);
        const auto length_sq = compare_records ? _mm_add_ss(_mm_add_ss(lane_y(q), lane_z(q)), q)
                                               : _mm_add_ss(lane_y(q), _mm_add_ss(lane_z(q), q));
        const auto nonzero = _mm_and_ps(_mm_cmpneq_ss(length_sq, _mm_setzero_ps()),
                                        _mm_cmpord_ss(length_sq, _mm_setzero_ps()));
        request.ray.swept = static_cast<std::uint8_t>(_mm_movemask_ps(nonzero) & 1);
        if (!environment_matches())
            throw UnsupportedShotPairSelectionPath{};
        return trace(request);
    }

    // 414BE620..414BE848. The pair in entry storage has the reverse word
    // order of the apply call. The late direct trace stops at the last impact.
    bool direct(Pair pair) { return probe({pair[1], pair[0]}, in.impacts.back()).entity == in.entity; }

    // 414B8200 tests the first impact after correcting a trial record. A
    // single player hit clears the result but the remaining probes still run.
    bool all_miss() {
        constexpr std::array<Pair, 5> choices{{{0, 0}, {2, 0}, {1, 0}, {3, 0}, {0, 1}}};
        const auto count = e.gate_41b71c70() ? 4u : 5u;
        bool none = true;
        for (Word i = 0; i < count; ++i) {
            const auto pair = choices[i];
            if (pair[1] && !(e.read_byte(in.shot + 0x180u) & 0x40))
                continue;
            // Unlike 414C29xx this pass also tries selector three without bit 80.
            if (pair[0] && !(e.read_byte(in.shot + 0x180u) & 0x20))
                continue;
            if (probe(pair, in.impacts.front()).entity == in.entity)
                none = false;
        }
        return none;
    }

    // 414B8350 uses a direct ray and a distinct threshold at 42078B70.
    // Its initial three probes are unconditional, even when +180 lacks 20.
    float record_distance(Triple impact) {
        const auto flags = shot_flags180();
        std::array<Pair, 5> choices{{{0, 0}, {1, 0}, {2, 0}}};
        Word count = 3;
        if (flags & 0x80)
            choices[count++] = {3, 0};
        if (flags & 0x40)
            choices[count++] = {0, 1};
        auto best = as_float(0x40800015u);
        bool found = false;
        for (Word i = 0; i < count; ++i) {
            const auto hit = probe(choices[i], impact, true);
            if (hit.entity != in.entity)
                continue;
            const auto d = _mm_sub_ps(lanes(hit.endpoint), lanes(impact));
            const auto q = _mm_mul_ps(d, d);
            const auto distance =
                _mm_cvtss_f32(_mm_sqrt_ss(_mm_add_ss(lane_z(q), _mm_add_ss(q, lane_y(q)))));
            if (distance >= best || (distance > 0.1f && hit.auxiliary_word != shot(0xA4)))
                continue;
            found = true;
            best = distance;
        }
        return found ? best : std::numeric_limits<float>::max();
    }

    // 414BDFF8 and 414BFE90. The short-distance path fills only the old
    // prefix before forcing count three, even when that prefix was empty.
    bool streak(Word slot, bool prefer_current, bool close) {
        const auto n = signed_word(e.read_word(slot + 0x10));
        if (n < 0 || n > 3)
            throw std::out_of_range("invalid resolver feedback streak");
        if (close && shot(0x2C) == shot(0x90)) {
            const auto tick = e.read_word(e.read_word(0x4223F428u) + 0x16Cu);
            if (signed_word(tick - e.read_word(in.target_context + 8)) >
                signed_word(e.read_word(0x4223DC24u)) / 4) {
                for (int i = 0; i < n; ++i)
                    e.write_byte(slot + 0xB + i, prefer_current);
                e.write_word(slot + 0x10, 3);
                return true;
            }
        }
        int i = 0;
        while (i < n && e.read_byte(slot + 0xB + i) == static_cast<std::uint8_t>(prefer_current))
            ++i;
        if (i != n) {
            e.write_word(slot + 0x10, 0);
            i = 0;
        }
        if (i == 3)
            return true;
        e.write_byte(slot + 0xB + i, prefer_current);
        e.write_word(slot + 0x10, i + 1);
        return i == 2;
    }

    // 414BD940 runs before the final trace. It changes the indexed player's
    // override, the shot's +95 discrepancy byte and the corrected banks.
    void compare_records(const ResolverReplayFeedback& facts, bool hurt) {
        const auto context = in.target_context;
        if (!e.read_word(context + 0xB0))
            return;
        const auto tick = shot(0x2C);
        const auto current = context_row(context, tick, e);
        const auto previous = context_row(context, tick - 1u, e);
        const auto original = e.read_byte(in.shot + 0x94);
        Word selected = original ? current : previous;
        const auto number = [&](Word a) { return as_float(e.read_word(a)); };
        const auto changed = [&](Word a, Word b) {
            const auto x = number(a), y = number(b);
            return x < y || x > y;
        };
        if (!facts.actor_active) {
            const auto index = e.read_word(context + 0xAC) & (e.read_word(context + 0xA8) - 1u);
            const auto first = e.read_word(e.read_word(context + 0xA4) + index * 4u);
            const auto angles = in.entity + e.read_word(0x42500650u);
            const auto origin = in.entity + e.read_word(0x424F4B24u);
            if (signed_word(e.read_word(first + 0x44)) > signed_word(tick) ||
                (changed(first + 0x2C, angles + 4) && changed(first + 0x28, angles)) ||
                changed(first + 0x10, origin) || changed(first + 0x14, origin + 4) ||
                changed(first + 0x18, origin + 8)) {
                e.write_word(in.shot + 0x88, selected);
                return;
            }
        }
        e.write_word(in.shot + 0x88, selected);
        if (!selected)
            return;
        const auto receiver = e.read_word(0x42508430u);
        if (receiver && e.integer_virtual34(receiver))
            return;
        const auto interval = number(e.read_word(0x4223CA04u) + 0x20);
        const auto time = static_cast<float>(signed_word(shot(0x30))) * interval;
        const auto slot = e.read_word(0x424B1C98u) + shot(0x18) * 0x44u;
        const auto correct = [&](Word record) {
            e.correct_replay_record_414b53f0(in.shot + 0xD0, record, time, !history_enabled(e));
        };
        const auto publish = [&](bool prefer_current) {
            e.write_byte(slot + 8, 1);
            e.write_byte(slot + 9, prefer_current);
            e.write_byte(in.shot + 0x95, original != static_cast<std::uint8_t>(prefer_current));
            selected = prefer_current ? current : previous;
        };
        const auto tally = [&](Word margin) {
            const auto a = e.read_word(slot + 0x14), b = e.read_word(slot + 0x18);
            const auto distance = signed_word(a - b) < 0 ? b - a : a - b;
            const auto x = signed_word(a), y = signed_word(b);
            if (distance <= margin && ((x > 0) == (y > 0) || (x <= 2 && y <= 2)))
                return;
            publish(x > y);
            e.write_word(slot + 0x1C, 0);
            e.write_word(slot + 0x14, 0);
            e.write_word(slot + 0x18, 0);
        };
        if (previous == current) {
            tally(5);
        } else {
            e.write_word(slot + 0x1C, e.read_word(slot + 0x1C) + 1);
            if (hurt) {
                const auto impact = chosen_impact();
                correct(current);
                const auto a = record_distance(impact);
                correct(previous);
                const auto b = record_distance(impact);
                if (a < b || a > b) {
                    const auto counter = slot + (a < b ? 0x14 : 0x18);
                    e.write_word(counter, e.read_word(counter) + 1);
                    if (streak(slot, a < b, std::min(a, b) <= 0.2f))
                        publish(a < b);
                }
            } else {
                correct(current);
                const auto a = all_miss();
                correct(previous);
                const auto b = all_miss();
                if (a != b && streak(slot, a, false))
                    publish(a);
                else if (signed_word(e.read_word(slot + 0x1C)) >= 2)
                    tally(3);
            }
        }
        if (!e.read_byte(in.shot + 0x95)) {
            const auto inverse = 1.0f / interval;
            const auto ticks = [&](Word a) {
                return _mm_cvttss_si32(_mm_set_ss(inverse * number(a) + 0.5f));
            };
            const auto yaw = [&](Word a) { return resolver_image::normalize(number(a)); };
            if (ticks(selected + 0x4C) != ticks(in.shot + 0x6C) ||
                std::abs(resolver_image::normalize(yaw(selected + 0x2C) - yaw(in.shot + 0x78))) > 10 ||
                std::abs(number(selected + 0x94) - number(in.shot + 0x74)) > 2 ||
                std::abs(number(selected + 0x90) - number(in.shot + 0x70)) > 2)
                e.write_byte(in.shot + 0x95, 1);
        }
        correct(selected);
        if (history_enabled(e) && changed(selected + 0x90, in.shot + 0x108)) {
            e.write_word(context + 0xB4, std::bit_cast<Word>(time));
            e.write_word(context + 0xB8,
                         std::bit_cast<Word>(number(in.shot + 0x108) + number(in.shot + 0xD8)));
        }
        e.write_word(in.shot + 0x88, selected);
    }

    bool current_pair() {
        const auto selection = shot(0xC8u);
        return direct({shot(0xC4u), selection});
    }

    Triple chosen_impact() {
        return in.impacts.size() == 1
                   ? in.impacts.front()
                   : nearest_impact(in.impacts, {shot(0xB4u), shot(0xB8u), shot(0xBCu)});
    }

    void select() {
        selected_impact = chosen_impact();
        ShotPairSelectionOutputs out{};
        out.distance_bits = 0x7F7FFFFFu;
        select_shot_pair_ordinary(out, in.entity, *this);
        // 414C2773..27A3. A failed selection leaves a previous override intact.
        if (out.result[1] != 0x7FFFFFFFu && out.result[0] != 0x7FFFFFFFu) {
            e.write_word(in.shot + 0xF194u, out.result[1]);
            e.write_word(in.shot + 0xF190u, out.result[0]);
            e.write_byte(in.shot + 0xF199u, 1);
            e.write_byte(in.shot + 0xF198u, static_cast<std::uint8_t>(out.result[1] != shot(0xC8u)));
        }
        // 414C27B2/JNE. The distance and auxiliary output of this fallback
        // feed reporting only. Its replay effects still precede publication.
        const auto distance = _mm_set_ss(as_float(out.distance_bits));
        const auto maximum = _mm_set_ss(std::numeric_limits<float>::max());
        const auto unequal =
            _mm_and_ps(_mm_cmpneq_ss(distance, maximum), _mm_cmpord_ss(distance, maximum));
        if (!(_mm_movemask_ps(unequal) & 1))
            current_pair();
    }

    void append_consistent_pairs(Word entry, bool hurt) {
        // 414B8010 initializes two lists from 42078B50/60. Gate AL != 0
        // picks the shorter one. No permutation by numeric pose index.
        constexpr std::array<Pair, 5> choices{{{0, 0}, {0, 2}, {0, 1}, {0, 3}, {1, 0}}};
        const auto count = e.gate_41b71c70() ? 4u : 5u;
        for (Word i = 0; i < count; ++i) {
            const auto pair = choices[i];
            if (pair[0] && !(e.read_byte(in.shot + 0x180u) & 0x40u))
                continue;
            if (pair[1]) {
                const auto flags = shot_flags180();
                if (!(flags & 0x20u) || (pair[1] == 3 && !(flags & 0x80u)))
                    continue;
            }
            // 414BE7F3..806 computes (entity_match XOR hurt XOR 1).
            if (direct(pair) != hurt)
                continue;
            const auto end = e.read_word(entry + 0x40u);
            if (end == e.read_word(entry + 0x44u)) {
                e.grow_insert_414babe0(entry + 0x3Cu, end, pair);
            } else {
                e.write_word(end, pair[0]);
                e.write_word(end + 4u, pair[1]);
                e.write_word(entry + 0x40u, end + 8u);
            }
        }
    }
};

} // namespace

std::optional<ResolverHistoryResult> update_resolver_history_ordinary(const ResolverHistoryInput& in,
                                                                      ResolverHistoryEffects& e) {
    const auto shot = in.shot;
    const auto history_base = e.read_word(0x424B004Cu);
    const auto target = e.read_word(shot + 0x18u);
    if (target >= 65u)
        throw std::out_of_range("resolver target outside the ordinary range");
    if (!in.entity || !in.target_context || in.impacts.empty())
        return {};
    const auto found = find_entry(shot, e);
    if (!found)
        return {};
    const Word entry = *found;
    const bool hurt = in.target_hurt || matching_impact(in);
    e.save_replay_413f8ab0();
    const auto command = e.read_word(shot + 0x20u);
    const auto index = std::bit_cast<std::int32_t>(command) % 150;
    const auto record = 0x424F7E98u + static_cast<Word>(index) * 0x98u;
    const bool same_command = e.read_word(record) == command;
    const bool marked = e.read_byte(record + 0x11u) != 0 && same_command;
    Replay replay(in, e);
    const bool geometry =
        in.impacts.size() >= 2 &&
        shot_result_geometry_predicate(point(replay.origin()), point(in.impacts.front()),
                                       point(in.impacts.back()));
    const auto history = history_base + target * 0x10940u;
    const bool current = e.read_byte(in.shot + 0x94u) != 0;
    const auto limit = e.read_word(in.shot + 0x2Cu) - (current ? 0u : 1u);
    const auto row = context_row(in.target_context, limit, e);
    const auto excluded = history_excludes_replay(in, history, row, e);
    if (const auto facts = e.replay_feedback()) {
        if (history_base)
            replace_snapshot(in, history, row, *facts, e);
        replay.compare_records(*facts, hurt);
    }

    // Classifier reason (+7C) and the eventual history state (+14) diverge.
    Word reason{};
    if (hurt) {
        reason = in.target_hurt ? 0u : 7u;
        replay.select();
    } else {
        const bool hit = replay.current_pair();
        if (excluded)
            reason = 6;
        else if (hit && !geometry)
            reason = marked && e.read_word(record + 0x14u) != 4 ? 4u : 1u;
        else if (geometry || marked)
            reason = 4;
        else if (e.read_byte(shot + 0x95u))
            reason = 5;
        else
            reason = replay.beyond() ? 3u : 2u;
    }

    // 414C2872..28F4. Stamp the target context before publishing the two
    // override words. The compact reader uses +30 and the larger reader +2C.
    if (reason == 1 || e.read_byte(shot + 0xF198u)) {
        const auto kind = e.read_word(shot + 0xC0u);
        if (kind >= 1 && kind <= 3)
            e.write_word(in.target_context + 0xF64u, e.read_word(e.read_word(0x4223CA04u)));
        else if (kind == 5 || kind == 7 || kind == 8)
            e.write_word(in.target_context + 0xF60u, e.read_word(e.read_word(0x4223CA04u)));
    }
    if (e.read_byte(shot + 0xF199u)) {
        e.write_byte(entry + 0x28u, 1);
        e.write_word(entry + 0x2Cu, e.read_word(shot + 0xF194u));
        e.write_word(entry + 0x30u, e.read_word(shot + 0xF190u));
    }
    if (reason != 6 && (e.read_word(shot + 0x180u) & 0x60u) && !geometry &&
        (!marked || e.read_word(record + 0x14u) == 4))
        replay.append_consistent_pairs(entry, hurt);

    // At 414C2B0D the distance is evaluated again, after replay and growth.
    // Reusing the earlier comparison would miss changes to the shot fields.
    Word state{};
    if (hurt)
        state = 1;
    else if (reason == 6)
        state = 5;
    else if (reason == 1) {
        const auto end = e.read_word(entry + 0x40u);
        state = end == e.read_word(entry + 0x3Cu) ? 5u : 4u;
    } else if ((reason & ~1u) == 2 && replay.beyond())
        state = 2;
    else
        state = 3;
    e.write_word(entry + 0x14u, state);
    if (reason == 1 && !e.read_byte(entry + 0x1Au)) {
        const auto owner = e.read_word(0x424B1C98u);
        const auto counter = owner + e.read_word(shot + 0x18u) * 0x44u + 0x34u;
        e.write_word(counter, e.read_word(counter) + 1u);
    }
    return ResolverHistoryResult{entry, reason, state};
}

} // namespace fc
