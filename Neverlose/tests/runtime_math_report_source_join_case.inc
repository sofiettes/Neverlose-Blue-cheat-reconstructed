struct Case;

struct Imported final : RuntimeMathRecordReportNativeUnresolvedCallBindings {
    Case& c;

    explicit Imported(Case& a) : c(a) {}

    void call_420277f6(U, const Context&) override;
};

struct Handlers final : RuntimeMathHandlerDispatchNativeBindings {
    Case& c;
    U checker_calls{}, callback_calls{};

    explicit Handlers(Case& a) : c(a) {}

    void call_42041d6c(U, const Context&) override;
    void call_42041d72(U, const Context&) override;
};

std::set<U> wrapper_rows, lower_rows, constructed_wrapper_rows, constructed_lower_rows;
constexpr U Pre = 0x100000u, ParentBP = 0xFFFF0u, P = 0xFFF70u, Wp = 0xFFF6Cu, WrapperEntry = 0xFFF44u,
            WrapperBP = 0xFFF40u, LowerEntry = 0xFFF20u, LowerBP = 0xFFF1Cu, ImportEntry = 0xFFEFCu;

struct Case {
    Memory memory;
    Inputs inputs;
    CandidateNativeAbiState cpu;
    CandidateNativeFpState fp;
    CandidateNativeConditionState flags;
    Origins origins;
    Numeric numeric;
    Environment env;
    RuntimeMathErrorNativeComponents error;
    RuntimeMathControlNativeComponents control;
    RuntimeMathHandleNativeComponents handle;
    Handlers handlers;
    ContextBindings lower_context;
    RuntimeMathErrorContextComposedSourceNativeComponents context;
    LowerNumeric lower_numeric;
    LowerOrigins lower_origins;
    LowerStatus status;
    RuntimeMathStatusNativeComponents status_components;
    Imported imported;
    RuntimeMathRecordReportNativeComponents record_components;
    RuntimeMathReportFrameSourceNativeComponents components;
    U type, selector, packet = 0x220000u, old_pointer = 0x230000u, expected_p0, scratch, expected_mask,
                      expected_p4, expected_code, import_calls{}, last_pc{}, wrapper_hits{},
                      lower_hits{};
    bool alternate = false, throw_import = false, throw_checker = false,
         callback_return_published = false;
    U post_checker_target = Handler, callback_control = 0x27Fu, parent_requests_at_callback{},
      lower_requests_at_callback{};
    CandidateNativeCallBoundary call{}, import_call{}, checker_call{}, callback_call{};
    std::vector<U> visited;
    std::function<void(U)> on_lower;

    explicit Case(U selected = 24u, U record_type = 8u)
        : cpu(memory,
              {0xE0000u, 0x120000u, "declared joined SS frames and scratch; no native pointer claim"},
              inputs, 0x51423u),
          fp(inputs, 0x51423u), flags(0x51423u), numeric(memory), error{numeric, origins, {}},
          control{env, numeric}, handle{numeric, origins, error, control}, handlers(*this),
          context{lower_context}, lower_numeric(memory), status(memory),
          status_components{status,
                            CandidateNativeFpInstructionOrigin{
                                0x42044965u, 0x7B000100u, std::uint16_t{0x33u}, {}, {}, {}}},
          imported(*this), record_components{lower_numeric, lower_origins, status_components, imported},
          components{handle, origins, record_components, handlers, context}, type(record_type),
          selector(selected), expected_p0(selected == 16u   ? 0xA5A40208u
                                          : selected == 22u ? 0xA5A402C8u
                                          : selected == 29u ? 0xA5A403A8u
                                                            : 0xA5A40308u),
          scratch(selected == 24u ? 0xA5A5A5A4u : 0xA5A5A5A3u),
          expected_mask(record_type == 1u ? 8u : 0x10u), expected_p4(record_type == 1u ? 0x10u : 1u),
          expected_code(record_type == 1u ? 0xC0000090u : 0xC000008Fu) {
        for (U at = Pre - 1024u; at < Pre + 32u; ++at)
            memory.cells[at] = 0xA5;
        for (U n = 0; n < 8u; ++n)
            cpu.define_register(R(n), 0xABC00000u + n);
        cpu.define_register(R::Esp, Pre);
        memory.put(Pre, selector);
        memory.put(Pre + 4u, packet);
        memory.put(Pre + 8u, old_pointer);
        memory.put(old_pointer, 0xBEEF0040u);
        memory.put(packet, type);
        memory.put(packet + 4u, 0x99887766u);
        memory.put(packet + 8u, 0x4000000000000000ull, 8);
        memory.put(packet + 16u, 0x4008000000000000ull, 8);
        memory.put(packet + 24u, 0x3FF0000000000000ull, 8);
        memory.put(Cookie, 0x12345600u);
        memory.put(Encoded, type == 1u ? 0x61345600u : 0x12345600u);
        memory.put(Checker, CheckerTarget);
        memory.put(0x421B8F14u, 0x74000000u);
        set(cw, 0x037Fu);
        set(sw, 0);
        set(tw, 0xFFFFu);
        flags.apply({All, 0x895u, 0});
        numeric.observe = [&](const I&) {
            if (callback_return_published)
                throw UnsupportedCandidateNativeAbiPath(
                    "no FP instruction is qualified after callback packet");
        };
    }

