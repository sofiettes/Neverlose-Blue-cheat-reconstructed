#include "fc/text_setting_fields.hpp"

#include <array>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <utility>

namespace {
using namespace fc::text_import;
using Json = nlohmann::json;
constexpr std::array fields{"none", "document",      "text",   "element",   "key", "new_value",
                            "mode", "show_in_binds", "active", "old_value", "rank"};
constexpr std::array phases{"ranked", "zero", "sync", "slot40", "zero40", "gate"};

void require(bool condition, const std::string& message) {
    if (!condition)
        throw std::runtime_error(message);
}

Json optional_text(const std::optional<std::string>& text) {
    return text ? Json(*text) : Json(nullptr);
}

Json ids(const std::vector<ControlId>& input) {
    auto out = Json::array();
    for (const auto id : input)
        out.push_back(id == 1 ? "self" : "peer");
    return out;
}

Json snapshot(const Control& c, const Registry& r) {
    return Json::array({c.text.stored(), c.text.initial(), optional_text(c.text.override_value()),
                        c.text.owner_token(), int(c.imported), int(c.dirty), c.bindings.size(),
                        ids(r.members), ids(r.row_owners), int(r.flag51)});
}

void replay(const Json& test) {
    const auto& seed = test.at("seed");
    const auto& doc = test.at("doc");
    const auto name = test.at("name").get<std::string>();
    Control c{1, Setting("default"), {}};
    c.text.write(std::string("stored"));
    c.text.write(std::string("override-heap-test"), true, 77);
    if (!seed.at("over").get<bool>())
        c.text.clear_override();
    c.bindings.reserve(seed.at("capacity").get<std::size_t>());
    if (seed.at("oldcount") == 1)
        c.bindings.push_back({99, 0, true, "old-candidate-heap", true, "preexisting0", 6, true});
    else
        require(seed.at("oldcount") == 0, name + ": unknown initial vector");
    c.imported = seed.at("initial_imported").get<bool>();
    c.dirty = seed.at("initial_dirty").get<bool>();
    c.suppressed = seed.at("busy").get<bool>();
    Registry registry{{}, {1}, seed.at("member").get<bool>()};
    if (registry.flag51)
        registry.members.push_back(1);

    auto calls = Json::array();
    FieldCallbacks hooks;
    const auto kids = seed.at("kids").get<int>();
    if (kids & 1)
        hooks.child78 = [&](const Json& node) {
            require(&node == &doc.at("4050482150"), name + ": child78 argument");
            calls.push_back(Json::array({"78", snapshot(c, registry)}));
        };
    if (kids & 2)
        hooks.child74 = [&](const Json& node) {
            require(&node == &doc.at("255668804"), name + ": child74 argument");
            calls.push_back(Json::array({"74", snapshot(c, registry)}));
            if (seed.at("reoverride").get<bool>())
                c.text.write(std::string("from-child"), true, 77);
        };
    if (seed.at("listener").get<bool>())
        hooks.on_text = [&](const std::string& stored) {
            require(&stored == &c.text.stored(), name + ": listener argument");
            calls.push_back(Json::array({"notify", snapshot(c, registry)}));
        };

    Trace trace;
    const auto result = import_fields(c, doc, registry, hooks, &trace);
    const auto compare = [&](const char* key, const Json& actual) {
        const auto& expected = test.at(key);
        if (actual != expected)
            throw std::runtime_error(name + ": " + key + " expected " + expected.dump() + ", got " +
                                     actual.dump());
    };
    compare(
        "stop",
        Json::array({static_cast<int>(result.stop), fields.at(static_cast<std::size_t>(result.field)),
                     result.element ? Json(*result.element) : Json(nullptr), result.completed}));
    compare("calls", calls);
    compare("state", snapshot(c, registry));
    auto rows = Json::array();
    for (const auto& b : c.bindings)
        rows.push_back(Json::array({b.key, b.mode, int(b.show_in_binds), b.new_value, int(b.active),
                                    b.old_value, b.rank, int(b.flag14), b.field18}));
    compare("rows", rows);
    auto observations = Json::array();
    for (const auto& point : trace)
        observations.push_back(Json::array({phases.at(static_cast<std::size_t>(point.at)), point.stored,
                                            optional_text(point.override_value)}));
    compare("phases", observations);
}

// Model-only boundary tests, not reference observations.
void check_boundaries() {
    Registry registry;
    Control c{1, Setting("before"), {}};
    const Trace sentinel{{Observation::At::gate, "existing", std::nullopt}};
    auto trace = sentinel;
    const auto invalid = import_fields(c, Json::array(), registry);
    require(invalid.stop == Stop::unsupported && invalid.field == Field::document && !c.imported,
            "non-object document must be out of scope");

    const Json row{{"193496974", 16}, {"192822961", "new"}, {"2090515018", 1}, {"3307068363", false}};
    for (const auto& [key, field] : std::array{
             std::pair{"193496974", Field::key}, std::pair{"192822961", Field::new_value},
             std::pair{"2090515018", Field::mode}, std::pair{"3307068363", Field::show_in_binds}}) {
        auto partial = row;
        partial.erase(key);
        const Json input{{"254269077", Json::array({partial})}};
        const auto r = import_fields(c, input, registry, {}, &trace);
        require(r.stop == Stop::unsupported && r.field == field && r.element == 0 && r.completed == 0 &&
                    c.bindings.size() == (field == Field::key ? 0u : 1u) && trace == sentinel &&
                    !c.dirty,
                "unconfirmed missing field was interpreted as a native error");
    }

    c.imported = false;
    const Json doc{{"277698370", "after"}, {"4050482150", nullptr}, {"255668804", false}};
    FieldCallbacks hooks;
    hooks.child78 = [](const Json& node) {
        require(node.is_null(), "null child was not forwarded");
        throw std::invalid_argument("child");
    };
    hooks.child74 = [](const Json&) { throw std::runtime_error("unexpected second child"); };
    try {
        (void)import_fields(c, doc, registry, hooks, &trace);
        throw std::runtime_error("child error swallowed");
    } catch (const std::invalid_argument& e) {
        require(std::string(e.what()) == "child" && !c.imported && c.text.stored() == "after" &&
                    c.bindings.size() == 1 && trace == sentinel,
                "wrong child failure boundary");
    }

    hooks = {};
    hooks.on_text = [](const auto&) { throw std::invalid_argument("listener"); };
    try {
        (void)import_fields(c, doc, registry, hooks, &trace);
        throw std::runtime_error("listener error swallowed");
    } catch (const std::invalid_argument& e) {
        require(std::string(e.what()) == "listener" && c.imported && c.dirty && c.bindings.empty() &&
                    trace.size() == 4 && trace.front() == sentinel.front() &&
                    trace.back().at == Observation::At::gate,
                "wrong listener failure boundary");
    }

    Input input{std::nullopt, true, true, {}};
    bool second = false;
    Callbacks typed;
    typed.child78 = [&] { input.has_field74 = false; };
    typed.child74 = [&] { second = true; };
    c.import_ordinary(input, registry, typed);
    require(!second, "typed child74 presence was cached before child78");

    hooks.child74 = [](const Json&) { throw std::runtime_error("stale child74"); };
    hooks.child78 = [&](const Json&) {
        hooks.child74 = {};
        hooks.on_text = {};
    };
    c.dirty = false;
    const auto removed = import_fields(c, doc, registry, hooks);
    require(removed.stop == Stop::returned && c.dirty, "callback removal disrupted import");

    std::string order;
    hooks.child78 = [&](const Json&) {
        hooks.child74 = [&](const Json&) {
            order += "74";
            hooks.on_text = [&](const auto&) { order += " notify"; };
        };
    };
    const auto added = import_fields(c, doc, registry, hooks);
    require(added.stop == Stop::returned && order == "74 notify", "new callbacks were not observed");
}
} // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "expected a synthetic JSONL fixture path");
        std::ifstream file(argv[1]);
        require(file.is_open(), "fixture open failed");
        std::set<std::string> names;
        std::size_t returned = 0, wrong = 0, nonobjects = 0;
        for (std::string line; std::getline(file, line);) {
            const auto test = Json::parse(line);
            require(names.insert(test.at("name").get<std::string>()).second, "duplicate case");
            replay(test);
            const auto code = test.at("stop").at(0).get<int>();
            returned += code == 0;
            wrong += code == 302;
            nonobjects += code == 305;
        }
        require(file.eof() && !file.bad() && names.size() == 60 && returned == 18 && wrong == 34 &&
                    nonobjects == 8,
                "incomplete reference set");
        check_boundaries();
        std::cout << Json{{"passed", true},       {"reference_cases", names.size()},
                          {"ordinary", returned}, {"302", wrong},
                          {"305", nonobjects},    {"model_boundaries", 10}}
                         .dump()
                  << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
