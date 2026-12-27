#include "fc/resolver_replay.hpp"
#include "fc/resolver_preparation.hpp"
#include "fc/resolver_trace.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace fc {
namespace {

using Word = std::uint32_t;
using Vec = std::array<float, 3>;
using Matrix = ResolverClientMatrix;
using Bytes = std::span<std::byte>;

// 413F8AB0 saves a different layout from the pending shot. In particular
// the absolute and network positions occupy distinct fields.
struct SavedPlayer {
    Vec origin, network, velocity, minimum, maximum, angles;
    Word flags, scalar;
    std::array<std::byte, 0x1800> matrices;
};

static_assert(offsetof(SavedPlayer, matrices) == 0x50);

// 41573520 uses double sin/cos with a binary32 angle and rounds the
// return before multiplication. The product order differs from 1086AA60.
Matrix row_rotation(Vec degrees) {
    const auto trig = [](float angle) {
        const double r = angle * std::bit_cast<float>(0x3C8EFA35u);
        return std::array{static_cast<float>(std::sin(r)), static_cast<float>(std::cos(r))};
    };
    const auto [sy, cy] = trig(degrees[1]);
    const auto [sp, cp] = trig(degrees[0]);
    const auto [sr, cr] = trig(degrees[2]);
    return {{{cp * cy, (cy * sr) * sp - cr * sy, (cr * cy) * sp + sy * sr, 0},
             {cp * sy, (sy * sr) * sp + cr * cy, (cr * sy) * sp - cy * sr, 0},
             {-sp, cp * sr, cp * cr, 0}}};
}

Word row_category(Word group) {
    constexpr std::array<Word, 8> groups{0, 2, 1, 4, 4, 6, 6, 3}; // 42079F64
    return group - 1 < groups.size() ? groups[group - 1] : 5u;
}

class PlayerReplay final : public ResolverHistoryEffects {
    ResolverReplayStorage& storage;
    Word entity;
    Word snapshot{};
    SavedPlayer saved{};
    Word saved_size{};
    bool captured{};

    Bytes tail(Word address) const {
        for (const auto& region : storage.regions) {
            if (address < region.address)
                continue;
            const auto offset = address - region.address;
            if (offset < region.bytes.size())
                return region.bytes.subspan(offset);
        }
        throw std::out_of_range("unmapped resolver replay address");
    }

    Bytes bytes(Word address, std::size_t count) const {
        if (!count)
            return {};
        const auto region = tail(address);
        if (count > region.size() || count - 1 > 0xFFFFFFFFu - address)
            throw std::out_of_range("short resolver replay region");
        return region.first(count);
    }

    template <class T> T get(Word address) const {
        T value;
        std::memcpy(&value, bytes(address, sizeof(T)).data(), sizeof(T));
        return value;
    }

    template <class T> void put(Word address, const T& value) {
        std::memcpy(bytes(address, sizeof(T)).data(), &value, sizeof(T));
    }

    Word read_word(Word a) override { return get<Word>(a); }

    std::uint8_t read_byte(Word a) override { return get<std::uint8_t>(a); }

    void write_word(Word a, Word v) override { put(a, v); }

    void write_byte(Word a, std::uint8_t v) override { put(a, v); }

    bool environment_matches() override { return storage.environment_matches; }

    Word integer_virtual34(Word receiver) override {
        for (const auto& item : storage.integers)
            if (item.receiver == receiver)
                return item.value;
        throw std::out_of_range("missing replay virtual +34 result");
    }

    Word float_virtual30_return_bits(Word receiver) override {
        if (receiver != 0x2E18D9F8u || !storage.time_bits)
            throw std::out_of_range("missing replay time");
        return *storage.time_bits;
    }

    std::uint8_t gate_41b71c70() override {
        const auto owner = read_word(0x424F639Cu);
        if (read_byte(owner + (read_byte(owner + 0x296D6u) ? 0x296D5u : 0x296D4u)))
            return 1;
        // 41B6CF80 with its property offset already initialized.
        const auto cell = read_word(0x4223FE60u);
        const auto object = cell ? read_word(cell) : 0u;
        return object && read_byte(object + read_word(0x42502B6Cu));
    }

