#include "descriptor.hpp"

#include <iostream>

int main() {
    using namespace descriptor;
    const Request request{Width::wide, true, 1, 0, 0x40, 0x180, 1};
    const auto result = run(request, [](const OpenInput&) {
        // The operation acquired descriptor 65 and then returned error 13.
        return Reply{65, 2, 13, 0xdb};
    });

    for (const Event& e : result.events) {
        switch (e.action) {
        case Action::write:
            std::cout << "Write the invalid descriptor\n";
            break;
        case Action::service:
            std::cout << "Receive descriptor " << e.value << '\n';
            break;
        case Action::clear:
            std::cout << "Store flags 0x" << std::hex << e.value << std::dec
                      << " at page " << e.page << ", byte " << e.offset << '\n';
            break;
        case Action::release:
            std::cout << "Release descriptor " << e.value << '\n';
            break;
        default:
            return 1;
        }
    }
    std::cout << "Return status " << result.status << '\n';
    return result.status == 13 && result.output == invalid_descriptor ? 0 : 1;
}
