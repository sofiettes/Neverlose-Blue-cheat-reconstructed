#include "resolver_sample_fixture.hpp"

namespace {
void publication() {
    Case c;
    check(c.run() == 1u, "second trial of pose one");
    check(c.trials == std::vector<float>{0.5f, 0, 0.25f, 0.75f, 0.75f, 0.25f}, "normalized trials");
    check(c.writes == std::vector<U>{current + 0xA0, current + 0x9D, ring, ring + 4, ring + 16,
                                     ring + 8, ring + 12, index_cell, count_cell},
          "publication order");
    check(c.read_word(current + 0xA0) == 1 && c.read_byte(current + 0x9D) == 1, "current publication");
    check(c.read_word(ring) == 0 && c.read_word(ring + 4) == 100 && c.read_word(ring + 8) == 1 &&
              c.read_word(ring + 12) == 0xCCDDEEFF && c.read_word(ring + 16) == bits(15),
          "five sample words");
    check(c.read_word(index_cell) == 1 && c.read_word(count_cell) == 1, "first append");
    check(c.read(35) == 1 && c.read_word(reason) == 2, "direct history at angle and age limits");
    check(c.read(-145) == 2 && c.read_word(reason) == 3, "opposite history at angle limit");
    c.put(0x424F4B7C, 151);
    bool missed = false;
    try {
        (void)c.read(0);
    } catch (Failure&) {
        missed = true;
    }
    check(missed, "stale sample must fall through to collection");
}

void ranking() {
    for (U trial = 0; trial < 8; ++trial) {
        Case c;
        c.bytes[current + 3] = 1;
        c.put(context + 0x1010, bits(35.001f));
        c.vectors[3] = {5, 0, 0};
        c.vectors[trial] = {0, 1, 0};
        check(c.run() == trial / 2 && c.trials.size() == 8, "one winner in eight trials");
        check(c.read_word(current + 0xA0) == trial / 2, "winner written to record");
        constexpr U opposite[]{0, 2, 1, 1};
        check(c.read(180) == opposite[trial / 2] && c.read_word(reason) == 3,
              "reader opposite permutation");
    }
    Case tied;
    tied.vectors[0] = {1, 0, 0};
    check(tied.run() == 0u, "earlier equal score wins even at index zero");
    Case none;
    none.bytes[current + 3] = 1;
    none.vectors[3] = {5, 0, 0};
    check(!none.run() && none.trials.size() == 6 && none.writes.empty(),
          "35 degrees excludes fourth, exact four cannot win");
    Case last;
    last.bytes[current + 3] = 1;
    last.put(context + 0x1010, bits(-36));
    last.vectors[3] = {5, 0, 0};
    last.vectors[6] = {0, 0, 11};
    last.vectors[7] = {0, 0, 10};
    check(last.run() == 3u, "fourth pose with relaxed bound");
    Case strict;
    strict.bytes[current + 3] = 1;
    strict.put(context + 0x1010, bits(36));
    strict.vectors[3] = {5, 0, 0};
    strict.vectors[6] = strict.vectors[7] = {11, 0, 0};
    check(!strict.run(), "fourth must beat ten");
    Case scaled;
    scaled.put(current + 0x220, bits(0.25f));
    scaled.put(current + 0x1E8, bits(0.5f));
    scaled.put(context + 0x84, bits(2));
    scaled.put(state + 0xF8, bits(-0.01f));
    scaled.put(state + 0xFC, bits(0));
    scaled.put(state + 0xA4, bits(0.5f));
    check(scaled.run() == 1u && scaled.powers.size() == 1 && std::isinf(scaled.powers[0]) &&
              scaled.powers[0] > 0,
          "negative first lane clamps to zero before blend");
    Case bounded;
    bounded.put(current + 0x220, bits(0.25f));
    bounded.put(current + 0x1E8, bits(0.5f));
    bounded.put(context + 0x84, bits(2));
    bounded.put(state + 0xF8, bits(1.01f));
    bounded.put(state + 0xFC, bits(-0.25f));
    bounded.put(state + 0xA4, bits(0.25f));
    check(bounded.run() == 1u && bounded.powers == std::vector<double>{(0.25f / 1.1f) / 0.75f},
          "upper and lower speed clamps precede interpolation, scale floored");
    check(scaled.angles == std::vector<double>{0.5, -0.5}, "two separate acos arguments");
    check(std::abs(scaled.trials[0] - 1.0f / 3) < 1e-6f &&
              std::abs(scaled.trials[1] - 1.0f / 6) < 1e-6f,
          "derived trial turns");
}

void gates() {
    for (U i = 0; i < 17; ++i) {
        Case c;
        c.put(current + 0x40, 2);
        switch (i) {
            case 0:
                c.bytes[current + 1] = 1;
                break;
            case 1:
                c.input.relation = 1;
                break;
            case 2:
                c.input.query_13c = 1;
                break;
            case 3:
                c.input.previous = 0;
                break;
            case 4:
                c.bytes[profile + 0x5EE] = 1;
                break;
            case 5:
                c.bytes[current + 0x38] = 2;
                break;
            case 6:
                c.bytes[previous + 0x38] = 0;
                break;
            case 7:
                c.put(current + 0x1C, bits(1));
                break;
            case 8:
                c.put(object + 0x424, 0);
                break;
            case 9:
                c.put(current + 0x228, bits(0.0005f));
                break;
            case 10:
                c.put(previous + 0x218, 8);
                break;
            case 11:
                c.put(current + 0x1E8, bits(0.001f));
                break;
            case 12:
                c.put(current + 0x6C, bits(15.015625f));
                break;
            case 13:
                c.put(previous + 0x220, bits(1.032f));
                break;
            case 14:
                c.put(previous + 0x1C, bits(30.01f));
                break;
            case 15:
                c.put(current + 0x370, bits(0.002f));
                c.put(previous + 0x1C, bits(15.1f));
                break;
            case 16:
                c.put(current + 0x370, bits(0.002f));
                c.put(previous + 0x24, bits(10));
                break;
        }
        check(!c.run() && c.writes.empty() && c.trials.empty(), "gate did not reject");
    }
    for (bool directional : {false, true}) {
        Case c;
        c.put(current + 0x40, 2);
        c.put(current + 0x370, bits(directional ? 0.002f : 0.001f));
        c.put(previous + 0x1C, bits(directional ? 15.0f : -30.0f));
        c.put(previous + 0x220, bits(1.03125f));
        check(c.run() == 1u, "inclusive speed and weight thresholds");
    }
    Case bypass;
    bypass.put(current + 0x40, 2);
    bypass.bytes[current + 5] = 1;
    bypass.put(previous + 0x1C, bits(100));
    check(bypass.run() == 1u, "byte five bypass");
}

void lifetime() {
    Case c;
    c.change_inputs = true;
    c.put(index_cell, 0xFFFFFFFFu);
    c.put(count_cell, 8);
    const U last = ring + 7 * 20;
    check(c.run() == 1u && c.read_word(last) == bits(-135), "late yaw and wrapped slot");
    check(c.read_word(index_cell) == 0 && c.read_word(count_cell) == 8 && c.writes.back() == index_cell,
          "wrapped cursor and saturated count");
    check(c.read(-135) == 1 && c.read_word(reason) == 2, "reader starts at wrapped slot seven");
    c.put(context + 0xF64, 0xABCD);
    fc::reset_resolver_samples_ordinary(context, c);
    for (U i = ring; i <= count_cell; i += 4)
        check(c.read_word(i) == 0, "reset extent");
    check(c.read_word(context + 0xF64) == 0xABCD && c.read_word(context + 0x1010) == bits(35),
          "reset preserves neighboring cells");
    Case signed_count;
    signed_count.put(count_cell, 0xFFFFFFFFu);
    check(signed_count.run() == 1u && signed_count.read_word(count_cell) == 0,
          "signed comparison and wrapping count");
    Case partial;
    partial.fail_write = ring + 8;
    bool failed = false;
    try {
        (void)partial.run();
    } catch (Failure&) {
        failed = true;
    }
    check(failed && partial.writes.back() == ring + 16 && !partial.read_word(index_cell),
          "partial publication");
    Case interrupted;
    interrupted.fail_trial = 6;
    failed = false;
    try {
        (void)interrupted.run();
    } catch (Failure&) {
        failed = true;
    }
    check(failed && interrupted.writes.empty(), "late trial failure must prevent publication");
    Case bad;
    bad.put(state + 0x1E4, 24);
    failed = false;
    try {
        (void)bad.run();
    } catch (const fc::UnsupportedResolverSamplePath&) {
        failed = true;
    }
    check(failed && bad.trials.empty(), "unsupported channel");
}
} // namespace

int main() {
    try {
        publication();
        ranking();
        gates();
        lifetime();
        std::cout << "Resolver samples passed " << checks << " checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Resolver samples failed after " << checks << " checks: " << e.what() << '\n';
    } catch (Failure&) {
        std::cerr << "Unexpected dependency after " << checks << " checks\n";
    }
    return 1;
}
