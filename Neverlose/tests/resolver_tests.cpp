#include "fc/resolver.hpp"
#include "fc/resolver_history.hpp"
#include "fc/target_feedback_collection.hpp"
#include "resolver_sample_fixture.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

namespace {
using Bytes = std::vector<std::byte>;
using Image = std::span<std::byte>;
using View = std::span<const std::byte>;
constexpr std::array<U, 5> banks{0x1570, 0x2D70, 0x4570, 0x5D70, 0x7570};
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();

void store(Image image, U offset, U value) {
    std::memcpy(image.data() + offset, &value, 4);
}

U word(View image, U offset) {
    U result;
    std::memcpy(&result, image.data() + offset, 4);
    return result;
}

// Both reader wrappers see the same entry and target context as the
// sample producer. The second index locates a distinct 10940h-byte slot.
struct Joined : Case {
    fc::ResolverReadInputs read_in{object, 3, 5, true, 0x100000};
    static constexpr U slot = 0x200000 + 5 * 0x10940;
    static constexpr U table = 0x300000;

    Joined() {
        put(0x424F45B0 + 3 * 4, context);
        put(context + 0xB0, 1);
        put(clock_cell, bits(17));
        put(0x424B004C, 0x200000);
        put(slot + 4, table);
        put(slot + 8, 8);
        put(slot + 0xC, 11);
        put(slot + 0x10, 1);
        put(table + 3 * 4, entry);
        put(0x424F4B18, 123);
    }

    void import_image(U address, View image) {
        for (const auto b : image)
            bytes[address++] = std::to_integer<std::uint8_t>(b);
    }

    void export_to(U address, Image image) {
        for (auto& b : image)
            b = static_cast<std::byte>(read_byte(address++));
    }

    std::uint8_t gate_41b71c70() override { return 0; }

    U context_41343b20(U target) override { return fc::resolver_context_ordinary(target, *this); }

    std::uint8_t predicate_413353e0(U token, U) override {
        return fc::resolver_time_gate_ordinary(token, *this);
    }