    ~Case() { numerical_arms += numeric.fmod.instructions + numeric.report.instructions; }

    void set(K key, U value) {
        const auto b = bits(value, 2);
        fp.write_field(key, 0, bytes(b));
    }

    void enter() {
        call = cpu.begin_call(0x4205094Bu, 5);
        memory.events.clear();
    }

    void row(U pc, U layer) {
        last_pc = memory.site = pc;
        visited.push_back(pc);
        if (pc == 0x42027506u) {
            ++wrapper_hits;
            check(cpu.reg(R::Esp).read() == WrapperEntry && memory.peek(WrapperEntry) == 0x420514EAu,
                  "real parent CALL owns wrapper physical entry and return");
        }
        if (pc == 0x420275C9u) {
            ++lower_hits;
            check(cpu.reg(R::Esp).read() == LowerEntry && memory.peek(LowerEntry) == 0x42027524u,
                  "real wrapper CALL owns lower physical entry and return");
        }
        if (pc == 0x420278B9u)
            check(cpu.reg(R::Esp).read() == (alternate ? 0xF8010u : LowerEntry) &&
                      memory.peek(cpu.reg(R::Esp).read()) == 0x42027524u,
                  "lower owns exactly its current physical RET word");
        if (pc == 0x42027528u)
            check(cpu.reg(R::Esp).read() == (alternate ? 0xF8034u : WrapperEntry) &&
                      memory.peek(cpu.reg(R::Esp).read()) == 0x420514EAu,
                  "wrapper owns exactly its current physical RET word");
        if (pc == 0x42051532u)
            check(cpu.reg(R::Esp).read() == Pre - 4u && memory.peek(Pre - 4u) == call.return_eip,
                  "parent owns original final RET word");
        if (layer == 2u && on_lower)
            on_lower(pc);
    }

    void run(bool observed) {
        ++(constructed ? constructed_modes : normal_modes)[observed ? 1u : 0u];
        ++(constructed ? constructed_cases : normal_cases);
        active_parent_trace = [&](U pc) { row(pc, 0); };
        active_wrapper_trace = [&](U pc) { row(pc, 1); };
        active_lower_trace = [&](U pc) { row(pc, 2); };
        try {
            if (observed)
                report_runtime_math_42051423_observed(call, cpu, fp, flags, components);
            else
                report_runtime_math_42051423_ordinary(call, cpu, fp, flags, components);
        } catch (...) {
            active_parent_trace = {};
            active_wrapper_trace = {};
            active_lower_trace = {};
            throw;
        }
        active_parent_trace = {};
        active_wrapper_trace = {};
        active_lower_trace = {};
    }

    bool read_at(U at, CandidateNativeCallPhase phase) const {
        return std::any_of(inputs.stack_reads.begin(), inputs.stack_reads.end(), [&](const auto& q) {
            return q.phase == phase && q.at == at && q.count == 4u;
        });
    }

    void handler_phase(const Context& actual, U eax, U declared_cw, std::optional<U> esi = {}) {
        Phase p{};
        p.identity = actual.native.call.phase;
        for (U n = 0; n < 8u; ++n)
            p.gp[n] = actual.entry_gp.read_register(R(n));
        p.gp[U(R::Esp)] = 0xFFF4Cu;
        p.gp[U(R::Eax)] = eax;
        if (esi)
            p.gp[U(R::Esi)] = *esi;
        p.control_word = declared_cw;
        p.status_word = 0;
        p.tag_word = 0xFFFFu;
        p.memory = memory.cells;
        inputs.phases.emplace(p.identity.ordinal, std::move(p));
    }