    Word field(Word offset_cell) { return entity + read_word(offset_cell); }

    Word collision() { return field(0x425006E8u); }

    Word matrix_size() {
        const auto count = read_word(entity + 0x2920u);
        if (count > 128)
            throw std::out_of_range("resolver replay exceeds one matrix bank");
        return count * 48u;
    }

    Word table() {
        // Networkable +28 at 101798A0 reads this+5C from entity+8.
        const auto index = read_word(entity + 0x64u);
        if (index >= 65u)
            throw std::out_of_range("resolver player index outside replay table");
        return 0x424B34F0u + index * 72u;
    }

    const ResolverReplayFeedback* replay_feedback() const override { return &storage.feedback; }

    void set_transform(Vec angles, Vec origin) {
        auto transform = resolver_client_angle_matrix_ordinary(angles);
        for (unsigned i = 0; i < 3; ++i)
            transform[i][3] = origin[i];
        put(entity + 0x444u, transform);
    }

    void save_replay_413f8ab0() override {
        const auto box = collision();
        // 101E7330 and 101E7340 first request a refresh at 101EB1C0.
        // For an unparented player the matrix uses the local angles before
        // the one-turn correction applied to the absolute copy.
        const auto flags = read_word(entity + 0xE8u);
        if (storage.absolute_queries_enabled && (flags & 0x800u)) {
            write_word(entity + 0xE8u, flags & ~0x800u);
            const auto origin = get<Vec>(entity + 0xACu);
            auto angles = get<Vec>(entity + 0xD0u);
            set_transform(angles, origin);
            put(entity + 0xA0u, origin);
            for (float& angle : angles) {
                if (angle > 180)
                    angle -= 360;
                else if (angle < -180)
                    angle += 360;
            }
            put(entity + 0xC4u, angles);
        }
        saved.origin = get<Vec>(entity + 0xA0u);
        saved.network = get<Vec>(field(0x424F4B24u));
        saved.angles = get<Vec>(entity + 0xC4u);
        saved.minimum = get<Vec>(box + 8);
        saved.maximum = get<Vec>(box + 0x14u);
        saved.flags = read_word(field(0x424F6398u));
        saved.scalar = read_word(field(0x425008C0u));
        saved.velocity = get<Vec>(field(0x424B0010u));
        saved_size = matrix_size();
        const auto matrices = bytes(read_word(entity + 0x2914u), saved_size);
        std::copy(matrices.begin(), matrices.end(), saved.matrices.begin());
        captured = true;
    }

    void copy_replay_snapshot(Word dest, Word source) override {
        const auto from = bytes(source, 0xF0C0u);
        std::copy(from.begin(), from.end(), bytes(dest, 0xF0C0u).begin());
    }

    // 414B53F0 always rebuilds from primary banks, including for a shot
    // whose +184 marker suppresses the later 413F3AC0 call.
    void correct_replay_record_414b53f0(Word source, Word record, float time,
                                        bool use_entry_height) override {
        ResolverMatrixModel model{};
        ResolverCorrectionBones bones{};
        std::array<Word, 128> masks{};
        const auto wrapper = read_word(field(0x424F4AE8u));
        const auto studio = wrapper ? read_word(wrapper) : 0;
        if (studio) {
            model.model.studio = tail(studio);
            const auto cache = table() - 0x28u;
            bones.active = read_byte(cache) != 0;
            if (bones.active) {
                bones.head = get<std::int32_t>(cache + 4);
                if (bones.head >= 0) {
                    bones.ankles = get<decltype(bones.ankles)>(cache + 0xC);
                    bones.weighted = get<decltype(bones.weighted)>(cache + 0x18);
                    const auto n = std::min(128u, read_word(studio + 0x9C));
                    if (const auto array = read_word(wrapper + 0x30); array && n) {
                        const auto flags = bytes(array, 4u * n);
                        std::memcpy(masks.data(), flags.data(), flags.size());
                        model.flags = std::span(masks).first(n);
                    }
                }
            }
        }
        correct_resolver_shot_record_ordinary(bytes(source, 0xF0C0u), bytes(record, 0x98u), time,
                                              use_entry_height, model, bones);
    }

