#include "modes.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using modes::Result;
using modes::Word;
using namespace std::string_view_literals;

void check_both(std::string_view mode, Word flags, Word attributes, bool valid) {
    const Result expected{flags, attributes, valid, !valid, valid ? 77u : 22u};
    const std::vector<std::uint8_t> bytes(mode.begin(), mode.end());
    const std::vector<std::uint16_t> wide(mode.begin(), mode.end());
    if (modes::parse(bytes, 0x800, 77) != expected || modes::parse(wide, 0x800, 77) != expected)
        throw std::runtime_error("Unexpected flags or status for " + std::string(mode));
}

void check_boundaries() {
    check_both("w,\0ccs=UTF-8"sv, 0x301, 2, false);
    check_both("wb+,ccs=UTF\0-8"sv, 0x8302, 4, false);
    check_both("wb+,ccs=UTF-8\0bad"sv, 0x48302, 4, true);
    check_both("wb+,ccs=UTF-8,ccs=UTF-8", 0x48302, 4, false);
    check_both("wb+,ccs=UTF-8\t", 0x48302, 4, false);
    check_both("r,ccS=UTF-8", 0, 1, false);
    check_both("r,ccs= UTF-8   ", 0x40000, 1, true);
}

void check_name(std::string name, Word flag) {
    const std::string prefix = "r,ccs=";
    for (std::size_t length = 0; length < name.size(); ++length)
        check_both(prefix + name.substr(0, length), 0, 1, false);

    // Every letter independently has two forms. Digits and hyphens stay fixed.
    std::vector<std::string> variants{name};
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (name[i] < 'A' || name[i] > 'Z')
            continue;
        const auto count = variants.size();
        for (std::size_t j = 0; j < count; ++j) {
            auto lower = variants[j];
            lower[i] = static_cast<char>(lower[i] + ('a' - 'A'));
            variants.push_back(lower);
        }
    }
    for (const auto& variant : variants)
        check_both(prefix + variant, flag, 1, true);
}

// A wide unit with a low byte of zero or space still counts as trailing data.
template <class Unit> void check_trailing_units() {
    const auto text = "r,ccs=UNICODE "sv;
    std::vector<Unit> mode(text.begin(), text.end());
    for (Word tail = 0; tail <= std::numeric_limits<Unit>::max(); ++tail) {
        mode.back() = static_cast<Unit>(tail);
        const bool valid = tail == 0 || tail == ' ';
        const Result expected{0x10000, 1, valid, !valid, valid ? 77u : 22u};
        if (modes::parse(mode, 0x800, 77) != expected)
            throw std::runtime_error("Unexpected result for trailing unit " + std::to_string(tail));
    }
}
} // namespace

int main() {
    check_boundaries();
    check_name("UTF-8", 0x40000);
    check_name("UTF-16LE", 0x20000);
    check_name("UNICODE", 0x10000);
    check_trailing_units<std::uint8_t>();
    check_trailing_units<std::uint16_t>();
    std::cout << "Matched encoding names, truncated modes and every trailing byte and wide unit.\n";
}
