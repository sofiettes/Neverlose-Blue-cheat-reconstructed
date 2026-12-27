#include "point_worker_final_join.hpp"
#include "candidate_worker_final_native_fixture.hpp"

void with_worker_final_inputs(
    fc::CandidateStorageEffects& storage, fc::CandidateEntryCollectionEffects& common,
    std::uint32_t stack,
    const std::function<void(fc::PointWorkerFinalInputs, fc::PointWorkerFinalInputs*)>& run,
    const WorkerFinalCase* full) {
    // Both branches use the worker's physical backing. Only the full path
    // needs per-call snapshots and the native children's frame bindings.
    ParentFixture components;
    const fc::CandidateNativeStackBounds bounds{stack - 0x4000u, stack + 0x208u,
                                                "worker and aligned final probe"};
    Abi abi(storage, bounds, components, 0x574F524Bu);
    abi.define_register(Reg::Ebp, stack + 0x230u);
    abi.define_register(Reg::Esp, stack);
    abi.define_exception_chain_head(stack + 0x210u);
    components.active = &abi;
    if (full) {
        components.outer_worker_stack = stack;
        components.worker_common = &common;
        components.index = full->actor_index;
        components.lookup_binding = full->lookup_binding;
        // The earlier EntryTest and final routine share memory. Give them
        // separate phases so intervening ordinary worker stores remain live.
        ParentFixture earlier;
        earlier.outer_worker_stack = stack;
        earlier.lookup_binding = full->lookup_binding;
        Abi history_abi(storage, bounds, earlier, 0x48495354u);
        earlier.active = &history_abi;
        fc::PointWorkerFinalInputs history{history_abi, common, earlier.components};
        run({abi, components, components.components}, &history);
        check(earlier.entity_calls == std::vector<U>{0x4135F393u},
              "entry test did not use its own native history lookup");
    } else {
        run({abi, common, components.components}, nullptr);
    }
    check(abi.reg(Reg::Esp).read() == stack && abi.exception_chain_head() == stack + 0x210u,
          "worker final return lost its current stack or FS head");
    if (!full) {
        check(components.actual_sites.empty(), "unexpected primitive on null-context return");
        return;
    }
    check(components.entity_calls.size() == 1 && components.index_calls == 4 &&
              components.copies.size() == 4 &&
              components.moduli ==
                  std::vector<std::pair<double, double>>{{45, 360}, {-45, 360}, {90, 360}} &&
              components.trig_calls.size() == 24,
          "worker skipped a final geometry pass or changed the angle order");
    for (U i = 0; i < 4; ++i)
        check(components.copies[i] == std::array<U, 4>{i ? 0x41478DEDu : 0x41478CEEu,
                                                       stack - 0x1910u + 0xD0u, full->matrix, 48u},
              "worker did not copy the same original matrix on every pass");
}
