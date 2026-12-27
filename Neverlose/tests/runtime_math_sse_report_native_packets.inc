void Indirect::call_420454f0(U target, const Context& actual) {
    ++c.decoder_calls;
    c.entry(actual, 0x420454F0u, 6u, S - 0x30u, target, 0x71001000u);
    check(c.decoder && c.word(actual, S - 0x30u) == 0x01234567u,
          "decoder receives exactly one current encoded DWORD");
    c.maybe_throw(actual);
    Packet p{};
    p.identity = actual.native.call.phase;
    p.gp = {{R::Esp, S - 0x2Cu}, {R::Ebp, Frame}};
    if (c.effective.type)
        p.gp.emplace(R::Eax, 0x71003040u);
    if (c.mutation == Mutation::Selector) {
        const auto value = bits(26u);
        actual.native.storage.write_bytes(S + 16u, bytes(value));
    }
    if (c.effective.numeric_count)
        c.fp_image(p, 0x37Fu);
    c.stack_image(p);
    if (c.is_fault("MISSING_POSTDECODER_SELECTOR"))
        for (U n = 0; n < 4u; ++n)
            p.stack.erase(S + 16u + n);
    c.publish(std::move(p));
}

void Indirect::call_checker(RuntimeMathSseReportNativeCheckerSite selected, U target,
                            const Context& actual) {
    ++c.checker_calls;
    const U site = U(selected);
    const U expected_site = c.effective.type == 4u   ? 0x420455BAu
                            : c.effective.type == 1u ? 0x42045664u
                                                     : 0x420456AAu;
    c.entry(actual, site, 6u, S - 0x30u, target, 0x71001100u);
    check(c.effective.type && site == expected_site, "record type reaches exact original checker site");
    check(actual.entry_gp.read_register(R::Esp) == S - 0x34u &&
              actual.entry_gp.read_register(R::Ebp) == Frame &&
              actual.entry_gp.read_register(R::Esi) == Result &&
              actual.entry_gp.read_register(R::Ecx) == c.selected_handler,
          "checker entry GP is current selected handler and physical frame/result pointer");
    check(c.word(actual, S - 0x30u) == P && c.word(actual, P) == c.effective.type &&
              c.word(actual, P + 4u) == c.effective.name,
          "current local record argument/type/name are literal original tokens");
    auto read64 = [&](U at) {
        const auto data = actual.native.storage.read_bytes(at, 8);
        check(data.size() == 8, "record scalar exact qword extent");
        W value{};
        for (U n = 0; n < 8u; ++n)
            value |= W(data[n]) << (8u * n);
        return value;
    };
    check(read64(P + 8u) == 0x4000000000000000ull && read64(P + 16u) == 0x4008000000000000ull &&
              read64(P + 24u) == 0x4010000000000000ull,
          "real individual source transfers build independent2/3/4 record fields");
    c.maybe_throw(actual);
    Packet p{};
    p.identity = actual.native.call.phase;
    p.gp = {{R::Esp, S - 0x30u}, {R::Ebp, Frame}, {R::Esi, Result}};
    if (!c.is_fault("MISSING_POSTCHECKER_EDI"))
        p.gp.emplace(R::Edi, c.post_checker_target);
    if (c.has_context)
        p.gp.emplace(R::Ebx, 0x33333333u);
    c.fp_image(p, 0x37Fu);
    c.stack_image(p);
    c.publish(std::move(p));
}

