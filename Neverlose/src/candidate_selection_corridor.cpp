#include "fc/candidate_selection_corridor.hpp"

#include <array>

namespace fc {
namespace {
using U = std::uint32_t;

struct Sites {
    U selected_slot;
    U builder_rejected;
    U no_active_selection;
    U selected;
};

Sites sites(CandidateSelectionSite site) {
    switch (site) {
        case CandidateSelectionSite::At4147BA0C:
            return {0xD0u, 0x4147C9FDu, 0x4147E4D7u, 0x4147BA6Eu};
        case CandidateSelectionSite::At4147FFFC:
            return {0xE0u, 0x41480FC1u, 0x41483C2Au, 0x4148005Eu};
    }
    throw UnsupportedCandidateSelectionCorridorPath("unknown candidate selection corridor site");
}

U read(CandidateStorageEffects& memory, U token, U width) {
    const auto bytes = memory.read_bytes(token, width);
    if (bytes.size() != width)
        throw UnsupportedCandidateSelectionCorridorPath("candidate selection caller operand is short");
    U value = 0;
    for (U i = 0; i < width; ++i)
        value |= U(bytes[i]) << (8u * i);
    return value;
}

void write(CandidateStorageEffects& memory, U token, U value, U width = 4) {
    std::array<std::uint8_t, 4> bytes;
    for (U i = 0; i < width; ++i)
        bytes[i] = static_cast<std::uint8_t>(value >> (8u * i));
    memory.write_bytes(token, std::span<const std::uint8_t>{bytes}.first(width));
}
} // namespace

UnsupportedCandidateSelectionCorridorPath::UnsupportedCandidateSelectionCorridorPath(const char* reason)
    : std::runtime_error(reason) {
}

CandidateSelectionResult build_and_select_candidates_ordinary(
    CandidateSelectionSite site, CandidateSelectionCaller caller,
    CandidateBuilderComponents builder_components, CandidateBuilderEffects& builder_effects,
    CandidateHistoryBaselineComponents& baseline, TargetSelectionEffects& selection_effects) {
    const auto exits = sites(site);
    const U frame = caller.frame_token, arguments = caller.outgoing_arguments;

    write(builder_effects, frame + 0x8Fu, 0, 1);
    write(builder_effects, arguments + 24u, 0);
    write(builder_effects, arguments + 20u, frame + 0x8Fu);
    write(builder_effects, arguments + 16u, frame + 0x19Cu);
    write(builder_effects, arguments + 12u, frame + 0x190u);
    write(builder_effects, arguments + 8u, frame + 0x110u);
    const auto second = read(builder_effects, frame + 0x104u, 4);
    write(builder_effects, arguments + 4u, second);
    const auto first = read(builder_effects, frame + 0x100u, 4);
    write(builder_effects, arguments, first);

    const auto returned =
        build_candidates_return_bits_ordinary(arguments, builder_components, builder_effects, baseline);
    if (read(builder_effects, frame + 0x8Fu, 1) != 0) {
        const auto owner = read(builder_effects, frame + 0x11Cu, 4);
        const auto value = read(builder_effects, frame + 0x15Cu, 4);
        write(builder_effects, owner + 0x30u, value);
    }
    if ((returned & 0xFFu) == 0)
        return {CandidateSelectionExit::BuilderRejected, exits.builder_rejected, returned,
                std::nullopt};

    const auto current = read(builder_effects, 0x424F4B7Cu, 4);
    write(builder_effects, 0x42505850u, current);
    // 4147BA44 / 41480034: the next PUSH reuses the old seventh argument word.
    write(builder_effects, arguments + 24u, frame + 0x190u);
    const auto descriptor = builder_effects.bind_bytes(frame + 0x190u, 8);
    if (descriptor.size() != 8)
        throw UnsupportedCandidateSelectionCorridorPath("candidate selection descriptor is short");
    const auto selected =
        select_target_ordinary(TargetSelectionDescriptorView{descriptor.data(), 8}, selection_effects);
    write(builder_effects, frame + exits.selected_slot, selected);
    const auto reloaded = read(builder_effects, frame + exits.selected_slot, 4);
    if (reloaded == 0 || read(builder_effects, reloaded + 0xC0u, 1) == 0)
        return {CandidateSelectionExit::NoActiveSelection, exits.no_active_selection, returned,
                reloaded};
    return {CandidateSelectionExit::Selected, exits.selected, returned, reloaded};
}

} // namespace fc
