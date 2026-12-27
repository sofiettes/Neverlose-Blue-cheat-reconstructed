U handler_formal(const Context& actual) {
    const auto data = actual.native.storage.read_bytes(0xFFF4Cu, 4);
    check(data.size() == 4, "inner handler formal has exact DWORD extent");
    U value{};
    for (U n = 0; n < 4u; ++n)
        value |= U(data[n]) << (8u * n);
    return value;
}

void Handlers::call_42041d6c(U target, const Context& actual) {
    ++checker_calls;
    c.checker_call = actual.native.call;
    check(c.type == 1u && target == CheckerTarget && actual.native.call.instruction == 0x42041D6Cu &&
              actual.native.call.return_eip == 0x42041D72u,
          "selected checker is actual inner CALL6 through captured target");
    check(actual.native.call.entry_esp == 0xFFF48u && actual.native.call.pre_call_esp == 0xFFF4Cu &&
              actual.entry_gp.read_register(R::Ebp) == 0xFFF54u &&
              actual.entry_gp.read_register(R::Esi) == Handler,
          "checker receives real dispatcher physical frame and decoded target");
    check(actual.native.call.phase.invocation == c.call.phase.invocation &&
              actual.native.call.phase.ordinal > c.import_call.phase.ordinal,
          "checker is a later actual call in the same source invocation");
    check(number(actual.entry_fp.read_field(cw, 0, 2)) == 0x27Fu,
          "checker actual entry sees real parent control update, before authored return packet");
    check(handler_formal(actual) == c.packet, "checker receives current physical record formal");
    check(c.memory.peek(0xFFF48u) == 0x42041D72u && c.memory.peek(0xFFF58u) == 0x42051513u &&
              c.memory.peek(Wp) == 0x27Fu && c.memory.peek(c.packet + 24u, 8) == 0x4014000000000000ull,
          "lower/wrapper/control finished before actual dispatcher checker");
    if (c.throw_checker) {
        const auto prefix = bits(0x71B3u, 2);
        actual.native.storage.write_bytes(0x600100u, bytes(prefix));
        throw UnsupportedCandidateNativeAbiPath("declared checker throws after completed source chain");
    }
    c.handler_phase(actual, 0, 0x27Fu, c.post_checker_target);
}

void Handlers::call_42041d72(U target, const Context& actual) {
    ++callback_calls;
    c.callback_call = actual.native.call;
    check(c.type == 1u && target == c.post_checker_target &&
              actual.native.call.instruction == 0x42041D72u &&
              actual.native.call.return_eip == 0x42041D74u,
          "CALL2 reacquires explicit current post-checker callback target");
    check(actual.native.call.entry_esp == 0xFFF48u && actual.native.call.pre_call_esp == 0xFFF4Cu &&
              actual.entry_gp.read_register(R::Ebp) == 0xFFF54u &&
              actual.entry_gp.read_register(R::Esi) == c.post_checker_target,
          "callback owns second physical call under same dispatcher frame");
    check(actual.native.call.phase.invocation == c.call.phase.invocation &&
              actual.native.call.phase.ordinal == c.checker_call.phase.ordinal + 1u,
          "callback has the next unique actual phase after checker");
    check(number(actual.entry_fp.read_field(cw, 0, 2)) == 0x27Fu,
          "callback entry consumes explicitly current checker-returnCW27F");
    check(handler_formal(actual) == c.packet,
          "callback formal comes from actual current checker-phase stack");
    check(c.memory.peek(0xFFF48u) == 0x42041D74u,
          "actual callback CALL2 replaces checker return word before entry");
    c.parent_requests_at_callback = U(c.numeric.requests.size());
    c.lower_requests_at_callback = U(c.lower_numeric.requests.size());
    c.handler_phase(actual, 1, c.callback_control);
    c.callback_return_published = true;
}
