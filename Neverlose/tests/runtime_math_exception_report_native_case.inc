struct Case;

struct HandlerCalls final : RuntimeMathHandlerDispatchNativeBindings {
    Case& c;

    explicit HandlerCalls(Case& a) : c(a) {}

    void call_42041d6c(U, const Context&) override;
    void call_42041d72(U, const Context&) override;
};

struct ContextCalls final : RuntimeMathErrorContextComposedNativeUnresolvedCallBindings {
    Case& c;

    explicit ContextCalls(Case& a) : c(a) {}

    void unresolved_direct_call(U, const Context&) override;
    void unresolved_indirect_call(U, const Context&) override;
};

struct FpCell {
    K key;
    U width;
    std::optional<B> value;
};

struct Case {
    const Profile& literal;
    Json data;
    bool failure = false, short_route = false, has_context = false, null_context = false,
         handled = true, active_handler = true;
    std::string kind;
    U s{}, bp{}, p{}, code = 6u, current_code = 6u, payload = 0x6A000100u, result_cw = 0x37Fu,
                      selected_target = 0x73000100u;
    W result = 0x4010000000000000ull;
    U checker_calls{}, callback_calls{}, context_calls{}, last_parent{}, last_child{},
        control_entries{}, handler_entries{}, setter_entries{}, slot_entries{}, getter_entries{};
    Memory memory;
    Inputs inputs;
    CandidateNativeAbiState cpu;
    CandidateNativeFpState fp;
    CandidateNativeConditionState conditions;
    Origins origins;
    Backend backend;
    HandlerCalls handlers;
    ContextCalls lower;
    RuntimeMathErrorContextComposedSourceNativeComponents context;
    RuntimeMathExceptionReportNativeComponents components;
    CandidateNativeCallBoundary call{};
    std::vector<CandidateNativeCallBoundary> opaque_calls;
    std::vector<U> parent_rows, control_rows, handler_rows, context_rows, lower_sites;
    std::optional<U> previous_pc;
    Counts before{};
    bool checkpointed = false, checkpoint_write = false;
    U checkpoint_at{}, checkpoint_width{}, checkpoint_gp_reads{};
    std::optional<U> checkpoint_sp, checkpoint_bp;
    Flags checkpoint_flags{};
    std::vector<FpCell> checkpoint_fp;
    std::map<U, std::uint8_t> checkpoint_memory;
    std::vector<std::pair<CandidateNativeCallPhase, U>> returned_ret_reads;