    std::optional<fc::ResolverChoice> resolve() {
        return fc::read_resolver_choice_ordinary(read_in, *this);
    }
};

void admission() {
    Joined c;
    c.put(context + 0x1070, 80);
    c.put(context + 0x1074, 120);
    check(!fc::take_resolver_record_ordinary(65, true, c) &&
              !fc::take_resolver_record_ordinary(3, true, c) && c.writes.empty(),
          "pending flag");
    c.bytes[context + 0x3F] = 1;
    check(!fc::take_resolver_record_ordinary(3, false, c) && !c.read_byte(context + 0x3F) &&
              c.read_word(context + 0x1074) == 80,
          "flush inactive target");
    c.put(context + 0xB0, 0);
    c.bytes[context + 0x3F] = 1;
    c.writes.clear();
    check(!fc::take_resolver_record_ordinary(3, true, c) && c.writes.size() == 1, "empty ring");
    for (float stamp : {12.0f, 22.0f, nan_value}) {
        c.put(context + 0xF64, bits(stamp));
        check(!fc::resolver_time_gate_ordinary(context, c), "cooldown includes equality and unordered");
    }
    c.put(context + 0xF64, bits(23));
    check(fc::resolver_time_gate_ordinary(context, c), "absolute time difference");
}

void joined() {
    Joined c;
    c.bytes[context + 0x3F] = 1;
    c.put(context + 0xA4, 0x310000);
    c.put(context + 0xA8, 8);
    c.put(context + 0xAC, 15);
    c.put(context + 0x24, bits(4));
    c.put(0x310000 + 7 * 4, current);
    const auto ref = fc::take_resolver_record_ordinary(3, true, c);
    check(ref && ref->owner == context && ref->current == current &&
              !fc::take_resolver_record_ordinary(3, true, c),
          "consume pending record once");
    Bytes owner(0x8D70), record(0x400), published(0xF0C0);
    c.export_to(ref->owner, Image(owner).first(0x1100));
    c.export_to(ref->current, record);
    fc::ResolverPoseInputs poses{};
    poses.record_yaw = 0;
    poses.third_pass = true;
    record[0x9D] = std::byte{1};
    store(record, 0xA8, bits(-37));
    store(owner, 0x1054, 17);
    const auto passes = fc::begin_resolver_record_ordinary(owner, record, true, true);
    check(word(owner, 0x34) == bits(4), "owner maximum");
    check(record[0x9D] == std::byte{} && passes.count == 4 && passes.order[0].mode == 2 &&
              passes.order[1].mode == 1 && passes.order[2].mode == 3 && passes.order[3].mode == 0,
          "reset and mode order");
    check(passes.order[2].state80[4] == 17 && passes.order[2].seed == -37.0f &&
              word(record, 0xAC) == bits(-37),
          "third pass borrows state on transition");
    const float yaws[]{0, -90, 90, 180};
    const float ids[]{1, 3, 2, 4};
    for (U i = 0; i < 4; ++i) {
        poses.snapshots[i].yaw = yaws[i];
        poses.snapshots[i].pose[0] = bits(ids[i]);
    }
    const auto plan = fc::pack_resolver_poses(poses, owner, context, record, current);
    check(plan.swapped && !plan.third_marker, "ordered sides");
    c.import_image(context, owner);
    c.import_image(current, record);
    c.input.poses = fc::resolver_sample_poses(poses, plan);
    check(c.run() == 1u && c.trials.size() == 6, "sample to pose");
    c.export_to(current, record);
    c.export_to(context, owner);
    // Stand in for the matrix builder by tagging the first cell with the
    // yaw actually packed in each job, including the swapped side jobs.
    constexpr U jobs[]{0x1080, 0x1278, 0x117C};
    for (U job : jobs)
        store(owner, word(owner, job) - context, word(owner, job + 0x14));
    fc::ResolverEntryInputs input{3, 1, true, 0, 100, 1.0f / 64};
    fc::initialize_resolver_entry_ordinary(published);
    fc::publish_resolver_entry_ordinary(input, owner, record, {}, published);
    check(word(published, 0xB0) == 0x24 && word(published, 0x90) == 1, "sample to entry");
    check(word(published, 0x74) == bits(90) && word(published, 0x78) == bits(-90) &&
              word(published, 0x30C0) == bits(90) && word(published, 0x18C0) == bits(-90),
          "bank order");
    c.import_image(entry, published);
    auto choice = c.resolve();
    check(choice && choice->side == 1 && !choice->compact, "reason one selection");
    check(c.read_word(entry + 0x58) == 1 && c.read_word(entry + 0x4C) == 123,
          "reader reason and stamp");
    Bytes out(48);
    check(fc::apply_resolver_choice_ordinary(*choice, owner, {}, {}, {}, out) == 1u &&
              word(out, 0) == bits(90),
          "reader to applied matrix");

    // Same stamp retains the cached selection, a fresh one reads +90.
    c.put(entry + 0x90, 2);
    check(c.resolve().value().side == 1, "cache miss with unchanged stamp");
    c.put(0x424F4B18, 124);
    check(c.resolve().value().side == 2, "stale side after change");
    c.put(entry + 0x90, 0);
    c.put(0x424F4B18, 125);
    check(!c.resolve().value().side && c.read_word(entry + 0x58) == 1, "winner zero");
    // Clear just the marker, retain +90 and rotate the record heading.
    record[0x9D] = std::byte{};
    store(record, 0x2C, bits(180));
    fc::publish_resolver_entry_ordinary(input, owner, record, {}, published);
    check(word(published, 0x90) == 1 && word(published, 0xB0) == 0x20, "conditional field retained");
    c.import_image(entry, published);
    choice = c.resolve();
    check(choice && choice->side == 2 && c.read_word(entry + 0x58) == 3, "opposite history");
    check(fc::apply_resolver_choice_ordinary(*choice, owner, {}, {}, {}, out) == 2u &&
              word(out, 0) == bits(-90),
          "opposite applied");
}

// Exercise the same sequence token across initialization, replay, the
// existing collector and the following decision. Only the negative-yaw
// fixture returns a matching entity from the external trace.
struct ReplayCase final : Joined, fc::ResolverHistoryEffects, fc::TargetFeedbackCollectionEffects {
    static constexpr U shot = 0x400000, row = 0x420000, owner = 0x430000, feedback = owner + 3 * 68;
    U replay_yaw{}, traces{};

