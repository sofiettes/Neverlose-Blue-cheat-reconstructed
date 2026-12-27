Counts delta(const Counts& now, const Counts& old) {
    return {now.fldcw_native - old.fldcw_native,   now.fldcw_requests - old.fldcw_requests,
            now.fld64_native - old.fld64_native,   now.fld64_requests - old.fld64_requests,
            now.software_wait - old.software_wait, now.software_fnstcw - old.software_fnstcw};
}

void Case::parent_checkpoint(U pc) {
    const U residue = s - 0x100000u;
    if (pc == 0x42027534u)
        check(cpu.reg(R::Esp).read() == s - 0x28u &&
                  flag_bits(conditions) == Flags{All, exception27529_lit::SubSp20Flags[residue]},
              "literal SUB ESP20 full conditions before XOR overwrites them");
    if (pc == 0x42027536u) {
        const U index = cpu.reg(R::Eax).read();
        check(index < 29u, "table index is within original29-entry loop");
        const Flags expected = index == 0u
                                   ? Flags{Logical, 0x44u}
                                   : Flags{All, exception27529_lit::IndexCmp29Flags[index - 1u]};
        check(flag_bits(conditions) == expected,
              "literal XOR or preceding CMP29 conditions at each real key read");
    }
    if (pc == 0x4202753Du) {
        const U index = cpu.reg(R::Eax).read();
        const bool unmatched = kind == "unmatched" || kind == "code1-short-present";
        const U matched = data.value("match_index", 0u);
        check(index < 29u, "checked key CMP keeps original index");
        const U value =
            !unmatched && index == matched ? 0x44u : exception27529_lit::MissKeyCmpFlags[index];
        check(flag_bits(conditions) == Flags{All, value},
              "all six literal key CMP conditions precede JE");
    }
    if (pc == 0x42027540u || pc == 0x42027543u) {
        const U index = cpu.reg(R::Eax).read();
        check(index >= 1u && index <= 29u, "actual INC loop index remains bounded");
        const U value = pc == 0x42027540u ? exception27529_lit::MissIndexIncFlags[index - 1u]
                                          : exception27529_lit::IndexCmp29Flags[index - 1u];
        check(flag_bits(conditions) == Flags{All, value},
              "literal INC carry preservation and CMP29 full conditions");
    }
    if (pc == 0x42027566u || pc == 0x42027570u)
        check(flag_bits(conditions) == Flags{All, 0x44u},
              "matched payload load/store preserves equal key CMP flags until TEST");
    if (pc == 0x42027572u)
        check(flag_bits(conditions) == Flags{Logical, short_route ? 0x44u : 4u},
              "literal current payload TEST conditions choose null versus record path");
    if (pc == 0x42027549u)
        check(flag_bits(conditions) == Flags{Logical, 0x44u},
              "short RMW or null TEST supplies exact logical zero conditions");
    if (pc == 0x42027564u)
        check(cpu.reg(R::Esp).read() == s - 0x28u &&
                  flag_bits(conditions) == Flags{All, exception27529_lit::ShortAdd0CFlags[residue]},
              "short current ADD0C supplies full literal final conditions");
    if (pc == 0x420275ACu)
        check(cpu.reg(R::Eax).read() == 0x37Fu && cpu.reg(R::Ecx).read() == 0xFFFF037Fu &&
                  flag_bits(conditions) == Flags{Logical, 0u},
              "actual control child returns oldCW and full ECX/OR16 conditions before LEA");
    if (pc == 0x420275B8u)
        check(cpu.reg(R::Esp).read() == s - 0x2Cu &&
                  flag_bits(conditions) == Flags{All, exception27529_lit::NonnullAdd0CFlags[residue]},
              "nonnull current ADD0C full conditions precede TEST");
    if (pc == 0x420275BAu)
        check(flag_bits(conditions) == Flags{Logical, handled ? 0u : 0x44u},
              "actual returned EAX TEST supplies exact handled/unhandled conditions");
}

void instruction_counts(const Case& c) {
    const auto got = delta(total, c.before);
    const auto& want = c.literal.counts;
    check(got.fldcw_native == want.fldcw_native && got.fldcw_requests == want.fldcw_requests &&
              got.fld64_native == want.fld64_native && got.fld64_requests == want.fld64_requests &&
              got.software_wait == want.software_wait && got.software_fnstcw == want.software_fnstcw,
          "each finite profile has its upfront native/software/request counts");
}

bool phase_read(const Inputs& inputs, CandidateNativeCallPhase phase, U at, U count) {
    return std::any_of(inputs.stack_reads.begin(), inputs.stack_reads.end(), [&](const auto& read) {
        return !read.inspection && read.phase == phase && read.at == at && read.count == count;
    });
}

void no_unused_source_FP(const Case& c) {
    for (const auto& read : c.inputs.fp_reads)
        if (!read.inspection)
            check(
                read.key == cw || read.key == sw || read.key == tw,
                "source and qualified empty-stack arms acquire no unrelated raw/XMM/MXCSR/environment FP input");
    check(c.inputs.fs_queries == 0u, "no FS0 input or host errno ABI is supplied");
}

