#include "fc/text_setting_import.hpp"

#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
using namespace fc::text_import;
using Value = Setting::Value;
using Ids = std::vector<ControlId>;
unsigned checks{};

void check(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
    ++checks;
}

Control make_control(bool over) {
    Control c{1, Setting{"default"}, {{99, 0, true, "stale", true, "preexisting", 6, true}}};
    c.text.import_value_prefix(Value{std::string("stored")});
    c.text.write(std::string("override-heap-test"), true, 77);
    if (!over)
        c.text.clear_override();
    return c;
}

void value_matrix() {
    struct Case {
        std::optional<Value> value;
        std::string expected;
        bool wrong{};
    };

    const Case cases[] = {{std::nullopt, "stored"},
                          {std::string("stored"), "stored"},
                          {std::string("next"), "next"},
                          {std::string(), ""},
                          {std::string("a\0b", 3), std::string("a\0b", 3)},
                          {std::string(600, 'x'), std::string(600, 'x')},
                          {true, "stored", true},
                          {std::int64_t{42}, "stored", true},
                          {std::monostate{}, "stored", true}};
    for (const auto& row : cases) {
        for (bool over : {false, true}) {
            auto c = make_control(over);
            Registry registry{{1, 2, 1}, {2, 1, 2, 1}, true};
            const auto before = c.bindings;
            const auto capacity = c.bindings.capacity();
            std::string order;
            auto see_text = [&] {
                check(c.text.stored() == row.expected && c.text.initial() == "default", "visible text");
                check(!c.text.override_value() && c.text.owner_token() == 77, "override and owner");
            };
            auto child = [&](char which) {
                order += which;
                see_text();
                check(!c.imported && !c.dirty && c.bindings == before, "child before marker and clear");
            };
            Callbacks cb{[&] { child('A'); }, [&] { child('B'); },
                         [&](const std::string& text) {
                             order += 'N';
                             see_text();
                             check(&text == &c.text.stored() && c.imported && c.dirty,
                                   "stored reference after +58");
                             check(c.bindings.empty() && registry.members == Ids{2} &&
                                       registry.row_owners == Ids{2, 2} && registry.flag51,
                                   "unregister before notify");
                         }};
            bool rejected = false;
            try {
                c.import_ordinary({row.value, true, true, {}}, registry, cb);
            } catch (const std::invalid_argument&) {
                rejected = true;
            }
            check(rejected == row.wrong && order == (row.wrong ? "" : "ABN"), "value path order");
            see_text();
            check(c.bindings.capacity() == capacity, "no shrink on clear");
            if (row.wrong) {
                check(!c.imported && !c.dirty && c.bindings == before, "wrong type stops at prefix");
                check(registry.members == Ids{1, 2, 1} && registry.row_owners == Ids{2, 1, 2, 1} &&
                          registry.flag51,
                      "wrong type preserves registry");
            }
        }
    }
}

void gates() {
    for (unsigned fields = 0; fields < 4; ++fields) {
        for (unsigned children = 0; children < 4; ++children) {
            auto c = make_control(true);
            Registry r{{1}, {1}, true};
            std::string order;
            Callbacks cb;
            if (children & 1)
                cb.child78 = [&] { order += 'A'; };
            if (children & 2)
                cb.child74 = [&] { order += 'B'; };
            cb.on_text = [&](const std::string&) { order += 'N'; };
            c.import_ordinary({{}, bool(fields & 1), bool(fields & 2), {}}, r, cb);
            const std::string expected[] = {"N", "AN", "BN", "ABN"};
            check(order == expected[fields & children], "each child requires pointer and field");
            check(c.imported && c.dirty && !r.flag51 && r.members.empty() && r.row_owners.empty(),
                  "marker independent of children; last member removed");
        }
    }
    for (bool suppressed : {false, true}) {
        for (bool listener : {false, true}) {
            for (bool dirty : {false, true}) {
                auto c = make_control(false);
                c.suppressed = suppressed;
                c.dirty = dirty;
                Registry r;
                unsigned calls = 0;
                Callbacks cb;
                cb.child74 = [&] { c.text.write(std::string("from-child"), true, 9); };
                if (listener)
                    cb.on_text = [&](const std::string&) { ++calls; };
                c.import_ordinary({{}, false, true, {}}, r, cb);
                check(c.imported && !c.text.override_value() && c.text.owner_token() == 9,
                      "+40 clears a fresh override even when suppressed");
                check(c.dirty == (dirty || !suppressed),
                      "guard preserves dirty; no listener still marks");
                check(calls == unsigned(listener && !suppressed), "optional callback gate");
            }
        }
    }
}