    void fields(Word scalar, Word flags, Vec network, Vec velocity) {
        write_word(field(0x425008C0u), scalar);
        write_word(field(0x424F6398u), flags);
        put(field(0x424F4B24u), network);
        put(field(0x424B0010u), velocity);
    }

    void dirty(Word owner, Word mask) {
        if (owner && read_word(owner + 0x64u))
            write_word(owner + 0xE8u, read_word(owner + 0xE8u) | mask);
    }

    // Wrappers 41B73790 / 41B739D0 resolve to client 101EA950 / 101EA790.
    // Ordinary unparented player. Local coordinates follow the absolute ones
    // only when the corresponding setter detects a changed component.
    void position(Vec angles, Vec origin) {
        const auto previous = get<Vec>(entity + 0xA0u);
        if (get<Vec>(entity + 0xC4u) != angles) {
            const auto box = entity + 0x320u;
            if (resolver_angle_changes_bounds_ordinary(get<std::uint16_t>(box + 0x20),
                                                       read_byte(box + 0x22), read_byte(box + 0x2A)))
                dirty(read_word(box + 4), 0xC000u);
            write_word(entity + 0xE8u, read_word(entity + 0xE8u) & ~0x800u);
            put(entity + 0xC4u, angles);
            set_transform(angles, previous);
            put(entity + 0xD0u, angles);
        }
        if (previous != origin) {
            if (read_word(entity + 0x64u)) {
                const auto owner = read_word(entity + 0x324u);
                if (owner)
                    write_word(owner + 0xE8u, read_word(owner + 0xE8u) | 0x8000u);
            }
            write_word(entity + 0xE8u, read_word(entity + 0xE8u) & ~0x800u);
            put(entity + 0xA0u, origin);
            for (Word i = 0; i < 3; ++i)
                put(entity + 0x450u + 16u * i, origin[i]);
            put(entity + 0xACu, origin);
        }
    }

    void bounds(Vec minimum, Vec maximum) {
        const auto box = collision();
        const auto owner = read_word(box + 4);
        const auto height = owner ? read_word(owner + read_word(0x425008D0u)) : 0;
        const auto stamp = owner ? read_word(owner + read_word(0x42500658u)) : 0;
        // Client 1028CC90. Its owner notification at 10432580 writes the
        // two temporary fields restored by both callers below. No separate
        // callback is required between those writes and the immediate undo.
        const bool lower_changed = minimum != get<Vec>(box + 8);
        const bool upper_changed = maximum != get<Vec>(box + 0x14u);
        if (lower_changed || upper_changed) {
            if (lower_changed)
                put(box + 8, minimum);
            if (upper_changed)
                put(box + 0x14u, maximum);
            put(box + 0x24u, resolver_bounds_radius_ordinary(minimum, maximum));
            dirty(owner, 0xC000u);
        }
        if (owner) {
            write_word(owner + read_word(0x425008D0u), height);
            write_word(owner + read_word(0x42500658u), stamp);
        }
    }

    void begin_replay_413fa900(Word source, const ShotPairApplyInput& a) override {
        if (a.expected_entity != entity || a.trailing_one != 1)
            throw std::invalid_argument("unsupported resolver replay call");
        snapshot = source;
        fields(read_word(snapshot + 0x94u), read_word(snapshot + 0x80u), get<Vec>(snapshot),
               get<Vec>(snapshot + 0x18u));
    }

    void apply_replay_angles(Word, ShotPairBits3 angles) override {
        position(std::bit_cast<Vec>(angles), get<Vec>(snapshot));
        bounds(get<Vec>(snapshot + 0x24u), get<Vec>(snapshot + 0x30u));
        write_word(field(0x42501CACu), read_word(read_word(0x42241C50u)));
        write_word(field(0x424F4AA8u) + 8, 0xFFF00u);
        write_word(field(0x424F4AA8u) + 4, 0xFFF00u);
    }