    ReplayCase() {
        put(0x424B1C98, owner);
        put(feedback + 0x20, 0x440000);
        put(feedback + 0x2C, 0);
        put(feedback + 0x30, 1);
        put(0x440000, 0x441000);
        put(0x441004, 0x442000);
        put(0x441008, 4);
        put(0x442000, row);
        const auto command = 0x424F7E98 + 77 * 0x98;
        put(command, 77);
        bytes[command + 0x11] = 0;
        put(context + 0xA0, 0x440000);
        put(0x42501CA4, 0);
        put(0x42241C4C, 0);
        put(0x42508430, 0);
        put(object + 0x2914, 0x450000);
        put(object + 0x2920, 1);
        put(clock_cell, bits(17));
        put(object + 0xE0, bits(10));
        put(object + 0xE4, 0);
        bytes[context + 0xF5C] = 1;
    }

    U read_word(U a) override { return Case::read_word(a); }

    std::uint8_t read_byte(U a) override { return Case::read_byte(a); }

    void write_word(U a, U v) override { Case::write_word(a, v); }

    void write_byte(U a, std::uint8_t v) override { Case::write_byte(a, v); }

    std::uint8_t gate_41b71c70() override { return 0; }

    U integer_virtual34(U) override { throw Failure{}; }

    U float_virtual30_return_bits(U) override { throw Failure{}; }

    bool environment_matches() override { return true; }

    void begin_replay_413fa900(U snapshot, const fc::ShotPairApplyInput&) override {
        check(snapshot == shot + 0xD0, "snapshot identity");
    }

    void apply_replay_angles(U, fc::ShotPairBits3 values) override { replay_yaw = values[1]; }

    void prepare_replay_history_413f3ac0(U) override {}

    void finish_replay(U, fc::ResolverReplayMatrixCopy copy) override {
        check(copy.bytes == 48 && read_word(copy.source) == replay_yaw, "prepared bank versus yaw");
    }

    fc::ShotPairTraceResult trace(const fc::ShotPairTraceRequest&) override {
        ++traces;
        return {{bits(10), 0, 0}, 0, replay_yaw == bits(-90) ? object : 0u};
    }

    void grow_insert_414babe0(U descriptor, U, fc::ShotPairBits2 pair) override {
        put(0x460000, pair[0]);
        put(0x460004, pair[1]);
        put(descriptor, 0x460000);
        put(descriptor + 4, 0x460008);
        put(descriptor + 8, 0x460008);
    }

    U local_actor() override { return object; }

    U origin_offset() override { return 0xE0; }

    U owner_base() override { return owner; }

    U atan2_return_bits(double y, double x) override { return Case::atan2_return_bits(y, x); }

    U fmod_return_bits(double x, double y) override { return Case::fmod_return_bits(x, y); }

    std::uint16_t classify_float_bits(U value) override { return Case::classify_float_bits(value); }

    void grow_pointer_vector_412f0f50(V& v, U, U& token) override {
        check(token == row, "collector must retain row");
        put(0x470000, token);
        v = {0x470000, 0x470004, 0x470004};
    }

    void collect_414c3840(U s, V& v, U e, U optional) override {
        fc::collect_target_feedback_ordinary(s, v, e, optional, *this);
    }

