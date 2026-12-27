const sse_lit::Normal& normal_named(std::string_view id) {
    const auto it = std::find_if(sse_lit::NormalProfiles.begin(), sse_lit::NormalProfiles.end(),
                                 [&](const auto& p) { return p.id == id; });
    if (it == sse_lit::NormalProfiles.end())
        throw std::runtime_error("unknown frozen base profile");
    return *it;
}
enum class Mutation { None, CallbackValue, ContextFinal, Selector, DecoderCapture };
struct Case;

struct Indirect final : RuntimeMathSseReportNativeUnresolvedCallBindings {
    Case& c;

    explicit Indirect(Case& a) : c(a) {}

    void call_420454f0(U, const Context&) override;
    void call_checker(RuntimeMathSseReportNativeCheckerSite, U, const Context&) override;
    void call_handler(RuntimeMathSseReportNativeHandlerSite, U, const Context&) override;
};

struct ContextCalls final : RuntimeMathErrorContextComposedNativeUnresolvedCallBindings {
    Case& c;

    explicit ContextCalls(Case& a) : c(a) {}

    void unresolved_direct_call(U, const Context&) override;
    void unresolved_indirect_call(U, const Context&) override;
};

struct InnerHandlers final : RuntimeMathHandlerDispatchNativeBindings {
    U calls{};

    void call_42041d6c(U, const Context&) override {
        ++calls;
        throw UnsupportedCandidateNativeAbiPath("unselected inner checker");
    }

    void call_42041d72(U, const Context&) override {
        ++calls;
        throw UnsupportedCandidateNativeAbiPath("unselected inner handler");
    }
};

struct FieldSnapshot {
    K key;
    U width;
    std::optional<B> value;
};

struct Case {
    const sse_lit::Normal& base;
    const sse_lit::Normal& effective;
    Mutation mutation;
    const sse_lit::Failure* fault;
    Memory memory;
    Inputs inputs;
    CandidateNativeAbiState cpu;
    CandidateNativeFpState fp;
    CandidateNativeConditionState conditions;
    Origins origins;
    Numeric numeric;
    Indirect indirect;
    ContextCalls actual_context;
    InnerHandlers inner;
    RuntimeMathErrorContextComposedSourceNativeComponents context;
    RuntimeMathSseReportNativeComponents components;
    U selector{}, pointer_mask{}, decoder_calls{}, checker_calls{}, handler_calls{}, last_parent_pc{},
        checkpoint_count{}, known_entries{}, slot_entries{}, getter_entries{};
    bool decoder{}, known_handler{}, has_context{}, null_context{}, arithmetic_done = false;
    W expected_result{};
    U result_at = Result, expected_slot{}, selected_handler{}, post_checker_target{};
    CandidateNativeCallBoundary call{};
    std::vector<CandidateNativeCallBoundary> opaque_calls;
    std::vector<U> context_sites, parent_rows, child_rows;
    std::optional<U> previous_pc;
    std::vector<std::pair<U, std::optional<std::uint8_t>>> old_output;
    std::vector<FieldSnapshot> saved_fp;
    Flags saved_flags{};
    U saved_esp{}, saved_bp{}, store_target{};
    W store_value{};
    std::size_t before_arms{}, before_requests{};
    U before_constructors{};

