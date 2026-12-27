std::vector<std::pair<K, U>> all_fields() {
    std::vector<std::pair<K, U>> out{{cw, 2}, {sw, 2}, {tw, 2}};
    for (U n = 0; n < 8u; ++n)
        out.push_back({{F::X87PhysicalRegister, std::uint8_t(n)}, 10});
    for (U n = 0; n < 8u; ++n)
        out.push_back({{F::XmmRegister, std::uint8_t(n)}, 16});
    out.push_back({{F::Mxcsr, 0}, 4});
    for (F f : {F::X87Opcode, F::X87InstructionPointer, F::X87InstructionSelector, F::X87DataPointer,
                F::X87DataSelector})
        out.push_back({{f, 0}, f == F::X87InstructionPointer || f == F::X87DataPointer ? 4u : 2u});
    return out;
}

std::pair<U, W> store_literal(U site) {
    switch (site) {
        case 0x420455A9u:
        case 0x42045653u:
        case 0x42045699u:
            return {P + 8u, 0x4000000000000000ull};
        case 0x420455B1u:
        case 0x4204565Bu:
        case 0x420456A1u:
            return {P + 16u, 0x4008000000000000ull};
        case 0x420455B7u:
        case 0x42045661u:
        case 0x420456A7u:
            return {P + 24u, 0x4010000000000000ull};
        case 0x420455E2u:
            return {Result, 0x3FF0000000000000ull};
        case 0x420456C5u:
            return {Result, 0x4010000000000000ull};
        default:
            throw std::runtime_error("unknown planned store prefix site");
    }
}

void Case::configure_fault() {
    if (!fault)
        return;
    if (fault->kind == sse_lit::FailureKind::FpPrefix) {
        const auto [at, value] = store_literal(fault->site);
        memory.failed_address = at;
        memory.failed_width = 8;
        memory.failed_value = value;
        memory.prefix = fault->prefix;
    } else if (fault->kind == sse_lit::FailureKind::ErrnoPrefix) {
        memory.failed_address = expected_slot;
        memory.failed_width = 4;
        memory.failed_value = base.errno_value;
        memory.prefix = fault->prefix;
    } else if (fault->kind == sse_lit::FailureKind::CallPrefix) {
        memory.failed_address = fault->site == 0x420454F0u ? S - 0x34u : S - 0x30u;
        memory.failed_width = 4;
        memory.failed_value = fault->site + (fault->site == 0x420454F0u ? 6u : 5u);
        memory.prefix = fault->prefix;
    } else if (fault->kind == sse_lit::FailureKind::SparseGuard) {
        if (is_fault("SHORT_DECODER_TARGET"))
            memory.short_address = 0x421B8D24u;
        else if (is_fault("SHORT_CHECKER_BA") || is_fault("SHORT_CHECKER_664") ||
                 is_fault("SHORT_CHECKER_6AA"))
            memory.short_address = 0x42529000u;
        else if (is_fault("SHORT_CONTEXT_FIRST_TARGET"))
            memory.short_address = 0x421B8DE8u;
        else if (is_fault("SHORT_CONTEXT_FINAL_TARGET"))
            memory.short_address = 0x421B8F50u;
        else if (is_fault("SHORT_FIRST_ARG1"))
            memory.short_address = A;
        else if (is_fault("ORIGIN_THROW_AT_STORE"))
            origins.missing = 0x42045653u;
    }
}