    void release_41da7be5(U, U) override {}
};

void feedback() {
    ReplayCase c;
    Bytes published(0xF0C0, std::byte{0x7B}), pending(0xF1A0, std::byte{0xBD}),
        row(0x48, std::byte{0xBD});
    fc::initialize_resolver_entry_ordinary(published);
    check(word(published, 0x4C) == 0 && word(published, 0x58) == 0x7B7B7B7B &&
              word(published, 0x90) == 0 && word(published, 0xB4) == 0xFFFFFFFF,
          "constructor holes");
    store(published, 0x68, bits(360));
    store(published, 0x60, bits(-340));
    store(published, 0x18, bits(2));
    store(published, 0x80, 1);
    store(published, 0xB0, 0x24);
    store(published, 0x90, 1);
    store(published, 0x70, 0);
    store(published, 0x74, bits(90));
    store(published, 0x78, bits(-90));
    store(published, 0x78C0, 0);
    store(published, 0xA8C0, bits(90));
    store(published, 0x90C0, bits(-90));
    fc::CandidateResultRecord candidate{};
    auto image = std::as_writable_bytes(std::span(candidate));
    store(image, 0x7C, bits(10));
    store(image, 0x84, bits(-2));
    store(image, 0x8C, 25);
    store(image, 0xDC, 1);
    store(image, 0xE4, 1);
    candidate[0x95] = 0xEA;
    fc::capture_resolver_shot_ordinary({3, 77, 100, {10, 0}, {1, 0, 0}, {10, 0, 0}}, candidate,
                                       published, pending, row);
    check(word(pending, 0x1C) == 77 && word(pending, 0x20) == 77 && word(pending, 0x24) == 100 &&
              word(pending, 0x2C) == 0 && pending[0x94] == std::byte{} &&
              pending[0x95] == std::byte{} && word(pending, 0xF190) == 0 &&
              word(pending, 0xF194) == 0 && word(pending, 0xF198) == 0xBDBD0000u,
          "fresh shot clears only the replay state");
    check(word(pending, 0) == bits(1) && word(pending, 0xC) == bits(10) && word(pending, 0xA4) == 25 &&
              word(pending, 0xB4) == bits(10) && word(pending, 0xBC) == bits(-2),
          "replay endpoints and candidate fields");
    check(word(pending, 0xC0) == 1 && word(pending, 0xC4) == 0 && word(pending, 0xC8) == 1 &&
              pending[0xCC] == std::byte{0xEA} && word(pending, 0x184) == 0x7FFFFFFF,
          "shot fields");
    check(word(row, 0x20) == 0 && word(row, 0x24) == bits(20) && word(row, 0x18) == 0x01010000 &&
              word(row, 0xC) == 1 && word(row, 0x10) == 0 && word(row, 0x14) == 0,
          "row fields");
    c.import_image(entry, published);
    c.import_image(c.shot, pending);
    c.import_image(c.row, row);
    const fc::ShotPairBits3 impact{bits(10), 0, 0};
    const auto result =
        fc::update_resolver_history_ordinary({c.shot, object, context, std::span(&impact, 1), true}, c);
    check(result && result->entry == c.row && result->state == 1 && c.traces == 6, "replay");
    check(c.read_word(context + 0xF64) == bits(17) && c.read_word(c.row + 0x2C) == 2,
          "changed winner timestamp");
    const auto next = c.resolve();
    check(next && next->side == 2 && c.read_word(entry + 0x58) == 6, "replay to collector to choice");
}

void decisions() {
    Joined c;
    c.put(entry + 0xB0, 0x60);
    // These are independent snapshots. They include table combinations
    // which the steady producer cannot create in a single pass.
    for (U mask = 0; mask < 16; ++mask) {
        c.bytes[context + 0xF5C] = mask & 1;
        c.bytes[context + 0xF5D] = mask & 2;
        c.bytes[context + 0xF5E] = mask & 4;
        c.bytes[profile + 0x5EE] = 2;
        c.bytes[profile + 0x5ED] = mask & 8;
        for (U side : {0u, 1u, 2u, 3u, 4u, 0xFFFFFFFFu}) {
            for (U compact : {0u, 1u, 2u}) {
                c.put(entry + 0x4C, 123);
                c.put(entry + 0x54, 123);
                c.put(entry + 0x8C, side);
                c.put(entry + 0x50, compact);
                const auto choice = c.resolve().value();
                const U expected = (mask & 9) != 9 ? 0u : (side == 3 && !(mask & 4)) ? 2u : side;
                check(choice.side == expected && choice.compact == ((mask & 10) == 10 ? compact : 0),
                      "availability and profile");
            }
        }
    }
    c.put(Joined::slot + 0x10, 0);
    check(c.resolve().value().side == 0, "empty ring");
    c.put(Joined::slot + 0x10, 1);
    c.read_in.actor_active = false;
    check(c.resolve().value().compact == 0, "inactive actor");
    c.bytes[context + 0x3E] = 1;
    check(!c.resolve(), "owner gate");
    c.read_in.target = 65;
    check(!c.resolve(), "invalid target");
}

void apply() {
    Bytes owner(0x8D70), out(96);
    constexpr Vec src{4, 5, 6}, dst{3, 5, 9};
    constexpr U flags[]{0x40000, 0x800FF};
    for (U i = 0; i < 5; ++i) {
        for (U cell = 0; cell < 24; ++cell)
            store(owner, banks[i] + cell * 4, bits(static_cast<float>(100 * i + cell)));
    }
    for (U side : {1u, 2u, 3u, 0u, 4u, 0xFFFFFFFFu}) {
        for (U compact : {0u, 1u, 2u}) {
            const fc::ResolverChoice choice{side, compact};
            const U expected = compact == 1 ? 4 : side < 4 ? side : 0;
            check(fc::apply_resolver_choice_ordinary(choice, owner, dst, src, flags, out) == expected,
                  "copy selection");
            for (U cell = 0; cell < 24; ++cell) {
                const float change = cell == 3 ? -1.0f : cell == 11 ? 3.0f : 0.0f;
                check(word(out, cell * 4) == bits(static_cast<float>(100 * expected + cell) + change),
                      "matrix translation or rotation");
            }
            check(word(owner, 0xF54) == side && word(owner, 0xF58) == compact, "raw decision cache");
            store(out, 0, 0xBAD);
            check(!fc::apply_resolver_choice_ordinary(choice, owner, dst, {}, {}, out) &&
                      word(out, 0) == 0xBAD,
                  "cache should skip copy");
        }
    }
    check(!fc::apply_resolver_choice_ordinary({0xFFFFFFFFu, 2}, owner, {nan_value, 5, 9}, {}, {}, out),
          "unordered coordinate compares equal");
    bool failed = false;
    try {
        (void)fc::apply_resolver_choice_ordinary({1, 0}, owner, dst, src, {}, out);
    } catch (const std::out_of_range&) {
        failed = true;
    }
    check(failed && word(owner, 0xF54) == 1 && word(out, 0) == bits(100), "cache before flags read");
}

// The last profile read is separate from the two cache-wrapper reads.
// Keep both wrappers enabled through their hits, then vary the final byte.
void post_reader_controls() {
    struct Observed final : Joined {
        U profiles{};
        std::uint8_t final_enable{};
        std::vector<U> fields;

        U read_word(U address) override {
            if (address == 0x424F639C && ++profiles == 3)
                bytes[profile + 0x5ED] = final_enable;
            return Joined::read_word(address);
        }

        std::uint8_t read_byte(U address) override {
            if (profiles == 3)
                fields.push_back(address);
            return Joined::read_byte(address);
        }
    } c;

    c.put(entry + 0xB0, 0x60);
    c.put(entry + 0x4C, 123);
    c.put(entry + 0x54, 123);
    c.bytes[profile + 0x5EE] = 2;
    constexpr U words[]{0, 1, 2, 3, 4, 0x103, 0x80000000u, 0xFFFFFFFFu};
    for (U mask = 0; mask < 16; ++mask) {
        c.bytes[context + 0xF5C] = mask & 1;
        c.bytes[context + 0xF5D] = mask & 2;
        c.bytes[context + 0xF5E] = mask & 4;
        c.final_enable = (mask & 8) ? 0xFF : 0;
        std::vector<U> order{profile + 0x5EE, context + 0xF5D, profile + 0x5ED, context + 0xF5C};
        if (mask & 1)
            order.push_back(context + 0xF5E);
        for (const U side : words)
            for (const U option : words) {
                c.profiles = 0;
                c.fields.clear();
                c.bytes[profile + 0x5ED] = 1;
                c.put(entry + 0x8C, side);
                c.put(entry + 0x50, option);
                const auto result = c.resolve().value();
                const auto expected_side = (mask & 9) != 9              ? 0u
                                           : (side == 3 && !(mask & 4)) ? 2u
                                                                        : side;
                check(c.profiles == 3 && c.fields == order,
                      "post-reader profile and context read order");
                check(result.side == expected_side &&
                          result.compact == ((mask & 10) == 10 ? option : 0),
                      "post-reader availability used the earlier profile");
                check(c.read_word(entry + 0x8C) == side && c.read_word(entry + 0x50) == option &&
                          c.writes.empty(),
                      "post-reader controls rewrote a cached input");
            }
    }
}

void matrix_cache_word_transitions() {
    constexpr U words[]{0, 1, 2, 3, 4, 0x101, 0x80000000u, 0xFFFFFFFFu};
    constexpr Vec xyz{1, 2, 3};
    Bytes owner(0x8D70), out(48);
    for (U i = 0; i < 3; ++i)
        store(owner, 0xF48 + i * 4, bits(xyz[i]));
    for (U i = 0; i < 5; ++i)
        store(owner, banks[i], 100 + i);
    const auto bank = [](U s, U c) { return c == 1 ? 4u : s <= 3 ? s : 0u; };
    U hits{}, same{}, changed{};
    for (U old_side : words)
        for (U old_option : words) {
            for (U side : words)
                for (U option : words) {
                    store(owner, 0xF54, old_side);
                    store(owner, 0xF58, old_option);
                    store(out, 0, 0xBAD);
                    const auto slot =
                        fc::apply_resolver_choice_ordinary({side, option}, owner, xyz, xyz, {}, out);
                    const U wanted = bank(side, option);
                    if (old_side == side && old_option == option) {
                        ++hits;
                        check(!slot && word(out, 0) == 0xBAD,
                              "matching raw words refreshed a cached matrix");
                    } else {
                        if (bank(old_side, old_option) == wanted)
                            ++same;
                        else
                            ++changed;
                        check(slot == wanted && word(out, 0) == 100 + wanted,
                              "changed raw key failed to copy");
                    }
                    check(word(owner, 0xF54) == side && word(owner, 0xF58) == option,
                          "matrix cache normalized the input words");
                }
        }
    check(hits == 64 && same == 1372 && changed == 2660, "matrix cache transition partition");
}

void matrix_cache_origin_comparisons() {
    struct Pair {
        U old_value, new_value;
        bool differs;
    };

    constexpr Pair pairs[]{{0x3F800000, 0x3F800000, false}, {0x80000000, 0, false},
                           {0x7FC00001, 0x3F800000, false}, {0x40000000, 0xFFC00002, false},
                           {0x7F800000, 0x7F800000, false}, {0x3F800000, 0x3F800001, true},
                           {0x3F800001, 0x3F800000, true}};
    Bytes owner(0x8D70), out(48);
    store(owner, 0xF54, 3);
    store(owner, 0xF58, 1);
    store(owner, banks[4], 42);
    U hits{}, misses{};
    for (const auto& x : pairs)
        for (const auto& y : pairs)
            for (const auto& z : pairs) {
                const Pair rows[]{x, y, z};
                Vec origin{};
                for (U i = 0; i < 3; ++i) {
                    store(owner, 0xF48 + i * 4, rows[i].old_value);
                    origin[i] = std::bit_cast<float>(rows[i].new_value);
                }
                store(out, 0, 0xBAD);
                const bool copy = x.differs || y.differs || z.differs;
                const auto result =
                    fc::apply_resolver_choice_ordinary({3, 1}, owner, origin, origin, {}, out);
                if (copy)
                    ++misses;
                else
                    ++hits;
                check(copy ? result == 4u && word(out, 0) == 42 : !result && word(out, 0) == 0xBAD,
                      "cache comparison lost an ordered difference or rejected unordered equality");
                for (U i = 0; i < 3; ++i)
                    check(word(owner, 0xF48 + i * 4) == (copy ? rows[i].new_value : rows[i].old_value),
                          "partial origin publication on a matrix cache hit or miss");
            }
    check(hits == 125 && misses == 218, "origin comparison partition");
}

void matrix_cache_translation_scope() {
    // One complete 0x1800-byte bank. The last matrix borders the next bank.
    Bytes owner(0x8D70), out(0x1800);
    std::array<U, 128> flags{};
    for (U i = 0; i < 128; ++i) {
        flags[i] = U{1} << (i % 32);
        for (U j = 0; j < 12; ++j)
            store(owner, banks[2] + i * 48 + j * 4, bits(static_cast<float>(12 * i + j)));
    }
    const auto old = owner;
    constexpr Vec src{4, 5, 6}, dst{3, 7, 9}, delta{-1, 2, 3};
    check(fc::apply_resolver_choice_ordinary({2, 0}, owner, dst, src, flags, out) == 2u,
          "full resolver bank did not reach translation");
    for (U i = 0; i < 128; ++i) {
        const auto bit = i % 32;
        for (U j = 0; j < 12; ++j) {
            const bool move = bit >= 8 && bit <= 18 && j % 4 == 3;
            const float expected = static_cast<float>(12 * i + j) + (move ? delta[j / 4] : 0.0f);
            check(word(out, i * 48 + j * 4) == bits(expected),
                  "translation changed the wrong cell or flag");
        }
    }
    check(std::equal(old.begin() + banks[2], old.begin() + banks[3], owner.begin() + banks[2]),
          "translation changed the stored source bank");
    const auto saved = out;
    store(owner, banks[2], 0xABC);
    flags.fill(0);
    check(!fc::apply_resolver_choice_ordinary({2, 0}, owner, dst, {}, flags, out) && out == saved,
          "changed bank contents, flags or record origin invalidated a matching key");
    // A changed option can still select the same slot.
    check(fc::apply_resolver_choice_ordinary({2, 0x101}, owner, dst, {}, flags, out) == 2u &&
              word(out, 0) == 0xABC && word(out, 8 * 48 + 12) == bits(99),
          "same-slot key change did not refresh the output with current flags");
    Bytes one(48);
    const U eligible[]{0x100};
    const Vec unordered{nan_value, 7, 9};
    check(fc::apply_resolver_choice_ordinary({2, 0}, owner, dst, unordered, {}, one) == 2u &&
              word(one, 12) == bits(3),
          "unordered coordinate alone caused translation");
    const Vec moved{nan_value, 5, 9};
    check(fc::apply_resolver_choice_ordinary({2, 2}, owner, dst, moved, eligible, one) == 2u &&
              std::isnan(std::bit_cast<float>(word(one, 12))) && word(one, 28) == bits(9) &&
              word(one, 44) == bits(11),
          "a moved axis did not enable all three translation deltas");
}

void entry_flags() {
    Bytes owner(0x1600), record(0xB0), old(0xB4), published(0xB4);
    store(owner, 0x30, bits(2));
    store(record, 0x4C, bits(1));
    store(record, 0x10, bits(64));
    store(record, 0x1C, bits(10));
    record[0x38] = std::byte{1};
    record[0x9D] = std::byte{1};
    store(published, 0x90, 0xFFFFFFFFu);
    fc::ResolverEntryInputs input{64, 0, false, 1, 75, 1.0f / 64};
    fc::publish_resolver_entry_ordinary(input, owner, record, old, published);
    check(record[0xD] == std::byte{1} && word(published, 0x90) == 0 && word(published, 0xB0) == 0x1004,
          "equality at tick, displacement, speed");
    store(record, 0x10, bits(65));
    store(record, 0x1C, bits(11));
    record[0] = record[1] = record[4] = std::byte{1};
    ++input.stamp;
    fc::publish_resolver_entry_ordinary(input, owner, record, old, published);
    check(word(published, 0xB0) == 0x1B1D, "greater than tick, displacement, speed");
    old[0xB1] = std::byte{8};
    fc::publish_resolver_entry_ordinary(input, owner, record, old, published);
    check(word(published, 0xB0) == 0x1B15, "previous entry bit 800");
    check(word(published, 0xC) == bits(11) && word(published, 0x5C) == bits(1),
          "absent animation state takes record velocity and unit factor");
    Bytes animation(0x348);
    input.state = animation;
    for (U j = 0; j < 3; ++j)
        store(animation, 0xC8 + 4 * j, 0xABC12340u + j);
    store(animation, 0x338, bits(58));
    input.clock = {0xFFFFFFFEu, 64, 107, 100};
    input.pose11_bits = 0x80000000u;
    const auto publish = [&] {
        fc::publish_resolver_entry_ordinary(input, owner, record, old, published);
    };
    publish();
    check(word(published, 0xC) == 0xABC12340u && word(published, 0x10) == 0xABC12341u &&
              word(published, 0x14) == 0xABC12342u && word(published, 0x18) == bits(11),
          "independent raw velocity triplets");
    check(word(published, 0x88) == 5 && word(published, 0x9C) == 0x80000000u &&
              word(published, 0x5C) == 0,
          "wrapped clock, signed zero pose, idle factor");
    input.clock.first = 108;
    store(animation, 0xF8, bits(1));
    publish();
    check(word(published, 0x88) == input.clock.base && word(published, 0x5C) == bits(.25f),
          "clock upper bound excluded and moving factor");
    input.clock.second.reset();
    store(animation, 0xA4, bits(1));
    store(animation, 0xFC, bits(2));
    publish();
    check(word(published, 0x88) == input.clock.base && word(published, 0x5C) == bits(1),
          "missing secondary clock, clamped duck factor");
    store(animation, 0x338, 0);
    store(animation, 0xA4, 0);
    publish();
    check(word(published, 0x5C) == bits(1), "zero yaw bound");
}

void cycle() {
    std::array<fc::ResolverPoseSnapshot, 4> poses{};
    fc::ResolverCycleInputs in{
        {0, 3, 0.5f}, fc::ResolverCycle{0, 3, 0.5f}, 0, 0.5f, 1.0f / 64, true, 985, true, 23};
    check(fc::correct_resolver_cycle_ordinary(in, poses) == 1, "cycle time");
    for (const auto& p : poses) {
        const float value = std::bit_cast<float>(p.pose[23]);
        check(std::abs(value - 0.28175f) < 0.000001f && p.pose[22] == 0 && p.pose[24] == 0,
              "four poses, last parameter");
    }
    in.current.cycle = 0.75f;
    check(fc::correct_resolver_cycle_ordinary(in, poses) == 1.5f && poses[0].pose[23] == 0x3F7F872Cu,
          "preserve exact cycle scale and bias");
    in.current.cycle = 0.5f;
    in.activity = 986;
    in.parameter = 0;
    check(fc::correct_resolver_cycle_ordinary(in, poses) == 1 && poses[0].pose[0] == 0, "zero channel");
    in.parameter = 24;
    check(fc::correct_resolver_cycle_ordinary(in, poses) == 1 && poses[0].pose[24] == 0, "channel 24");
    for (U i = 0; i < 12; ++i) {
        auto skip = in;
        switch (i) {
            case 0:
                skip.previous.reset();
                break;
            case 1:
                skip.flags38 = 1;
                break;
            case 2:
                skip.current.movement = 9;
                break;
            case 3:
                skip.previous->movement = 9;
                break;
            case 4:
                skip.rate = 0;
                break;
            case 5:
                skip.rate = nan_value;
                break;
            case 6:
                skip.current.sequence++;
                break;
            case 7:
                skip.previous->cycle = 0.51f;
                break;
            case 8:
                skip.current.cycle = std::bit_cast<float>(0x3F7FBDFEu);
                break;
            case 9:
                skip.animation_and_model = false;
                break;
            case 10:
                skip.activity = 984;
                break;
            case 11:
                skip.activity = 987;
                break;
        }
        check(!fc::correct_resolver_cycle_ordinary(skip, poses), "cycle gate");
    }
}
} // namespace

int main() {
    try {
        admission();
        joined();
        feedback();
        decisions();
        apply();
        post_reader_controls();
        matrix_cache_word_transitions();
        matrix_cache_origin_comparisons();
        matrix_cache_translation_scope();
        entry_flags();
        cycle();
        std::cout << "Resolver passed " << checks << " checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Resolver failed after " << checks << " checks, " << e.what() << '\n';
    } catch (Failure&) {
        std::cerr << "Unexpected dependency after " << checks << " checks\n";
    }
    return 1;
}