    explicit Case(const sse_lit::Normal& p, Mutation m = Mutation::None,
                  const sse_lit::Failure* f = nullptr)
        : base(p), effective(m == Mutation::Selector ? normal_named("SUP_26") : p), mutation(m),
          fault(f), cpu(memory,
                        {0x170000u, 0x1A0000u,
                         "declared SSE reporter stack and controlled target-read ESP mutation"},
                        inputs, 0x454D7u),
          fp(inputs, 0x454D7u), conditions(0x454D7u), numeric(memory), indirect(*this),
          actual_context(*this), context{actual_context},
          components{numeric, origins, indirect, inner, context} {
        selector = m == Mutation::Selector ? 3u : p.selector;
        pointer_mask = effective.pointer_mask;
        decoder = p.decoder;
        known_handler = p.source_handler;
        has_context = p.id == "KNOWN_H33_CONTEXT" || p.id == "KNOWN_H34_FALLBACK";
        null_context = p.id == "KNOWN_H34_FALLBACK";
        expected_result = effective.result;
        if (m == Mutation::CallbackValue)
            expected_result = 0x4014000000000000ull;
        if (m == Mutation::ContextFinal)
            expected_result = 0x4018000000000000ull;
        if (m == Mutation::CallbackValue || m == Mutation::ContextFinal)
            result_at = Result2;
        expected_slot =
            has_context ? (null_context ? 0x424ADF20u : (m == Mutation::ContextFinal ? Q2 : Q) + 0x10u)
                        : 0u;
        selected_handler = decoder ? 0x71003040u : 0x42041D42u;
        post_checker_target = known_handler ? 0x42041D42u : decoder ? 0x71003080u : 0x71003000u;
        cpu.define_register(R::Esp, S + 4u);
        cpu.define_register(R::Ebp, 0xB0B0B0u);
        cpu.define_register(R::Esi, 0x11111111u);
        cpu.define_register(R::Edi, 0x22222222u);
        if (pointer_mask & 1u) {
            memory.put(S + 4u, A);
            memory.put(A,
                       effective.selector == 1000u || effective.selector == 1001u
                           ? 0x4008000000000000ull
                           : 0x4000000000000000ull,
                       8);
        }
        if (pointer_mask & 2u) {
            memory.put(S + 8u, A2);
            memory.put(A2, 0x4008000000000000ull, 8);
        }
        if (pointer_mask & 4u) {
            memory.put(S + 12u, Result);
            memory.put(Result, 0x4010000000000000ull, 8);
        }
        memory.put(S + 16u, selector);
        memory.put(0x42528B1Cu, decoder ? 1u : 0u);
        if (decoder) {
            memory.put(0x42528B20u, 0x01234567u);
            memory.put(0x421B8D24u, 0x71001000u);
        }
        if (effective.type) {
            memory.put(0x42529000u, 0x71001100u);
        }
        if (known_handler) {
            memory.put(0x42262700u, 0x13579BDFu);
            memory.put(0x42528B00u, 0x13579BDFu);
        }
        if (has_context) {
            memory.put(0x424AE0D0u, null_context ? 0xFFFFFFFFu : 7u);
            memory.put(0x421B8DE8u, 0x71002000u);
            memory.put(0x421B8F50u, 0x71002020u);
        }
        if (effective.numeric_count) {
            if (!is_fault("FLD1_SPARSE_NO_CW"))
                set(cw, 0x37Fu);
            set(sw, 0);
            set(tw, 0xFFFFu);
        }
        memory.on_read = [&](U at, U count) {
            read_checkpoint(at, count);
            if (effective.type == 0u && at >= Result && W(at) + count <= W(Result) + 8u)
                throw UnsupportedCandidateNativeAbiPath(
                    "output-only result backing is unavailable as input");
        };
        inputs.on_stack_read = [&](U at, U count) { read_checkpoint(at, count); };
        numeric.observe = [&](const I& i, const CandidateNativeFpReadView& before) {
            on_numeric(i, before);
        };
        if (m == Mutation::DecoderCapture)
            memory.after_capture = [&](U at, U count) {
                if (at == 0x421B8D24u) {
                    check(count == 4u, "captured decoder target remains DWORD");
                    memory.put(at, 0x71001040u);
                    cpu.define_register(R::Esp, 0x190000u);
                }
            };
        configure_fault();
        before_arms = pool.own_arms();
        before_constructors = pool.constructors;
    }

    bool is_fault(std::string_view id) const { return fault && fault->id == id; }

    void set(K key, U value) {
        const auto b = bits(value, 2);
        fp.write_field(key, 0, bytes(b));
    }

    void arithmetic_checkpoint() {
        if (arithmetic_done)
            return;
        arithmetic_done = true;
        ++checkpoint_count;
        const auto& a = effective.arithmetic;
        check(cpu.reg(R::Eax).read() == a.eax,
              "literal signed-selector reduction is observed before pointer overwrite");
        if (a.ecx_available)
            check(cpu.reg(R::Ecx).read() == a.ecx, "literal selector ECX is retained where consumed");
        check(flag_bits(conditions) == Flags{a.known, a.value},
              "literal independent selector arithmetic condition mask/value");
    }

    void read_checkpoint(U at, U count) {
        if (inputs.running && at == S + 4u && count == 4u && effective.numeric_count)
            arithmetic_checkpoint();
    }

