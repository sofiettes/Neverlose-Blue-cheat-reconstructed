#include "fc/candidate_feedback.hpp"
#include "fc/shot_pair_selection.hpp"
#include "fc/target_feedback_collection.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cfenv>
#include <cmath>
#include <functional>
#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <xmmintrin.h>

namespace {
using U = std::uint32_t;
unsigned checks{};

void check(bool x, const char* m) {
    ++checks;
    if (!x)
        throw std::runtime_error(m);
}

U bits(float x) {
    return std::bit_cast<U>(x);
}

template <class T> U word(const T& a, std::size_t o) {
    return static_cast<U>(a[o]) | (static_cast<U>(a[o + 1]) << 8) | (static_cast<U>(a[o + 2]) << 16) |
           (static_cast<U>(a[o + 3]) << 24);
}

template <class T> void store(T& a, std::size_t o, U x) {
    for (unsigned i = 0; i < 4; ++i)
        a[o + i] = static_cast<std::uint8_t>(x >> (8 * i));
}

struct Failure {};

struct Effects final : fc::CandidateFeedbackEffects, fc::TargetFeedbackCollectionEffects {
    static constexpr U entry = 0x10000, object = 0x20000, context = 0x30000, owner = 0x40000,
                       actor = 0x50000, actor_cell = 0x60000, profile = 0x70000, peb = 0x80000,
                       cell = 0x90000, descriptor = 0xA0000, array = 0xB0000, a = 0xC0000, b = 0xD0000,
                       clock = 0xE0000, reference_token = 0xF0000;
    fc::CandidateResultRecord candidate{};
    std::map<U, std::uint8_t> memory;
    std::vector<std::string> events;
    std::vector<U> kinds;
    std::vector<std::array<U, 2>> writes, releases;
    std::vector<std::array<U, 3>> collections;
    std::vector<std::vector<U>> matches;
    std::function<void(const std::string&)> hook;
    std::uint8_t bypass{0x80}, gate{};
    U kind3{bits(200)}, kind2{bits(200)}, target{3}, next_allocation{0x200000};
    fc::TargetFeedbackQueryResult reader_query{};
    unsigned queries{}, reader_queries{}, updates{};

    Effects() {
        candidate.fill(0xA5);
        store(candidate, 0, object);
        store(candidate, 4, entry);
        store(candidate, 0x4C, target);
        store(candidate, 0x50, 100);
        store(candidate, 0x54, 10);
        candidate[0x58] = 0;
        fill(entry, 0x100);
        fill(context, 0x1100);
        fill(profile, 0x1000);
        fill(owner, 0x1200);
        fill(peb, 0x100);
        fill(a, 0x50);
        fill(b, 0x50);
        fill(actor + 0x2000, 8);
        fill(clock, 4);
        put(peb + 0xA8, 0x20);
        put(0x424F639C, profile);
        put(0x424AFD68, actor_cell);
        put(actor_cell, actor);
        put(0x424FD7A8, 0);
        put(0x424FD7AC, 0);
        put(0x424B0020, 0x1000);
        put(0x424F4B24, 0x2000);
        put(0x424F4B18, 1000);
        put(0x424F4B7C, 100);
        put(0x4223DC24, 10);
        put(0x4223CA04, clock);
        put(clock, bits(100));
        put(entry, bits(10));
        put(entry + 0x60, bits(180));
        put(entry + 0x68, bits(180));
        const auto slot = owner + target * 68u;
        put(slot + 0x20, cell);
        put(slot + 0x2C, 7);
        put(slot + 0x30, 2);
        put(cell, descriptor);
        put(descriptor + 4, array);
        put(descriptor + 8, 8);
        put(array + 28, a);
        put(array, b);
        memory[profile + 0x5EC] = 1;
        for (U s : {a, b}) {
            memory[s + 0x1B] = 1;
            memory[s + 0x19] = 1;
            memory[s + 0x34] = 1;
        }
        put(a + 0x14, 0);
        put(b + 0x14, 4);
        memory[b + 0x28] = 1;
        put(b + 0x2C, 17);
        put(b + 0x30, 0xDEADBEEF);
    }

    void fill(U address, U size) {
        for (U i = 0; i < size; ++i)
            memory[address + i] = 0;
    }

    void put(U address, U x) {
        for (unsigned i = 0; i < 4; ++i)
            memory[address + i] = static_cast<std::uint8_t>(x >> (8 * i));
    }

    U get(U address) const {
        U x = 0;
        for (unsigned i = 0; i < 4; ++i) {
            auto p = memory.find(address + i);
            if (p == memory.end())
                throw std::runtime_error("undefined fixture DWORD");
            x |= static_cast<U>(p->second) << (8 * i);
        }
        return x;
    }

    void event(std::string s) {
        events.push_back(s);
        if (hook)
            hook(s);
    }

