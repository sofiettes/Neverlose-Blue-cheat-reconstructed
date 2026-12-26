#include "modes.hpp"

#include <charconv>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using modes::Result;
using modes::Word;

Word decimal(std::string_view token) {
    Word value = 0;
    const auto end = token.data() + token.size();
    const auto status = std::from_chars(token.data(), end, value);
    if (status.ec != std::errc{} || status.ptr != end)
        throw std::invalid_argument("Expected an unsigned decimal word");
    return value;
}

template <class Unit> Result read_mode(std::istringstream& stream, Word defaults, Word error) {
    std::vector<Unit> units;
    for (std::string token; stream >> token;) {
        const auto value = decimal(token);
        if (value > std::numeric_limits<Unit>::max())
            throw std::invalid_argument("Code unit exceeds declared width");
        units.push_back(static_cast<Unit>(value));
    }
    return modes::parse(units, defaults, error);
}

Result parse_line(const std::string& line) {
    std::istringstream in(line);
    std::string width, flags, error;
    if (!(in >> width >> flags >> error))
        throw std::invalid_argument("Expected width, default flags and initial error");
    if (width == "1")
        return read_mode<std::uint8_t>(in, decimal(flags), decimal(error));
    if (width == "2")
        return read_mode<std::uint16_t>(in, decimal(flags), decimal(error));
    throw std::invalid_argument("Width must be 1 or 2");
}

void example(std::string_view mode, Word open_flags, Word stream_flags, bool valid) {
    const Result expected{open_flags, stream_flags, valid, !valid, valid ? 77u : 22u};
    const std::vector<std::uint8_t> bytes(mode.begin(), mode.end());
    const std::vector<std::uint16_t> wide(mode.begin(), mode.end());
    if (modes::parse(bytes, 0x800, 77) != expected || modes::parse(wide, 0x800, 77) != expected)
        throw std::runtime_error("Mode differs for " + std::string(mode));
}

void check_update_guard() {
    for (Word access : {2u, 0xffffffffu}) {
        for (Word attributes : {0u, 0xfffffffbu}) {
            modes::detail::Options options;
            const Result initial{access, attributes, false, false, 77};
            options.out = initial;
            if (options.apply('+') || !options.update || options.out != initial)
                throw std::runtime_error("Rejected update must consume only its guard");

            // Remove the flag conflict to isolate the duplicate check.
            options.out.open_flags &= ~2u;
            const Result retry = options.out;
            if (options.apply('+') || !options.update || options.out != retry)
                throw std::runtime_error("A consumed update guard must reject a second attempt");
        }
    }
}

void self_test() {
    check_update_guard();
    example("", 0, 0x800, false);
    example("   ", 0, 0x800, false);
    example(" r ", 0, 1, true);
    example("r++", 2, 4, false);
    example("wxxNN", 0x781, 2, true);
    example("ax", 0x109, 2, false);
    example("w+tDc", 0x4342, 0x804, true);
    example("a+bn", 0x810a, 4, true);
    example("rStR", 0x4020, 1, false);
    example("rTT", 0x1000, 1, false);
    example("wcn", 0x301, 0x802, false);
    example("rbt", 0x8000, 1, false);
    example("rDD", 0x40, 1, false);
    example("r, ccs = utf-8 ", 0x40000, 1, true);
    example("a,ccs=uTf-16Le", 0x20109, 2, true);
    example("w,ccs=UNICODE?", 0x10301, 2, false);
    example("r,CCS=UTF-8", 0, 1, false);
    example("r\t", 0, 1, false);
    example(std::string_view("r\0z", 3), 0, 1, true);
    if (parse_line("2 44 66 370") != Result{0, 44, false, true, 22} ||
        parse_line("1 44 66 114 0 255") != Result{0, 1, true, false, 66})
        throw std::runtime_error("Unit preservation");
    std::cout << "Matched 19 paired examples and two raw-unit cases.\n";
}
} // namespace

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    std::size_t row = 0;
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--test") {
            self_test();
            return 0;
        }
        if (argc != 1)
            throw std::invalid_argument("Usage mode_cli [--test]");
        for (std::string line; std::getline(std::cin, line);) {
            ++row;
            const auto result = parse_line(line);
            std::cout << result.open_flags << ' ' << result.stream_flags << ' ' << result.valid << ' '
                      << result.invalid << ' ' << result.error << '\n';
        }
    } catch (const std::exception& e) {
        std::cerr << "Row " << row << " failed. " << e.what() << '\n';
        return 2;
    }
}