void final_scalar(Case& c) {
    Inspect guard(c.memory);
    check(number(c.fp.read_field(cw, 0, 2)) == c.result_cw,
          "final CW is explicit current phase control");
    const U status = U(number(c.fp.read_field(sw, 0, 2)));
    check(
        (status & 0x3800u) == 0x3800u && (status & 0x200u) == 0u && (status & 0x3Fu) == 0u,
        "exact scalar load pushes TOP7, clears C1 and detects no causes; no universal other-C-bit policy");
    check(number(c.fp.read_field(tw, 0, 2)) == 0x3FFFu,
          "only loaded physical7 tag changes from empty to valid");
    const auto it =
        std::find_if(exception27529_lit::ScalarValues.begin(), exception27529_lit::ScalarValues.end(),
                     [&](const auto& x) { return x.binary64 == c.result; });
    check(it != exception27529_lit::ScalarValues.end(), "finite scalar result literal exists");
    const auto value = c.fp.read_field({F::X87PhysicalRegister, 7u}, 0, 10u);
    check(std::equal(value.bytes.begin(), value.bytes.begin() + 10, it->extended80_le.begin()),
          "returned ST0 has independent exact extended80 scalar bits");
    check(number(c.fp.read_field({F::X87InstructionPointer, 0}, 0, 4)) ==
                  (c.short_route ? 0x79000000u : 0x79000020u) &&
              number(c.fp.read_field({F::X87InstructionSelector, 0}, 0, 2)) == 0x33u &&
              number(c.fp.read_field({F::X87Opcode, 0}, 0, 2)) == 0x545u,
          "final computational origin uses declared runtimeIP/CS and actual encoded FOP");
    check(number(c.fp.read_field({F::X87DataPointer, 0}, 0, 4)) == c.backend.own_token &&
              number(c.fp.read_field({F::X87DataSelector, 0}, 0, 2)) == 0x53u,
          "final data origin uses current reached SS operand token and selector");
    for (U n = 0; n < 7u; ++n)
        rejected([&] { (void)c.fp.read_field({F::X87PhysicalRegister, std::uint8_t(n)}, 0, 10); },
                 "untouched empty physical slots remain unavailable");
    for (U n = 0; n < 8u; ++n)
        rejected([&] { (void)c.fp.read_field({F::XmmRegister, std::uint8_t(n)}, 0, 16); },
                 "unused XMM bytes remain unavailable");
    rejected([&] { (void)c.fp.read_field({F::Mxcsr, 0}, 0, 4); }, "unused MXCSR remains unavailable");
}