    void normal(bool observed) {
        check(cpu.reg(R::Esp).read() == Pre, "joined source restores actual original caller stack");
        for (R r : {R::Ebx, R::Esi, R::Edi, R::Ebp})
            check(cpu.reg(r).read() == 0xABC00000u + U(r),
                  "all saved outer registers come from real epilogues");
        check(flag_bits(flags) == Flags{All, 0x44u},
              "parent cookie source defines final successful flags44");
        check(memory.peek(Pre - 4u) == call.return_eip && memory.peek(ParentBP + 4u) == call.return_eip,
              "original and aligned return cells retain actual outer continuation");
        check(memory.peek(Pre) == selector && memory.peek(Pre + 4u) == packet &&
                  memory.peek(Pre + 8u) == old_pointer && memory.peek(old_pointer) == 0xBEEF0040u,
              "caller formals and old CW pointee remain genuine original bytes");
        check(
            (type == 1u ? (handlers.checker_calls == 1u && handlers.callback_calls == 1u)
                        : (handlers.checker_calls == 0 && handlers.callback_calls == 0)) &&
                lower_context.queries == 0 && inputs.fs_queries == 0 && env.requests == 0,
            "finite paths use only selected checker/callback outcomes and no context/FS/ENV algorithm");
        check(number(fp.read_field(cw, 0, 2)) == (type == 6u   ? 0x40u
                                                  : type == 1u ? callback_control
                                                               : 0x27Fu),
              "current control follows real parent update and any explicit later callback outcome");
        if (type == 6u) {
            check(import_calls == 0 && lower_origins.requests.empty() &&
                      lower_numeric.requests.empty() && status.requests.empty() &&
                      inputs.phases.empty(),
                  "bypass acquires no lower origin/status/import or phase packet");
            check(memory.peek(packet + 24u, 8) == 0x3FF0000000000000ull,
                  "bypass keeps original result");
            if (observed)
                check(wrapper_hits == 0 && lower_hits == 0, "bypass never enters either joined child");
            return;
        }
        check(import_calls == 1 && inputs.phases.size() == (type == 1u ? 3u : 1u),
              "only actual import and selected inner checker/callback return phases are supplied");
        check(
            std::all_of(inputs.query_phases.begin(), inputs.query_phases.end(),
                        [&](auto phase) {
                            return phase == import_call.phase ||
                                   (type == 1u &&
                                    (phase == checker_call.phase || phase == callback_call.phase));
                        }),
            "all deferred acquisitions use exact actual call phases, never invented wrapper/parent outcomes");
        for (U at : {alternate ? 0xF8010u : LowerEntry, alternate ? 0xF8034u : WrapperEntry})
            check(read_at(at, import_call.phase),
                  "lower/wrapper RET reacquires explicit actual import-phase bytes");
        check(read_at(Pre - 4u, type == 1u ? callback_call.phase : import_call.phase),
              "final parent RET reacquires the latest explicit current phase");
        if (type == 1u) {
            check(read_at(0xFFF58u, callback_call.phase),
                  "real dispatcher RET uses callback-phase physical return word");
            check(numeric.requests.size() == parent_requests_at_callback &&
                      lower_numeric.requests.size() == lower_requests_at_callback,
                  "no FP instruction occurs after callback CW transport");
            check(std::find(inputs.query_phases.begin(), inputs.query_phases.end(),
                            checker_call.phase) != inputs.query_phases.end() &&
                      std::find(inputs.query_phases.begin(), inputs.query_phases.end(),
                                callback_call.phase) != inputs.query_phases.end(),
                  "later checker and callback phases are actually acquired");
        }
        check(memory.peek(Wp) == 0x27Fu && lower_numeric.requests.size() == 6 &&
                  status.requests.size() == 4,
              "real lower scalar/status sequence and current parent W are preserved");
        check(
            memory.peek(packet + 24u, 8) == (alternate ? 0x3FF0000000000000ull : 0x4014000000000000ull),
            "normal result5.0 or declared alternate target leaves actual original result accordingly");
        if (alternate)
            check(memory.peek(0x240000u) == 0x40800000u && memory.peek(0xF7100u) == 0x27Fu,
                  "current lower P/W/B/mode and alternate stack produce declared float4.0");
        if (observed) {
            check(wrapper_hits == 1 && lower_hits == 1,
                  "exactly one real wrapper/lower source entry on joined route");
            std::size_t next = 0;
            constexpr std::array<U, 14> sequence{0x420514E5u, 0x42027506u, 0x4202751Fu, 0x420275C9u,
                                                 0x420276A3u, 0x420277E8u, 0x420277F6u, 0x420278B9u,
                                                 0x42027524u, 0x42027528u, 0x420514EAu, 0x420514F8u,
                                                 0x42051527u, 0x42051532u};
            for (U pc : visited)
                if (next < sequence.size() && sequence[next] == pc)
                    ++next;
            check(next == sequence.size(),
                  "parent/wrapper/lower CALL and RET ownership follows original source order");
            if (type == 1u)
                check(std::find(visited.begin(), visited.end(), 0x4205150Eu) != visited.end() &&
                          std::find(visited.begin(), visited.end(), 0x4205151Au) == visited.end(),
                      "actual positive callback result skips errno source only on this finite path");
        }
    }
};