void Case::on_numeric(const I& i, const CandidateNativeFpReadView& before) {
    if (i.opcode == O::Fld1)
        arithmetic_checkpoint();
    else {
        U expected{};
        switch (i.origin.evidence_instruction) {
            case 0x420455A4u:
            case 0x4204564Eu:
            case 0x42045694u:
            case 0x42045619u:
                expected = A;
                break;
            case 0x420455ACu:
            case 0x42045656u:
            case 0x4204569Cu:
                expected = A2;
                break;
            case 0x420455B4u:
            case 0x4204565Eu:
            case 0x420456A4u:
                expected = Result;
                break;
            case 0x420456C2u:
                expected = P + 24u;
                break;
            case 0x420455A9u:
            case 0x42045653u:
            case 0x42045699u:
                expected = P + 8u;
                break;
            case 0x420455B1u:
            case 0x4204565Bu:
            case 0x420456A1u:
                expected = P + 16u;
                break;
            case 0x420455B7u:
            case 0x42045661u:
            case 0x420456A7u:
                expected = P + 24u;
                break;
            case 0x420455E2u:
                expected = Result;
                break;
            case 0x420456C5u:
                expected = result_at;
                break;
            default:
                throw std::runtime_error("unexpected memory numeric site");
        }
        check(
            i.origin.memory_token == expected,
            "every successful/failed memory numeric request owns its literal current input/local/output token");
        if (i.opcode == O::Fld64) {
            const W value = expected == A ? (effective.selector == 1000u || effective.selector == 1001u
                                                 ? 0x4008000000000000ull
                                                 : 0x4000000000000000ull)
                            : expected == A2     ? 0x4008000000000000ull
                            : expected == Result ? 0x4010000000000000ull
                                                 : expected_result;
            check(
                number(i.captured_operand) == value,
                "exact reached captured scalar bytes match independent input/current-retval literals");
        }
    }
    if (!fault || fault->kind != sse_lit::FailureKind::FpPrefix ||
        fault->site != i.origin.evidence_instruction)
        return;
    const auto [at, value] = store_literal(fault->site);
    store_target = at;
    store_value = value;
    check(i.opcode == O::Fstp64 && i.origin.memory_token == at,
          "planned failed Fstp targets the exact current SS/DS operand");
    old_output.clear();
    for (U n = 0; n < 8u; ++n)
        old_output.push_back({at + n, memory.cells.contains(at + n)
                                          ? std::optional<std::uint8_t>{memory.cells.at(at + n)}
                                          : std::nullopt});
    saved_flags = flag_bits(conditions);
    saved_esp = cpu.reg(R::Esp).read();
    saved_bp = cpu.reg(R::Ebp).read();
    saved_fp.clear();
    const bool was_running = inputs.running;
    inputs.running = false;
    for (const auto& [key, width] : all_fields()) {
        std::optional<B> captured;
        try {
            captured = before.read_field(key, 0, width);
        } catch (const UnsupportedCandidateNativeAbiPath&) {
        }
        saved_fp.push_back({key, width, captured});
    }
    inputs.running = was_running;
}

Flags expected_flags(const Case& c) {
    if (c.has_context)
        return c.null_context ? Flags{0x8C5u, 0x44u} : Flags{All, 0u};
    if (c.effective.type) {
        if (c.known_handler)
            return {0x8C5u, 0x44u};
        if (c.effective.type == 4u)
            return {0, 0};
        return {0x8C5u, 0};
    }
    return {c.effective.arithmetic.known, c.effective.arithmetic.value};
}

