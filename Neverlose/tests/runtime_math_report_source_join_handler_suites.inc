void handler_phases() {
    for (bool observed : {false, true}) {
        Case c(24, 1);
        c.enter();
        c.run(observed);
        c.normal(observed);
    }
    constructed = true;
    for (bool observed : {false, true}) {
        Case c(24, 1);
        c.post_checker_target = 0x73001000u;
        c.callback_control = 0xC7Fu;
        c.enter();
        c.run(observed);
        c.normal(observed);
        check(c.callback_return_published && c.handlers.callback_calls == 1,
              "constructed changed target and callback CW are actual distinct inner outcomes");
    }
    for (bool observed : {false, true}) {
        Case c(24, 1);
        c.throw_checker = true;
        c.enter();
        rejected([&] { c.run(observed); },
                 "checker throw propagates after completed real lower/wrapper/control chain");
        check(c.import_calls == 1 && c.handlers.checker_calls == 1 && c.handlers.callback_calls == 0 &&
                  c.inputs.phases.size() == 1,
              "checker failure supplies no callback or synthetic outer return packet");
        check(c.memory.peek(0x600100u, 2) == 0x71B3u && c.memory.peek(Wp) == 0x27Fu &&
                  c.memory.peek(c.packet + 24u, 8) == 0x4014000000000000ull,
              "checker failure retains explicit prefix and completed source result/W");
        const U before = c.inputs.gp_queries;
        rejected([&] { (void)c.cpu.reg(R::Ebp).read(); },
                 "checker throw poisons current whole-chain GP state");
        rejected([&] { (void)c.fp.read_field(cw, 0, 2); },
                 "checker throw poisons current whole-chain FP state");
        rejected([&] { (void)c.flags.read(1); },
                 "checker throw poisons current whole-chain conditions");
        check(c.inputs.gp_queries == before,
              "poisoned checker path cannot acquire replacement GP data");
        if (observed)
            check(std::find(c.visited.begin(), c.visited.end(), 0x42051527u) == c.visited.end() &&
                      std::find(c.visited.begin(), c.visited.end(), 0x42051532u) == c.visited.end(),
                  "failed checker reaches neither cookie nor parent RET");
    }
    constructed = false;
}
