#pragma once

#include "fc/point_worker.hpp"
#include "fc/candidate_native_abi.hpp"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

// Invocation-local authored ABI data for both actual Worker Filter11 calls.
// Negative stack bytes share their final eight bytes with the old Worker
// caller-window fixture. No output or completed constructor result is supplied.
class WorkerFilterJoin final : public fc::CandidateStorageEffects, public fc::CandidateNativeAbiInputs {
public:
    using U = std::uint32_t;
    using Output = std::array<std::uint8_t, 0x10>;
    explicit WorkerFilterJoin(std::span<std::uint8_t, 0x14> stack);
    ~WorkerFilterJoin();
    fc::CandidateNativeAbiState& enter(fc::PointWorkerFilterSite,
                                       fc::PointWorkerEntryPreparationContext);
    fc::CandidateNativeAbiState& cpu();
    std::span<std::uint8_t, 0x14> stack() const;

    std::optional<fc::PointWorkerEntryPreparationContext> context;
    std::vector<fc::PointWorkerFilterSite> sites;
    std::vector<std::pair<U, U>> reads;
    std::vector<std::pair<U, std::vector<std::uint8_t>>> writes;
    std::vector<Output> entered_output, completed_output;
    std::function<void(U, U)> before_read;
    std::function<void(U, std::span<const std::uint8_t>)> before_write;
    std::optional<U> missing_read, short_read;
    std::optional<unsigned> failed_write;
    unsigned write_prefix{}, write_attempts{}, unexpected_inputs{};
    std::optional<Output> failed_output;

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
    Output output_now() const;
    std::span<std::uint8_t, 0x14> stack_;
    std::unique_ptr<fc::CandidateNativeAbiState> cpu_;
};