    void prepare_replay_history_413f3ac0(Word source) override {
        const auto receiver = read_word(0x42508430u);
        if (receiver && integer_virtual34(receiver))
            return;
        if (read_word(source + 0xB4u) == 0x7FFFFFFFu)
            return;
        if (!storage.preparation)
            throw std::invalid_argument("missing resolver preparation for replacement entry");
        auto inputs = *storage.preparation;
        inputs.suppressed = false;
        inputs.actor_time.reset();
        inputs.actor.flags = read_word(field(0x424F6398u));
        if (inputs.context) {
            const auto slot = read_word(0x424B1C98u) + read_word(source + 0x3C) * 0x44u;
            if (read_byte(slot + 8))
                inputs.context->index_override = read_byte(slot + 9) != 0;
        }
        prepare_resolver_entry_ordinary(bytes(source, 0xF0C0u), inputs);
    }

    // Initialized 413F77E0, including the FSTP32 narrowing at 413FC5C0.
    float scale(Word studio) {
        if (read_word(field(0x42501CA8u)) && read_word(studio + 0x9Cu) != 1)
            return 1.0f;
        auto value = read_word(field(0x42501CB0u));
        if ((value & 0x7FFFFFFFu) > 0x7F800000u)
            value |= 0x00400000u;
        return std::bit_cast<float>(value);
    }

    Word header(Word slot) {
        const auto wrapper = read_word(slot);
        return wrapper ? read_word(wrapper) : 0;
    }

    void finish_replay(Word, ResolverReplayMatrixCopy copy) override {
        if (copy.bytes != matrix_size())
            throw std::invalid_argument("inconsistent replay matrix count");
        const auto src = bytes(copy.source, copy.bytes);
        const auto dst = bytes(copy.destination, copy.bytes);
        std::copy(src.begin(), src.end(), dst.begin());

        const auto studio = header(field(0x424F4AE8u));
        if (!studio)
            return;
        const auto rows = table();
        const auto index = get<std::int32_t>(field(0x424F4ABCu));
        if (get<std::int32_t>(studio + 0xACu) < index)
            return;
        const auto set = studio + read_word(studio + 0xB0u) + static_cast<Word>(index) * 12u;
        if (get<std::int32_t>(set + 4) <= 0)
            return;
        const float factor = scale(studio);
        const auto begin = read_word(rows), end = read_word(rows + 4);
        if (end < begin || (end - begin) % 64u)
            throw std::invalid_argument("invalid resolver transform rows");
        if (begin != end) {
            const auto origin = get<Vec>(snapshot);
            for (Word row = begin; row != end; row += 64u) {
                const auto bone = read_word(read_word(row + 0x30u));
                if (bone >= copy.bytes / 48u)
                    throw std::out_of_range("transform outside replay bank");
                const auto target = copy.destination + bone * 48u;
                put(target, compose_resolver_row_ordinary(get<Matrix>(target), get<Matrix>(row), origin,
                                                          factor));
            }
        }
        write_byte(rows + 0xCu, 1);
    }