void rebuild() {
    auto c = make_control(true);
    Registry r{{2}, {2, 1}, true};
    Input input{std::string("next"),
                true,
                false,
                {{0, 0, true, "skip", true, "zero"},
                 {-1, 1, true, "skip", true, "negative"},
                 {16, 2, true, "new", true, "first", 0},
                 {17, 1, false, "new", true, "duplicate", 0},
                 {18, -1, true, "new", true, "upper", 4},
                 {19, 1, false, "new", true, "outside", 5},
                 {20, 0, true, "kept", false, "inactive", 3, true, 9.0f}}};
    unsigned calls = 0;
    Callbacks cb;
    cb.child78 = [&] { check(c.text.stored() == "next", "child sees value before old text wins"); };
    cb.on_text = [&](const std::string& value) {
        ++calls;
        check(value == "first" && c.text.initial() == "default" && !c.text.override_value(),
              "lowest matched rank wins; no override or default replacement");
        check(r.members == Ids{2, 1} && r.row_owners == Ids{2, 1} && r.flag51, "registered once");
        check(c.bindings.size() == 5 && !c.bindings[0].active && c.bindings[1].active &&
                  !c.bindings[2].active && !c.bindings[2].rank && c.bindings[3].active,
              "one first match per rank; count accepted records only");
    };
    c.import_ordinary(input, r, cb);
    c.import_ordinary(input, r, cb);
    check(calls == 2 && input.bindings[2].active, "repeat rebuild, not append or input mutation");
    check(c.bindings[0].key == 160 && c.bindings[1].key == 162 && c.bindings[2].key == 164 &&
              c.bindings[3].key == 19,
          "modifier mapping");
    check(c.bindings[4] == Binding{20, 0, true, "kept", false, "inactive", 3}, "fresh runtime fields");
    check(c.text.export_value_leaf().second == "first", "export unchanged");

    input.bindings = {{5, 0, false, "new", true, "earlier", 99},
                      {6, 1, false, "new", true, "ranked", 1},
                      {7, 0, false, "new", true, std::string("last\0text", 9), -1}};
    input.value.reset();
    c.import_ordinary(input, r);
    check(c.text.stored() == std::string("last\0text", 9), "mode zero follows ranked even if missing");
    for (const auto& b : c.bindings)
        check(!b.active && !b.rank && !b.flag14, "consume clears three fields");
    check(r.members == Ids{2, 1}, "inactive but nonempty stays registered");
    input.bindings = {{12, 1, false, "unused", true, "", 0}};
    c.import_ordinary(input, r);
    check(c.text.stored().empty(), "absent old text defaults to empty");
    input.bindings = {{-1, 1, false, "invalid", true, "unused", 0}};
    c.import_ordinary(input, r);
    check(c.bindings.empty() && r.members == Ids{2} && r.row_owners == Ids{2}, "all keys rejected");
}

void intermediate_states() {
    using At = Observation::At;
    for (const std::string& fresh : {std::string("from-child"), std::string()}) {
        auto c = make_control(true);
        Registry registry{{2, 1, 1}, {1, 2, 1}, false};
        Callbacks cb;
        cb.child74 = [&] { c.text.write(fresh, true, 9); };
        Trace trace;
        Input input{
            std::string("incoming"),
            false,
            true,
            {{16, 1, true, "new", true, "ranked", 1}, {17, 0, false, "new", true, "restored", 0}}};
        c.import_ordinary(input, registry, cb, &trace);
        check(trace == Trace{{At::ranked, "ranked", fresh},
                             {At::zero, "restored", fresh},
                             {At::sync, "restored", fresh},
                             {At::slot40, "restored", fresh},
                             {At::gate, "restored", {}}},
              "binding writes must preserve a child override until slot +40");
        check(c.text.owner_token() == 9 && !c.text.override_value(), "clear retains the child's token");
        check(registry.members == Ids{2, 1, 1} && registry.row_owners == Ids{1, 2, 1} &&
                  registry.flag51,
              "registration avoids appending, not repairing existing duplicates");
    }
}

void notification_only() {
    auto c = make_control(true);
    c.bindings.push_back({8, 1, false, "new", true, "ignored", 1});
    unsigned calls = 0;
    Callbacks cb;
    cb.on_text = [&](const std::string& value) {
        ++calls;
        check(!c.imported && c.dirty && !c.text.override_value(), "slot +40 without base import");
        check(value == "stored" && !c.bindings[0].active && !c.bindings[0].rank &&
                  !c.bindings[0].flag14 && c.bindings[1].active,
              "snapshot restored, edits retained");
    };
    Trace trace;
    c.notify_change(cb, &trace);
    using At = Observation::At;
    check(trace == Trace{{At::slot40, "stored", "override-heap-test"},
                         {At::zero40, "preexisting", {}},
                         {At::gate, "stored", {}}},
          "standalone +40 temporarily selects the old value, then restores stored");
    check(calls == 1, "standalone notification");
}
} // namespace

int main() {
    try {
        value_matrix();
        gates();
        rebuild();
        intermediate_states();
        notification_only();
        std::cout << "{\"passed\":true,\"semantic_checks\":" << checks
                  << ",\"target_code_executed\":false}\n";
    } catch (const std::exception& error) {
        std::cerr << "check " << checks + 1 << ": " << error.what() << '\n';
        return 1;
    }
}