    U read_word(U address) override {
        event("r" + std::to_string(address));
        return get(address);
    }

    std::uint8_t read_byte(U address) override {
        event("b" + std::to_string(address));
        auto p = memory.find(address);
        if (p == memory.end())
            throw std::runtime_error("undefined fixture byte");
        return p->second;
    }

    void write_word(U address, U x) override {
        event("w" + std::to_string(address));
        writes.push_back({address, x});
        put(address, x);
    }

    std::uint8_t query_41b72a10_byte_13c(U o) override {
        check(o == word(candidate, 0), "query object was not captured from candidate0");
        ++queries;
        event("query-stage");
        return bypass;
    }

    U prescreen_414793d0_return_bits(fc::CandidateResultRecord& c, U kind) override {
        check(&c == &candidate && (kind == 3 || kind == 2), "scalar helper candidate/kind differs");
        kinds.push_back(kind);
        event("scalar" + std::to_string(kind));
        return kind == 3 ? kind3 : kind2;
    }

    U owner_base() override {
        event("owner");
        return owner;
    }

    U local_actor() override { return get(get(0x424AFD68)); }

    U origin_offset() override { return get(0x424F4B24); }

    U peb_object() override {
        event("peb");
        return peb;
    }

    std::int32_t tls_epoch() override { return 0; }

    fc::TargetFeedbackQueryResult query_virtual20(U receiver, U index) override {
        check(receiver == 0x5325D3E8u && index == target, "reader query target/receiver differs");
        ++reader_queries;
        event("query-reader");
        return reader_query;
    }

    std::uint8_t gate_41b71c70() override {
        event("gate");
        return gate;
    }

    U selection_41348a60(U, U, U) override { throw std::logic_error("unused selection helper"); }

    U context_41343b20(U index) override {
        check(index == target, "context target differs");
        return context;
    }

    std::uint8_t predicate_413353e0(U c, U o) override {
        check(c == context && o == object, "predicate args differ");
        return 0;
    }

    U entity_413130e0(U property) override {
        check(property == actor + 0x1000, "entity property differs");
        return 0x12340000;
    }

    void update_413fd8f0(U e, U o, U entity, U worker) override {
        check(e == entry && o == object && entity == 0x12340000 && worker == reference_token,
              "native reference-pointer token was not forwarded");
        ++updates;
        event("update");
    }

    std::uint16_t classify_float_bits(U value) override {
        if ((value & 0x7F800000u) != 0x7F800000u)
            return 0;
        return (value & 0x7FFFFFu) ? 2 : 1;
    }

    U fmod_return_bits(double value, double modulus) override {
        return bits(static_cast<float>(std::fmod(value, modulus)));
    }

    U atan2_return_bits(double y, double x) override {
        return bits(static_cast<float>(std::atan2(y, x)));
    }

    void grow_pointer_vector_412f0f50(fc::TargetFeedbackPointerVector& out, U position,
                                      U& token) override {
        check(position == out.end && out.end == out.capacity && out.begin == 0,
              "real collector growth differs");
        const auto base = next_allocation;
        next_allocation += 0x1000;
        fill(base, 0x100);
        put(base, token);
        out = {base, base + 4, base + 0x100};
    }

    void collect_414c3840(U slot, fc::TargetFeedbackPointerVector& out, U e, U optional) override {
        check(slot == owner + (target << 6) + (target << 2) && e == entry,
              "actual collector slot/entry identity differs");
        collections.push_back({slot, e, optional});
        event("collect");
        fc::collect_target_feedback_ordinary(slot, out, e, optional, *this);
        // Inspect the fixture's bytes directly so the recorded provider reads stay unchanged.
        auto& snapshot = matches.emplace_back();
        for (auto p = out.begin; p != out.end; p += 4)
            snapshot.push_back(get(p));
    }

    void release_41da7be5(U allocation, U size) override {
        event("release");
        releases.push_back({allocation, size});
    }

    void grow_insert_412f0f50(fc::TargetFeedbackPointerVector&, U, U) override {
        throw std::logic_error("unused option growth");
    }

    void append_41335240(fc::TargetFeedbackPointerVector&, fc::TargetFeedbackWordSource) override {
        throw std::logic_error("unused option append");
    }

    void destroy_412a25c0(fc::TargetFeedbackPointerVector&) override {
        throw std::logic_error("unused option destructor");
    }

    void run() { fc::prepare_candidate_feedback_ordinary(candidate, reference_token, *this); }

