// Offline fixture adapter, not a parser for a product configuration.
#include "fc/text_setting_import.hpp"

#include <bit>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {
using namespace fc::text_import;

std::string pack(const std::string& s) {
    constexpr char digits[] = "0123456789abcdef";
    std::string out = "s";
    for (unsigned char c : s) {
        out += digits[c >> 4];
        out += digits[c & 15];
    }
    return out;
}

std::string unpack(const std::string& token) {
    auto digit = [](char c) {
        if ('0' <= c && c <= '9')
            return c - '0';
        if ('a' <= c && c <= 'f')
            return c - 'a' + 10;
        throw std::runtime_error("invalid hex digit");
    };
    if (token.size() % 2 == 0 || token.front() != 's')
        throw std::runtime_error("expected s followed by hex byte pairs");
    std::string text;
    for (std::size_t i = 1; i < token.size(); i += 2)
        text += static_cast<char>(16 * digit(token[i]) + digit(token[i + 1]));
    return text;
}

std::vector<ControlId> ids(const std::string& token) {
    if (token.empty() || token.front() != 'i' || token.find_first_not_of("12", 1) != std::string::npos)
        throw std::runtime_error("invalid control list");
    std::vector<ControlId> out;
    for (std::size_t i = 1; i < token.size(); ++i)
        out.push_back(static_cast<ControlId>(token[i] - '0'));
    return out;
}

std::string pack_ids(const std::vector<ControlId>& values) {
    std::string out = "i";
    for (auto id : values)
        out += std::to_string(id);
    return out;
}

const char* label(Observation::At at) {
    using At = Observation::At;
    switch (at) {
        case At::ranked:
            return "ranked";
        case At::zero:
            return "zero";
        case At::sync:
            return "sync";
        case At::slot40:
            return "slot40";
        case At::zero40:
            return "zero40";
        case At::gate:
            return "gate";
    }
    throw std::logic_error("unknown observation");
}

void replay(const std::string& row, bool phases) {
    std::istringstream in(row);
    std::string name, value, members, owners;
    bool over, suppressed, listener, dirty, imported, direct, reoverride;
    int children, fields, prior, count;
    if (!(in >> name >> value >> over >> children >> fields >> suppressed >> listener >> dirty >>
          imported >> prior >> members >> owners >> direct >> reoverride >> count) ||
        children < 0 || children > 3 || fields < 0 || fields > 3 || prior < 0 || prior > 2 ||
        count < 0 || count > 7)
        throw std::runtime_error("invalid fixture header");

    Control c{1, Setting{"default"}, {}, imported, dirty, suppressed};
    c.text.import_value_prefix(std::string("stored"));
    c.text.write(std::string("override-heap-test"), true, 77);
    if (!over)
        c.text.clear_override();
    for (int i = 0; i < prior; ++i)
        c.bindings.push_back(
            {99 + i, 0, true, "old-candidate-heap", true, "preexisting" + std::to_string(i), 6, true});
    Registry registry{ids(members), ids(owners), members.size() > 1};
    Input input;
    if (value == "bool")
        input.value = true;
    else if (value == "num")
        input.value = std::int64_t{42};
    else if (value == "null")
        input.value = std::monostate{};
    else if (value != "missing")
        input.value = unpack(value);
    input.has_field78 = (fields & 1) != 0;
    input.has_field74 = (fields & 2) != 0;
    for (int i = 0; i < count; ++i) {
        Binding b;
        std::string old_text, new_text;
        if (!(in >> b.key >> b.mode >> b.show_in_binds >> b.active >> old_text >> new_text >> b.rank))
            throw std::runtime_error("invalid binding");
        b.old_value = unpack(old_text);
        b.new_value = unpack(new_text);
        input.bindings.push_back(std::move(b));
    }
    std::string extra;
    if (in >> extra)
        throw std::runtime_error("unexpected trailing field");

    std::ostringstream out;
    out << name;
    const auto snap = [&](const char* tag) {
        const auto& override_value = c.text.override_value();
        out << ' ' << tag << ' ' << pack(c.text.stored()) << ' ' << pack(c.text.initial()) << ' '
            << (override_value ? pack(*override_value) : "-") << ' ' << c.text.owner_token() << ' '
            << c.imported << ' ' << c.dirty << ' ' << c.bindings.size() << ' '
            << pack_ids(registry.members) << ' ' << pack_ids(registry.row_owners) << ' '
            << registry.flag51;
    };
    Callbacks callbacks;
    if (children & 1)
        callbacks.child78 = [&] { snap("78"); };
    if (children & 2)
        callbacks.child74 = [&] {
            snap("74");
            if (reoverride)
                c.text.write(std::string("from-child"), true, 77);
        };
    if (listener)
        callbacks.on_text = [&](const std::string& text) {
            if (&text != &c.text.stored())
                throw std::logic_error("expected a reference to stored");
            snap("notify");
        };
    Trace trace;
    try {
        if (direct)
            c.notify_change(callbacks, phases ? &trace : nullptr);
        else
            c.import_ordinary(input, registry, callbacks, phases ? &trace : nullptr);
        snap("ok");
    } catch (const std::invalid_argument&) {
        snap("error");
    }
    if (phases) {
        std::cout << name;
        for (const auto& step : trace)
            std::cout << ' ' << label(step.at) << ' ' << pack(step.stored) << ' '
                      << (step.override_value ? pack(*step.override_value) : "-");
        std::cout << '\n';
        return;
    }
    for (const auto& b : c.bindings)
        out << " B " << b.key << ' ' << static_cast<std::uint32_t>(b.mode) << ' ' << b.show_in_binds
            << ' ' << b.active << ' ' << static_cast<std::uint32_t>(b.rank) << ' ' << b.flag14 << ' '
            << std::bit_cast<std::uint32_t>(b.field18) << ' ' << pack(b.new_value) << ' '
            << pack(b.old_value);
    std::cout << out.str() << '\n';
}
} // namespace

int main(int argc, char** argv) {
    if (argc > 2 || (argc == 2 && std::string_view(argv[1]) != "--phases")) {
        std::cerr << "usage: text_replay [--phases]\n";
        return 2;
    }
    std::size_t line = 0;
    std::string row;
    try {
        while (std::getline(std::cin, row)) {
            ++line;
            replay(row, argc == 2);
        }
        if (line == 0 || !std::cin.eof() || !std::cout.flush())
            throw std::runtime_error("missing input or stream failure");
    } catch (const std::exception& error) {
        std::cerr << "fixture line " << line << ": " << error.what() << '\n';
        return 2;
    }
}