void Case::complete(bool observed) {
    instruction_counts(*this);
    no_unused_source_FP(*this);
    const U wanted_sp = is("CALLBACK_CURRENT_FRAME") ? 0x180008u : s;
    check(cpu.reg(R::Esp).read() == wanted_sp && cpu.reg(R::Ebp).read() == InitialBp,
          "current physical LEAVE/RET0 owns actual final frame and no formal cleanup");
    U wanted_eax = handled && !short_route ? 1u : current_code - 3u;
    if (has_context)
        wanted_eax = null_context ? 0x424ADF20u : Q + 0x10u;
    const U wanted_ecx = short_route ? (has_context ? 0x13572468u : 0xFFFF037Fu)
                         : handled   ? p
                                     : current_code;
    check(cpu.reg(R::Eax).read() == wanted_eax && cpu.reg(R::Ecx).read() == wanted_ecx,
          "final EAX and current POP/control ECX follow literal source route");
    if (!short_route)
        check(cpu.reg(R::Esi).read() == (is("CALLBACK_CURRENT_FRAME") ? 0x1234ABCDu : InitialEsi),
              "nonnull main POP ESI reloads actual original or relocated saved word");
    else if (has_context)
        check(
            cpu.reg(R::Esi).read() == code,
            "short context path leaves explicitly returned current ESI code without a phantom save/restore");
    else {
        Inspect guard(memory);
        rejected([&] { (void)cpu.reg(R::Esi).read(); },
                 "short unsupported-code route never acquires or defines unused ESI");
    }
    if (has_context) {
        check(cpu.reg(R::Ebx).read() == 0x52000002u && cpu.reg(R::Edi).read() == 0x53000003u,
              "real getter epilogue restores actual saved EBX/EDI words");
        check(memory.peek(null_context ? 0x424ADF20u : Q + 0x10u) == (code == 1u ? 0x21u : 0x22u),
              "real setter publishes literal error DWORD at actual resolved/fallback slot");
    }
    {
        Inspect guard(memory);
        rejected([&] { (void)cpu.reg(R::Edx).read(); },
                 "unused EDX remains unavailable across all reached source/packet paths");
    }
    const Flags expected_flags = short_route
                                     ? Flags{All, exception27529_lit::ShortAdd0CFlags[s - 0x100000u]}
                                 : handled     ? Flags{Logical, 0u}
                                 : has_context ? Flags{All, 0u}
                                               : Flags{All, 4u};
    check(flag_bits(conditions) == expected_flags,
          "literal final conditions preserve ADD versus TEST versus real setter/resolver ownership");
    final_scalar(*this);
    check(origins.requests.size() == 1u &&
              origins.requests[0] == (short_route ? 0x4202755Eu : 0x420275C3u),
          "exact one reached own computational origin");
    std::vector<U> keys, payload_reads;
    for (const auto& e : memory.events)
        if (!e.inspection && !e.write && e.count == 4u && e.at >= 0x42165300u && e.at < 0x421653E8u) {
            if (((e.at - 0x42165300u) & 7u) == 0u)
                keys.push_back(e.at);
            else if (((e.at - 0x42165300u) & 7u) == 4u)
                payload_reads.push_back(e.at);
            else
                throw AssertionFailure("unexpected table read alignment");
        }
    const bool unmatched = kind == "unmatched" || kind == "code1-short-present";
    const U key_count = unmatched ? 29u : is("LIVE_SECOND_KEY") ? 2u : data.value("key_reads", 1u);
    check(keys.size() == key_count && payload_reads.size() == (unmatched ? 0u : 1u),
          "exact first-match key count and separately reached payload count");
    for (U n = 0; n < key_count; ++n)
        check(keys[n] == 0x42165300u + 8u * n,
              "live keys are visited in exact increasing order without overrun");
    if (!unmatched)
        check(payload_reads[0] == 0x42165304u + 8u * (key_count - 1u),
              "only first matched current payload is consumed");
    const auto old_local_reads =
        std::count_if(memory.events.begin(), memory.events.end(), [&](const Event& e) {
            return !e.inspection && !e.write && e.at == p + 4u && e.count == 4u;
        });
    check(
        old_local_reads == (unmatched ? 1 : 0),
        "unmatched AND performs real checked old-local read; matched null and nonnull payload paths only store that field");
    check(checker_calls == (active_handler ? 1u : 0u) && callback_calls == (active_handler ? 1u : 0u) &&
              context_calls == (has_context ? 3u : 0u),
          "actual binding visits distinguish handled/unhandled/zero and real context routes");
    const auto call_word = [&](U site, U at) {
        const auto encoded = bits(site + 5u);
        const std::vector<std::uint8_t> expected(encoded.bytes.begin(), encoded.bytes.begin() + 4);
        check(std::any_of(memory.events.begin(), memory.events.end(),
                          [&](const Event& e) {
                              return e.write && !e.inspection && e.at == at && e.count == 4u &&
                                     e.data == expected;
                          }),
              "actual parent CALL5 return-store journal exists at independent literal stack cell");
    };
    if (short_route) {
        call_word(0x42027551u, s - 0x34u);
        call_word(0x42027559u, s - 0x38u);
    } else {
        call_word(0x420275A7u, s - 0x38u);
        call_word(0x420275B0u, s - 0x3Cu);
        if (!handled)
            call_word(0x420275BDu, s - 0x34u);
    }
    check(memory.peek(s - 4u) == 0x65027525u, "original physical return word remains intact");
    const std::array<U, 9> incoming{code,        0x12345678u, 0u,          0x40000000u, 0u,
                                    0x40080000u, 0u,          0x40100000u, 0x37Fu};
    for (U n = 0; n < incoming.size(); ++n)
        check(memory.peek(s + 4u * n) == incoming[n],
              "all nine incoming formal DWORDs retain caller ownership");
    if (has_context) {
        const auto phase = opaque_calls.back().phase;
        const U t = short_route ? s - 0x38u : s - 0x34u;
        for (U at : {t - 0xCu, t - 8u, t, s - 4u})
            check(phase_read(inputs, phase, at, 4u),
                  "all real context/setter/main RETs reacquire current final-phase DWORDs");
        check(phase_read(inputs, phase, short_route ? bp + 0x20u : bp - 8u, 8u),
              "post-context scalar loads route-specific current formal or local qword");
        if (short_route)
            for (const auto& read : inputs.stack_reads)
                if (!read.inspection)
                    check(!(read.at >= p + 0x18u && read.at < p + 0x20u),
                          "short context cannot consume phantom local result bytes");
    } else if (active_handler) {
        const auto phase = opaque_calls.back().phase;
        check(phase_read(inputs, phase, is("CALLBACK_CURRENT_FRAME") ? 0xF800Cu : s - 0x3Cu, 4u) &&
                  phase_read(inputs, phase, is("CALLBACK_CURRENT_FRAME") ? 0x180004u : s - 4u, 4u),
              "dispatcher and main RET cells belong to actual callback phase");
    }
    if (observed) {
        check(control_entries == 1u && control_rows.size() == 18u,
              "observed control217 route selects actual18-row control body");
        check(handler_entries == (!short_route ? 1u : 0u) &&
                  setter_entries == ((short_route || !handled) ? 1u : 0u) &&
                  slot_entries == (has_context ? 1u : 0u) && getter_entries == (has_context ? 1u : 0u),
              "observed real source child entry journals remain separate");
    }
}