void Case::complete(bool observed) {
    check(cpu.reg(R::Esp).read() == S + 4u && cpu.reg(R::Ebp).read() == 0xB0B0B0u &&
              cpu.reg(R::Esi).read() == 0x11111111u && cpu.reg(R::Edi).read() == 0x22222222u,
          "actual current savedSI/DI/BP and originalRET restore caller-owned stack");
    check(memory.peek(S) == call.return_eip &&
              memory.peek(S + 16u) == (mutation == Mutation::Selector ? 26u : selector),
          "actual original return word and current selector formal remain data");
    check(inner.calls == 0 && inputs.fs_queries == 0,
          "known zero-handler and selected context paths invoke no inner handler/FS oracle");
    check(numeric.requests.size() == effective.numeric_count,
          "literal own numerical request count for successful profile");
    if (effective.has_result) {
        check(memory.peek(result_at, 8) == expected_result,
              "current retval/input and current result pointer produce declared literal scalar");
        if (result_at == Result2)
            check(memory.peek(Result, 8) == 0x4010000000000000ull,
                  "changed current output pointer leaves old result unchanged");
        check(number(fp.read_field(tw, 0, 2)) == 0xFFFFu &&
                  (number(fp.read_field(sw, 0, 2)) & 0x3800u) == 0,
              "successful numeric path has balanced virtual TOP/tags");
    } else {
        check(numeric.requests.empty() && origins.requests.empty() && pool.own_arms() == before_arms &&
                  pool.constructors == before_constructors,
              "defaults acquire no numeric origin/backend/host arm or lazy constructor");
        check(inputs.entry_fp_queries == 0 && inputs.fp_reads.empty(),
              "defaults acquire no entry or returned FP field");
        check(cpu.reg(R::Eax).read() == effective.arithmetic.eax,
              "unsupported signed selector keeps literal reduced EAX");
    }
    if (effective.numeric_count)
        check(arithmetic_done && checkpoint_count == 1u,
              "supported path checks selector arithmetic before numeric/input pointer overwrite");
    check(flag_bits(conditions) == expected_flags(*this),
          "literal final known/unknown condition metadata follows actual source path");
    check(decoder_calls == (decoder ? 1u : 0u) && checker_calls == (effective.type ? 1u : 0u) &&
              handler_calls == (effective.type && !known_handler ? 1u : 0u),
          "actual decoder/checker/non-source callback distribution follows finite profile");
    if (effective.type == 4u && !known_handler) {
        check(std::none_of(inputs.gp_reads.begin(), inputs.gp_reads.end(),
                           [&](const auto& q) {
                               return q.phase == opaque_calls.back().phase && q.reg == R::Eax;
                           }),
              "type4 never acquires unavailable returned callback EAX");
        rejected([&] { (void)cpu.reg(R::Eax).read(); },
                 "type4 callback EAX remains unavailable after ignored result");
    }
    if (has_context) {
        const std::vector<U> wanted{0x4203DC19u, null_context ? 0x4203DC48u : 0x4203DC2Cu, 0x4203DCBBu};
        check(
            context_sites == wanted && memory.peek(expected_slot) == base.errno_value,
            "real composed getter/resolver paths perform exact three lower calls and literal errno publication");
        check(number(fp.read_field(cw, 0, 2)) == (mutation == Mutation::ContextFinal ? 0x27Fu : 0x37Fu),
              "final memory numeric transfer uses explicit current final-context CW");
    } else
        check(context_sites.empty(), "non-context paths never demand lower context outcomes");
    for (const auto& q : inputs.gp_reads)
        check(std::any_of(opaque_calls.begin(), opaque_calls.end(),
                          [&](const auto& issued) { return issued.phase == q.phase; }),
              "deferred GP queries belong only to actual reached calls");
    for (const auto& q : inputs.stack_reads)
        check(std::any_of(opaque_calls.begin(), opaque_calls.end(),
                          [&](const auto& issued) { return issued.phase == q.phase; }),
              "deferred stack queries belong only to actual reached calls");
    for (const auto& q : inputs.fp_reads)
        check(std::any_of(opaque_calls.begin(), opaque_calls.end(),
                          [&](const auto& issued) { return issued.phase == q.phase; }),
              "deferred FP queries belong only to actual reached calls");
    if (mutation == Mutation::DecoderCapture)
        check(
            memory.peek(0x421B8D24u) == 0x71001040u,
            "constructed target-read backing mutation remains while captured call uses original target");
    if (observed) {
        if (mutation == Mutation::None)
            check(std::equal(parent_rows.begin(), parent_rows.end(), base.trace.begin(),
                             base.trace.end()),
                  "observed own instruction sequence equals frozen literal parent trace");
        check(known_entries == (known_handler ? 1u : 0u) && slot_entries == (has_context ? 1u : 0u) &&
                  getter_entries == (has_context ? 1u : 0u),
              "real known handler/composed slot/getter source entries have separate collectors");
    }
}