    explicit Case(const Profile& descriptor, bool is_failure = false)
        : literal(descriptor), data(Json::parse(descriptor.declarations_json)), failure(is_failure),
          kind(descriptor.kind), s(0x100000u + data.value("residue", 0u)), bp(s - 8u), p(bp - 0x20u),
          inputs(memory),
          cpu(memory, {0xE0000u, 0x1C0000u, "declared original and relocated27529 virtualSS envelope"},
              inputs, 0x27529u),
          fp(inputs, 0x27529u), conditions(0x27529u), backend(memory, cpu), handlers(*this),
          lower(*this), context{lower}, components{backend, origins, handlers, context} {
        short_route = kind == "unmatched" || kind == "matched-null" || kind == "short" ||
                      kind == "control-short" || kind == "setter-short" ||
                      kind == "code1-short-present";
        has_context = data.contains("context") || kind == "code1-short-present";
        null_context = data.value("context", std::string{}) == "fallback";
        code = kind == "code1-short-present" ? 1u : data.value("code", 6u);
        current_code = is("CALLBACK_CURRENT_SAVED_ESI") ? 8u : code;
        handled = kind != "nonnull-unhandled" && kind != "setter-unhandled" &&
                  kind != "nonnull-real-zero-dispatch";
        active_handler = !short_route && kind != "nonnull-real-zero-dispatch";
        if (kind == "entry-rejection")
            active_handler = true;
        if (is("FRESH_MATCH_PAYLOAD"))
            payload = 0x6A000200u;
        if (is("CALLBACK_CURRENT_RESULT") || is("CALLBACK_CURRENT_FRAME"))
            result = 0x4018000000000000ull;
        if (is("CHECKER_TARGET_AND_CALLBACK_CW")) {
            selected_target = 0x73000200u;
            result = 0x4014000000000000ull;
            result_cw = 0x27Fu;
        }
        cpu.define_register(R::Esp, s);
        cpu.define_register(R::Ebp, InitialBp);
        if (!short_route)
            cpu.define_register(R::Esi, InitialEsi);
        if (has_context) {
            cpu.define_register(R::Ebx, 0x52000002u);
            cpu.define_register(R::Edi, 0x53000003u);
        }
        for (U at = s - 0x200u; at < s + 0x40u; ++at)
            memory.cells[at] = 0xA5u;
        const std::array<U, 9> formals{
            code,        0x12345678u, 0u,
            0x40000000u, 0u,          0x40080000u,
            0u,          0x40100000u, is("FLDCW_BACKEND_THROW") ? 0x27Fu : 0x37Fu};
        for (U n = 0; n < formals.size(); ++n)
            memory.put(s + 4u * n, formals[n]);
        for (U n = 0; n < 29u; ++n)
            memory.put(0x42165300u + 8u * n, 0x01000000u + n);
        const bool unmatched = kind == "unmatched" || kind == "code1-short-present";
        if (!unmatched) {
            const U index = data.value("match_index", 0u);
            memory.put(0x42165300u + 8u * index, 0x12345678u);
            memory.put(0x42165304u + 8u * index, short_route ? 0u : 0x6A000100u);
        }
        if (is("DUPLICATE_FIRST_NULL") || is("DUPLICATE_FIRST_NONNULL")) {
            memory.put(0x421653E0u, 0x12345678u);
            memory.put(0x421653E4u, is("DUPLICATE_FIRST_NULL") ? 0x6A000100u : 0u);
        }
        if (is("LIVE_SECOND_KEY")) {
            memory.put(0x42165300u, 0x01000000u);
            memory.put(0x42165308u, 0x01000001u);
            memory.put(0x4216530Cu, 0u);
        }
        if (is("NULL_MISSING_OLD_LOCAL"))
            for (U n = 0; n < 4u; ++n)
                memory.cells.erase(p + 4u + n);
        if (!short_route) {
            memory.put(0x42262700u, 0u);
            memory.put(0x42528B00u, active_handler ? 0x73000100u : 0u);
            if (active_handler)
                memory.put(0x42529000u, 0x73000000u);
        }
        if (has_context) {
            memory.put(0x424AE0D0u, null_context ? 0xFFFFFFFFu : 7u);
            memory.put(0x421B8DE8u, 0x71002000u);
            memory.put(0x421B8F50u, 0x71002020u);
        }
        if (!is("FNSTCW_MISSING_CW"))
            set(cw, is("PENDING_WAIT") ? 0x37Eu : 0x37Fu);
        if (!is("WAIT_MISSING_SW"))
            set(sw, is("PENDING_WAIT") ? 0x81u : 0u);
        if (!begins("OWN_MISSING_TW_"))
            set(tw, 0xFFFFu);
        conditions.apply({All, 0x895u, 0});
        backend.expected_cw = result_cw;
        backend.own_value = result;
        backend.own_token = is("CALLBACK_CURRENT_FRAME") ? 0x17FFF8u
                            : short_route                ? bp + 0x20u
                                                         : bp - 8u;
        memory.before_read = [&](U at, U count) {
            if (is("LIVE_SECOND_KEY") && at == 0x42165308u && count == 4u)
                memory.put(at, 0x12345678u);
        };
        memory.after_capture = [&](U at, U count) {
            if (at == 0x42165300u && count == 4u) {
                if (is("FRESH_MATCH_PAYLOAD"))
                    memory.put(0x42165304u, 0x6A000200u);
                if (is("CAPTURED_ECX_BEFORE_KEY_READ"))
                    cpu.define_register(R::Ecx, 0xDEADBEEFu);
            }
        };
        memory.failure_checkpoint = [&](U at, U count) { checkpoint(at, count); };
        backend.on_prepare = [&](const I& i, const CandidateNativeFpReadView& before_view) {
            on_numeric(i, before_view);
        };
        origins.on_query = [&](U pc) {
            if (begins("OWN_ORIGIN_") && pc == site_from_id())
                checkpoint(backend.own_token, 8u);
        };
        before = total;
    }

