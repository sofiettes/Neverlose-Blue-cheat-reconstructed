void Imported::call_420277f6(U target, const Context &ctx) {
    ++c.import_calls;
    c.import_call = ctx.native.call;
    check(target == 0x74000000u && ctx.native.call.instruction == 0x420277F6u &&
              ctx.native.call.return_eip == 0x420277FCu,
          "sole unresolved import uses current captured IAT and actual CALL6");
    check(ctx.native.call.entry_esp == ImportEntry && ctx.native.call.pre_call_esp == 0xFFF00u &&
              ctx.native.call.phase.invocation == c.call.phase.invocation,
          "all source layers share actual invocation and literal import stack");
    auto word = [&](U at) {
        const auto b = ctx.native.storage.read_bytes(at, 4);
        check(b.size() == 4, "joint physical word exact extent");
        U value{};
        for (U n = 0; n < 4u; ++n)
            value |= U(b[n]) << (n * 8u);
        return value;
    };
    const std::array<U, 4> args{c.expected_code, 0, 1, 0xFFF24u};
    for (U n = 0; n < 4u; ++n)
        check(word(ImportEntry + 4u + 4u * n) == args[n],
              "import formals are literal code/zero/one/address-of-current-P-cell");
    const std::array<U, 7> lower_args{P, Wp, c.expected_mask, c.selector, c.packet + 8u, c.packet + 24u,
                                      0};
    for (U n = 0; n < 7u; ++n)
        check(word(LowerEntry + 4u + 4u * n) == lower_args[n],
              "actual seven lower formals retain six parent values and wrapper zero");
    for (U n = 0; n < 6u; ++n)
        check(word(WrapperEntry + 4u + 4u * n) == lower_args[n],
              "actual wrapper incoming six formals retain physical parent order");
    check(ctx.entry_gp.read_register(R::Ebp) == LowerBP && ctx.entry_gp.read_register(R::Esi) == Wp &&
              ctx.entry_gp.read_register(R::Ebx) == c.packet + 24u &&
              ctx.entry_gp.read_register(R::Esp) == ImportEntry,
          "one joint captures current shared source GP state");
    check(c.memory.peek(P) == c.expected_p0 && c.memory.peek(P + 4u) == c.expected_p4 &&
              c.memory.peek(P + 8u) == 0x1Fu && c.memory.peek(P + 12u) == 0,
          "independent genuine-A5 selector/control/status record literals");
    check(c.memory.peek(P + 0x10u, 8) == 0x4000000000000000ull &&
              c.memory.peek(P + 0x50u, 8) == 0x3FF0000000000000ull,
          "actual qword operand2.0 and pre-import result1.0");
    check(c.memory.peek(P + 0x20u) == 0xA5A5A5A3u && c.memory.peek(P + 0x60u) == 0xA5A5A5A3u &&
              c.memory.peek(P + 0x40u) == c.scratch,
          "lower format words and parent scratch retain independent genuine bits");
    if (c.selector != 24u)
        check(c.memory.peek(P + 0x30u, 8) == 0x4008000000000000ull,
              "selected parent two-instruction arg2 copy reaches real lower packet");
    check(number(ctx.entry_fp.read_field(cw, 0, 2)) == 0x37Fu &&
              number(ctx.entry_fp.read_field(sw, 0, 2)) == 0x4000u &&
              number(ctx.entry_fp.read_field(tw, 0, 2)) == 0xFFFFu,
          "actual shared FP state includes authored clear before unresolved import");
    check(c.memory.peek(WrapperEntry) == 0x420514EAu && c.memory.peek(LowerEntry) == 0x42027524u &&
              c.memory.peek(ImportEntry) == 0x420277FCu,
          "each actual source CALL publishes its own continuation once");
    auto store = [&](U at, W value, U count = 4u) {
        const auto b = bits(value, count);
        ctx.native.storage.write_bytes(at, bytes(b));
    };
    if (c.throw_import) {
        store(0x600000u, 0x39A7u, 2);
        throw UnsupportedCandidateNativeAbiPath("declared import throws");
    }
    Phase p{};
    p.identity = ctx.native.call.phase;
    for (U n = 0; n < 8u; ++n)
        p.gp[n] = ctx.entry_gp.read_register(R(n));
    p.gp[U(R::Esp)] = 0xFFF10u;
    store(Wp, 0x27Fu);
    if (!c.alternate) {
        store(P, 8);
        store(P + 8u, 0);
        store(P + 0x50u, 0x4014000000000000ull, 8);
    } else {
        p.gp[U(R::Esp)] = 0xF8000u;
        p.gp[U(R::Ebp)] = 0xF9000u;
        p.gp[U(R::Esi)] = 0xF7100u;
        p.gp[U(R::Ebx)] = 0x240000u;
        store(0xF9008u, 0xF7000u);
        store(0xF9020u, 1);
        store(0xF7000u, 8);
        store(0xF7008u, 0);
        store(0xF7050u, 0x40800000u);
        store(0xF7100u, 0x27Fu);
        store(0x240000u, 0xCCCCCCCCCCCCCCCCull, 8);
        constexpr std::array<std::pair<U, U>, 9> words{{{0xF8000u, 0x220000u},
                                                        {0xF8004u, 0x10u},
                                                        {0xF8008u, 0xFFFF8u},
                                                        {0xF800Cu, 0xFFF40u},
                                                        {0xF8010u, 0x42027524u},
                                                        {0xF8030u, 0xFFFF0u},
                                                        {0xF8034u, 0x420514EAu},
                                                        {0xF8050u, 0xABC00002u},
                                                        {0xF8054u, 0xABC00001u}}};
        for (auto [at, value] : words)
            store(at, value);
    }
    p.control_word = 0x37Fu;
    p.status_word = 0;
    p.tag_word = 0xFFFFu;
    p.memory = c.memory.cells;
    c.inputs.phases.emplace(p.identity.ordinal, std::move(p));
}
void trace_parent(U pc, CandidateNativeAbiState &, CandidateNativeFpState &,
                  CandidateNativeConditionState &) {
    (constructed ? constructed_rows : normal_rows).insert(pc);
    if (active_parent_trace)
        active_parent_trace(pc);
}
void trace_wrapper(U pc, CandidateNativeAbiState &, CandidateNativeFpState &,
                   CandidateNativeConditionState &) {
    (constructed ? constructed_wrapper_rows : wrapper_rows).insert(pc);
    if (active_wrapper_trace)
        active_wrapper_trace(pc);
}
void trace_lower(U pc, CandidateNativeAbiState &, CandidateNativeFpState &,
                 CandidateNativeConditionState &) {
    (constructed ? constructed_lower_rows : lower_rows).insert(pc);
    if (active_lower_trace)
        active_lower_trace(pc);
}
