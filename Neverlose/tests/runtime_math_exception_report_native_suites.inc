void run_success(const Profile& profile, bool observed) {
    active_id = std::string(profile.id);
    Case c(profile);
    c.enter();
    c.run(observed);
    c.complete(observed);
}

void normal_suite() {
    constructed = false;
    for (const auto& profile : exception27529_lit::NormalProfiles)
        for (bool observed : {false, true})
            run_success(profile, observed);
}

void constructed_suite() {
    constructed = true;
    for (const auto& profile : exception27529_lit::ConstructedNormalProfiles)
        for (bool observed : {false, true})
            run_success(profile, observed);
}

void failure_suite() {
    constructed = true;
    for (const auto& profile : exception27529_lit::FailureProfiles)
        for (bool observed : {false, true}) {
            active_id = std::string(profile.id);
            Case c(profile, true);
            c.enter();
            bool caught = false, lower_failure = false;
            try {
                c.run(observed);
            } catch (const AuthoredLowerFailure&) {
                caught = true;
                lower_failure = true;
            } catch (const UnsupportedCandidateNativeAbiPath&) {
                caught = true;
            }
            check(caught, "every declared failing profile reaches a source/input/actual lower failure");
            c.verify_failure(observed, lower_failure);
        }
}

void coverage() {
    const std::set<U> expected_rows(exception27529_lit::OriginalRows.begin(),
                                    exception27529_lit::OriginalRows.end());
    std::set<std::pair<U, U>> expected_edges;
    for (const auto& edge : exception27529_lit::OriginalEdges)
        expected_edges.insert({edge.from, edge.to});
    std::set<U> expected_calls;
    for (const auto& call : exception27529_lit::OriginalCalls)
        expected_calls.insert(call.site);
    const std::set<U> expected_returns(exception27529_lit::OriginalReturns.begin(),
                                       exception27529_lit::OriginalReturns.end());
    const std::set<U> expected_numeric{0x4202755Eu, 0x420275C3u};
    check(normal_rows == expected_rows && normal_edges == expected_edges &&
              normal_call_sites == expected_calls && normal_ret_sites == expected_returns &&
              normal_numeric_sites == expected_numeric,
          "normal own coverage equals pinned56PC/58edge/5CALL/2RET/2Fld64 sets");
    check(std::includes(expected_rows.begin(), expected_rows.end(), constructed_rows.begin(),
                        constructed_rows.end()),
          "constructed prefixes never add unrelated own rows");
    check(normal_modes == std::array<U, 2>{54u, 54u} &&
              constructed_modes == std::array<U, 2>{105u, 105u},
          "exact ordinary/observed attempt distribution108normal+16constructednormal+194failures");
    const auto& want = exception27529_lit::ExpectedInstructions;
    check(total.fldcw_native == want.fldcw_native && total.fldcw_requests == want.fldcw_requests &&
              total.fld64_native == want.fld64_native && total.fld64_requests == want.fld64_requests &&
              total.software_wait == want.software_wait &&
              total.software_fnstcw == want.software_fnstcw,
          "exact upfront318-attempt instruction count gate");
    check(native.instructions == 328u && native.instructions == total.fldcw_native + total.fld64_native,
          "exact existing native arms328, no constructor admissions or other opcodes");
    std::cout << "scope normal=" << normal_modes[0] + normal_modes[1]
              << " constructed=" << constructed_modes[0] + constructed_modes[1]
              << " ownPC=" << normal_rows.size() << " ownEdges=" << normal_edges.size()
              << " ownCALL=" << normal_call_sites.size() << " ownRET=" << normal_ret_sites.size()
              << " ownFld64Sites=" << normal_numeric_sites.size() << " native=" << native.instructions
              << " nativeFldcw=" << total.fldcw_native << " nativeFld64=" << total.fld64_native
              << " requestsFldcw=" << total.fldcw_requests << " requestsFld64=" << total.fld64_requests
              << " softwareWAIT=" << total.software_wait << " softwareFNSTCW=" << total.software_fnstcw
              << " admissions=0 original=0 imported=0\n";
}
