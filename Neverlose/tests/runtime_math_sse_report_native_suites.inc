std::size_t ordinary_success_requests{}, constructed_success_requests{};

void normal_suite() {
    constructed = false;
    for (const auto& profile : sse_lit::NormalProfiles)
        for (bool observed : {false, true}) {
            active_id = std::string(profile.id);
            Case c(profile);
            c.enter();
            c.run(observed);
            c.complete(observed);
            ordinary_success_requests += c.numeric.requests.size();
        }
}

Mutation mutation_named(std::string_view id) {
    if (id == "CURRENT_CALLBACK_RETVAL_AND_ESI")
        return Mutation::CallbackValue;
    if (id == "CURRENT_CONTEXT_FINAL_EBX_ESI_CW")
        return Mutation::ContextFinal;
    if (id == "CURRENT_SELECTOR_AFTER_DECODER")
        return Mutation::Selector;
    if (id == "CAPTURED_DECODER_TARGET_AND_ESP")
        return Mutation::DecoderCapture;
    throw std::runtime_error("unknown frozen constructed profile");
}

void constructed_suite() {
    constructed = true;
    for (const auto& profile : sse_lit::ConstructedProfiles)
        for (bool observed : {false, true}) {
            active_id = std::string(profile.id);
            Case c(normal_named(profile.base), mutation_named(profile.id));
            c.enter();
            c.run(observed);
            c.complete(observed);
            check(c.numeric.requests.size() == profile.numeric_count,
                  "constructed success has its frozen own request count");
            constructed_success_requests += c.numeric.requests.size();
        }
}

void failure_suite() {
    constructed = true;
    for (const auto& profile : sse_lit::FailureProfiles)
        for (bool observed : {false, true}) {
            active_id = std::string(profile.id);
            Case c(normal_named(profile.base), Mutation::None, &profile);
            c.enter();
            rejected(
                [&] { c.run(observed); },
                "frozen incomplete/sparse/lower outcome stops source without invented continuation");
            c.verify_failure(observed);
        }
    constructed = false;
}

void coverage() {
    const std::set<U> expected(sse_lit::OriginalRows.begin(), sse_lit::OriginalRows.end());
    const std::set<std::pair<U, U>> edges(sse_lit::OriginalEdges.begin(), sse_lit::OriginalEdges.end());
    std::set<U> numeric_expected;
    for (const auto& site : sse_lit::NumericSites)
        numeric_expected.insert(site.pc);
    check(normal_modes == std::array<std::size_t, 2>{41, 41} &&
              constructed_modes == std::array<std::size_t, 2>{132, 132},
          "all173 frozen profiles run once in ordinary and observed variants");
    check(normal_rows == expected && normal_edges == edges && normal_numeric_sites == numeric_expected,
          "normal own coverage exactly equals pinned147PC/167edges/23numeric sites");
    check(std::includes(expected.begin(), expected.end(), constructed_rows.begin(),
                        constructed_rows.end()),
          "constructed own rows remain inside original selection");
    check(ordinary_success_requests == 284u && constructed_success_requests == 36u,
          "planned142 ordinary-normal plus18 constructed-normal own requests per variant");
    check(pool.constructors == 1u && pool.admissions == 40u && pool.constant &&
              pool.constant->profile.admission_host_restored,
          "one lazy reusedPow constructor has exactly40 separately audited admissions");
    check(pool.fld64 == 690u && pool.fstp64 == 708u && pool.fld1 == 22u && pool.own_arms() == 1420u,
          "actual own operations equal upfront690Fld64+708Fstp64+22Fld1;40admissions remain separate");
    check(pool.memory.instructions == pool.fld64 + pool.fstp64 &&
              pool.constant->instructions == pool.fld1 && pool.constant->executions[0] == pool.fld1,
          "actual own native operations are counted separately from requests/admissions");
    for (U n = 1; n < pool.constant->executions.size(); ++n)
        check(pool.constant->executions[n] == 0u, "Pow backend executes only existingFld1 source form");
    std::cout << "normal rows=" << normal_rows.size() << "/147 edges=" << normal_edges.size()
              << "/167 numeric_sites=" << normal_numeric_sites.size() << "/23\n";
    std::cout << "normal ordinary=" << normal_modes[0] << " observed=" << normal_modes[1]
              << " constructed ordinary=" << constructed_modes[0]
              << " observed=" << constructed_modes[1]
              << " successful_own_requests=" << ordinary_success_requests + constructed_success_requests
              << '\n';
    std::cout << "native_fld64=" << pool.fld64 << " native_fstp64=" << pool.fstp64
              << " native_fld1=" << pool.fld1 << " native_own_total=" << pool.own_arms()
              << " lazyPow_constructors=" << pool.constructors
              << " admission_instructions=" << pool.admissions
              << " original_external_target_execution=0\n";
}

void trace_parent(U pc, CandidateNativeAbiState&, CandidateNativeFpState&,
                  CandidateNativeConditionState&) {
    if (parent_trace)
        parent_trace(pc);
}

void trace_handler(U pc, CandidateNativeAbiState&, CandidateNativeFpState&,
                   CandidateNativeConditionState&) {
    if (child_trace)
        child_trace(pc);
}

void trace_context(U pc, CandidateNativeAbiState&, CandidateNativeFpState&,
                   CandidateNativeConditionState&, const CandidateNativeCallBoundary&) {
    if (child_trace)
        child_trace(pc);
}
