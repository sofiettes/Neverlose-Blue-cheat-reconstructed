#include <cstddef>
#include <iostream>
#include <exception>
std::size_t run_prescreen_power_joins();
std::size_t run_gate_power_joins();
std::size_t run_scalar_power_joins();
std::size_t run_outer_power_joins();

int main() {
    const char* part = "Prescreen";
    try {
        std::size_t n = 0;
        n += run_prescreen_power_joins();
        part = "Gate";
        n += run_gate_power_joins();
        part = "Scalar";
        n += run_scalar_power_joins();
        part = "Outer";
        n += run_outer_power_joins();
        std::cout
            << "Native power parent joins: " << n
            << " checks passed (authored ordinary anchors and explicit returned-state/failure cases)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Power parent join (" << part << "): " << e.what() << '\n';
        return 1;
    }
}
