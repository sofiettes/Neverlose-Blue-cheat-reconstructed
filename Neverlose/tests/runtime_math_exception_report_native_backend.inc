struct Origins final : RuntimeMathExceptionReportNativeOrigins {
    mutable std::vector<U> requests;
    std::optional<U> missing;
    std::function<void(U)> on_query;

    CandidateNativeFpInstructionOrigin origin_for_x87_instruction(U pc) const override {
        requests.push_back(pc);
        check(pc == 0x4202755Eu || pc == 0x420275C3u,
              "only the two original own computational origins are queried");
        if (on_query)
            on_query(pc);
        if (missing == pc)
            throw UnsupportedCandidateNativeAbiPath("declared reached own origin unavailable");
        CandidateNativeFpInstructionOrigin out{};
        out.evidence_instruction = 0xBAAD0000u;
        out.memory_token = 0xBAD01004u;
        out.virtual_instruction = pc == 0x4202755Eu ? 0x79000000u : 0x79000020u;
        out.code_selector = std::uint16_t{0x33u};
        out.data_selector = std::uint16_t{0x53u};
        out.x87_opcode = std::uint16_t{0x545u};
        return out;
    }
};

struct Counts {
    U fldcw_native{}, fldcw_requests{}, fld64_native{}, fld64_requests{}, software_wait{},
        software_fnstcw{};
};

Counts total;
NativeFmodX87Fixture native;

struct Backend final : CandidateNativeFpInstructionBackend {
    Memory& memory;
    CandidateNativeAbiState& cpu;
    std::vector<I> requests;
    std::optional<E> returned_delivery_effect;
    U expected_cw = 0x37Fu, own_token{};
    W own_value = 0x4010000000000000ull;
    std::function<void(const I&, const CandidateNativeFpReadView&)> on_prepare;

    explicit Backend(Memory& m, CandidateNativeAbiState& a) : memory(m), cpu(a) {}

    E prepare_instruction(const I& i, const CandidateNativeFpReadView& before) override {
        requests.push_back(i);
        memory.site = i.origin.evidence_instruction;
        check(i.xmm_destination == 0u && i.xmm_source == 0u && i.logical_st_index == 0u &&
                  i.x87_compare_status_profile == CandidateNativeFpX87CompareStatusProfile::IntelSdm093,
              "canonical unused instruction fields");
        if (i.opcode == O::Wait)
            ++total.software_wait;
        else if (i.opcode == O::Fnstcw)
            ++total.software_fnstcw;
        else if (i.opcode == O::Fldcw)
            ++total.fldcw_requests;
        else if (i.opcode == O::Fld64)
            ++total.fld64_requests;
        else
            throw AssertionFailure(
                "only source WAIT/FNSTCW and existing native Fldcw/Fld64 arms are admitted");
        if (on_prepare)
            on_prepare(i, before);
        E e{};
        e.completion = CandidateNativeFpCompletion::Advanced;
        if (i.opcode == O::Wait) {
            check(i.origin.evidence_instruction == 0x4204493Cu && !i.origin.memory_token &&
                      !i.origin.virtual_instruction && !i.origin.code_selector &&
                      !i.origin.data_selector && !i.origin.x87_opcode &&
                      i.operand_kind == CandidateNativeFpOperandKind::None &&
                      i.captured_operand.size == 0u,
                  "actual control WAIT has no memory or fabricated runtime origin");
            const U status = U(number(before.read_field(sw, 0, 2)));
            const U causes = status & 0x3Fu;
            const U pending = causes ? (causes & ~U(number(before.read_field(cw, 0, 2)))) : 0u;
            if (pending) {
                check(status == 0x81u && pending == 1u,
                      "only independently declared pending-WAIT software vector selected");
                e.completion = CandidateNativeFpCompletion::ExceptionDelivered;
                e.write_count = 1;
                e.writes[0] = {sw, 0, bits(0x8081u, 2)};
                e.detected_x87_causes = std::uint16_t{0};
                e.pending_x87_causes_after = std::uint16_t{1};
                CandidateNativeFpDelivery delivery{};
                delivery.native_vector = 16;
                delivery.x87_status = std::uint16_t{0x8081u};
                delivery.unmasked_causes = 1;
                delivery.delivery_origin = i.origin;
                e.delivery = delivery;
                returned_delivery_effect = e;
            }
            return e;
        }
        if (i.opcode == O::Fnstcw) {
            check(i.origin.evidence_instruction == 0x4204493Du &&
                      i.origin.memory_token == cpu.reg(R::Ebp).read() - 4u &&
                      i.operand_kind == CandidateNativeFpOperandKind::None &&
                      i.captured_operand.size == 0u,
                  "actual no-wait control store owns current child SS local");
            check(!i.origin.virtual_instruction && !i.origin.code_selector && !i.origin.data_selector &&
                      !i.origin.x87_opcode,
                  "control store does not fabricate computational origins");
            e.writeback = CandidateNativeFpWriteback::Produced;
            e.result_destination = CandidateNativeFpResultDestination::MemoryOperand;
            e.result = before.read_field(cw, 0, 2);
            return e;
        }
        if (i.opcode == O::Fldcw) {
            check(i.origin.evidence_instruction == 0x42044956u &&
                      i.origin.memory_token == cpu.reg(R::Ebp).read() - 8u &&
                      i.operand_kind == CandidateNativeFpOperandKind::CapturedMemory &&
                      i.captured_operand.size == 2u,
                  "actual fresh control load owns current child SS local");
            check(number(i.captured_operand) == 0x37Fu, "ordinary control merge literal is037F");
            check(number(before.read_field(cw, 0, 2)) == 0x37Fu,
                  "native control arm has qualified canonical beforeCW037F");
        } else {
            check(i.origin.evidence_instruction == 0x4202755Eu ||
                      i.origin.evidence_instruction == 0x420275C3u,
                  "only two own Fld64 source instructions reach native scalar backend");
            check(i.origin.virtual_instruction ==
                          (i.origin.evidence_instruction == 0x4202755Eu ? 0x79000000u : 0x79000020u) &&
                      i.origin.code_selector == 0x33u && i.origin.data_selector == 0x53u &&
                      i.origin.x87_opcode == 0x545u,
                  "exact independently declared computational origins and SS selector");
            check(i.origin.memory_token == own_token && i.origin.memory_token != 0xBAD01004u,
                  "Fld64 uses literal current formal/local/relocated operand token");
            check(i.operand_kind == CandidateNativeFpOperandKind::CapturedMemory &&
                      i.captured_operand.size == 8u && number(i.captured_operand) == own_value,
                  "own Fld64 captures exact current declared result qword");
            check(number(before.read_field(cw, 0, 2)) == expected_cw,
                  "own scalar uses independently declared current phase canonical CW");
            if (!constructed)
                normal_numeric_sites.insert(i.origin.evidence_instruction);
        }
        const U old = native.instructions;
        e = native.prepare_instruction(i, before);
        check(native.instructions == old + 1u && native.last_host_restored,
              "one existing native instruction arm restores complete host FP state");
        if (i.opcode == O::Fldcw)
            ++total.fldcw_native;
        else
            ++total.fld64_native;
        return e;
    }
};