    // 414F4720 processes the 40h-byte rows in storage order. Category zero
    // waits for a strictly closer category 1/2. Once another category wins,
    // only its contiguous run can shorten that category's fraction.
    ShotPairTraceResult trace_rows(const ShotPairTraceRequest& request, Word rows, Word set,
                                   Word studio) {
        const auto factor = scale(studio);
        const auto origin = get<Vec>(field(0x424F4B24u));
        const auto matrices = read_word(field(0x424F4AA8u));
        const bool prepared = read_byte(rows + 0xCu) != 0;
        const auto start = std::bit_cast<Vec>(request.ray.start);
        const auto delta = std::bit_cast<Vec>(request.ray.delta);
        auto ray = request.ray;
        if (factor > 1.0f + 0x1p-23f || factor < 1.0f - 0x1p-23f) {
            const auto inverse = 1.0f / factor;
            Vec scaled, direction;
            for (unsigned i = 0; i < 3; ++i) {
                scaled[i] = (start[i] - origin[i]) * inverse + origin[i];
                direction[i] = delta[i] * inverse;
            }
            ray.start = std::bit_cast<ShotPairBits3>(scaled);
            ray.delta = std::bit_cast<ShotPairBits3>(direction);
        }

        struct Category {
            float fraction{1.0f};
            Word index{};
        };

        std::array<Category, 7> hits{};
        Word selected = 7;
        bool first = false;
        const auto begin = read_word(rows), end = read_word(rows + 4);
        if (end < begin || (end - begin) % 64u)
            throw std::invalid_argument("invalid resolver trace rows");
        for (auto row = begin; row != end; row += 64u) {
            const auto category = read_word(row + 0x38u);
            if (selected != 7 && selected != category)
                break;
            if (first && category >= 3)
                break;
            if (category >= hits.size())
                throw std::out_of_range("invalid replay category");
            const auto box = read_word(row + 0x30u);
            const auto bone = read_word(box);
            if (bone >= read_word(entity + 0x2920u))
                throw std::out_of_range("resolver trace bone outside bank");
            auto matrix = get<Matrix>(matrices + bone * 48u);
            if (!prepared)
                matrix = compose_resolver_row_ordinary(matrix, get<Matrix>(row), origin, factor);
            auto& current = hits[category];
            const auto fraction =
                clip_resolver_hitbox_ordinary(ray, matrix, bytes(box, 0x34u), current.fraction);
            if (!fraction)
                continue;
            current = {*fraction, read_word(row + 0x34u)};
            if (!category)
                first = true;
            else if (!first || category > 2 || !(current.fraction >= hits[0].fraction))
                selected = category;
        }
        // A miss bypasses 414F38C0 and leaves 102093EA's initialized endpoint
        // intact. Adding the zero offset changes a negative-zero start.
        // A hit reconstructs the endpoint with the original unscaled ray.
        // Metadata comes from set[index], not the geometry pointer at row+30.
        if (selected == 7 && first)
            selected = 0;
        const bool found = selected != 7;
        const auto fraction = found ? hits[selected].fraction : 1.0f;
        Vec endpoint;
        for (unsigned i = 0; i < 3; ++i)
            endpoint[i] = found ? delta[i] * fraction + start[i] : delta[i] + (start[i] + 0.0f);
        Word group{};
        if (found) {
            const auto index = hits[selected].index;
            if (index >= read_word(set + 4))
                throw std::out_of_range("resolver hitbox metadata");
            group = read_word(set + read_word(set + 8) + index * 0x44u + 4);
        }
        return {std::bit_cast<ShotPairBits3>(endpoint), group, found ? entity : 0u};
    }

    ShotPairTraceResult trace(const ShotPairTraceRequest& request) override {
        const auto box = collision();
        const auto origin = get<Vec>(entity + 0xA0u);
        ResolverTraceModel model{};
        model.solid_type = read_byte(box + 0x22u);
        model.solid_flags = get<std::uint16_t>(box + 0x20u);
        if (model.solid_type == 5 && !(model.solid_flags & 1))
            return trace_resolver_player_ordinary(request, model);
        if (model.solid_type == 2 && !(model.solid_flags & 1))
            model.bounds = ResolverTraceBounds{origin, get<Vec>(box + 8), get<Vec>(box + 0x14u)};
        if (storage.route == ResolverReplayRoute::resolver_rows) {
            const auto rows = table();
            if (read_byte(rows - 0x28u)) {
                const auto studio = header(field(0x424F4AE8u));
                if (studio) {
                    const auto index = get<std::int32_t>(field(0x424F4ABCu));
                    if (get<std::int32_t>(studio + 0xACu) >= index) {
                        const auto set =
                            studio + read_word(studio + 0xB0u) + static_cast<Word>(index) * 12u;
                        if (read_word(set + 4))
                            return trace_rows(request, rows, set, studio);
                    }
                }
            }
            // False from 415A1F00 allows the engine's bounds test. A miss
            // from 414F4720 still returns true and never reaches this call.
            return trace_resolver_player_ordinary(request, model);
        }
        const auto studio = header(entity + 0x2950u);
        if (studio) {
            model.studio = tail(studio);
            model.matrices = bytes(read_word(entity + 0x2914u), matrix_size());
            model.hitbox_set = read_word(entity + 0x9FCu);
            model.scale = get<float>(entity + 0x274Cu);
            model.scale_mode = read_word(entity + 0x2750u);
            // 101D6AF2 uses the absolute position if all three render
            // coordinates are the FLT_MAX sentinel.
            constexpr auto marker = std::numeric_limits<float>::max();
            const auto render = get<Vec>(entity + 0x2970u);
            model.origin = render == Vec{marker, marker, marker} ? origin : render;
        }
        return trace_resolver_player_ordinary(request, model);
    }