    bool is(std::string_view name) const { return literal.id == name; }

    bool begins(std::string_view prefix) const { return literal.id.starts_with(prefix); }

    U site_from_id() const {
        for (U site : {0x4202755Eu, 0x420275C3u}) {
            const auto text = site == 0x4202755Eu ? "4202755E" : "420275C3";
            if (literal.id.find(text) != std::string_view::npos)
                return site;
        }
        return 0u;
    }

    void set(K key, U value) {
        const auto b = bits(value, 2u);
        fp.write_field(key, 0, bytes(b));
    }

    std::vector<FpCell> fp_image_now(const CandidateNativeFpReadView* view = nullptr) {
        Inspect guard(memory);
        std::vector<FpCell> out;
        for (K key : fp_fields()) {
            const U width = fp_width(key);
            std::optional<B> value;
            try {
                value = view ? view->read_field(key, 0, width) : fp.read_field(key, 0, width);
            } catch (const UnsupportedCandidateNativeAbiPath&) {
            }
            out.push_back({key, width, value});
        }
        return out;
    }

    void checkpoint(U at, U count, const CandidateNativeFpReadView* view = nullptr) {
        if (checkpointed)
            return;
        checkpointed = true;
        checkpoint_at = at;
        checkpoint_width = count;
        Inspect guard(memory);
        try {
            checkpoint_sp = cpu.reg(R::Esp).read();
        } catch (const UnsupportedCandidateNativeAbiPath&) {
        }
        try {
            checkpoint_bp = cpu.reg(R::Ebp).read();
        } catch (const UnsupportedCandidateNativeAbiPath&) {
        }
        checkpoint_flags = flag_bits(conditions);
        checkpoint_fp = fp_image_now(view);
        checkpoint_memory = memory.cells;
        checkpoint_gp_reads = U(inputs.gp_reads.size());
    }

    void enter() {
        call = cpu.begin_call(0x65027520u, 5u);
        check(call.entry_esp == s - 4u, "actual external CALL owns planned entrySP");
        memory.events.clear();
        memory.read_occurrences.clear();
        memory.write_occurrences.clear();
        if (is("CURRENT_ENTRY_ESP"))
            cpu.define_register(R::Esp, call.entry_esp - 4u);
        if (is("FOREIGN_CALL_IDENTITY"))
            call.phase.invocation ^= 0x1111u;
        if (begins("BAD_OUTER_RET_"))
            memory.put(s - 4u, 0xBAD00000u);
        configure_fault();
    }

    void run(bool observed) {
        ++(constructed ? constructed_modes : normal_modes)[observed ? 1u : 0u];
        inputs.running = true;
        previous_pc.reset();
        parent_trace = [&](U pc) {
            last_parent = memory.site = pc;
            parent_rows.push_back(pc);
            if (!constructed) {
                normal_rows.insert(pc);
                if (previous_pc)
                    normal_edges.insert({*previous_pc, pc});
                for (const auto& x : exception27529_lit::OriginalCalls)
                    if (x.site == pc)
                        normal_call_sites.insert(pc);
                for (U x : exception27529_lit::OriginalReturns)
                    if (x == pc)
                        normal_ret_sites.insert(pc);
                parent_checkpoint(pc);
            } else
                constructed_rows.insert(pc);
            previous_pc = pc;
        };
        control_trace = [&](U pc) {
            last_child = memory.site = pc;
            control_rows.push_back(pc);
            if (pc == 0x42044935u)
                ++control_entries;
        };
        handler_trace = [&](U pc) {
            last_child = memory.site = pc;
            handler_rows.push_back(pc);
            if (pc == 0x42041D42u)
                ++handler_entries;
        };
        context_trace = [&](U pc) {
            last_child = memory.site = pc;
            context_rows.push_back(pc);
            if (pc == 0x42027255u)
                ++setter_entries;
            if (pc == 0x42026FB4u)
                ++slot_entries;
            if (pc == 0x4203DC15u)
                ++getter_entries;
        };
        try {
            if (observed)
                report_runtime_math_exception_42027529_observed(call, cpu, fp, conditions, components);
            else
                report_runtime_math_exception_42027529_ordinary(call, cpu, fp, conditions, components);
        } catch (...) {
            clear_trace();
            throw;
        }
        clear_trace();
    }

