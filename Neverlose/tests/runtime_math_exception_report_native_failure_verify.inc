void preserved_checkpoint(Case& c) {
    if (!c.checkpointed)
        return;
    Inspect guard(c.memory);
    if (c.checkpoint_sp)
        check(c.cpu.reg(R::Esp).read() == *c.checkpoint_sp,
              "failing checked instruction does not advance captured current ESP");
    if (c.checkpoint_bp)
        check(c.cpu.reg(R::Ebp).read() == *c.checkpoint_bp,
              "failing checked instruction preserves current EBP");
    check(flag_bits(c.conditions) == c.checkpoint_flags,
          "failure preserves exact current condition known-mask/value");
    const auto after = c.fp_image_now();
    check(after.size() == c.checkpoint_fp.size(), "complete25-field FP snapshot has stable shape");
    for (U n = 0; n < after.size(); ++n) {
        const auto& old = c.checkpoint_fp[n];
        const auto& now = after[n];
        check(old.key == now.key && old.width == now.width &&
                  old.value.has_value() == now.value.has_value(),
              "failure preserves all FP field availability");
        if (old.value)
            check(same(*old.value, *now.value),
                  "failed publication/preparation preserves every known FP byte");
    }
    if (c.checkpoint_write) {
        check(c.memory.failed_writes == 1u && c.memory.write_fault.has_value(),
              "exact one authored publication failure reached");
        const auto& fault = *c.memory.write_fault;
        const auto event =
            std::find_if(c.memory.events.rbegin(), c.memory.events.rend(), [&](const Event& e) {
                return e.write && !e.inspection && e.at == fault.address && e.count == fault.width;
            });
        check(event != c.memory.events.rend(),
              "failed write journal retains complete attempted extent");
        auto expected = c.checkpoint_memory;
        for (U n = 0; n < fault.prefix; ++n)
            expected[fault.address + n] = event->data[n];
        check(c.memory.cells == expected,
              "failed publication leaves exactly declared byte prefix and no rollback or later write");
    } else
        check(c.memory.cells == c.checkpoint_memory,
              "failed read/origin/preparation preserves completed memory prefix");
}

void publication_literals(Case& c) {
    if (!c.checkpoint_write)
        return;
    U sp{}, frame = c.bp;
    Flags flags{};
    std::optional<U> eax, ecx;
    if (c.begins("PUSH_BP_PREFIX_")) {
        sp = c.s - 4u;
        frame = InitialBp;
        flags = {All, 0x895u};
    } else if (c.begins("RMW_STORE_")) {
        sp = c.s - 0x28u;
        flags = {All, 0x44u};
        eax = 29u;
    } else if (c.begins("PAYLOAD_STORE_")) {
        sp = c.s - 0x28u;
        flags = {All, 0x44u};
        eax = 0x6A000100u;
    } else if (c.begins("LOCAL_PREFIX_")) {
        const U site = U(std::stoul(std::string(c.literal.id.substr(13u)), nullptr, 16));
        flags = {Logical, 4u};
        switch (site) {
            case 0x42027577u:
                sp = c.s - 0x28u;
                eax = 0u;
                break;
            case 0x4202757Du:
                sp = c.s - 0x28u;
                eax = 0x40000000u;
                break;
            case 0x42027583u:
                sp = c.s - 0x28u;
                eax = 0u;
                break;
            case 0x4202758Du:
                sp = c.s - 0x2Cu;
                eax = 0x40080000u;
                break;
            case 0x4202759Bu:
                sp = c.s - 0x34u;
                eax = 0u;
                break;
            case 0x420275A1u:
            case 0x420275A4u:
                sp = c.s - 0x34u;
                eax = 0x40100000u;
                break;
            default:
                throw AssertionFailure("missing original-derived publication literal");
        }
    } else if (c.begins("CALL_RETURN_")) {
        const U site = U(std::stoul(std::string(c.literal.id.substr(12u, 8u)), nullptr, 16));
        switch (site) {
            case 0x42027551u:
                sp = c.s - 0x30u;
                flags = {Logical, 0x44u};
                eax = 0u;
                break;
            case 0x42027559u:
                sp = c.s - 0x34u;
                flags = {Logical, 0u};
                eax = 0x37Fu;
                break;
            case 0x420275A7u:
                sp = c.s - 0x34u;
                flags = {Logical, 4u};
                eax = 0x40100000u;
                break;
            case 0x420275B0u:
                sp = c.s - 0x38u;
                flags = {Logical, 0u};
                eax = c.p;
                break;
            case 0x420275BDu:
                sp = c.s - 0x30u;
                flags = {Logical, 0x44u};
                eax = 0u;
                break;
            default:
                throw AssertionFailure("missing literal parent CALL5 frame");
        }
    } else if (c.begins("FNSTCW_PREFIX_")) {
        sp = c.s - 0x44u;
        frame = c.s - 0x3Cu;
        flags = {Logical, 4u};
        eax = 0x40100000u;
    } else if (c.begins("MERGED_CW_PREFIX_")) {
        sp = c.s - 0x44u;
        frame = c.s - 0x3Cu;
        flags = {Logical, 0u};
        eax = 0x37Fu;
        ecx = 0xFFFF037Fu;
    } else
        throw AssertionFailure("missing independent failed-publication anchor");
    check(c.cpu.reg(R::Esp).read() == sp && c.cpu.reg(R::Ebp).read() == frame,
          "literal original failed-store SP/BP, independent of produced checkpoint");
    check(flag_bits(c.conditions) == flags, "literal original prepublication conditions");
    if (eax)
        check(c.cpu.reg(R::Eax).read() == *eax, "literal original prepublication EAX");
    if (ecx)
        check(c.cpu.reg(R::Ecx).read() == *ecx, "literal original prepublication ECX");
}

