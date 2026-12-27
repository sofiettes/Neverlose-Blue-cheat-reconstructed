#include "candidate_worker_final_native_fixture.hpp"

namespace {

void early_exits_and_real_success() {
    ParentFixture early;
    early.put(0x424F45B0u, 0);
    early.run_parent();
    check(
        early.actual_sites.empty() && early.entity_calls.empty() && early.copies.empty() &&
            early.getb(ParentFixture::candidate + 0x138u) == 0,
        "real parent null context path runs source probe/frame/context then exits before matrix helpers");
    check(early.last_esp == ParentFixture::worker_sp && early.last_fs == NativeCase::entry_fs &&
              early.initial_fs_queries == std::vector<U>{0},
          "parent RET4 restores actual entryFS0 after the closed probe leaves FS0 untouched");
    ParentFixture full;
    full.on_exit = [&](Abi& abi) {
        check(abi.reg(Reg::Ebp).read() == NativeCase::saved_bp &&
                  abi.reg(Reg::Ebx).read() == NativeCase::saved_bx &&
                  abi.reg(Reg::Esi).read() == NativeCase::saved_si &&
                  abi.reg(Reg::Edi).read() == NativeCase::saved_di,
              "real complete parent consumes its source saved GP cells");
    };
    full.run_parent();
    check(full.getb(ParentFixture::candidate + 0x138u) == 1 &&
              full.last_esp == ParentFixture::worker_sp && full.last_fs == NativeCase::entry_fs,
          "real parent and all closed child joins complete candidate ready store and RET4");
    check(
        full.entity_calls.size() == 1 && full.copies.size() == 4 && full.moduli.size() == 3 &&
            full.trig_calls.size() == 24 && full.index_calls == 4,
        "successful parent executes real context/index/lookup, four geometry/copy/State/bank passes and three classifier/fmod loops");
    for (U i = 0; i < 4; ++i) {
        const U output = ParentFixture::bank_data + i * 0x1000u;
        check(full.get(ParentFixture::candidate + 0x13Cu + i * 12u + 4u) == output + 80u,
              "each real bank retains actual one-record active extent");
        check(full.get(output) == bits(1) && full.get(output + 0x14u) == bits(1) &&
                  full.get(output + 0x28u) == bits(1) && full.get(output + 0x2Cu) == bits(-4),
              "independent identity local/bone transform retains State-corrected Z in each real bank");
        check(full.copies[i][3] == 144u, "metadata count3 limits source scratch copy to144 bytes");
    }
    check(full.get(ParentFixture::parent_S + 0xD0u + 144u) == 0xC7C7C7C7u,
          "short source copy retains actual unwritten matrix scratch remainder");
}

void worker_angle_and_descriptor_order() {
    using F = ParentFixture;
    constexpr U s = F::parent_S, c = F::candidate;
    constexpr std::array<float, 3> offsets{45, -45, 90};

    // The first pass copies the input unchanged. The later passes each
    // add their own displacement to that same input before calling fmod.
    struct Angles {
        float input;
        std::array<float, 3> normalized;
    };

    constexpr Angles cases[] = {{135, {180, 90, -135}},   {-135, {-90, -180, -45}},
                                {170, {-145, 125, -100}}, {-170, {-125, 145, -80}},
                                {495, {180, 90, -135}},   {-495, {-90, -180, -45}}};
    for (const auto& angles : cases) {
        F f;
        f.entry_worker_sp = s + 0x1910u;
        f.put(F::entry_record + 0x68u, bits(angles.input));
        for (U i = 0; i < 3; ++i)
            f.put(0x42077EA8u + 4u * i, bits(offsets[i]));
        // Distinct sentinels cover all five earlier descriptors and the pose word.
        for (U offset = 0xF8u; offset <= 0x134u; offset += 4u)
            f.put(c + offset, 0xA5000000u + offset);
        const auto earlier = f.snapshot(c + 0xF8u, 0x40u);
        f.before_actual = [&](const Entry& entry) {
            const auto site = entry.native().call.instruction;
            if (site != 0x41478CEEu && site != 0x41478DEDu)
                return;
            const auto i = U(f.copies.size());
            check(i < 4u && site == (i == 0 ? 0x41478CEEu : 0x41478DEDu) && f.moduli.size() == i,
                  "one original copy precedes three interleaved modulus and copy calls");
            check(f.arg(entry, 0) == s + 0xD0u && f.arg(entry, 1) == F::entry_record + 0xC0u &&
                      f.arg(entry, 2) == 144u,
                  "each angle pass copies three original matrices into the same scratch range");
            check(f.word(entry, s + 0xC8u) == bits(i == 0 ? angles.input : angles.normalized[i - 1u]),
                  "copy sees the expected angle including the exact signed 180 boundaries");
            check(f.word(entry, s + (i == 0 ? 8u : 12u)) == c + 0x13Cu + 12u * i &&
                      f.getb(c + 0x138u) == 0,
                  "copy sees the next final descriptor before publication");
            if (i != 0) {
                check(f.moduli.back() ==
                          std::pair<double, double>{angles.input + offsets[i - 1u], 360.0},
                      "modulus receives the independently displaced angle and 360 as two doubles");
            }
        };
        const bool fail_last = angles.input == -170;
        if (fail_last)
            f.deny_write = F::bank_data + 0x3000u;
        if (fail_last)
            caught<Failure>([&] { f.run_from_worker(); });
        else
            check(f.run_from_worker() == c, "ordinary final call returned a different candidate");
        check(f.copies.size() == 4 && f.moduli.size() == 3 &&
                  f.get(s + 0x18D8u) == f.entry_worker_sp - 12u && f.get(s + 0x18DCu) == s,
              "aligned worker entry retains the parent frame through all four copies");
        check(f.snapshot(c + 0xF8u, 0x40u) == earlier,
              "final preparation preserves earlier descriptors and pose");
        std::vector<U> destinations;
        for (const auto& [token, bytes] : f.source_writes) {
            if (token != s - 16u || bytes.size() != 4)
                continue;
            U value;
            std::memcpy(&value, bytes.data(), 4);
            if (value >= c + 0x13Cu && value < c + 0x16Cu)
                destinations.push_back(value);
        }
        check(destinations == std::vector<U>{c + 0x13Cu, c + 0x148u, c + 0x154u, c + 0x160u},
              "four bank calls receive the final descriptor addresses in order");
        check(f.getb(c + 0x138u) == (fail_last ? 0u : 1u),
              "only completion of the last bank publishes the ready byte");
        if (fail_last) {
            check(f.get(F::bank_data + 0x2000u) != 0xDCDCDCDCu &&
                      f.get(F::bank_data + 0x3000u) == 0xDCDCDCDCu,
                  "last bank failure preserves the third bank and leaves the rejected word unchanged");
        } else
            check(f.last_esp == f.entry_worker_sp && f.last_fs == NativeCase::entry_fs,
                  "aligned worker call restores the original stack and exception head");
    }
}

void worker_call_boundary() {
    using F = ParentFixture;
    constexpr U stack = F::parent_S + 0x1910u;
    F misaligned;
    caught<fc::UnsupportedCandidateWorkerFinalPath>([&] { misaligned.run_from_worker(); });
    check(misaligned.source_writes.empty(), "invalid worker frame issued a CALL");
    for (unsigned mode = 0; mode < 3; ++mode) {
        F f;
        f.entry_worker_sp = stack;
        f.put(0x424F45B0u, 0);
        f.put(0x42508430u, Case::engine);
        f.put(Case::table + 0x34u, 0xAABB1234u);
        f.before_actual = [&](const Entry& entry) {
            check(entry.native().call.instruction == 0x41B8AD9Cu &&
                      f.word(entry, stack - 4) == 0xFFFFFFFEu &&
                      f.word(entry, stack - 8) == 0x414A5D22u &&
                      f.word(entry, stack - 12) == NativeCase::saved_bp &&
                      f.word(entry, stack - 16) == 0xFFFFFFFEu &&
                      f.word(entry, stack - 20) == F::candidate && f.word(entry, stack - 24) == stack,
                  "final prologue did not receive the worker CALL, timing and saved registers");
            if (mode) {
                const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(0xB10000u);
                entry.native().storage.write_bytes(stack - (mode == 1 ? 20 : 24), bytes);
            }
        };
        if (mode == 2)
            caught<fc::UnsupportedCandidateWorkerFinalPath>([&] { f.run_from_worker(0xFFFFFFFEu); });
        else
            check(f.run_from_worker(0xFFFFFFFEu) == (mode ? 0xB10000u : F::candidate) &&
                      f.last_esp == stack,
                  "worker did not receive the live EDI after RET4");
        check(f.actual_sites.size() == 1 && f.getb(F::candidate + 0x138u) == 0,
              "unexpected final early return");
    }
}

void entry_validation_and_probe_data() {
    for (bool forged : {false, true}) {
        ParentFixture f;
        std::vector<std::uint8_t> before;
        std::size_t writes{};
        f.on_failure = [&](Abi&) {
            check(
                f.snapshot(NativeCase::stack_begin, NativeCase::stack_size) == before &&
                    f.source_writes.size() == writes && f.actual_sites.empty(),
                "wrong physical ESP or forged issued call fails before any parent source write or primitive");
        };
        caught<std::runtime_error>([&] {
            f.run_parent(64, [&](Boundary& call, Abi& abi) {
                if (forged)
                    ++call.return_eip;
                else
                    abi.reg(Reg::Esp) += 4u;
                before = f.snapshot(NativeCase::stack_begin, NativeCase::stack_size);
                writes = f.source_writes.size();
            });
        });
    }
    ParentFixture real;
    real.put(0x424F45B0u, 0);
    real.run_parent();
    const auto find_write = [&](U token, U word) {
        for (std::size_t i = 0; i < real.source_writes.size(); ++i) {
            const auto& [address, bytes] = real.source_writes[i];
            if (address == token && bytes.size() == 4) {
                U value;
                std::memcpy(&value, bytes.data(), 4);
                if (value == word)
                    return i;
            }
        }
        return real.source_writes.size();
    };
    const auto save = find_write(ParentFixture::parent_S + 0x18E8u, ParentFixture::candidate);
    const auto moved = find_write(ParentFixture::parent_S - 4u, 0x41478543u);
    const auto frame = find_write(ParentFixture::parent_S + 0x18D8u, ParentFixture::parent_S + 0x1900u);
    const auto admin = find_write(ParentFixture::parent_S + 0x18E8u, 0xFFFFFFFFu);
    check(
        save < moved && moved < frame && frame < admin,
        "real probe saves candidateECX and relocates originalRET before parent frame stores reuse its savedECX cell");
    check(
        real.get(ParentFixture::parent_S + 0x18DCu) == ParentFixture::parent_S &&
            real.initial_fs_queries == std::vector<U>{0} && real.actual_sites.empty(),
        "closed probe derives actual parent frame and leaves entryFS0 live without an opaque snapshot");
    check(std::find(real.live_reads.begin(), real.live_reads.end(),
                    std::pair{ParentFixture::parent_S, 4u}) != real.live_reads.end() &&
              std::find(real.live_reads.begin(), real.live_reads.end(),
                        std::pair{ParentFixture::parent_S - 0x1000u, 4u}) != real.live_reads.end(),
          "joined source probe consumes both actual page bases including below the final parent frame");
    ParentFixture changed;
    changed.map(0xB10000u, 0x400);
    changed.put(0xB1004Cu, 1);
    changed.entry_candidate = 0xB10000u;
    changed.run_parent();
    check(
        changed.copies.empty() && changed.get(ParentFixture::parent_S - 4u) == 1 &&
            changed.getb(ParentFixture::candidate + 0x138u) == 0,
        "actual incoming candidateECX survives real probe save/restore and selects the native context index");
    ParentFixture shifted;
    shifted.put(0x424F45B0u, 0);
    shifted.entry_worker_sp += 0x100u;
    shifted.run_parent();
    const U shifted_s = ParentFixture::parent_S + 0x100u;
    check(
        shifted.get(shifted_s + 0x18D8u) == shifted.entry_worker_sp - 12u &&
            shifted.get(shifted_s + 0x18DCu) == shifted_s &&
            shifted.last_esp == shifted.entry_worker_sp && shifted.last_fs == NativeCase::entry_fs,
        "actual callerESP derives shifted parent frame and BP through complete source probe and RET4");
    ParentFixture redirected;
    redirected.put(0x42508430u, Case::engine);
    redirected.put(Case::table + 0x34u, 0xAABBCCDDu);
    redirected.convar_result = 1;
    const U bp = ParentFixture::parent_S + 0x1C00u;
    redirected.put(bp - 12u, 0x11111111u);
    redirected.put(bp - 8u, 0x22222222u);
    redirected.put(bp - 4u, 0x33333333u);
    redirected.put(bp, 0x44444444u);
    redirected.put(bp + 4u, 0x414A5D22u);
    redirected.after_phase = [&](NativeCase::Snapshot& returned) {
        if (returned.call.instruction == 0x41B8AD9Cu)
            returned.gp[3] = bp;
    };
    redirected.on_exit = [&](Abi& abi) {
        check(
            abi.reg(Reg::Esi).read() == 0x11111111u && abi.reg(Reg::Edi).read() == 0x22222222u &&
                abi.reg(Reg::Ebx).read() == 0x33333333u && abi.reg(Reg::Ebp).read() == 0x44444444u,
            "parent source POPs consume actual BP returned by a real primitive rather than a fabricated probe result");
    };
    redirected.run_parent();
    check(
        redirected.get(ParentFixture::parent_S + 0x18D8u) == ParentFixture::parent_S + 0x1900u &&
            redirected.last_esp == bp + 12u && redirected.last_fs == NativeCase::entry_fs,
        "actual later primitive redirects parent epilogue while the closed probe frame prefix and saved entryFS0 stay source owned");
    ParentFixture head;
    head.fail_entry_fs = true;
    head.on_failure = [&](Abi& abi) {
        check(
            abi.reg(Reg::Esp).read() == ParentFixture::parent_S &&
                abi.reg(Reg::Esi).read() == ParentFixture::parent_S,
            "missing entryFS0 leaves actual closed-probe result readable rather than poisoning an invented opaque phase");
    };
    caught<Failure>([&] { head.run_parent(); });
    check(
        head.get(ParentFixture::parent_S + 0x18D8u) == ParentFixture::parent_S + 0x1900u &&
            head.get(ParentFixture::parent_S + 0x18DCu) == ParentFixture::parent_S &&
            head.get(ParentFixture::parent_S + 0x18E0u) == 0xC7C7C7C7u && head.actual_sites.empty(),
        "missing actual entryFS0 fails after complete probe and earlier admin stores before FS0 capture/install");
    ParentFixture missing;
    missing.bind_entry_candidate = false;
    missing.on_failure = [&](Abi& abi) {
        check(
            abi.reg(Reg::Esp).read() == ParentFixture::parent_S + 0x18ECu &&
                abi.reg(Reg::Eax).read() == 0x18F0u,
            "unbound incomingECX fails at real probe PUSH before any probe stack transition or frame assumption");
    };
    caught<fc::UnsupportedCandidateNativeAbiPath>([&] { missing.run_parent(); });
    check(
        missing.get(ParentFixture::parent_S + 0x18ECu) == 0x41478543u &&
            missing.get(ParentFixture::parent_S + 0x18D8u) == 0xC7C7C7C7u &&
            missing.initial_fs_queries.empty(),
        "unbound actual candidate retains only real parent prefix and probe CALL before source ECX use");
    for (bool short_value : {false, true}) {
        ParentFixture page;
        if (short_value)
            page.short_read = ParentFixture::parent_S - 0x1000u;
        else
            page.missing_read = ParentFixture::parent_S - 0x1000u;
        page.on_failure = [&](Abi& abi) {
            check(
                abi.reg(Reg::Esp).read() == ParentFixture::parent_S + 0x18E8u &&
                    abi.reg(Reg::Eax).read() == ParentFixture::parent_S - 0x1000u &&
                    abi.reg(Reg::Ecx).read() == ParentFixture::parent_S - 4u,
                "missing/short below-frame page retains real probe savedESP/current page/target before POP or return relocation");
        };
        caught<std::runtime_error>([&] { page.run_parent(); });
        check(
            page.get(ParentFixture::parent_S + 0x18E8u) == ParentFixture::candidate &&
                page.get(ParentFixture::parent_S + 0x18E0u) == 0xC7C7C7C7u &&
                page.initial_fs_queries.empty() && page.actual_sites.empty(),
            "page failure retains probe ECX save and prior source bytes with no parent frame or primitive fallback");
    }
    for (bool partial : {false, true}) {
        ParentFixture store;
        if (partial) {
            store.partial_write = ParentFixture::parent_S - 4u;
            store.partial_prefix = 2;
        } else
            store.deny_write = ParentFixture::parent_S - 4u;
        store.on_failure = [&](Abi& abi) {
            check(
                abi.reg(Reg::Esp).read() == ParentFixture::parent_S - 4u &&
                    abi.reg(Reg::Eax).read() == 0x41478543u &&
                    abi.reg(Reg::Ecx).read() == ParentFixture::candidate,
                "failed relocatedRET store retains actual restoredECX and XCHGESP/EAX before realRET");
        };
        caught<Failure>([&] { store.run_parent(); });
        check(
            store.get(ParentFixture::parent_S - 4u) == (partial ? 0xC7C78543u : 0xC7C7C7C7u) &&
                store.get(ParentFixture::parent_S + 0x18D8u) == 0xC7C7C7C7u,
            "read-only or partial relocatedRET retains actual completed bytes before parent frame writes");
    }
    ParentFixture coverage;
    coverage.stack_coverage_begin = ParentFixture::parent_S - 4u;
    coverage.on_failure = [&](Abi& abi) {
        check(
            abi.reg(Reg::Esp).read() == ParentFixture::parent_S + 0x18E8u &&
                abi.reg(Reg::Eax).read() == ParentFixture::parent_S - 0x1000u &&
                abi.reg(Reg::Ecx).read() == ParentFixture::parent_S - 4u,
            "insufficient joined envelope fails at real below-frame page consumption after prior source probe prefix");
    };
    caught<fc::UnsupportedCandidateNativeAbiPath>([&] { coverage.run_parent(); });
    check(
        coverage.live_reads.back() == std::pair{ParentFixture::parent_S, 4u} &&
            coverage.get(ParentFixture::parent_S + 0x18E0u) == 0xC7C7C7C7u,
        "coverage guard rejects below-frame page before unchecked backing acquisition or parent frame install");
    for (bool missing_phase : {false, true}) {
        ParentFixture phase;
        phase.put(0x42508430u, Case::engine);
        phase.put(Case::table + 0x34u, 0xAABBCCDDu);
        phase.convar_result = 1;
        const U reused = ParentFixture::parent_S + 0x18ECu, head_word = 0xFA701234u;
        if (missing_phase)
            phase.missing_stack = reused;
        phase.before_actual = [&](const Entry& entry) {
            if (entry.native().call.instruction == 0x41B8AD9Cu) {
                const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(head_word);
                entry.native().storage.write_bytes(reused, bytes);
            }
        };
        phase.after_phase = [&](NativeCase::Snapshot& returned) {
            if (returned.call.instruction == 0x41B8AD9Cu)
                returned.gp[1] = ParentFixture::parent_S + 12u;
        };
        if (missing_phase) {
            phase.on_failure = [&](Abi& abi) {
                check(
                    abi.reg(Reg::Esp).read() == ParentFixture::parent_S &&
                        abi.reg(Reg::Eax).read() == 1 &&
                        abi.reg(Reg::Esi).read() == ParentFixture::parent_S + 12u,
                    "missing actual post-primitive stack retains current phase GP before FS0 restore or POPs");
            };
            caught<fc::UnsupportedCandidateNativeAbiPath>([&] { phase.run_parent(); });
        } else {
            phase.run_parent();
            check(
                phase.last_fs == head_word && phase.last_esp == ParentFixture::worker_sp,
                "real primitive can reuse the consumed original probeRET cell and redirected ESI reloads its actual phase bytes for FS0 restore");
        }
        check(
            phase.actual_sites == std::vector<U>{0x41B8AD9Cu} &&
                std::any_of(
                    phase.stack_reads.begin(), phase.stack_reads.end(),
                    [&](auto request) { return request == std::array<U, 3>{0x41B8AD9Cu, reused, 4u}; }),
            "source-owned probe creates no opaque snapshot and later shared storage loads belong to actual virtual34 phase");
        check(std::none_of(phase.gp_reads.begin(), phase.gp_reads.end(),
                           [](auto query) { return query.first == 0x4147853Eu; }),
              "later source GP consumption never acquires fabricated post-probe snapshots");
    }
}

void context_index_lookup_and_generator_joins() {
    ParentFixture negative;
    negative.put(ParentFixture::context + 0x4Cu, 12);
    negative.run_parent();
    check(negative.entity_calls.empty() && negative.copies.empty() &&
              negative.getb(ParentFixture::candidate + 0x138u) == 0,
          "native index below minus1 exits before lookup and matrix work");
    ParentFixture exact;
    exact.put(ParentFixture::context + 0x4Cu, 11);
    exact.put(ParentFixture::context + 0xF04u + 0x24u, bits(0.25f));
    exact.run_parent();
    check(exact.entity_calls.size() == 1 && exact.get(ParentFixture::parent_S + 0xA8u) == bits(0.25f) &&
              exact.getb(ParentFixture::candidate + 0x138u) == 1,
          "exact minus1 reaches real nonpositive native lookup then actual context-F04 fallback");
    ParentFixture generated;
    generated.put(ParentFixture::context + 0xF40u, ParentFixture::history);
    generated.run_parent();
    check(
        std::any_of(generated.frame_calls.begin(), generated.frame_calls.end(),
                    [](auto frame) { return frame[0] == 0x41343200u; }) &&
            generated.getb(ParentFixture::candidate + 0x138u) == 1,
        "real native lookup enters published generator source and its actual early RET before fallback parent completion");
    ParentFixture aliased;
    aliased.put(0x42508430u, Case::engine);
    aliased.put(Case::table + 0x34u, 0xAABBCCDDu);
    aliased.map(0x41488EF0u, 0x20u);
    aliased.put(0x41488EFCu, 0);
    bool saw_limit = false;
    aliased.before_actual = [&](const Entry& entry) {
        if (entry.native().call.instruction == 0x41B8AD9Cu) {
            const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(0x41478585u);
            entry.native().storage.write_bytes(ParentFixture::parent_S + 12u, bytes);
        }
        if (entry.native().call.instruction == 0x4135F393u) {
            saw_limit = true;
            check(
                entry.reg(Reg::Ebp).read() == ParentFixture::context,
                "index consumes delta argument after parent frame8 store aliases its already pushed cell");
        }
    };
    aliased.after_phase = [&](NativeCase::Snapshot& phase) {
        if (phase.call.instruction == 0x41B8AD9Cu)
            phase.gp[4] = ParentFixture::parent_S + 12u;
    };
    aliased.throw_site = 0x4135F393u;
    caught<Failure>([&] { aliased.run_parent(); });
    bool saw_delta = false, saw_context_after = false;
    for (const auto& [token, bytes] : aliased.source_writes)
        if (token == ParentFixture::parent_S + 8u && bytes.size() == 4) {
            U value;
            std::memcpy(&value, bytes.data(), 4);
            if (value == 1)
                saw_delta = true;
            else if (saw_delta && value == ParentFixture::context)
                saw_context_after = true;
        }
    check(
        saw_limit && saw_delta && saw_context_after,
        "real index PUSH/store alias retains source order without typed arguments or post-frame overlays");
}

void copy_domains_and_actual_failures() {
    ParentFixture zero;
    zero.put(Case::model + 0x9Cu, 0);
    for (U i = 0; i < 3; ++i)
        for (U n = 0; n < 12; ++n)
            zero.put(ParentFixture::parent_S + 0xD0u + i * 48u + n * 4u,
                     zero.get(ParentFixture::entry_record + 0xC0u + i * 48u + n * 4u));
    zero.missing_read = ParentFixture::entry_record + 0xC0u;
    zero.run_parent();
    check(zero.copies.size() == 4 && std::all_of(zero.copies.begin(), zero.copies.end(),
                                                 [](auto copy) { return copy[3] == 0; }),
          "zero signed metadata count produces four actual zero-byte copy calls");
    for (U i = 0; i < 4; ++i)
        check(zero.get(ParentFixture::bank_data + i * 0x1000u + 0x2Cu) == bits(10),
              "unwritten actual scratch matrix feeds real bank when State count is nonpositive");
    ParentFixture wrapped;
    wrapped.put(Case::model + 0x9Cu, 0xFFFFFFFFu);
    caught<Failure>([&] { wrapped.run_parent(); });
    check(wrapped.copies.size() == 1 && wrapped.copies.front()[3] == 0xFFFFFFD0u &&
              wrapped.trig_calls.empty(),
          "negative metadata count reaches actual wrapped48-byte copy length before backend failure");
    ParentFixture format;
    format.put(0x424F4AE8u, 0);
    format.throw_site = 0x41478C19u;
    caught<Failure>([&] { format.run_parent(); });
    check(
        format.get(ParentFixture::parent_S - 20u) == 0x41478C1Eu &&
            format.get(ParentFixture::parent_S + 0xA4u) == bits(1) && format.copies.empty(),
        "formatter failure follows exact source argument/CALL stores and completed State-field prefix");
    ParentFixture repaired;
    repaired.put(0x424F4AE8u, 0);
    repaired.on_format = [&] { repaired.put(0x424F4AE8u, 0x180); };
    repaired.run_parent();
    check(
        repaired.diagnostics == std::vector<std::string>{"%s %s %s is 0\n"} &&
            repaired.getb(ParentFixture::candidate + 0x138u) == 1,
        "actual formatter mutation of missing property is reloaded before real helper graph continues");
    for (U site : {0x41478CEEu, 0x41478DEDu, 0x41478D70u}) {
        ParentFixture failure;
        failure.throw_site = site;
        failure.on_failure = [&](Abi& abi) {
            caught<fc::UnsupportedCandidateNativeAbiPath>([&] { (void)abi.reg(Reg::Ebp).read(); });
        };
        caught<Failure>([&] { failure.run_parent(); });
        check(failure.actual_sites.back() == site &&
                  failure.getb(ParentFixture::candidate + 0x138u) == 0,
              "copy/fmod actual throw poisons phase after own source CALL and before ready flag");
        if (site == 0x41478CEEu)
            check(failure.trig_calls.empty() && failure.moduli.empty(),
                  "first copy failure precedes native State and bank");
        else
            check(failure.get(ParentFixture::bank_data + 0x2Cu) == bits(-4) &&
                      failure.trig_calls.size() == 6,
                  "later actual failure retains completed first real State/bank output");
        if (site == 0x41478D70u)
            check(failure.get(ParentFixture::parent_S - 20u) == 0x41478D75u &&
                      failure.get(ParentFixture::parent_S + 0x98u) == 0xC7C7C7C7u,
                  "fmod failure keeps both stored doubles and CALL word before unreached FSTP32 spill");
    }
}

void actual_bank_and_return_aliases() {
    ParentFixture scaled;
    scaled.put(Case::actor + 0x1A4u, bits(2));
    scaled.run_parent();
    for (U i = 0; i < 4; ++i) {
        const U output = ParentFixture::bank_data + i * 0x1000u;
        check(
            scaled.get(output) == bits(0.5f) && scaled.get(output + 0x14u) == bits(0.5f) &&
                scaled.get(output + 0x28u) == bits(0.5f) && scaled.get(output + 0x2Cu) == bits(-2),
            "real Scale2 and bank reciprocal/column path produce independent half-basis and translated Z");
    }
    ParentFixture loop;
    loop.put(ParentFixture::candidate + 0x148u + 4u, ParentFixture::bank_data + 0x1000u);
    loop.before_actual = [&](const Entry& entry) {
        if (entry.native().call.instruction == 0x41343D7Du) {
            const auto put = [&](U token, U value) {
                const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(value);
                entry.native().storage.write_bytes(token, bytes);
            };
            put(entry.native().call.entry_esp + 0xACu, ParentFixture::candidate + 0x200u);
            put(ParentFixture::parent_S + 0x4Cu, 0xFFFFFFFCu);
        }
    };
    loop.run_parent();
    check(loop.copies.size() == 2 && loop.moduli.size() == 1 && loop.fills.size() == 1 &&
              loop.getb(ParentFixture::candidate + 0x138u) == 1,
          "actual bank fill mutates live parent counter so complete source exits after one later loop");
    check(
        loop.get(ParentFixture::parent_S + 0xCu) == ParentFixture::candidate + 0x20Cu &&
            loop.get(ParentFixture::parent_S + 0x4Cu) == 0xFFFFFFFCu,
        "parent increments actual bank-restored BX and rereads aliased frame4C rather than a typed destination or fixed loop");
    ParentFixture changed;
    bool immutable = false;
    changed.before_actual = [&](const Entry& entry) {
        if (entry.native().call.instruction == 0x41478CEEu) {
            const U original = entry.reg(Reg::Edi).read();
            changed.active->define_register(Reg::Edi, 0xDEAD0000u);
            immutable = entry.reg(Reg::Edi).read() == original;
            check(original == ParentFixture::parent_S + 0xD0u,
                  "actual copy entry snapshots incoming matrix pointer before later live GP change");
        }
    };
    caught<fc::UnsupportedCandidateEntryStatePath>([&] { changed.run_parent(); });
    check(
        immutable && changed.copies.size() == 1 && changed.trig_calls.empty() &&
            changed.get(ParentFixture::parent_S - 12u) == 0xDEAD0000u,
        "immutable primitive entry preserves incoming GP while actual changed returned DI drives following native State argument");
    ParentFixture wrong;
    wrong.put(0x42508430u, Case::engine);
    wrong.put(Case::table + 0x34u, 0xAABBCCDDu);
    wrong.before_actual = [&](const Entry& entry) {
        if (entry.native().call.instruction == 0x41B8AD9Cu) {
            const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(0xBAD0BAD0u);
            entry.native().storage.write_bytes(ParentFixture::parent_S + 0x1904u, bytes);
        }
    };
    wrong.put(0x424F45B0u, 0);
    bool saw = false;
    wrong.on_failure = [&](Abi& abi) {
        saw = true;
        check(abi.reg(Reg::Ebp).read() == NativeCase::saved_bp &&
                  abi.reg(Reg::Esi).read() == NativeCase::saved_si &&
                  abi.exception_chain_head() == NativeCase::entry_fs,
              "wrong parent closed RET is checked after completed GP POPs and actual FS0 restoration");
    };
    caught<fc::UnsupportedCandidateNativeAbiPath>([&] { wrong.run_parent(); });
    check(saw, "parent closed return alias has no invented successful cleanup");
}
}

int main() {
    try {
        check(std::fegetround() == FE_TONEAREST, "nearest/even required");
        check((_mm_getcsr() & 0xFFC0u) == 0x1F80u, "strict masked gradual SSE2 required");
        early_exits_and_real_success();
        entry_validation_and_probe_data();
        context_index_lookup_and_generator_joins();
        copy_domains_and_actual_failures();
        actual_bank_and_return_aliases();
        worker_angle_and_descriptor_order();
        worker_call_boundary();
        std::cout << "candidate worker final native: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "candidate worker final native after " << checks << ": " << e.what() << '\n';
        return 1;
    } catch (...) {
        std::cerr << "candidate worker final native after " << checks
                  << ": unexpected actual failure\n";
        return 1;
    }
}
