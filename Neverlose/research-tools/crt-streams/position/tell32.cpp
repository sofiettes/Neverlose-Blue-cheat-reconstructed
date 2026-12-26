#include "entries.hpp"
#include "fixtures.hpp"

namespace {
using namespace position;

enum class Kind { ordinary, sentinel, negative, overflow, prior };

// The indices are one-based and preserve repeated inputs in occurrence order.
// The three service strings come from the corresponding saved caller paths.
struct Comparison {
    std::size_t wide_index, narrow_index;
    Offset full;
    Word low;
    Kind kind;
    const char* forward;
    const char* owned;
    const char* borrowed;
};
#include "fixtures/pairs.inc"

constexpr ThreadErrors initial{0x21436587, 0x10203040};

const Example& row(std::size_t index, Route route) {
    check(index && index <= std::size(examples), "Bad worker row");
    const auto& q = examples[index - 1];
    check(q.route == route, "Bad worker route");
    return q;
}

void forward(const Comparison& expected, const Example& q) {
    Fixture f(q);
    auto errors = initial;
    Tell32 api(f.device, errors);
    const auto value = api.forward_position(q.present ? &f.stream : nullptr, f.context);
    const auto& seen = api.last();
    check(value == expected.full && value == q.result, "Forwarded result lost bits");
    check(api.idle() && !seen.at_release && !seen.finished, "Unexpected ownership on forward");
    check(seen.route.calls == expected.forward, "Forward path");
    check(f.context.error == q.error && f.context.dirty == q.dirty, "Forward context");
    check(errors == initial, "Forward published a thread error");
    f.verify(q);
}

void narrow(const Comparison& expected, const Example& q, bool borrow) {
    Fixture f(q);
    auto errors = initial;
    Tell32 api(f.device, errors);
    const auto before = f.context;
    auto* stream = q.present ? &f.stream : nullptr;
    const auto value = borrow ? api.tell_locked(stream, f.context) : api.tell_stream(stream);
    const auto& seen = api.last();
    check(value == expected.low && value == q.result, "Narrow return word");
    check(api.idle() && seen.route.calls == (borrow ? expected.borrowed : expected.owned),
          "Narrow lock, validation or publication order");

    Context pending = borrow ? before : Context{};
    if (q.dirty)
        pending = {q.error, 1};
    if (borrow) {
        check(!seen.finished && f.context == pending, "Borrowed context ownership");
    } else {
        check(seen.finished == pending && f.context == before, "Local context ownership");
    }
    const Word primary = !borrow && q.dirty ? q.error : initial.primary;
    check(errors == ThreadErrors{primary, initial.secondary}, "Thread errors after narrow return");

    if (q.present) {
        check(seen.at_release == Release{expected.low, initial, pending},
              "Return word, pending error or publication before unlock");
        f.verify(q);
    } else {
        check(!seen.at_release && f.stream.count == q.count, "Null stream reached release");
        check(f.device.worker.calls.empty() && f.device.helper.calls.empty() &&
                  f.device.seeks.empty() && !f.device.reads,
              "Null stream reached the narrow worker");
    }
}

struct Totals {
    Word ordinary = 0, sentinel = 0, negative = 0, overflow = 0, prior = 0;
    Word nulls = 0, published = 0, locked = 0;

    void tally(const Comparison& test, const Example& full, const Example& low) {
        check(full.present == low.present && full.final_count == low.final_count, "Pairing");
        check(test.low == (test.kind == Kind::overflow ? failure : Word(test.full)), "Low word");
        check(bool(full.dirty) == (test.kind == Kind::prior), "Earlier error flag");
        check(bool(low.dirty) == (test.kind == Kind::prior || test.kind == Kind::overflow),
              "Narrow error flag");
        switch (test.kind) {
        case Kind::ordinary:
            ++ordinary;
            break;
        case Kind::sentinel:
            ++sentinel;
            break;
        case Kind::negative:
            ++negative;
            break;
        case Kind::overflow:
            ++overflow;
            break;
        case Kind::prior:
            ++prior;
            break;
        }
        published += low.dirty;
        if (low.present)
            locked += 2;
        else
            ++nulls;
    }
};

void compare() {
    static_assert(std::size(comparisons) == 1349);
    Totals counts;
    for (const auto& test : comparisons) {
        try {
            const auto& full = row(test.wide_index, Route::wide);
            const auto& low = row(test.narrow_index, Route::narrow);
            forward(test, full);
            narrow(test, low, false);
            narrow(test, low, true);
            counts.tally(test, full, low);
        } catch (const std::exception& e) {
            throw std::runtime_error("Rows " + std::to_string(test.wide_index) + " and " +
                                     std::to_string(test.narrow_index) + " failed. " + e.what());
        }
    }
    check(counts.ordinary == 314 && counts.sentinel == 344 && counts.negative == 77,
          "Clean return classes");
    check(counts.prior == 129 && counts.nulls == 1 && counts.overflow == 485 &&
              counts.published == 614 && counts.locked == 2696,
          "Publication or release totals");
    std::cout
        << "Matched 4047 calls on 1349 paired inputs with 2696 lock and release pairs.\n"
        << "Published 614 primary errors from 485 overflows, 128 worker errors and one null stream.\n";
}

// Additional model tests deliberately share a thread and device across calls.
// A stale pending error must survive clean borrowed calls, and a fresh owned
// call must leave the prior thread error alone unless it produces a new one.
void reuse(ThreadErrors initial_errors, Context context) {
    Stream first, second;
    first.count = 3;
    Device device;
    auto errors = initial_errors;
    Tell32 api(device, errors);

    const auto original = context;
    device.position = 100;
    check(api.tell_locked(&first, context) == 97 && context == original && errors == initial_errors,
          "Clean borrow changed caller state");
    device.position = 0x100000005ull;
    check(api.forward_position(&second, context) == device.position && context == original &&
              !api.last().at_release && errors == initial_errors,
          "Wide pass-through after borrow");
    check(api.tell_locked(&second, context) == failure && context == Context{22, 1} &&
              errors == initial_errors && !api.last().finished,
          "Borrowed overflow");

    // A subtraction can also produce all ones without creating an error.
    device.position = 2;
    check(api.tell_stream(&first) == failure && api.last().finished == Context{} &&
              errors == initial_errors,
          "All ones spuriously published");
    check(api.tell_stream(nullptr) == failure && api.last().finished == Context{22, 1} &&
              !api.last().at_release && errors == ThreadErrors{22, initial_errors.secondary},
          "Owned null call");

    device.position = 0x7fffffffu;
    check(api.tell_stream(&second) == 0x7fffffffu && api.last().finished == Context{} &&
              api.last().route.calls ==
                  "init frame acquire narrow save release_helper release finish" &&
              errors == ThreadErrors{22, initial_errors.secondary} && api.idle(),
          "Stale publication");
    check(device.seeks.size() == 5 && device.reads == 0, "Device call count");
}

void repeated_calls() {
    constexpr Word primary[] = {0, 7, 22, failure};
    constexpr Word secondary[] = {0, 0x10203040, failure};
    constexpr Context contexts[] = {{0, 0}, {0x87654321, 1}};
    for (auto p : primary)
        for (auto s : secondary)
            for (auto context : contexts)
                reuse({p, s}, context);
    std::cout << "Checked 144 further calls across 24 reused thread states.\n";
}
} // namespace

int main() {
    try {
        compare();
        repeated_calls();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
