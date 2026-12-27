void prefix_bytes(const Case& c, U at, W value, U width, U prefix, std::optional<W> old_value = {}) {
    const auto data = bits(value, width);
    for (U n = 0; n < width; ++n) {
        if (n < prefix)
            check(c.memory.cells.contains(at + n) && c.memory.cells.at(at + n) == data.bytes[n],
                  "only exact little-endian completed prefix is published");
        else if (old_value)
            check(c.memory.cells.contains(at + n) &&
                      c.memory.cells.at(at + n) == std::uint8_t(*old_value >> (8u * n)),
                  "unwritten suffix retains literal earlier current word");
        else
            check(!c.memory.cells.contains(at + n), "unwritten suffix remains genuinely unavailable");
    }
}

void Case::verify_failure(bool observed) {
    check(fault != nullptr, "negative verification has frozen descriptor");
    if (fault->kind == sse_lit::FailureKind::FpPrefix) {
        check(memory.failed_writes == 1u && store_target != 0 && saved_fp.size() == 25u,
              "selected own Fstp checked-publication fault actually triggered");
        check(flag_bits(conditions) == saved_flags && cpu.reg(R::Esp).read() == saved_esp &&
                  cpu.reg(R::Ebp).read() == saved_bp,
              "failed publication leaves conditions/current stack/frame before native epilogue");
        for (const auto& item : saved_fp) {
            if (item.value)
                check(same(fp.read_field(item.key, 0, item.width), *item.value),
                      "failed Fstp retains every available FP/raw/tag/environment field");
            else
                rejected([&] { (void)fp.read_field(item.key, 0, item.width); },
                         "failed Fstp leaves every unavailable FP field unavailable");
        }
        const auto wanted = bits(store_value, 8);
        for (U n = 0; n < 8u; ++n) {
            const U at = store_target + n;
            if (n < fault->prefix)
                check(memory.cells.contains(at) && memory.cells.at(at) == wanted.bytes[n],
                      "Fstp exposes exact completed output bytes");
            else if (old_output[n].second)
                check(memory.cells.at(at) == *old_output[n].second,
                      "Fstp failure retains exact prior backing suffix");
            else
                check(!memory.cells.contains(at),
                      "Fstp failure does not initialize missing suffix bytes");
        }
        const auto event =
            std::find_if(memory.events.rbegin(), memory.events.rend(), [&](const auto& e) {
                return e.write && e.at == store_target && e.count == 8u;
            });
        check(event != memory.events.rend() &&
                  std::equal(event->data.begin(), event->data.end(), wanted.bytes.begin(),
                             wanted.bytes.begin() + 8),
              "attempted full Fstp payload has independently literal scalar bits");
        std::size_t count{};
        for (U pc : base.trace) {
            if (std::any_of(sse_lit::NumericSites.begin(), sse_lit::NumericSites.end(),
                            [&](const auto& n) { return n.pc == pc; }))
                ++count;
            if (pc == fault->site)
                break;
        }
        check(
            numeric.requests.size() == count && pool.own_arms() - before_arms == count &&
                numeric.requests.back().origin.evidence_instruction == fault->site,
            "failed Fstp prepared exactly the reached own instruction prefix, with no later native/source work");
    } else if (fault->kind == sse_lit::FailureKind::ErrnoPrefix) {
        check(memory.failed_writes == 1u && context_sites.size() == 3u && numeric.requests.size() == 6u,
              "real getter/resolver source returns before literal errno prefix failure");
        prefix_bytes(*this, expected_slot, base.errno_value, 4, fault->prefix);
        check(cpu.reg(R::Esp).read() == S - 0x2Cu && cpu.reg(R::Eax).read() == expected_slot,
              "failed literal store retains real composed returned slot and current caller stack");
        check(
            flag_bits(conditions) == (null_context ? Flags{0x8C5u, 0x44u} : Flags{All, 0u}) &&
                number(fp.read_field(cw, 0, 2)) == 0x37Fu,
            "failed errno store does not synthesize final FP transfer or alter returned condition/CW prefix");
    } else if (fault->kind == sse_lit::FailureKind::CallPrefix) {
        const bool decoder_call = fault->site == 0x420454F0u;
        const U at = decoder_call ? S - 0x34u : S - 0x30u;
        const U value = fault->site + (decoder_call ? 6u : 5u);
        check(memory.failed_writes == 1u && context_sites.empty() && decoder_calls == 0u,
              "failed return publication invokes no new lower/source child");
        prefix_bytes(*this, at, value, 4, fault->prefix,
                     decoder_call ? std::nullopt : std::optional<W>{P});
        check(cpu.reg(R::Esp).read() == at + 4u,
              "incomplete CALL return word leaves exact pre-CALL ESP");
        check(numeric.requests.size() == (decoder_call ? 0u : 6u),
              "failed CALL preserves only its earlier source numerical prefix");
        if (!decoder_call)
            check(std::none_of(memory.events.begin(), memory.events.end(),
                               [](const auto& e) {
                                   return !e.write && (e.at == 0x421B8DE8u || e.at == 0x421B8F50u ||
                                                       e.at == 0x424AE0D0u || e.at == 0x42026FB4u);
                               }),
                  "direct45671 CALL neither invents an IAT read nor enters context getter");
        if (observed)
            check(slot_entries == 0u && getter_entries == 0u,
                  "failed direct source CALL enters no slot/getter collector");
    } else if (fault->kind == sse_lit::FailureKind::LowerThrow) {
        check(!opaque_calls.empty() && opaque_calls.back().instruction == fault->site &&
                  memory.peek(0x300000u, 2) == 0x39A7u,
              "one reached actual lower call retains its declared backing prefix before throw");
        const auto gp_count = inputs.gp_reads.size(), fp_count = inputs.fp_reads.size();
        rejected([&] { (void)cpu.reg(R::Ebp).read(); },
                 "uncertain actual lower failure poisons whole CPU state");
        rejected([&] { (void)fp.read_field(cw, 0, 2); },
                 "uncertain actual lower failure poisons whole FP state");
        rejected(
            [&] { conditions.apply({1, 1, 0}); },
            "uncertain actual lower failure poisons condition owner rather than only unknown values");
        check(inputs.gp_reads.size() == gp_count && inputs.fp_reads.size() == fp_count,
              "poison is checked before any replacement input acquisition");
        check(numeric.requests.size() == (fault->site == 0x420454F0u ? 0u : 6u),
              "lower throw never synthesizes later own scalar transfer");
    } else {
        check(memory.failed_writes == 0u, "sparse/width guard is not a checked-write exception");
        if (is_fault("SHORT_DECODER_TARGET"))
            check(decoder_calls == 0 && numeric.requests.empty() && inputs.packets.empty() &&
                      cpu.reg(R::Esp).read() == S - 0x30u,
                  "short decoder target publishes no call/joint");
        else if (is_fault("SHORT_CHECKER_BA") || is_fault("SHORT_CHECKER_664") ||
                 is_fault("SHORT_CHECKER_6AA"))
            check(
                checker_calls == 0 && handler_calls == 0 && numeric.requests.size() == 6u &&
                    inputs.packets.empty() && cpu.reg(R::Esp).read() == S - 0x30u,
                "short current checker target preserves exactly earlier record transfers and argument push");
        else if (is_fault("SHORT_CONTEXT_FIRST_TARGET"))
            check(context_sites.empty() && numeric.requests.size() == 6u &&
                      cpu.reg(R::Esp).read() == S - 0x3Cu,
                  "short first context target enters no lower joint after real prologue");
        else if (is_fault("SHORT_CONTEXT_FINAL_TARGET"))
            check(context_sites == std::vector<U>{0x4203DC19u, 0x4203DC2Cu} &&
                      numeric.requests.size() == 6u && cpu.reg(R::Esp).read() == S - 0x40u,
                  "short final context target preserves two actual calls and current token push only");
        else if (is_fault("MISSING_POSTCHECKER_EDI"))
            check(checker_calls == 1u && handler_calls == 0 && numeric.requests.size() == 6u &&
                      cpu.reg(R::Esp).read() == S - 0x30u,
                  "unavailable current EDI never falls back to selected prechecker target");
        else if (is_fault("MISSING_POSTHANDLER_EBP"))
            check(handler_calls == 1u && numeric.requests.size() == 6u && origins.requests.size() == 6u,
                  "missing current frame stops before final origin/backend");
        else if (is_fault("MISSING_POSTHANDLER_CW"))
            check(
                handler_calls == 1u && numeric.requests.size() == 7u &&
                    pool.own_arms() - before_arms == 6u,
                "missing current CW stops reached final load before native arm with no earlier-CW fallback");
        else if (is_fault("MISSING_POSTDECODER_SELECTOR"))
            check(decoder_calls == 1u && checker_calls == 0 && numeric.requests.empty() &&
                      origins.requests.empty(),
                  "current postdecoder selector bytes cannot come from old backing/formal");
        else if (is_fault("FLD1_SPARSE_NO_CW")) {
            check(numeric.requests.size() == 2u && numeric.requests[0].opcode == O::Fld1 &&
                      numeric.requests[1].opcode == O::Fstp64 && pool.own_arms() - before_arms == 1u,
                  "sparse Fld1 advances without CW, then Fstp rejects before its native arm");
            check(inputs.entry_reads == std::vector<K>{cw} &&
                      number(fp.read_field(sw, 0, 2)) == 0x3800u &&
                      number(fp.read_field(tw, 0, 2)) == 0x3FFFu,
                  "only following Fstp acquires missing CW; one pushed constant remains live");
            B one = bits(0x8000000000000000ull, 10);
            one.bytes[8] = 0xFF;
            one.bytes[9] = 0x3F;
            check(same(fp.read_field({F::X87PhysicalRegister, 7}, 0, 10), one),
                  "sparse Fld1 leaves literal raw80 one without pop");
            rejected([&] { (void)fp.read_field(cw, 0, 2); },
                     "internal masked scratch did not define virtual CW");
        } else if (is_fault("SHORT_FIRST_ARG1"))
            check(numeric.requests.empty() && origins.requests.empty() && checker_calls == 0,
                  "seven-byte operand capture fails before pure origin or numeric work");
        else if (is_fault("ORIGIN_THROW_AT_STORE"))
            check(numeric.requests.size() == 1u && origins.requests.size() == 2u &&
                      number(fp.read_field(sw, 0, 2)) == 0x3800u &&
                      number(fp.read_field(tw, 0, 2)) == 0x3FFFu && !memory.cells.contains(P + 8u),
                  "pure reached store-origin failure retains committed first load without output/pop");
        else
            throw std::runtime_error("unimplemented frozen sparse guard");
    }
    if (observed)
        check(
            last_parent_pc == fault->site || (fault->site >= 0x4203DC19u && fault->site <= 0x4203DCBBu),
            "observed failure stops at original parent instruction or its actual reached source child");
    if (observed && fault->site >= 0x4203DC19u && fault->site <= 0x4203DCBBu)
        check(!child_rows.empty() && child_rows.back() == fault->site,
              "failed actual context instruction synthesizes no getter/resolver continuation");
    check(std::find(parent_rows.begin(), parent_rows.end(), 0x420456CAu) == parent_rows.end(),
          "failed path never synthesizes original parent RET");
}