    void enter() {
        call = cpu.begin_call(0x690454D7u, 5);
        check(call.entry_esp == S, "virtual caller issues exact planned SSE entry stack");
        memory.events.clear();
    }

    void run(bool observed) {
        ++(constructed ? constructed_modes : normal_modes)[observed ? 1u : 0u];
        inputs.running = true;
        previous_pc.reset();
        parent_trace = [&](U pc) {
            last_parent_pc = memory.site = pc;
            parent_rows.push_back(pc);
            if (!constructed) {
                normal_rows.insert(pc);
                if (previous_pc)
                    normal_edges.insert({*previous_pc, pc});
            } else
                constructed_rows.insert(pc);
            previous_pc = pc;
        };
        child_trace = [&](U pc) {
            child_rows.push_back(pc);
            memory.site = pc;
            if (pc == 0x42041D42u) {
                ++known_entries;
                check(cpu.reg(R::Esp).read() == S - 0x34u &&
                          memory.peek(S - 0x34u) == (effective.type == 4u   ? 0x420455C2u
                                                     : effective.type == 1u ? 0x4204566Cu
                                                                            : 0x420456B2u),
                      "real known handler owns actual parent CALL2 entry");
            }
            if (pc == 0x42026FB4u) {
                ++slot_entries;
                check(cpu.reg(R::Esp).read() == S - 0x30u &&
                          memory.peek(S - 0x30u) == (effective.type == 1u ? 0x42045676u : 0x420456BCu),
                      "real composed slot owns direct parent CALL5 entry");
            }
            if (pc == 0x4203DC15u) {
                ++getter_entries;
                check(cpu.reg(R::Esp).read() == S - 0x34u && memory.peek(S - 0x34u) == 0x42026FB9u &&
                          cpu.reg(R::Ebx).read() == 0x33333333u,
                      "real getter owns slot-issued CALL and actual saved EBX input");
            }
        };
        try {
            if (observed)
                report_runtime_math_sse_420454d7_observed(call, cpu, fp, conditions, components);
            else
                report_runtime_math_sse_420454d7_ordinary(call, cpu, fp, conditions, components);
        } catch (...) {
            inputs.running = false;
            parent_trace = {};
            child_trace = {};
            throw;
        }
        inputs.running = false;
        parent_trace = {};
        child_trace = {};
    }

    U word(const Context& c, U at) {
        const auto data = c.native.storage.read_bytes(at, 4);
        check(data.size() == 4, "actual physical formal DWORD extent");
        U value{};
        for (U n = 0; n < 4u; ++n)
            value |= U(data[n]) << (8u * n);
        return value;
    }

    void entry(const Context& actual, U site, U size, U pre, U target, U expected_target) {
        check(actual.native.call.instruction == site && actual.native.call.return_eip == site + size &&
                  actual.native.call.pre_call_esp == pre && actual.native.call.entry_esp == pre - 4u,
              "actual issued CALL site/size/physical frame");
        check(target == expected_target,
              "actual captured machine/evidence target is literal input data");
        check(actual.native.call.phase.invocation == call.phase.invocation,
              "all actual calls share original source invocation");
        check(memory.peek(pre - 4u) == site + size, "checked CALL return word precedes binding entry");
        opaque_calls.push_back(actual.native.call);
    }

    void publish(Packet packet) {
        check(inputs.packets.emplace(packet.identity.ordinal, std::move(packet)).second,
              "each actual opaque phase is published only once");
    }

    void stack_image(Packet& packet) { packet.stack = memory.cells; }

    void fp_image(Packet& packet, U control) {
        packet.fp.emplace(key_id(cw), bits(control, 2));
        packet.fp.emplace(key_id(sw), bits(0, 2));
        packet.fp.emplace(key_id(tw), bits(0xFFFFu, 2));
    }

    void maybe_throw(const Context& actual) {
        if (fault && fault->kind == sse_lit::FailureKind::LowerThrow &&
            fault->site == actual.native.call.instruction) {
            const auto prefix = bits(0x39A7u, 2);
            actual.native.storage.write_bytes(0x300000u, bytes(prefix));
            throw UnsupportedCandidateNativeAbiPath("declared reached lower call throws");
        }
    }

    void configure_fault();
    void on_numeric(const I&, const CandidateNativeFpReadView&);
    void complete(bool observed);
    void verify_failure(bool observed);
};