    Word allocate(Word needed, Word alignment) {
        const auto padding = (0u - storage.free_begin) & (alignment - 1u);
        if (!storage.free_begin || storage.free_begin > storage.free_end ||
            padding > storage.free_end - storage.free_begin)
            throw std::out_of_range("no storage for resolver vector growth");
        const auto base = storage.free_begin + padding;
        if (needed > storage.free_end - base)
            throw std::out_of_range("short resolver vector arena");
        (void)bytes(base, needed);
        storage.free_begin = base + needed;
        return base;
    }

    // Only the append-at-end branch of 414BABE0 is reachable here. A
    // caller-owned monotonic range substitutes for the process allocator.
    void grow_insert_414babe0(Word descriptor, Word end, ShotPairBits2 pair) override {
        const auto old = read_word(descriptor);
        if (end < old || (end - old) % 8u)
            throw std::invalid_argument("invalid history vector");
        const auto size = (end - old) / 8u;
        const auto capacity = std::max(size + 1u, size + size / 2u);
        if (capacity >= 0x1FFFFFFCu)
            throw std::length_error("resolver history vector overflow");
        const bool large = capacity >= 0x200u;
        const auto needed = capacity * 8u + (large ? 0x23u : 0u);
        const auto base = allocate(needed, 1);
        const auto dest = large ? (base + 0x23u) & ~31u : base;
        if (large)
            write_word(dest - 4, base);
        put(dest + size * 8u, pair);
        const auto previous = bytes(old, size * 8u);
        std::copy(previous.begin(), previous.end(), bytes(dest, size * 8u).begin());
        write_word(descriptor, dest);
        write_word(descriptor + 4, dest + (size + 1u) * 8u);
        write_word(descriptor + 8, dest + capacity * 8u);
    }

public:
    PlayerReplay(ResolverReplayStorage& image, Word actor) : storage(image), entity(actor) {}