void Case::verify_failure(bool observed, bool lower_failure) {
    instruction_counts(*this);
    no_unused_source_FP(*this);
    const bool expected_lower = is("CHECKER_THROW") || is("CALLBACK_THROW") || begins("CONTEXT_THROW_");
    check(lower_failure == expected_lower,
          "authored lower throw class cannot be confused with a source/input guard");
    if (expected_lower) {
        check(memory.peek(0x300000u, 2u) == 0x39A7u,
              "actual lower throw retains its declared checked prefix");
        rejected([&] { (void)cpu.reg(R::Esp).read(); },
                 "uncompleted actual lower joint poisons current ABI state");
        rejected([&] { (void)fp.read_field(cw, 0, 2); },
                 "uncompleted actual lower joint poisons current FP state");
        rejected([&] { (void)conditions.read(0u); },
                 "uncompleted actual lower joint poisons current condition ownership");
        check(origins.requests.empty(), "lower throw never reaches own computational origin");
        if (is("CHECKER_THROW"))
            check(checker_calls == 1u && callback_calls == 0u && context_calls == 0u,
                  "checker throw stops callback and later source");
        if (is("CALLBACK_THROW"))
            check(checker_calls == 1u && callback_calls == 1u && context_calls == 0u,
                  "callback throw stops later setter/scalar source");
        if (begins("CONTEXT_THROW_")) {
            const U expected = is("CONTEXT_THROW_4203DC19")   ? 1u
                               : is("CONTEXT_THROW_4203DC2C") ? 2u
                                                              : 3u;
            check(context_calls == expected, "real context stops at declared exact lower boundary");
            check(!memory.cells.contains(Q + 0x10u), "context throw never reaches real errno store");
        }
        return;
    }
    preserved_checkpoint(*this);
    publication_literals(*this);
    if (memory.read_fault)
        check(memory.failed_reads == 1u && checkpointed,
              "exact checked read-shape/throw input reached once");
    if (is("CURRENT_ENTRY_ESP") || is("FOREIGN_CALL_IDENTITY")) {
        check(memory.events.empty() && backend.requests.empty() && opaque_calls.empty() &&
                  origins.requests.empty(),
              "entry guard fails before prologue/storage/FP/child behavior");
        return;
    }
    if (is("OWN_MISSING_TW_420275C3")) {
        check(checker_calls == 1u && callback_calls == 1u && opaque_calls.size() == 2u,
              "missing currentTW follows exactly the real checker and callback phases");
        const auto callback = opaque_calls.back();
        check(callback.instruction == 0x42041D72u,
              "current missingTW belongs to actual final callback phase");
        const auto& packet = inputs.packets.at(callback.phase.ordinal);
        check(packet.identity == callback.phase && !packet.fp.contains(field_id(tw)),
              "only declared final callback packet omits TW for this exact profile");
        check(
            std::any_of(inputs.fp_reads.begin(), inputs.fp_reads.end(),
                        [&](const Inputs::FpRead& read) {
                            return !read.inspection && !read.entry && read.phase == callback.phase &&
                                   read.key == tw && read.at == 1u && read.count == 1u;
                        }),
            "real scalar tag-byte1 acquisition fails in current callbackphase, independent of inspection");
    }
    if (is("PENDING_WAIT")) {
        check(backend.returned_delivery_effect.has_value() &&
                  backend.returned_delivery_effect->delivery.has_value(),
              "declared WAIT produces a complete nondefault delivery envelope");
        const auto& effect = *backend.returned_delivery_effect;
        const auto& delivered = *effect.delivery;
        check(effect.completion == CandidateNativeFpCompletion::ExceptionDelivered &&
                  effect.detected_x87_causes == std::uint16_t{0u} &&
                  effect.pending_x87_causes_after == std::uint16_t{1u},
              "declared delivery has explicit detected/pending cause audits");
        check(
            delivered.native_vector == 16u && delivered.x87_status == 0x8081u &&
                delivered.mxcsr_status == 0u && delivered.unmasked_causes == 1u,
            "finite delivered packet explicitly carries vector16/status8081/cause1 rather than default zero status");
        check(
            delivered.delivery_origin.evidence_instruction == 0x4204493Cu &&
                !delivered.delivery_origin.virtual_instruction &&
                !delivered.delivery_origin.code_selector && !delivered.delivery_origin.memory_token &&
                !delivered.delivery_origin.data_selector && !delivered.delivery_origin.x87_opcode &&
                !delivered.detection_origin,
            "WAIT delivery owns exact instruction identity and no fabricated runtime/detection origin");
        check(number(fp.read_field(cw, 0, 2)) == 0x37Eu && number(fp.read_field(sw, 0, 2)) == 0x8081u &&
                  number(fp.read_field(tw, 0, 2)) == 0xFFFFu,
              "declared software pending delivery commits only explicit status vector");
        check(cpu.reg(R::Esp).read() == s - 0x40u && cpu.reg(R::Ebp).read() == s - 0x38u &&
                  flag_bits(conditions) == Flags{Logical, 0x44u},
              "pending delivery leaves real short control prologue and preexisting integer flags");
        check(backend.requests.size() == 1u && origins.requests.empty() && opaque_calls.empty(),
              "prior pending WAIT prevents FNSTCW/control merge/setter/own scalar");
    }
    if (begins("OWN_READ_")) {
        check(origins.requests.size() <= 1u &&
                  (origins.requests.empty() || origins.requests[0] == site_from_id()),
              "failing own operand allows only one pure query of that exact reached origin");
    }
    if (begins("OWN_ORIGIN_")) {
        check(origins.requests.size() == 1u && origins.requests[0] == site_from_id(),
              "missing reached origin is not replaced by evidence metadata");
    }
    if (is("CHECKER_MISSING_ESI") || is("CHECKER_WRONG_PHASE_IDENTITY"))
        check(checker_calls == 1u && callback_calls == 0u && context_calls == 0u,
              "current checker phase failure prevents CALL ESI and later consumers");
    if (is("CALLBACK_MISSING_ESP")) {
        check(checker_calls == 1u && callback_calls == 1u,
              "both exact handler phases complete before missing current POP stack pointer");
        check(flag_bits(conditions) == Flags{},
              "no fabricated condition preservation across callback joint");
    }
    if (is("CALLBACK_MISSING_EAX")) {
        check(cpu.reg(R::Esp).read() == s - 0x2Cu && flag_bits(conditions) == Flags{All, 0x14u},
              "main current ADD0C completes before unavailable returned EAX TEST");
        check(context_calls == 0u && origins.requests.empty(),
              "missing current callback EAX prevents setter and own numeric");
    }
    if (is("CALLBACK_MISSING_CURRENT_RETVAL")) {
        check(cpu.reg(R::Esp).read() == s - 0x2Cu && cpu.reg(R::Ebp).read() == bp &&
                  flag_bits(conditions) == Flags{Logical, 0u},
              "missing current local qword fails at actual handled scalar prefix");
        check(origins.requests.size() <= 1u &&
                  (origins.requests.empty() || origins.requests[0] == 0x420275C3u),
              "failed current callback result never queries an unrelated origin");
    }
    if (is("CALLBACK_MISSING_OUTER_RET") || begins("BAD_OUTER_RET_")) {
        check(
            cpu.reg(R::Esp).read() == s - 4u && cpu.reg(R::Ebp).read() == InitialBp,
            "bad or unavailable actual RET word preserves completed LEAVE and unconsumed return cell");
        const Flags expected = short_route ? Flags{All, 0x14u} : Flags{Logical, 0u};
        check(flag_bits(conditions) == expected,
              "late RET failure retains final literal integer prefix");
        final_scalar(*this);
    }
    if (is("FNSTCW_MISSING_CW"))
        check(cpu.reg(R::Esp).read() == s - 0x40u && cpu.reg(R::Ebp).read() == s - 0x38u,
              "SW0 WAIT advances lazily before actual missingCW FNSTCW read");
    if (observed) {
        check(!parent_rows.empty(), "observed failure retains its actual non-entry instruction prefix");
        if (begins("OWN_READ_") || begins("OWN_ORIGIN_") || begins("OWN_BACKEND_") ||
            begins("OWN_MISSING_TW_"))
            check(last_parent == site_from_id(),
                  "own failure occurs at exact original reached scalar row");
    }
}
