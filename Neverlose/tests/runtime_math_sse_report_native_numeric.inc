const sse_lit::NumericSite& numeric_site(U pc) {
    const auto it = std::find_if(sse_lit::NumericSites.begin(), sse_lit::NumericSites.end(),
                                 [&](const auto& x) { return x.pc == pc; });
    if (it == sse_lit::NumericSites.end())
        throw std::runtime_error("unexpected own numeric origin");
    return *it;
}

struct Origins final : RuntimeMathSseReportNativeOrigins {
    mutable std::vector<U> requests;
    std::optional<U> missing;

    CandidateNativeFpInstructionOrigin origin_for_x87_instruction(U pc) const override {
        requests.push_back(pc);
        const auto& n = numeric_site(pc);
        if (missing == pc)
            throw UnsupportedCandidateNativeAbiPath("declared reached origin failure");
        const U index = U(&n - sse_lit::NumericSites.data());
        CandidateNativeFpInstructionOrigin o{};
        o.evidence_instruction = 0xBAD01000u;
        o.virtual_instruction = 0x7C000000u + index * 0x20u;
        o.code_selector = std::uint16_t{0x33u};
        o.x87_opcode = n.fop;
        if (n.domain != sse_lit::Domain::None) {
            o.memory_token = 0xBAD01004u;
            o.data_selector = std::uint16_t(n.domain == sse_lit::Domain::SS ? 0x53u : 0x2Bu);
        }
        return o;
    }
};

struct Pool {
    NativeFmodX87Fixture memory;
    std::unique_ptr<NativePowX87Fixture> constant;
    U constructors{}, admissions{};
    std::size_t fld64{}, fstp64{}, fld1{};

    std::size_t own_arms() const {
        return std::size_t(memory.instructions) + (constant ? constant->instructions : 0u);
    }

    NativePowX87Fixture& constant_backend() {
        if (!constant) {
            auto selected = std::make_unique<NativePowX87Fixture>();
            check(selected->profile.admission_instructions == 40u &&
                      selected->profile.admission_host_restored,
                  "lazy existingPow constructor40 admissions restore host state");
            ++constructors;
            admissions += selected->profile.admission_instructions;
            constant = std::move(selected);
        }
        return *constant;
    }
};

Pool pool;

struct Numeric final : CandidateNativeFpInstructionBackend {
    Memory& memory;
    std::vector<I> requests;
    U expected_cw = 0x37Fu;
    std::function<void(const I&, const CandidateNativeFpReadView&)> observe;

    explicit Numeric(Memory& m) : memory(m) {}

    E prepare_instruction(const I& i, const CandidateNativeFpReadView& before) override {
        requests.push_back(i);
        memory.site = i.origin.evidence_instruction;
        if (!constructed)
            normal_numeric_sites.insert(i.origin.evidence_instruction);
        const auto& literal = numeric_site(i.origin.evidence_instruction);
        const U index = U(&literal - sse_lit::NumericSites.data());
        const O expected = literal.op == sse_lit::Op::Fld1    ? O::Fld1
                           : literal.op == sse_lit::Op::Fld64 ? O::Fld64
                                                              : O::Fstp64;
        check(i.opcode == expected && i.origin.virtual_instruction == 0x7C000000u + index * 0x20u &&
                  i.origin.code_selector == 0x33u && i.origin.x87_opcode == literal.fop,
              "exact reached opcode and declared independent code origins");
        check(i.xmm_destination == 0u && i.xmm_source == 0u && i.logical_st_index == 0u &&
                  i.x87_compare_status_profile == CandidateNativeFpX87CompareStatusProfile::IntelSdm093,
              "canonical unused fields and ordinary instruction profile only");
        if (i.opcode == O::Fld64)
            check(i.operand_kind == CandidateNativeFpOperandKind::CapturedMemory &&
                      i.captured_operand.size == 8u,
                  "Fld64 consumes exact captured qword bytes");
        if (i.opcode == O::Fstp64)
            check(i.operand_kind == CandidateNativeFpOperandKind::None && i.captured_operand.size == 0u,
                  "Fstp64 consumes current FP top without invented memory input");
        if (i.opcode == O::Fld1)
            check(!i.origin.memory_token && !i.origin.data_selector &&
                      i.operand_kind == CandidateNativeFpOperandKind::None &&
                      i.captured_operand.size == 0,
                  "Fld1 has no memory input or data-origin publication");
        else
            check(
                i.origin.memory_token &&
                    i.origin.data_selector == (literal.domain == sse_lit::Domain::SS ? 0x53u : 0x2Bu),
                "memory numeric request owns captured current token and correct virtualSS/DS selector");
        if (observe)
            observe(i, before);
        E e{};
        if (i.opcode == O::Fld1) {
            auto& backend = pool.constant_backend();
            const U old = backend.instructions;
            e = backend.prepare_instruction(i, before);
            check(backend.instructions == old + 1u && backend.last_host_restored,
                  "one existingFld1 arm restores complete host state");
            ++pool.fld1;
        } else {
            check(number(before.read_field(cw, 0, 2)) == expected_cw,
                  "memory scalar operation uses its explicitly declared current phase CW");
            const U old = pool.memory.instructions;
            e = pool.memory.prepare_instruction(i, before);
            check(pool.memory.instructions == old + 1u && pool.memory.last_host_restored,
                  "one qualifiedFld64/Fstp64 arm restores host state");
            if (i.opcode == O::Fld64)
                ++pool.fld64;
            else
                ++pool.fstp64;
        }
        return e;
    }
};