    unsigned count(const std::string& s) const {
        return static_cast<unsigned>(std::count(events.begin(), events.end(), s));
    }
};

void scalar_gates_and_raw_bits() {
    struct Case {
        U flags, result3, result2, minimum, health;
        bool qualified;
        std::vector<U> calls;
    };

    const std::vector<Case> cases = {
        {0, bits(200), bits(200), 10, 100, false, {}},
        {6, bits(200), bits(300), 10, 100, true, {3}},
        {6, bits(9), bits(200), 10, 100, true, {3, 2}},
        {6, 0x7FC12345u, bits(9), 10, 100, false, {3, 2}},
        {2, 0, bits(100), 100, 100, true, {2}},
        {4, bits(99.9f), 0, 10, 100, false, {3}},
        {4, bits(100.9f), 0, 10, 100, true, {3}},
        {4, 0x7F800000u, 0, 10, 0x80000000u, true, {3}},
        {4, 0x7F800000u, 0, 10, 0, false, {3}},
        {4, 0x4F000000u, 0, 10, 0x80000000u, true, {3}},
        {4, 0xCF000000u, 0, 0x80000000u, 0x80000000u, true, {3}},
        {4, 0x7F812345u, 0, 0x80000000u, 0x80000000u, false, {3}},
    };
    for (const auto& c : cases) {
        Effects e;
        e.candidate[0x58] = static_cast<std::uint8_t>(c.flags);
        e.kind3 = c.result3;
        e.kind2 = c.result2;
        store(e.candidate, 0x54, c.minimum);
        store(e.candidate, 0x50, c.health);
        e.put(Effects::entry + 0xB0, 0xFA55F3A5u);
        const auto before = e.candidate;
        e.run();
        check(e.candidate[0x19] == static_cast<std::uint8_t>(c.qualified) && e.kinds == c.calls,
              "kind3/kind2 scalar gate order/threshold/CVTT/signed health differs");
        check(e.get(Effects::entry + 0xB0) == (c.qualified ? 0xFA55F7A5u : 0xFA55F3A5u & 0xFFFFFBFFu),
              "entryB0 did not preserve every bit except400");
        check(word(e.candidate, 0xE0) == 0 && word(e.candidate, 0xDC) == 0 &&
                  word(e.candidate, 0xE4) == 0 && e.reader_queries == 0 && e.collections.empty(),
              "raw nonzero query byte bypassed initial fields or entered feedback");
        for (std::size_t i = 0; i < e.candidate.size(); ++i)
            if (i != 0x19 && (i < 0xDC || i >= 0xE8))
                check(e.candidate[i] == before[i], "candidate stage wrote unrelated byte");
    }
}

void actual_call_mutations_and_partial_writes() {
    Effects e;
    e.candidate[0x58] = 4;
    e.kind3 = bits(200);
    e.kind2 = bits(200);
    e.hook = [&](const std::string& s) {
        if (s == "query-stage") {
            check(word(e.candidate, 0xE0) == 0xA5A5A5A5u, "query occurred after resets");
        }
        if (s == "scalar3") {
            check(word(e.candidate, 0xE0) == 0 && word(e.candidate, 0xDC) == 0 &&
                      word(e.candidate, 0xE4) == 0,
                  "resets did not precede scalar helper");
            store(e.candidate, 0x54, 201);
            e.candidate[0x58] = 2;
        }
        if (s == "scalar2") {
            store(e.candidate, 0x54, 1);
            store(e.candidate, 0x50, 200);
            store(e.candidate, 0xE0, 11);
            store(e.candidate, 0xDC, 12);
            store(e.candidate, 0xE4, 13);
        }
    };
    e.run();
    check(e.kinds == std::vector<U>{3, 2} && e.candidate[0x19] == 1 && word(e.candidate, 0xE0) == 11 &&
              word(e.candidate, 0xDC) == 12 && word(e.candidate, 0xE4) == 13,
          "fresh flags/threshold/health or post-reset actual helper mutations were lost");
    Effects redirected;
    redirected.candidate[0x58] = 4;
    const U alternate = 0x110000;
    redirected.fill(alternate, 0x100);
    redirected.put(alternate + 0xB0, 0x12340000);
    redirected.hook = [&](const std::string& s) {
        if (s == "scalar3")
            store(redirected.candidate, 4, alternate);
    };
    redirected.run();
    check(redirected.get(alternate + 0xB0) == 0x12340400 && redirected.get(Effects::entry + 0xB0) == 0,
          "entry flags used candidate4 cached before scalar helper");
    for (const auto& failure : std::array<std::string, 4>{
             "query-stage", "scalar3", "r" + std::to_string(Effects::entry + 0xB0),
             "w" + std::to_string(Effects::entry + 0xB0)}) {
        Effects f;
        f.candidate[0x58] = 4;
        const auto before = f.candidate;
        f.hook = [&](const std::string& s) {
            if (s == failure)
                throw Failure{};
        };
        bool failed = false;
        try {
            f.run();
        } catch (const Failure&) {
            failed = true;
        }
        check(failed && f.events.back() == failure,
              "candidate dependency failure was swallowed or execution continued");
        if (failure == "query-stage")
            check(f.candidate == before,
                  "failed initial query changed candidate before returning output byte");
        else
            check(word(f.candidate, 0xE0) == 0 && word(f.candidate, 0xDC) == 0 &&
                      word(f.candidate, 0xE4) == 0,
                  "later failure rolled back initial resets");
    }
}

void compact_cache_full_wrapper() {
    for (U selector : {0u, 1u, 2u, 255u}) {
        Effects e;
        e.put(Effects::entry + 0xB0, 0x40);
        e.memory[Effects::profile + 0x5EE] = static_cast<std::uint8_t>(selector);
        e.memory[Effects::profile + (selector == 0 ? 0x5EC : 0x5ED)] = 1;
        e.put(Effects::entry + 0x50, 0x89ABCDEF);
        e.put(Effects::entry + 0x54, 1000);
        check(fc::read_candidate_feedback_compact_cached_ordinary(Effects::entry, 0xFFFFFFFFu, e.target,
                                                                  e) == 0x89ABCDEFu &&
                  e.collections.empty(),
              "compact cache raw hit/selector/unused argument differs");
    }
    Effects off;
    off.put(Effects::entry + 0x50, 7);
    off.put(Effects::entry + 0x54, 8);
    check(fc::read_candidate_feedback_compact_cached_ordinary(Effects::entry, 0, off.target, off) ==
                  0 &&
              off.count("gate") == 0 &&
              off.writes ==
                  std::vector<std::array<U, 2>>{{Effects::entry + 0x50, 0}, {Effects::entry + 0x54, 0}},
          "compact disabled clear/gate laziness differs");
    Effects real;
    real.put(Effects::entry + 0xB0, 0x60);
    real.memory[Effects::a + 0x1C] = real.memory[Effects::b + 0x1C] = 1;
    real.hook = [&](const std::string& s) {
        if (s == "release")
            real.put(0x424F4B18, 1234);
    };
    check(fc::read_candidate_feedback_compact_cached_ordinary(Effects::entry, 0, real.target, real) ==
                  0xDEADBEEFu &&
              real.get(Effects::entry + 0x50) == 0xDEADBEEFu && real.get(Effects::entry + 0x54) == 1234,
          "real collector/compact wrapper raw miss/fresh publication differs");
    check(real.collections.size() == 1 && real.releases.size() == 1,
          "compact wrapper substituted a completed policy result");
}

// Match exactly one applied pair. Entity mismatches leave the other
// choices out of the distance comparison. All positions are synthetic.
struct Replay final : fc::ShotPairSelectionEffects {
    U flags{};
    fc::ShotPairBits2 winner{}, applied{};

