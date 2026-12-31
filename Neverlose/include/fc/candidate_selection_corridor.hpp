#pragma once

#include "fc/candidate_builder.hpp"
#include "fc/target_selection.hpp"
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace fc {

class UnsupportedCandidateSelectionCorridorPath final : public std::runtime_error {
public:
    explicit UnsupportedCandidateSelectionCorridorPath(const char* reason);
};

enum class CandidateSelectionSite { At4147BA0C, At4147FFFC };
// Selected means this corridor reached its active-token join, not that the
// containing aim/fire owner has accepted a complete firing decision.
enum class CandidateSelectionExit { BuilderRejected, NoActiveSelection, Selected };

struct CandidateSelectionCaller {
    std::uint32_t frame_token;
    // Actual seven-DWORD outgoing argument base, native incoming ESP-1Ch.
    // The Builder effects bind these cells and all overlapping caller data.
    std::uint32_t outgoing_arguments;
};

struct CandidateSelectionResult {
    CandidateSelectionExit exit;
    std::uint32_t next_instruction;
    std::uint32_t builder_eax;
    // Engaged only after Selector returned and the parent output slot was
    // written and reread. An engaged zero retains the actual parent reload.
    std::optional<std::uint32_t> selected_token;
};

// Ordinary data/call projection of 4147B9DB..4147BA6E or
// 4147FFCB..4148005E. The corridor writes the actual seven Builder arguments,
// calls its recovered implementation, publishes the conditional owner update
// before testing AL, and on success calls the recovered Selector on the live
// frame+190h descriptor. Builder argument aliases cannot redirect that LEA.
// The Selector PUSH overwrites the prior seventh DWORD at outgoing_arguments+24
// (decimal byte offset), corresponding to native incoming ESP-4.
//
// Effects must bind the same live frame, arguments, descriptors and candidate
// records across both components. Directional byte/DWORD reads and writes keep
// their native order and modulo32 addresses. Missing/short bindings or child
// failures propagate with completed prefixes; no rollback is supplied.
// The containing aim/fire owner, GP/ESP/flags, CALL/RET words, fault/unwind and
// live engine acquisition are outside this ordinary projection. Child
// implementations retain their own documented supported input requirements.
CandidateSelectionResult build_and_select_candidates_ordinary(
    CandidateSelectionSite site, CandidateSelectionCaller caller,
    CandidateBuilderComponents builder_components, CandidateBuilderEffects& builder_effects,
    CandidateHistoryBaselineComponents& baseline, TargetSelectionEffects& selection_effects);

} // namespace fc
