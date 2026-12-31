#pragma once

#include "fc/point_worker.hpp"
#include "fc/candidate_native_abi.hpp"
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

// Test-only backing for the actual Worker leaf CALLs. The resolver supplies
// external live bytes; frame, candidate and negative stack aliases use the
// actual context acquired lazily by the production baseline entry.
class WorkerLeafJoin final : public fc::CandidateStorageEffects, public fc::CandidateNativeAbiInputs {
public:
    using U = std::uint32_t;
    using Resolver = std::function<std::span<std::uint8_t>(U, U)>;
    explicit WorkerLeafJoin(Resolver);
    ~WorkerLeafJoin();
    fc::CandidateNativeAbiState& enter(fc::PointWorkerLeafSite, fc::PointWorkerEntryPreparationContext);
    fc::CandidateNativeAbiState& cpu();

    std::optional<fc::PointWorkerEntryPreparationContext> context;
    std::vector<fc::PointWorkerLeafSite> sites;
    std::vector<std::pair<U, U>> reads;
    std::vector<std::pair<U, std::vector<std::uint8_t>>> writes;
    std::function<void(U, U)> before_read;
    std::function<void(U, std::span<const std::uint8_t>)> before_write;
    std::optional<U> missing_read;
    unsigned unexpected_inputs{};

    std::span<std::uint8_t> bind_bytes(U, U) override;
    std::span<const std::uint8_t> read_bytes(U, U) override;
    void write_bytes(U, std::span<const std::uint8_t>) override;
    U allocate_41da7b7c(U) override;
    void copy_4200c9a0(U, U, U) override;
    void dispose_41da7be5(U, U) override;
    void dispose_aligned_41da7bf3(U, U, U) override;
    std::span<const std::uint8_t> stack_bytes_after_call(fc::CandidateNativeCallPhase, U, U) override;
    U register_after_call(fc::CandidateNativeCallPhase, fc::CandidateNativeRegister) override;
    U exception_chain_head_at_entry() override;
    U exception_chain_head_after_call(fc::CandidateNativeCallPhase) override;

private:
    Resolver resolve_;
    std::unique_ptr<fc::CandidateNativeAbiState> cpu_;
};
