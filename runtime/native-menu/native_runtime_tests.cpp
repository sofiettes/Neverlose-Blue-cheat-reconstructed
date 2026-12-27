#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include "native_runtime.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
// A plain in-memory fixture. The section and getter are inert data and no
// simulated function is ever called.
struct WeaponFixture {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS32 nt{};
    IMAGE_SECTION_HEADER section{};
    unsigned char data[256]{};
    void* table[3]{};
    void* receiver{table};
    void* second_receiver{table};

    WeaponFixture() {
        dos.e_magic = IMAGE_DOS_SIGNATURE;
        dos.e_lfanew = offsetof(WeaponFixture, nt);
        nt.Signature = IMAGE_NT_SIGNATURE;
        nt.FileHeader.NumberOfSections = 1;
        nt.FileHeader.SizeOfOptionalHeader = sizeof(nt.OptionalHeader);
        nt.FileHeader.Machine = IMAGE_FILE_MACHINE_I386;
        nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR32_MAGIC;
        nt.OptionalHeader.SizeOfImage = sizeof(*this);
        section.Characteristics = IMAGE_SCN_MEM_EXECUTE;
        section.VirtualAddress = offsetof(WeaponFixture, data);
        section.Misc.VirtualSize = sizeof(data);
        // The extra indirection from the old resolver would load table[0]
        // as a table address instead of using the receiver's actual table.
        table[2] = &data[128];
    }

    void site(size_t offset, const void* object, const void* argument) {
        constexpr unsigned char description[] = {
            0x8B, 0x35, 0, 0, 0, 0, 0xFF, 0x10, 0x0F, 0xB7, 0xC0,
            0xB9, 0, 0, 0, 0, 0x50, 0xFF, 0x56, 0x08
        };
        static_assert(sizeof(object) == 4 && sizeof(description) == 20);
        if (offset > sizeof(data) - sizeof(description)) throw std::runtime_error("invalid fixture offset");
        std::memcpy(data + offset, description, sizeof(description));
        std::memcpy(data + offset + 2, &object, sizeof(object));
        std::memcpy(data + offset + 12, &argument, sizeof(argument));
    }
};
static_assert(offsetof(WeaponFixture, section) == offsetof(WeaponFixture, nt) + sizeof(IMAGE_NT_HEADERS32));

int resolver_checks() {
    using nl_supertoss::detail::ResolveWeaponSystem;
    WeaponFixture image;
    int checks{};
    auto verify = [&](const char* expected, size_t size = sizeof(WeaponFixture)) {
        ++checks;
        void* output = &image.second_receiver;
        const char* error = ResolveWeaponSystem(&image, size, output);
        if (expected) {
            if (!error || !std::strstr(error, expected) || output)
                throw std::runtime_error(expected);
        } else if (error || output != &image.receiver) {
            throw std::runtime_error(error ? error : "returned a table instead of the receiver");
        }
    };
    verify("call site missing");
    image.site(0, &image.receiver, &image.receiver);
    verify(nullptr);
    image.section.Misc.VirtualSize = 19;
    verify("call site missing");
    image.section.Misc.VirtualSize = 20;
    verify(nullptr);
    image.section.Misc.VirtualSize = sizeof(image.data);
    image.data[19] = 4;
    verify("call site missing");
    image.data[19] = 8;
    constexpr size_t last = sizeof(image.data) - 20;
    image.site(last, &image.receiver, &image.receiver);
    verify(nullptr);
    image.site(last, &image.second_receiver, &image.second_receiver);
    verify("conflicting");
    image.site(last, &image.receiver, &image.second_receiver);
    verify("invalid weapon information receiver");
    image.site(last, nullptr, nullptr);
    verify("invalid weapon information receiver");
    image.site(last, &image.receiver, &image.receiver);
    image.receiver = nullptr;
    verify("table unavailable");
    image.receiver = &image.second_receiver;
    verify("table unavailable");
    image.receiver = image.table;
    image.table[2] = nullptr;
    verify("getter unavailable");
    image.table[2] = &image.data[128];
    image.section.Characteristics = IMAGE_SCN_MEM_READ;
    verify("call site missing");
    image.section.Characteristics = IMAGE_SCN_MEM_EXECUTE;
    verify("section layout", offsetof(WeaponFixture, data) - 1);
    image.section.Misc.VirtualSize = sizeof(image);
    verify("section layout");
    image.section.Misc.VirtualSize = sizeof(image.data);
    verify(nullptr);
    return checks;
}
} // namespace

int main() {
    try {
        const int count = resolver_checks();
        std::cout << "Passed " << count << " synthetic weapon resolver checks\n";
    } catch (const std::exception& error) {
        std::cerr << "Unexpected weapon resolver result, expected " << error.what() << '\n';
        return 4;
    }
    nl_supertoss::NativeRuntime runtime;
    if (runtime.Ready() || runtime.Initialize() || runtime.Ready() || !runtime.Failure()) return 1;
    const fc::ThrowAngles original{7, 45, -1};
    auto camera = original;
    bool third = true;
    if (runtime.GetCamera(camera) || camera != original || runtime.SetCamera(original) ||
        runtime.IsThirdPerson(third) || !third || runtime.Read({}, {})) return 2;
    runtime.Reset();
    if (runtime.Ready() || !runtime.Failure() || runtime.ClientInterface() || runtime.ClientMode()) return 3;
    std::cout << "Native runtime unavailable-module behavior passed\n";
}
