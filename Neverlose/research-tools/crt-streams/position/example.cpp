#include "entries.hpp"
#include <iostream>

int main() {
    position::Stream stream;
    position::Device device;
    position::ThreadErrors errors{7, 9};
    position::Tell32 api(device, errors);

    stream.count = 3;
    device.position = 100;
    const auto offset = api.tell_stream(&stream);
    std::cout << "Position " << offset << '\n';

    stream.count = 0;
    device.position = 0x100000005ull;
    position::Context context;
    const auto full = api.forward_position(&stream, context);
    const auto small = api.tell_locked(&stream, context);
    std::cout << "Wide " << full << ", pending " << context.error << ", published " << errors.primary
              << '\n';
    if (offset != 97 || full != device.position || small != position::failure || !context.dirty ||
        context.error != 22 || errors.primary != 7)
        return 1;

    const auto result = api.tell_stream(&stream);
    std::cout << "After owned call " << errors.primary << '\n';
    return result == position::failure && errors.primary == 22 && errors.secondary == 9 && api.idle()
               ? 0
               : 1;
}
