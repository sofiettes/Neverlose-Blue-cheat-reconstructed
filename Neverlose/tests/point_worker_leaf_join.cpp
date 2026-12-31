#include "point_worker_leaf_join.hpp"
#include <algorithm>
#include <stdexcept>

namespace {
using U = std::uint32_t;

[[noreturn]] void leaf_fixture_operation_missing() {
    throw std::runtime_error("unexpected worker leaf fixture operation");
}
}

WorkerLeafJoin::WorkerLeafJoin(Resolver resolver) : resolve_(std::move(resolver)) {
}

WorkerLeafJoin::~WorkerLeafJoin() = default;

fc::CandidateNativeAbiState& WorkerLeafJoin::enter(fc::PointWorkerLeafSite site,
                                                   fc::PointWorkerEntryPreparationContext value) {
    sites.push_back(site);
    context.emplace(value);
    if (!cpu_) {
        cpu_ = std::make_unique<fc::CandidateNativeAbiState>(
            *this,
            fc::CandidateNativeStackBounds{value.parent_stack - 8u,
                                           value.parent_stack + value.parent_data.size(),
                                           "actual Worker leaf caller and live frame"},
            *this, 0x4C454146u);
        cpu_->define_register(fc::CandidateNativeRegister::Esp, value.parent_stack);
    }
    return *cpu_;
}

fc::CandidateNativeAbiState& WorkerLeafJoin::cpu() {
    if (!cpu_)
        leaf_fixture_operation_missing();
    return *cpu_;
}

std::span<std::uint8_t> WorkerLeafJoin::bind_bytes(U token, U count) {
    if (!context)
        leaf_fixture_operation_missing();
    const auto& c = *context;
    const auto project = [&](U base,
                             std::span<std::uint8_t> bytes) -> std::optional<std::span<std::uint8_t>> {
        const U delta = token - base;
        if (delta <= bytes.size() && count <= bytes.size() - delta)
            return bytes.subspan(delta, count);
        return std::nullopt;
    };
    const U below = token - (c.parent_stack - 8u);
    if (below < 8u && count <= 8u - below)
        return c.caller_stack.bind_bytes(token, count);
    if (auto value = project(c.parent_stack, c.parent_data))
        return *value;
    if (auto value = project(c.candidate_token, c.candidate))
        return *value;
    if (auto value = project(c.original_candidate_token, c.original_candidate))
        return *value;
    return resolve_(token, count);
}

std::span<const std::uint8_t> WorkerLeafJoin::read_bytes(U token, U count) {
    reads.emplace_back(token, count);
    if (before_read)
        before_read(token, count);
    if (missing_read == token)
        throw std::runtime_error("missing worker leaf byte input");
    return bind_bytes(token, count);
}

void WorkerLeafJoin::write_bytes(U token, std::span<const std::uint8_t> bytes) {
    if (before_write)
        before_write(token, bytes);
    auto output = bind_bytes(token, static_cast<U>(bytes.size()));
    std::copy(bytes.begin(), bytes.end(), output.begin());
    writes.emplace_back(token, std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
}

WorkerLeafJoin::U WorkerLeafJoin::allocate_41da7b7c(U) {
    leaf_fixture_operation_missing();
}

void WorkerLeafJoin::copy_4200c9a0(U, U, U) {
    leaf_fixture_operation_missing();
}

void WorkerLeafJoin::dispose_41da7be5(U, U) {
    leaf_fixture_operation_missing();
}

void WorkerLeafJoin::dispose_aligned_41da7bf3(U, U, U) {
    leaf_fixture_operation_missing();
}

std::span<const std::uint8_t> WorkerLeafJoin::stack_bytes_after_call(fc::CandidateNativeCallPhase, U,
                                                                     U) {
    ++unexpected_inputs;
    leaf_fixture_operation_missing();
}

WorkerLeafJoin::U WorkerLeafJoin::register_after_call(fc::CandidateNativeCallPhase,
                                                      fc::CandidateNativeRegister) {
    ++unexpected_inputs;
    leaf_fixture_operation_missing();
}

WorkerLeafJoin::U WorkerLeafJoin::exception_chain_head_at_entry() {
    ++unexpected_inputs;
    leaf_fixture_operation_missing();
}

WorkerLeafJoin::U WorkerLeafJoin::exception_chain_head_after_call(fc::CandidateNativeCallPhase) {
    ++unexpected_inputs;
    leaf_fixture_operation_missing();
}
