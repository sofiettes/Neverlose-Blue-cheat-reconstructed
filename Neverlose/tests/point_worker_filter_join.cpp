#include "point_worker_filter_join.hpp"
#include <algorithm>
#include <stdexcept>

namespace {
[[noreturn]] void filter_fixture_operation_missing() {
    throw std::runtime_error("unexpected Worker filter fixture operation");
}
}

WorkerFilterJoin::WorkerFilterJoin(std::span<std::uint8_t, 0x14> stack) : stack_(stack) {
}

WorkerFilterJoin::~WorkerFilterJoin() = default;

fc::CandidateNativeAbiState& WorkerFilterJoin::enter(fc::PointWorkerFilterSite site,
                                                     fc::PointWorkerEntryPreparationContext value) {
    sites.push_back(site);
    context.emplace(value);
    entered_output.push_back(output_now());
    if (!cpu_) {
        cpu_ = std::make_unique<fc::CandidateNativeAbiState>(
            *this,
            fc::CandidateNativeStackBounds{value.parent_stack - 0x14u,
                                           value.parent_stack + value.parent_data.size(),
                                           "actual Worker three PUSHes, CALL, ESI save and data"},
            *this, 0x46494C54u);
        // Captured Worker ABI inputs for this authored invocation.
        cpu_->define_register(fc::CandidateNativeRegister::Esp, value.parent_stack);
        cpu_->define_register(fc::CandidateNativeRegister::Esi, value.parent_stack);
    }
    return *cpu_;
}

fc::CandidateNativeAbiState& WorkerFilterJoin::cpu() {
    if (!cpu_)
        filter_fixture_operation_missing();
    return *cpu_;
}

std::span<std::uint8_t, 0x14> WorkerFilterJoin::stack() const {
    return stack_;
}

WorkerFilterJoin::Output WorkerFilterJoin::output_now() const {
    if (!context)
        filter_fixture_operation_missing();
    Output output;
    std::copy_n(context->parent_data.begin() + 0x1F8, output.size(), output.begin());
    return output;
}

std::span<std::uint8_t> WorkerFilterJoin::bind_bytes(U token, U count) {
    if (!context)
        filter_fixture_operation_missing();
    const auto& c = *context;
    const auto project = [&](U base,
                             std::span<std::uint8_t> bytes) -> std::optional<std::span<std::uint8_t>> {
        const U delta = token - base;
        if (delta <= bytes.size() && count <= bytes.size() - delta)
            return bytes.subspan(delta, count);
        return std::nullopt;
    };
    if (auto value = project(c.parent_stack - 0x14u, stack_))
        return *value;
    if (auto value = project(c.parent_stack, c.parent_data))
        return *value;
    if (auto value = project(c.candidate_token, c.candidate))
        return *value;
    if (auto value = project(c.original_candidate_token, c.original_candidate))
        return *value;
    throw std::runtime_error("undefined Worker filter fixture storage");
}

std::span<const std::uint8_t> WorkerFilterJoin::read_bytes(U token, U count) {
    reads.emplace_back(token, count);
    if (before_read)
        before_read(token, count);
    if (missing_read == token) {
        failed_output = output_now();
        throw std::runtime_error("missing Worker filter source read");
    }
    const auto bytes = bind_bytes(token, count);
    if (short_read == token && count) {
        failed_output = output_now();
        return bytes.first(count - 1u);
    }
    return bytes;
}

void WorkerFilterJoin::write_bytes(U token, std::span<const std::uint8_t> bytes) {
    const auto ordinal = write_attempts++;
    if (before_write)
        before_write(token, bytes);
    auto output = bind_bytes(token, static_cast<U>(bytes.size()));
    if (failed_write == ordinal) {
        const auto n = std::min<std::size_t>(write_prefix, bytes.size());
        std::copy_n(bytes.begin(), n, output.begin());
        failed_output = output_now();
        throw std::runtime_error("partial Worker filter source write");
    }
    std::copy(bytes.begin(), bytes.end(), output.begin());
    writes.emplace_back(token, std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
    if (token == context->parent_stack + 0x204u)
        completed_output.push_back(output_now());
}

WorkerFilterJoin::U WorkerFilterJoin::allocate_41da7b7c(U) {
    filter_fixture_operation_missing();
}

void WorkerFilterJoin::copy_4200c9a0(U, U, U) {
    filter_fixture_operation_missing();
}

void WorkerFilterJoin::dispose_41da7be5(U, U) {
    filter_fixture_operation_missing();
}

void WorkerFilterJoin::dispose_aligned_41da7bf3(U, U, U) {
    filter_fixture_operation_missing();
}

std::span<const std::uint8_t> WorkerFilterJoin::stack_bytes_after_call(fc::CandidateNativeCallPhase, U,
                                                                       U) {
    ++unexpected_inputs;
    filter_fixture_operation_missing();
}

WorkerFilterJoin::U WorkerFilterJoin::register_after_call(fc::CandidateNativeCallPhase,
                                                          fc::CandidateNativeRegister) {
    ++unexpected_inputs;
    filter_fixture_operation_missing();
}

WorkerFilterJoin::U WorkerFilterJoin::exception_chain_head_at_entry() {
    ++unexpected_inputs;
    filter_fixture_operation_missing();
}

WorkerFilterJoin::U WorkerFilterJoin::exception_chain_head_after_call(fc::CandidateNativeCallPhase) {
    ++unexpected_inputs;
    filter_fixture_operation_missing();
}
