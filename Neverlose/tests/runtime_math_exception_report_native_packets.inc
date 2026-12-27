void HandlerCalls::call_42041d6c(U target, const Context& actual) {
    ++c.checker_calls;
    c.entry(actual, 0x42041D6Cu, 6u, c.s - 0x48u, target, 0x73000000u);
    check(c.active_handler && !c.short_route,
          "only actual nonnull active-dispatch route reaches checker");
    check(actual.entry_gp.read_register(R::Esp) == c.s - 0x4Cu &&
              actual.entry_gp.read_register(R::Ebp) == c.s - 0x40u &&
              actual.entry_gp.read_register(R::Esi) == 0x73000100u &&
              actual.entry_gp.read_register(R::Ecx) == 0x73000100u,
          "checker immutable current GP and physical dispatcher frame");
    check(c.word(actual, c.s - 0x48u) == c.p && c.word(actual, c.p) == c.code &&
              c.word(actual, c.p + 4u) == c.payload,
          "actual record formal/code/opaque current payload literals");
    check(c.qword(actual, c.p + 8u) == 0x4000000000000000ull &&
              c.qword(actual, c.p + 0x10u) == 0x4008000000000000ull &&
              c.qword(actual, c.p + 0x18u) == 0x4010000000000000ull,
          "real sixDWORD transfers form2/3/4 scalar record before checker");
    {
        Inspect guard(c.memory);
        check(number(actual.entry_fp.read_field(cw, 0, 2)) == 0x37Fu,
              "checker receives actual source-installed CW037F");
    }
    c.maybe_throw(actual);
    Packet packet{};
    packet.identity = actual.native.call.phase;
    packet.gp = {{R::Esp, c.s - 0x48u}, {R::Ebp, c.s - 0x40u}};
    if (!c.is("CHECKER_MISSING_ESI"))
        packet.gp.emplace(R::Esi, c.selected_target);
    if (c.has_context) {
        packet.gp.emplace(R::Ebx, 0x52000002u);
        packet.gp.emplace(R::Edi, 0x53000003u);
    }
    c.fp_packet(packet, 0x37Fu);
    c.stack_packet(packet);
    if (c.is("CHECKER_WRONG_PHASE_IDENTITY"))
        packet.identity.invocation ^= 0x1111u;
    c.publish(std::move(packet));
}

void HandlerCalls::call_42041d72(U target, const Context& actual) {
    ++c.callback_calls;
    c.entry(actual, 0x42041D72u, 2u, c.s - 0x48u, target, c.selected_target);
    check(c.word(actual, c.s - 0x48u) == c.p, "callback receives current phase record formal");
    check(actual.entry_gp.read_register(R::Esi) == c.selected_target,
          "CALL ESI reacquires the explicitly returned current target");
    {
        Inspect guard(c.memory);
        check(number(actual.entry_fp.read_field(cw, 0, 2)) == 0x37Fu,
              "callback entry uses explicitly declared checker CW037F");
    }
    c.maybe_throw(actual);
    if (c.is("CALLBACK_CURRENT_RESULT") || c.is("CHECKER_TARGET_AND_CALLBACK_CW")) {
        const auto value = bits(c.result, 8u);
        actual.native.storage.write_bytes(c.p + 0x18u, bytes(value));
    }
    if (c.is("CALLBACK_CURRENT_SAVED_ESI")) {
        const auto value = bits(8u);
        actual.native.storage.write_bytes(c.s - 0x44u, bytes(value));
    }
    if (c.is("CALLBACK_CURRENT_FRAME")) {
        for (const auto [at, value] : std::array<std::pair<U, U>, 7>{{{0xF8000u, c.p},
                                                                      {0xF8004u, 6u},
                                                                      {0xF8008u, 0x180000u},
                                                                      {0xF800Cu, 0x420275B5u},
                                                                      {0xF801Cu, 0x1234ABCDu},
                                                                      {0x180000u, InitialBp},
                                                                      {0x180004u, 0x65027525u}}}) {
            const auto b = bits(value);
            actual.native.storage.write_bytes(at, bytes(b));
        }
        const auto scalar = bits(0x4018000000000000ull, 8u);
        actual.native.storage.write_bytes(0x17FFF8u, bytes(scalar));
    }
    Packet packet{};
    packet.identity = actual.native.call.phase;
    packet.gp = {{R::Ebp, c.s - 0x40u}};
    if (!c.is("CALLBACK_MISSING_ESP"))
        packet.gp.emplace(R::Esp, c.is("CALLBACK_CURRENT_FRAME") ? 0xF8000u : c.s - 0x48u);
    if (!c.is("CALLBACK_MISSING_EAX"))
        packet.gp.emplace(R::Eax, c.handled ? 1u : 0u);
    if (c.has_context) {
        packet.gp.emplace(R::Ebx, 0x52000002u);
        packet.gp.emplace(R::Edi, 0x53000003u);
    }
    c.fp_packet(packet, c.result_cw);
    c.stack_packet(packet);
    if (c.is("OWN_MISSING_TW_420275C3"))
        packet.fp.erase(field_id(tw));
    if (c.is("CALLBACK_MISSING_CURRENT_RETVAL"))
        packet.stack.erase(c.p + 0x18u);
    if (c.is("CALLBACK_MISSING_OUTER_RET"))
        packet.stack.erase(c.s - 4u);
    c.publish(std::move(packet));
}