void Indirect::call_handler(RuntimeMathSseReportNativeHandlerSite selected, U target,
                            const Context& actual) {
    ++c.handler_calls;
    const U site = U(selected);
    const U expected_site = c.effective.type == 4u   ? 0x420455C0u
                            : c.effective.type == 1u ? 0x4204566Au
                                                     : 0x420456B0u;
    c.entry(actual, site, 2u, S - 0x30u, target, c.post_checker_target);
    check(!c.known_handler && site == expected_site && target != 0x42041D42u,
          "only actual non-source target uses typed outer callback packet");
    check(c.word(actual, S - 0x30u) == P &&
              actual.entry_gp.read_register(R::Edi) == c.post_checker_target,
          "CALL2 reacquires actual returned EDI and current argument");
    c.maybe_throw(actual);
    Packet p{};
    p.identity = actual.native.call.phase;
    p.gp = {{R::Esp, S - 0x30u}, {R::Esi, c.mutation == Mutation::CallbackValue ? Result2 : Result}};
    if (!c.is_fault("MISSING_POSTHANDLER_EBP"))
        p.gp.emplace(R::Ebp, Frame);
    if (c.effective.type != 4u)
        p.gp.emplace(R::Eax, 1u);
    if (c.mutation == Mutation::CallbackValue) {
        const auto scalar = bits(0x4014000000000000ull, 8);
        actual.native.storage.write_bytes(P + 24u, bytes(scalar));
    }
    c.fp_image(p, 0x37Fu);
    if (c.is_fault("MISSING_POSTHANDLER_CW"))
        p.fp.erase(key_id(cw));
    c.stack_image(p);
    c.publish(std::move(p));
}

void context_lower(Case& c, U target, const Context& actual, bool direct) {
    const U site = actual.native.call.instruction;
    c.context_sites.push_back(site);
    check(c.has_context, "only declared real context routes may reach lower bindings");
    Packet p{};
    p.identity = actual.native.call.phase;
    if (site == 0x4203DC19u) {
        c.entry(actual, site, 6u, S - 0x3Cu, target, 0x71002000u);
        check(!direct, "first context call is captured current IAT, not direct evidence");
        c.maybe_throw(actual);
        p.gp = {{R::Eax, 0x55667788u}, {R::Esp, S - 0x3Cu}};
    } else if (site == 0x4203DC2Cu) {
        c.entry(actual, site, 5u, S - 0x40u, target, 0x4203FA50u);
        check(direct && !c.null_context && c.word(actual, S - 0x40u) == 7u,
              "nonnull lookup has one literal current index argument");
        c.maybe_throw(actual);
        p.gp = {{R::Eax, Q}, {R::Edi, 0x55667788u}, {R::Esp, S - 0x3Cu}};
    } else if (site == 0x4203DC48u) {
        c.entry(actual, site, 5u, S - 0x44u, target, 0x4203FA8Fu);
        check(direct && c.null_context && c.word(actual, S - 0x44u) == 0xFFFFFFFFu &&
                  c.word(actual, S - 0x40u) == 0xFFFFFFFFu,
              "fallback helper has two actualFFFFFFFF formals");
        c.maybe_throw(actual);
        p.gp = {{R::Eax, 0u}, {R::Edi, 0x55667788u}, {R::Esp, S - 0x3Cu}};
    } else if (site == 0x4203DCBBu) {
        c.entry(actual, site, 6u, S - 0x40u, target, 0x71002020u);
        check(!direct && c.word(actual, S - 0x40u) == 0x55667788u,
              "final current IAT receives exact preserved token formal");
        c.maybe_throw(actual);
        const bool changed = c.mutation == Mutation::ContextFinal;
        p.gp = {{R::Ebx, c.null_context ? 0u
                         : changed      ? Q2
                                        : Q},
                {R::Ebp, Frame},
                {R::Esi, changed ? Result2 : Result},
                {R::Esp, S - 0x3Cu}};
        if (changed) {
            const auto scalar = bits(0x4018000000000000ull, 8);
            actual.native.storage.write_bytes(P + 24u, bytes(scalar));
            c.numeric.expected_cw = 0x27Fu;
        }
        c.fp_image(p, changed ? 0x27Fu : 0x37Fu);
    } else
        throw UnsupportedCandidateNativeAbiPath(
            "whole context/getter/allocator/field-writer outcome is forbidden");
    c.stack_image(p);
    c.publish(std::move(p));
}

void ContextCalls::unresolved_direct_call(U target, const Context& actual) {
    context_lower(c, target, actual, true);
}

void ContextCalls::unresolved_indirect_call(U target, const Context& actual) {
    context_lower(c, target, actual, false);
}