    void clear_trace() {
        inputs.running = false;
        parent_trace = {};
        control_trace = {};
        handler_trace = {};
        context_trace = {};
    }

    U word(const Context& actual, U at) {
        Inspect guard(memory);
        const auto data_bytes = actual.native.storage.read_bytes(at, 4u);
        check(data_bytes.size() == 4u, "exact current immutable-entry physical DWORD extent");
        U value{};
        for (U n = 0; n < 4u; ++n)
            value |= U(data_bytes[n]) << (8u * n);
        return value;
    }

    W qword(const Context& actual, U at) {
        Inspect guard(memory);
        const auto value = actual.native.storage.read_bytes(at, 8u);
        check(value.size() == 8u, "exact current record scalar extent");
        W out{};
        for (U n = 0; n < 8u; ++n)
            out |= W(value[n]) << (8u * n);
        return out;
    }

    void entry(const Context& actual, U site, U size, U pre, U target, U expected_target) {
        check(actual.native.call.instruction == site && actual.native.call.return_eip == site + size &&
                  actual.native.call.pre_call_esp == pre && actual.native.call.entry_esp == pre - 4u,
              "actual typed CALL site,size and physical current stack geometry");
        check(target == expected_target && actual.native.call.phase.invocation == call.phase.invocation,
              "exact captured target and original source invocation");
        check(memory.peek(pre - 4u) == site + size,
              "CALL publishes exact return word before lower binding");
        opaque_calls.push_back(actual.native.call);
    }

    void publish(Packet packet) {
        check(inputs.packets.emplace(packet.identity.ordinal, std::move(packet)).second,
              "each actual opaque phase has one explicit input packet");
    }

    void fp_packet(Packet& packet, U control) {
        packet.fp.emplace(field_id(cw), bits(control, 2u));
        packet.fp.emplace(field_id(sw), bits(0u, 2u));
        packet.fp.emplace(field_id(tw), bits(0xFFFFu, 2u));
    }

    void stack_packet(Packet& packet) { packet.stack = memory.cells; }

    void context_result_packet(Packet& packet) {
        const U low = short_route ? bp + 0x20u : bp - 8u;
        const auto value = bits(0x4010000000000000ull, 8u);
        for (U n = 0; n < 8u; ++n)
            packet.stack[low + n] = value.bytes[n];
        if (short_route)
            for (U n = 0; n < 8u; ++n)
                packet.stack.erase(p + 0x18u + n);
    }

    void maybe_throw(const Context& actual) {
        const U site = actual.native.call.instruction;
        bool hit = (is("CHECKER_THROW") && site == 0x42041D6Cu) ||
                   (is("CALLBACK_THROW") && site == 0x42041D72u);
        if (begins("CONTEXT_THROW_")) {
            const std::string text = std::string(literal.id.substr(14u));
            hit = site == U(std::stoul(text, nullptr, 16));
        }
        if (hit) {
            const auto prefix = bits(0x39A7u, 2u);
            actual.native.storage.write_bytes(0x300000u, bytes(prefix));
            throw AuthoredLowerFailure{};
        }
    }

    void configure_fault();
    void on_numeric(const I&, const CandidateNativeFpReadView&);
    void parent_checkpoint(U);
    void complete(bool);
    void verify_failure(bool, bool);
};