void context_lower(Case& c, U target, const Context& actual, bool direct) {
    ++c.context_calls;
    const U site = actual.native.call.instruction;
    c.lower_sites.push_back(site);
    check(c.has_context,
          "only explicitly selected real setter/context source route reaches lower boundaries");
    const U t = c.short_route ? c.s - 0x38u : c.s - 0x34u;
    Packet packet{};
    packet.identity = actual.native.call.phase;
    if (site == 0x4203DC19u) {
        c.entry(actual, site, 6u, t - 0x14u, target, 0x71002000u);
        check(!direct, "context first lower call uses actual current IAT");
        c.maybe_throw(actual);
        packet.gp = {{R::Eax, 0x55667788u}, {R::Esp, t - 0x14u}};
    } else if (site == 0x4203DC2Cu) {
        c.entry(actual, site, 5u, t - 0x18u, target, 0x4203FA50u);
        check(direct && !c.null_context && c.word(actual, t - 0x18u) == 7u,
              "present lookup actual direct call receives literal current index7");
        c.maybe_throw(actual);
        packet.gp = {{R::Eax, Q}, {R::Edi, 0x55667788u}, {R::Esp, t - 0x14u}};
    } else if (site == 0x4203DC48u) {
        c.entry(actual, site, 5u, t - 0x1Cu, target, 0x4203FA8Fu);
        check(direct && c.null_context && c.word(actual, t - 0x1Cu) == 0xFFFFFFFFu &&
                  c.word(actual, t - 0x18u) == 0xFFFFFFFFu,
              "fallback lookup actual direct call receives two currentFFFFFFFF formals");
        c.maybe_throw(actual);
        packet.gp = {{R::Eax, 0u}, {R::Edi, 0x55667788u}, {R::Esp, t - 0x14u}};
    } else if (site == 0x4203DCBBu) {
        c.entry(actual, site, 6u, t - 0x18u, target, 0x71002020u);
        check(!direct && c.word(actual, t - 0x18u) == 0x55667788u,
              "final context IAT receives actual preserved token formal");
        c.maybe_throw(actual);
        packet.gp = {{R::Ebx, c.null_context ? 0u : Q},
                     {R::Ebp, c.bp},
                     {R::Esi, c.code},
                     {R::Ecx, 0x13572468u},
                     {R::Esp, t - 0x14u}};
    } else
        throw AssertionFailure("whole context/getter/allocator/slot oracle is forbidden");
    check(c.word(actual, t - 0x14u) == 0x53000003u && c.word(actual, t - 0x10u) == 0x52000002u,
          "real getter saved original EDI/EBX before lower calls");
    check(c.word(actual, t - 0xCu) == 0x42026FB9u &&
              c.word(actual, t - 8u) == (c.code == 1u ? 0x4202727Eu : 0x42027271u) &&
              c.word(actual, t - 4u) == c.bp &&
              c.word(actual, t) == (c.short_route ? 0x4202755Eu : 0x420275C2u),
          "real setter/resolver/getter own exact physical source return cells");
    c.fp_packet(packet, 0x37Fu);
    c.stack_packet(packet);
    c.context_result_packet(packet);
    c.publish(std::move(packet));
}

void ContextCalls::unresolved_direct_call(U target, const Context& actual) {
    context_lower(c, target, actual, true);
}

void ContextCalls::unresolved_indirect_call(U target, const Context& actual) {
    context_lower(c, target, actual, false);
}