    void prepare_rows() {
        const auto rows = table();
        write_byte(rows - 0x28u, 0);
        const auto wrapper = read_word(field(0x424F4AE8u));
        const auto studio = wrapper ? read_word(wrapper) : 0;
        if (!studio)
            return;
        // 413529BD..41352D0B initializes the correction fields in the
        // same record. A subsequent 414B53F0 consumes this cached state.
        ResolverMatrixModel model{};
        model.model.studio = tail(studio);
        std::array<std::int32_t, 128> parents{};
        if (get<std::int32_t>(wrapper + 0x50) > 0) {
            const auto count = read_word(studio + 0x9C);
            if (count > parents.size())
                throw std::out_of_range("invalid replay hierarchy");
            const auto src = bytes(read_word(wrapper + 0x44), count * 4u);
            if (count)
                std::memcpy(parents.data(), src.data(), src.size());
            model.parents = std::span(parents).first(count);
        }
        const auto bones = resolver_correction_bones_ordinary(model);
        put(rows - 0x24, bones.head);
        put(rows - 0x20, bones.spine);
        put(rows - 0x1C, bones.ankles);
        put(rows - 0x10, bones.weighted);
        const auto index = get<std::int32_t>(field(0x424F4ABCu));
        if (index < 0 || get<std::int32_t>(studio + 0xACu) < index)
            throw std::out_of_range("invalid replay hitbox set");
        const auto set = studio + read_word(studio + 0xB0u) + static_cast<Word>(index) * 12u;
        const auto count = static_cast<Word>(std::max(0, get<std::int32_t>(set + 4)));
        auto base = read_word(rows);
        const auto limit = read_word(rows + 8);
        write_word(rows + 4, base);
        if (limit < base || (limit - base) % 64u || count > 0x3FFFFFFu)
            throw std::out_of_range("invalid replay row capacity");
        auto capacity = (limit - base) / 64u;
        if (capacity < count) {
            // Same final capacity as repeated append at 414F3B40.
            while (capacity < count)
                capacity = std::min(0x3FFFFFFu, std::max(capacity + 1u, capacity + capacity / 2u));
            base = allocate(capacity * 64u, capacity >= 64 ? 32u : 16u);
            write_word(rows, base);
            write_word(rows + 8, base + capacity * 64u);
        }
        // 414F3EC0 orders by signed category then original hitbox index.
        // Emit each category in that order directly. The unused +3C
        // padding word is never consulted by the replay.
        const auto first = count ? set + read_word(set + 8) : 0u;
        auto end = base;
        for (Word group = 0; group < 7; ++group) {
            for (Word i = 0; i < count; ++i) {
                const auto hitbox = first + i * 0x44u;
                if (row_category(read_word(hitbox + 4)) != group)
                    continue;
                put(end, row_rotation(get<Vec>(hitbox + 0x24u)));
                write_word(end + 0x30u, hitbox);
                write_word(end + 0x34u, i);
                write_word(end + 0x38u, group);
                end += 64u;
            }
        }
        write_word(rows + 4, end);
        write_byte(rows - 0x28u, 1);
    }

    // 413F4D70. The marker is cleared first. The counter and mask writes
    // survive. The matrix destination and byte count are fetched again.
    void restore() {
        write_byte(table() + 0xCu, 0);
        fields(saved.scalar, saved.flags, saved.network, saved.velocity);
        position(saved.angles, saved.origin);
        bounds(saved.minimum, saved.maximum);
        const auto size = matrix_size();
        if (!captured || size > saved_size)
            throw std::out_of_range("short saved resolver pose");
        const auto dest = bytes(read_word(entity + 0x2914u), size);
        std::copy_n(saved.matrices.begin(), size, dest.begin());
    }
};

} // namespace

void prepare_resolver_replay_rows_ordinary(ShotPairEntity entity, ResolverReplayStorage& storage) {
    PlayerReplay(storage, entity).prepare_rows();
}

bool resolver_angle_changes_bounds_ordinary(std::uint16_t flags, std::uint8_t type, std::uint8_t mode) {
    if (flags & 0x100u)
        return true;
    switch (mode) {
        case 0:
        case 1:
        case 6:
            return !(flags & 0x40u) && type != 0 && type != 2;
        case 3:
        case 5:
        case 7:
            return false;
        default:
            return true;
    }
}

float resolver_bounds_radius_ordinary(Vec minimum, Vec maximum) {
    const auto x = maximum[0] - minimum[0];
    const auto y = maximum[1] - minimum[1];
    const auto z = maximum[2] - minimum[2];
    return std::sqrt((x * x + y * y) + z * z) * 0.5f;
}

ShotPairTraceResult trace_resolver_replay_ordinary(const ShotPairTraceRequest& request,
                                                   ResolverReplayStorage& storage) {
    if (request.ray.is_ray != 1 || request.ray.transform_token ||
        request.ray.extents != ShotPairBits3{} || request.ray.start_offset != ShotPairBits3{} ||
        request.mask != 0x4600400Bu || !request.expected_entity)
        throw std::invalid_argument("unsupported resolver replay request");
    PlayerReplay replay(storage, request.expected_entity);
    ResolverHistoryEffects& effects = replay;
    return effects.trace(request);
}

std::optional<ResolverHistoryResult> update_resolver_replay_ordinary(const ResolverHistoryInput& input,
                                                                     ResolverReplayStorage& storage) {
    PlayerReplay replay(storage, input.entity);
    const auto result = update_resolver_history_ordinary(input, replay);
    if (result)
        replay.restore();
    return result;
}

} // namespace fc
