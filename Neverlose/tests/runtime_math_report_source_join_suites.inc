void anchors() {
    for (U selector : {24u, 16u, 22u, 29u})
        for (bool observed : {false, true}) {
            Case c(selector);
            c.enter();
            c.run(observed);
            c.normal(observed);
        }
    for (bool observed : {false, true}) {
        Case c(24, 6);
        c.lower_origins.missing = 0x420277C0u;
        c.throw_import = true;
        c.enter();
        c.run(observed);
        c.normal(observed);
    }
}

bool same(const B& a, const B& b) {
    return a.size == b.size && std::equal(a.bytes.begin(), a.bytes.begin() + a.size, b.bytes.begin());
}

void failures() {
    constructed = true;
    for (bool observed : {false, true}) {
        Case c;
        c.alternate = true;
        c.enter();
        c.run(observed);
        c.normal(observed);
    }
    {
        Case c;
        c.lower_origins.missing = 0x420277C0u;
        c.enter();
        rejected([&] { c.run(true); },
                 "reached lower origin failure cannot synthesize upper continuations");
        check(c.import_calls == 0 && c.lower_numeric.requests.empty() && c.status.requests.size() == 2,
              "source status getter precedes failed lower first load");
        check(std::find(c.visited.begin(), c.visited.end(), 0x420514F8u) == c.visited.end(),
              "failed lower origin never reaches parent control child");
    }
    for (U prefix : {1u, 7u}) {
        Case c;
        B saved_sw{}, saved_tw{}, saved_raw{};
        U top{};
        c.lower_numeric.action = [&](const I& i, const CandidateNativeFpReadView& before) {
            if (i.origin.evidence_instruction != 0x420277C5u)
                return;
            saved_sw = before.read_field(sw, 0, 2);
            saved_tw = before.read_field(tw, 0, 2);
            top = (U(number(saved_sw)) >> 11) & 7u;
            saved_raw = before.read_field({F::X87PhysicalRegister, std::uint8_t(top)}, 0, 10);
        };
        c.memory.failed_site = 0x420277C5u;
        c.memory.prefix = prefix;
        c.enter();
        rejected([&] { c.run(true); },
                 "lower checked FSTP prefix retains source-owned FP state without higher cleanup");
        check(c.import_calls == 0 && same(c.fp.read_field(sw, 0, 2), saved_sw) &&
                  same(c.fp.read_field(tw, 0, 2), saved_tw) &&
                  same(c.fp.read_field({F::X87PhysicalRegister, std::uint8_t(top)}, 0, 10), saved_raw),
              "failed lower store retains status/tag/raw80 without committing pop");
        const auto out = bits(0x4000000000000000ull, 8);
        for (U n = 0; n < 8u; ++n)
            check(c.memory.cells.at(P + 0x10u + n) == (n < prefix ? out.bytes[n] : 0xA5u),
                  "only declared FSTP byte prefix replaces genuine parent frame holes");
        check(std::find(c.visited.begin(), c.visited.end(), 0x420514F8u) == c.visited.end(),
              "failed lower publication never reaches parent control");
    }
    for (bool observed : {false, true}) {
        Case c;
        c.throw_import = true;
        c.enter();
        rejected([&] { c.run(observed); }, "import throw cannot invent any higher source return");
        check(c.import_calls == 1 && c.memory.peek(0x600000u, 2) == 0x39A7u &&
                  c.lower_numeric.requests.size() == 4,
              "import throw retains completed lower prefix and exactly four preimport scalar requests");
        rejected([&] { (void)c.cpu.reg(R::Ebp).read(); },
                 "joint failure poisons GP across whole source chain");
        rejected([&] { (void)c.fp.read_field(sw, 0, 2); },
                 "joint failure poisons FP across whole source chain");
        rejected([&] { (void)c.flags.read(1); },
                 "joint failure poisons conditions across whole source chain");
        if (observed)
            check(std::find(c.visited.begin(), c.visited.end(), 0x420278B9u) == c.visited.end() &&
                      std::find(c.visited.begin(), c.visited.end(), 0x42027528u) == c.visited.end(),
                  "failed import reaches neither lower nor wrapper RET");
    }
    {
        Case c;
        c.on_lower = [&](U pc) {
            if (pc == 0x420276A3u) {
                c.set(cw, 0x037Eu);
                c.set(sw, 0x8081u);
            }
        };
        c.enter();
        rejected([&] { c.run(true); }, "constructed pending getter WAIT stops real joined source");
        check(c.import_calls == 0 && c.lower_numeric.requests.empty() &&
                  c.status.requests.size() == 1 && number(c.fp.read_field(sw, 0, 2)) == 0x8081u,
              "pending getter never stores, clears, numerically loads or imports");
        check(std::find(c.visited.begin(), c.visited.end(), 0x420514F8u) == c.visited.end(),
              "pending getter does not synthesize parent continuation");
    }
    constructed = false;
}

void coverage() {
    const std::set<U> parent_expected(report_test::original_parent_rows.begin(),
                                      report_test::original_parent_rows.end());
    const std::set<U> lower_expected(record_test::OriginalRows.begin(),
                                     record_test::OriginalRows.end());
    const std::set<U> wrapper_expected{0x42027506u, 0x42027508u, 0x42027509u, 0x4202750Bu, 0x4202750Du,
                                       0x42027510u, 0x42027513u, 0x42027516u, 0x42027519u, 0x4202751Cu,
                                       0x4202751Fu, 0x42027524u, 0x42027527u, 0x42027528u};
    for (const auto& rows : {normal_rows, constructed_rows})
        check(std::includes(parent_expected.begin(), parent_expected.end(), rows.begin(), rows.end()),
              "all parent observations belong to pinned original110");
    for (const auto& rows : {lower_rows, constructed_lower_rows})
        check(std::includes(lower_expected.begin(), lower_expected.end(), rows.begin(), rows.end()),
              "all lower observations belong to pinned original269");
    check(wrapper_rows == wrapper_expected &&
              std::includes(wrapper_expected.begin(), wrapper_expected.end(),
                            constructed_wrapper_rows.begin(), constructed_wrapper_rows.end()),
          "exact normal wrapper14 PCs and bounded constructed wrapper PCs match saved original");
    check(normal_modes == std::array<std::size_t, 2>{6, 6} &&
              constructed_modes == std::array<std::size_t, 2>{4, 8},
          "finite ordinary/observer invocation distribution");
    check(wrapper_rows.size() == 14 && lower_rows.contains(0x420278B9u),
          "normal source join reaches full straight wrapper and lower real RET");
    std::cout << "normal parentPC=" << normal_rows.size() << "/110 wrapperPC=" << wrapper_rows.size()
              << "/14 lowerPC=" << lower_rows.size() << "/269\n";
    std::cout << "normal ordinary=" << normal_modes[0] << " observed=" << normal_modes[1]
              << " constructed ordinary=" << constructed_modes[0]
              << " observed=" << constructed_modes[1] << " lower_native=" << numeric_arms
              << " status_software=" << status_arms << " fnclex_software=" << fnclex_arms
              << " parent_native=" << numerical_arms << " original_import_execution=0\n";
}
} // namespace

int main() {
    using namespace join_test;
    try {
        stage = "normal required-source anchors";
        anchors();
        stage = "finite current/failure joins";
        failures();
        stage = "current checker/callback phases";
        handler_phases();
        stage = "scope";
        coverage();
        std::cout << "PASS checks=" << checks
                  << " source_invocations=" << normal_cases + constructed_cases << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << stage << " checks=" << checks << ": " << e.what() << '\n';
        return 1;
    }
}