    U shot_flags180() override { return flags; }

    U impact_z_bits() override { return 0; }

    U shot_origin_z_bits() override { return 0; }

    fc::ShotPairBits2 impact_xy_bits() override { return {}; }

    fc::ShotPairBits2 shot_origin_xy_bits() override { return {}; }

    void apply_pair(const fc::ShotPairApplyInput& input) override { applied = input.pair; }

    bool environment_matches() override { return true; }

    fc::ShotPairTraceResult trace(const fc::ShotPairTraceRequest& request) override {
        return {{}, 17, applied == winner ? request.expected_entity : 0u};
    }

    U impact_x_bits() override { return 0; }

    fc::ShotPairBits2 impact_yz_bits() override { return {}; }

    U shot_auxiliary_match_word() override {
        throw std::logic_error("unexpected match for zero distance");
    }
};

void replay_ordinal_in_feedback() {
    struct Case {
        U flags;
        fc::ShotPairBits2 winner;
        U ordinal;
    };

    std::vector<Case> cases;
    for (U flags : {0x20u, 0x60u, 0xA0u, 0xE0u}) {
        for (U slot = 0; slot < 3; ++slot)
            cases.push_back({flags, {slot, 0}, slot});
        if (flags & 0x80)
            cases.push_back({flags, {3, 0}, 3});
        if (flags & 0x40)
            cases.push_back({flags, {0, 1}, flags == 0x60 ? 3u : 4u});
    }
    check(cases.size() == 16, "incomplete set of enabled replay positions");
    for (const auto& c : cases) {
        Replay replay;
        replay.flags = c.flags;
        replay.winner = c.winner;
        fc::ShotPairSelectionOutputs out{};
        fc::select_shot_pair_ordinary(out, Effects::object, replay);
        check(out.result == fc::ShotPairBits2{0, c.ordinal}, "unexpected replay result");

        Effects e;
        e.bypass = 0;
        e.put(Effects::entry + 0xB0, c.flags);
        const auto flag6 = static_cast<std::uint8_t>((c.flags >> 6) & 1);
        e.memory[Effects::a + 0x1C] = e.memory[Effects::b + 0x1C] = flag6;
        // Supply the successful classifier handoff explicitly. The sequence
        // receives the second result word first, via shot +F194 and +F190.
        e.memory[Effects::b + 0x28] = 1;
        e.put(Effects::b + 0x2C, out.result[1]);
        e.put(Effects::b + 0x30, out.result[0]);
        e.run();
        check(word(e.candidate, 0xDC) == c.ordinal && word(e.candidate, 0xE0) == 0 &&
                  word(e.candidate, 0xE4) == 6,
              "marked feedback lost the replay ordinal");
        const auto collections = e.collections.size();
        const auto changed = c.ordinal == 1 ? 2u : 1u;
        e.put(Effects::b + 0x2C, changed);
        e.run();
        check(word(e.candidate, 0xDC) == c.ordinal && e.collections.size() == collections,
              "unchanged stamp reread the sequence");
        e.put(0x424F4B18, 1001);
        e.run();
        check(word(e.candidate, 0xDC) == changed && e.collections.size() > collections,
              "fresh stamp failed to read changed feedback");
        // History +1B/+1C preserve bits 5 and 6. Changing bit 7 changes
        // the replay list but leaves those collection predicates unchanged.
        e.put(Effects::b + 0x2C, out.result[1]);
        e.put(Effects::entry + 0xB0, c.flags ^ 0x80);
        e.put(0x424F4B18, 1002);
        e.run();
        check(word(e.candidate, 0xDC) == c.ordinal && word(e.candidate, 0xE0) == 0 &&
                  word(e.candidate, 0xE4) == 6,
              "bit 7 changed the marked feedback result");
        e.memory[Effects::a + 0x1C] ^= 1;
        e.memory[Effects::b + 0x1C] ^= 1;
        e.put(0x424F4B18, 1003);
        e.run();
        check(word(e.candidate, 0xE4) == 4, "incompatible sequence flags survived collection");
    }
}

// Both records pass the standard collector, including the wrap from
// ring index seven to zero. The noncanonical option words are markers
// for the source reads, not claimed replay results.
void marked_ring(Effects& e, bool reversed = false) {
    e.bypass = 0;
    e.put(Effects::entry + 0xB0, 0x60);
    e.put(Effects::array + 28, reversed ? Effects::b : Effects::a);
    e.put(Effects::array, reversed ? Effects::a : Effects::b);
    for (const auto item : {Effects::a, Effects::b}) {
        e.memory[item + 0x1C] = 1;
        e.memory[item + 0x28] = 1;
        e.put(item + 0x14, item == Effects::a ? 5 : 4);
        e.put(item + 0x2C, item == Effects::a ? 2 : 3);
        e.put(item + 0x30, item == Effects::a ? 0x101 : 0x102);
    }
}

void marked_history_order() {
    using E = Effects;
    for (bool reverse : {false, true})
        for (bool swap : {false, true})
            for (U states : {1u, 2u, 3u}) {
                E e;
                marked_ring(e, reverse);
                if (!(states & 1))
                    e.put(E::a + 0x14, 0);
                if (!(states & 2))
                    e.put(E::b + 0x14, 0);
                const auto first = reverse ? E::b : E::a, second = reverse ? E::a : E::b;
                const auto left = states == 3 ? first : states == 1 ? E::a : E::b;
                const auto right = states == 3 && swap ? second : left;
                const auto option = e.get(left + 0x30), value = e.get(right + 0x2C);
                e.hook = [&](const std::string& event) {
                    if (event != "query-reader")
                        return;
                    check(word(e.candidate, 0xE0) == option && word(e.candidate, 0xDC) == 0 &&
                              e.releases.size() == 1,
                          "compact publication was not complete before the next query");
                    if (swap) {
                        e.put(E::array + 28, second);
                        e.put(E::array, first);
                    }
                };
                e.run();
                const std::vector<U> before{first, second},
                    after{swap ? second : first, swap ? first : second};
                check(e.matches == std::vector<std::vector<U>>{before, after} && e.releases.size() == 2,
                      "history traversals lost the wrapped ring order or ownership");
                check(word(e.candidate, 0xE0) == option && word(e.candidate, 0xDC) == value &&
                          word(e.candidate, 0xE4) == 6,
                      "the two readers did not choose their own first active record");
                for (const auto item : {E::a, E::b}) {
                    check(e.count("r" + std::to_string(item + 0x30)) == U(item == left) &&
                              e.count("r" + std::to_string(item + 0x2C)) == U(item == right),
                          "unselected override words were read");
                }
            }
}

void independent_history_caches() {
    using E = Effects;
    constexpr U stamp = 0x424F4B18;
    for (bool compact_hit : {false, true})
        for (bool larger_hit : {false, true})
            for (U option : {0u, 1u, 0x101u}) {
                E e;
                marked_ring(e);
                e.put(E::a + 0x30, compact_hit ? 0xCAFEBABEu : option);
                e.put(E::entry + 0x50, compact_hit ? option : 0xDEADBEEFu);
                e.put(E::entry + 0x54, compact_hit ? 1000 : 999);
                e.put(E::entry + 0x8C, 19);
                e.put(E::entry + 0x58, 7);
                e.put(E::entry + 0x4C, larger_hit ? 1000 : 999);
                e.run();
                const bool fallback = !larger_hit && option != 1;
                const auto expected = larger_hit ? 19u : fallback ? 2u : 0u;
                const auto reason = larger_hit ? 7u : fallback ? 6u : 0u;
                check(word(e.candidate, 0xE0) == option && word(e.candidate, 0xDC) == expected &&
                          word(e.candidate, 0xE4) == reason,
                      "independent cache stamps were collapsed or the compact result was narrowed");
                check(e.get(E::entry + 0x50) == option && e.get(E::entry + 0x54) == 1000 &&
                          e.get(E::entry + 0x8C) == expected && e.get(E::entry + 0x4C) == 1000 &&
                          e.get(E::entry + 0x58) == reason,
                      "wrong reader cache publication");
                check(e.collections.size() == U(!compact_hit) + U(fallback) &&
                          e.releases.size() == e.collections.size() &&
                          e.reader_queries == U(!larger_hit) && e.updates == U(fallback),
                      "a cache hit reran a reader");
                check(e.count("r" + std::to_string(E::a + 0x30)) == U(!compact_hit) &&
                          e.count("r" + std::to_string(E::a + 0x2C)) == U(fallback),
                      "wrong source for a cached value");
            }
    // A changed global stamp at the query invalidates only the internal
    // compact check. The candidate already holds the first return.
    for (const auto options : {std::array<U, 2>{1, 0}, std::array<U, 2>{0, 1}}) {
        E e;
        marked_ring(e);
        e.put(E::a + 0x30, options[0]);
        e.hook = [&](const std::string& event) {
            if (event == "query-reader") {
                e.put(stamp, 1001);
                e.put(E::a + 0x30, options[1]);
            }
        };
        e.run();
        const bool stop = options[1] == 1;
        check(word(e.candidate, 0xE0) == options[0] && e.get(E::entry + 0x50) == options[1] &&
                  e.get(E::entry + 0x54) == 1001 && e.get(E::entry + 0x4C) == 1001,
              "the nested compact refresh overwrote the earlier candidate word");
        check(word(e.candidate, 0xDC) == (stop ? 0u : 2u) &&
                  word(e.candidate, 0xE4) == (stop ? 0u : 6u) && e.updates == U(!stop) &&
                  e.collections.size() == (stop ? 2u : 3u) && e.releases.size() == e.collections.size(),
              "larger reader used the earlier compact value after the stamp changed");
    }
}

void clear_and_reenable_history() {
    using E = Effects;
    constexpr U stamp = 0x424F4B18;
    for (U now : {0u, 1000u}) {
        E e;
        marked_ring(e);
        e.put(stamp, now);
        e.put(E::entry + 0x54, now - 1);
        e.put(E::entry + 0x4C, now - 1);
        e.run();
        check(e.get(E::entry + 0x50) == 0x101 && e.get(E::entry + 0x8C) == 2 &&
                  e.collections.size() == 2,
              "history was not populated before disabling the profile");
        e.memory[E::profile + 0x5EC] = 0;
        e.run();
        check(e.get(E::entry + 0x50) == 0 && e.get(E::entry + 0x54) == 0 &&
                  e.get(E::entry + 0x4C) == now && e.get(E::entry + 0x8C) == 0 &&
                  e.get(E::entry + 0x58) == 0 && e.collections.size() == 2,
              "disabled readers cleared the wrong values or stamps");
        e.memory[E::profile + 0x5EC] = 1;
        e.run();
        check(word(e.candidate, 0xDC) == 0 && word(e.candidate, 0xE4) == 0 &&
                  word(e.candidate, 0xE0) == (now ? 0x101u : 0u) && e.reader_queries == 1 &&
                  e.collections.size() == (now ? 3u : 2u),
              "same-stamp reenable did not preserve the larger cache hit");
        e.put(stamp, now + 1);
        e.run();
        check(word(e.candidate, 0xDC) == 2 && word(e.candidate, 0xE4) == 6 &&
                  word(e.candidate, 0xE0) == 0x101 && e.reader_queries == 2 &&
                  e.collections.size() == (now ? 5u : 4u) && e.collections.size() == e.releases.size(),
              "a fresh stamp failed to repopulate the two cleared caches");
    }
}

void compact_history_rescans() {
    using E = Effects;
    for (bool leading_zero : {false, true})
        for (U previous : {0u, 1u}) {
            E e;
            marked_ring(e);
            const auto unmarked = leading_zero ? E::b : E::a;
            e.memory[unmarked + 0x28] = 0;
            e.put(E::a + 0x14, leading_zero ? 0 : 4);
            e.put(E::a + 0x10, previous);
            const auto result =
                fc::read_candidate_feedback_compact_cached_ordinary(E::entry, E::object, e.target, e);
            check(result == U(leading_zero && previous == 1) &&
                      e.matches == std::vector<std::vector<U>>{{E::a, E::b}},
                  "unmarked compact rescan failed to restart from the first collected pointer");
            check(e.count("b" + std::to_string(unmarked + 0x28)) == 1 &&
                      e.count("b" + std::to_string((leading_zero ? E::a : E::b) + 0x28)) == 0 &&
                      e.count("r" + std::to_string(E::b + 0x30)) == 0,
                  "compact scan searched beyond the first active record for a marked result");
        }
}

void separate_optional_history() {
    using E = Effects;
    constexpr U pair = 0x110000, current = E::entry + 0x48;
    enum class Path { Marked, EmptyState, Previous, Pair, Mismatch };
    for (auto path : {Path::Marked, Path::EmptyState, Path::Previous, Path::Pair, Path::Mismatch}) {
        E e;
        marked_ring(e);
        // The standard scan admits A and the optional scan admits B.
        e.memory[E::a + 0x34] = 0;
        e.memory[E::b + 0x19] = 0;
        e.put(current, 3);
        if (path == Path::EmptyState)
            e.put(E::b + 0x14, 0);
        if (path == Path::Previous) {
            e.memory[E::b + 0x28] = 0;
            e.put(E::b + 0x14, 2);
            e.put(E::b + 0xC, 3);
        }
        if (path == Path::Pair || path == Path::Mismatch) {
            e.put(E::b + 0x2C, 4);
            e.put(E::b + 0x3C, pair);
            e.put(E::b + 0x40, pair + 8);
            e.put(pair, 0x1234);
            e.put(pair + 4, path == Path::Pair ? 3 : 5);
        }
        const U trigger = path == Path::EmptyState ? E::b + 0x14
                          : path == Path::Previous ? E::b + 0xC
                          : path == Path::Marked   ? E::b + 0x2C
                                                   : pair + 4;
        const auto change = "r" + std::to_string(trigger);
        e.hook = [&](const std::string& event) {
            if (event == change)
                e.put(current, 9);
        };
        e.run();
        const bool fallback = path == Path::Mismatch;
        const U selection = fallback ? 2u : path == Path::Marked ? 3u : 9u;
        const U reason = fallback ? 6u : path == Path::Previous ? 7u : path == Path::Pair ? 8u : 5u;
        check(e.count("r" + std::to_string(E::a + 0x2C)) == U(fallback),
              "optional reader consumed A's marked selection outside standard fallback");
        check(e.count(change) == 1 && e.get(current) == 9 && word(e.candidate, 0xDC) == selection &&
                  word(e.candidate, 0xE0) == 0x101 && word(e.candidate, 0xE4) == reason,
              "optional reader lost its saved or freshly read current value");
        std::vector<std::vector<U>> expected{{E::a}, {E::b}};
        if (fallback)
            expected.push_back({E::a});
        check(e.matches == expected && e.releases.size() == expected.size() &&
                  e.collections[0][2] == 0 && e.collections[1][2] == current &&
                  (!fallback || e.collections[2][2] == 0),
              "optional scan consumed standard records or retained a released vector");
    }
}

void history_without_state() {
    using E = Effects;
    constexpr U third = 0x110000;
    constexpr U words[]{0, 1, 2, 3, 4, 0x80000000u, 0xFFFFFFFFu};
    for (U flags : {0x60u, 0xE0u})
        for (U first : words)
            for (U count : {1u, 2u, 3u})
                for (U second : words) {
                    if (count == 1 && second != 0)
                        continue;
                    E e;
                    marked_ring(e);
                    e.put(E::entry + 0xB0, flags);
                    e.fill(third, 0x50);
                    e.put(E::array + 4, third);
                    e.memory[third + 0x19] = e.memory[third + 0x1B] = e.memory[third + 0x1C] = 1;
                    e.put(E::owner + e.target * 68 + 0x30, count);
                    e.put(E::a + 0x14, 0);
                    e.put(E::b + 0x14, 0);
                    e.put(E::a + 0xC, first);
                    e.put(E::b + 0xC, second);
                    e.put(third + 0xC, 2);
                    e.run();
                    const auto expected = [&]() -> U {
                        if ((flags & 0x80) && first != 1 && first != 2)
                            return first == 0 ? 3u : first == 3 ? 2u : 0u;
                        if (count > 1 && first != second && (second == 1 || second == 2))
                            return 0;
                        return first == 1 ? 2u : 1u;
                    }();
                    check(word(e.candidate, 0xDC) == expected && word(e.candidate, 0xE0) == 0 &&
                              word(e.candidate, 0xE4) == 6,
                          "nonempty state-zero history lost the fallback result or reason");
                    check(e.matches.size() == 2 && e.matches[0].size() == count &&
                              e.matches[0] == e.matches[1] && e.releases.size() == 2,
                          "state-zero records were discarded by the collector");
                    const auto reads = [&](U address) {
                        return e.count("r" + std::to_string(address));
                    };
                    check(reads(third + 0x14) == (count == 3 ? 2u : 0u),
                          "the third state was not checked by both readers");
                    check(reads(E::a + 0xC) == 1 && reads(E::b + 0xC) == U(count > 1) &&
                              reads(third + 0xC) == 0 && reads(E::a + 0x30) == 0 &&
                              reads(E::b + 0x30) == 0 && reads(E::a + 0x2C) == 0 &&
                              reads(E::b + 0x2C) == 0,
                          "state-zero fallback read a marked override or a third previous selector");
                    if (count > 1) {
                        auto pos = [&](U address) {
                            return std::find(e.events.begin(), e.events.end(),
                                             "r" + std::to_string(address));
                        };
                        check(pos(E::b + 0xC) < pos(E::a + 0xC),
                              "state-zero fallback did not load the second selector first");
                    }
                }
}

void real_candidate_feedback_pipeline() {
    for (bool qualified : {false, true}) {
        Effects e;
        e.bypass = 0;
        e.candidate[0x58] = 4;
        e.kind3 = bits(qualified ? 200.0f : 9.0f);
        e.put(Effects::entry + 0xB0, 0x20);
        e.put(Effects::entry + 0x48, 9);
        e.memory[Effects::entry + 0x44] = 1;
        e.put(Effects::a + 0x14, 4);
        e.put(Effects::a + 0xC, 3);
        e.memory[Effects::a + 0x19] = 0;
        e.memory[Effects::a + 0x34] = 1;
        e.memory[Effects::b + 0x19] = 1;
        e.memory[Effects::b + 0x34] = 0;
        e.run();
        check(e.candidate[0x19] == static_cast<std::uint8_t>(qualified) && word(e.candidate, 0xE0) == 0,
              "real candidate flag/compact initial stage differs");
        check(word(e.candidate, 0xDC) == (qualified ? 9u : 17u) &&
                  word(e.candidate, 0xE4) == (qualified ? 5u : 6u),
              "actualB0bit400 did not join large-reader stale-preservation/fallback reason policy");
        check(
            e.collections.size() == (qualified ? 1u : 2u) &&
                e.collections[0][2] == Effects::entry + 0x48 &&
                e.releases.size() == e.collections.size() && e.updates == 1,
            "real candidate→cachedreader→collector chain bypassed controller or lost optional pointer/cleanup");
    }
    Effects raw;
    raw.bypass = 0;
    raw.put(Effects::entry + 0xB0, 0x60);
    raw.memory[Effects::a + 0x1C] = raw.memory[Effects::b + 0x1C] = 1;
    raw.run();
    check(word(raw.candidate, 0xE0) == 0xDEADBEEFu && word(raw.candidate, 0xDC) == 17 &&
              word(raw.candidate, 0xE4) == 6,
          "noncanonical compact E0 did not pass through actual large/cache controller");
    Effects reason;
    reason.bypass = 0;
    reason.put(Effects::entry + 0xB0, 0x20);
    reason.reader_query = {1, std::uint8_t{1}};
    const U alternate = 0x110000;
    reason.fill(alternate, 0x100);
    reason.put(alternate + 0x58, 77);
    reason.hook = [&](const std::string& s) {
        if (s == "query-reader")
            store(reason.candidate, 4, alternate);
    };
    reason.run();
    check(word(reason.candidate, 0xDC) == 0 && word(reason.candidate, 0xE4) == 77,
          "post-reader E4 reason copy used entry pointer cached before actual call");
}
}

int main() {
    try {
        check(std::fegetround() == FE_TONEAREST, "nearest/even required");
        check((_mm_getcsr() & 0xFFC0u) == 0x1F80u, "masked SSE/gradual underflow required");
        scalar_gates_and_raw_bits();
        actual_call_mutations_and_partial_writes();
        compact_cache_full_wrapper();
        real_candidate_feedback_pipeline();
        replay_ordinal_in_feedback();
        marked_history_order();
        independent_history_caches();
        separate_optional_history();
        history_without_state();
        clear_and_reenable_history();
        compact_history_rescans();
        std::cout << "candidate feedback: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "candidate feedback failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
