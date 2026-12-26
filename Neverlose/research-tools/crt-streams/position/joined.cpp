#include "fixtures.hpp"

namespace {
void direct(const Example& q) {
    Fixture f(q);
    auto* stream = q.present ? &f.stream : nullptr;
    Offset value = 0;
    switch (q.route) {
    case Route::wide:
        value = worker(stream, f.device, f.context);
        break;
    case Route::narrow:
        value = narrow_position(stream, f.device, f.context);
        break;
    case Route::text:
        value = text_position(f.stream, f.device, q.position);
        break;
    case Route::read:
        value = read_position(f.stream, f.device, q.position, q.offset);
        break;
    }
    check(value == q.result && f.context.error == q.error && f.context.dirty == q.dirty,
          "Direct result or context");
    f.verify(q);
}

void save(const Example& q) {
    Fixture f(q);
    Session<> session(f.stream, f.device);
    Positioning api(session);
    struct Guarded {
        Word before = 0xc0ffee01;
        Pair value{0x11223344, 0x55667788};
        Word after = 0xc0ffee02;
    } output;
    const auto saved = api.save_position(1, &output.value);
    const auto status = q.result == UINT64_MAX ? 0xffffffffu : 0u;
    check(saved.status == status && saved.high == static_cast<Word>(q.result >> 32), "Save status");
    check((Offset{output.value.high} << 32 | output.value.low) == q.result, "Stored words");
    check(output.before == 0xc0ffee01 && output.after == 0xc0ffee02, "Destination guard");
    check(session.idle() && session.trace.calls == "init frame acquire position release finish",
          "Save lock or context order");
    check(session.primary_error == (q.dirty ? q.error : 0x21436587u) &&
              session.secondary_error == 0x10203040 && session.last_context.dirty == q.dirty,
          "Save publication");
    f.verify(q);
}

void run() {
    static_assert(std::size(examples) == 3324);
    Word number = 0, successes = 0, failures = 0, dirty = 0;
    for (const auto& test : examples) {
        ++number;
        try {
            direct(test);
            if (test.route == Route::wide && test.present) {
                save(test);
                test.result == UINT64_MAX ? ++failures : ++successes;
                dirty += test.dirty;
            }
        } catch (const std::exception& e) {
            throw std::runtime_error("Worker example " + std::to_string(number) + " failed. " +
                                     e.what());
        }
    }
    check(successes == 876 && failures == 472 && dirty == 128, "Save totals");
    std::cout << "Matched 3324 direct rows and 1348 saves, including 128 published errors.\n";
}
} // namespace

int main() {
    try {
        run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
