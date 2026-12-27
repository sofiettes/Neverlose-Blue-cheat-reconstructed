void Case::configure_fault() {
    if (!failure)
        return;
    const auto read = [&](U at, U width, const std::string& mode) {
        memory.read_fault = ReadFault{at, width, 1u, mode};
    };
    const auto write = [&](U at, U width, W value, U prefix) {
        memory.write_fault = WriteFault{at, width, 1u, prefix, value};
        checkpoint_write = true;
    };
    const U prefix = data.value("prefix", 0u);
    if (begins("PUSH_BP_PREFIX_"))
        write(bp, 4u, InitialBp, prefix);
    else if (begins("SELECTOR_"))
        read(s + 4u, 4u, data.at("read_shape").get<std::string>());
    else if (begins("KEY0_"))
        read(0x42165300u, 4u, data.at("read_shape").get<std::string>());
    else if (begins("KEY28_"))
        read(0x421653E0u, 4u, data.at("read_shape").get<std::string>());
    else if (begins("PAYLOAD_") && !begins("PAYLOAD_STORE_"))
        read(0x42165304u, 4u, data.at("read_shape").get<std::string>());
    else if (begins("RMW_READ_"))
        read(p + 4u, 4u, data.at("read_shape").get<std::string>());
    else if (begins("RMW_STORE_PREFIX_"))
        write(p + 4u, 4u, 0u, prefix);
    else if (begins("PAYLOAD_STORE_PREFIX_"))
        write(p + 4u, 4u, 0x6A000100u, prefix);
    else if (begins("FORMAL_")) {
        const U displacement = U(std::stoul(std::string(literal.id.substr(7u)), nullptr, 16));
        read(bp + displacement, 4u, "throw");
    } else if (begins("LOCAL_PREFIX_")) {
        const U site = U(std::stoul(std::string(literal.id.substr(13u)), nullptr, 16));
        U displacement{}, value{};
        switch (site) {
            case 0x42027577u:
                displacement = 8u;
                break;
            case 0x4202757Du:
                displacement = 0xCu;
                value = 0x40000000u;
                break;
            case 0x42027583u:
                displacement = 0x10u;
                break;
            case 0x4202758Du:
                displacement = 0x14u;
                value = 0x40080000u;
                break;
            case 0x4202759Bu:
                displacement = 0x18u;
                break;
            case 0x420275A1u:
                displacement = 0;
                value = 6u;
                break;
            case 0x420275A4u:
                displacement = 0x1Cu;
                value = 0x40100000u;
                break;
            default:
                throw AssertionFailure("unrecognized frozen local publication");
        }
        write(p + displacement, 4u, value, 2u);
    } else if (begins("CALL_RETURN_")) {
        const U site = U(std::stoul(std::string(literal.id.substr(12u, 8u)), nullptr, 16));
        U at{};
        switch (site) {
            case 0x42027551u:
                at = s - 0x34u;
                break;
            case 0x42027559u:
                at = s - 0x38u;
                break;
            case 0x420275A7u:
                at = s - 0x38u;
                break;
            case 0x420275B0u:
                at = s - 0x3Cu;
                break;
            case 0x420275BDu:
                at = s - 0x34u;
                break;
            default:
                throw AssertionFailure("unrecognized frozen CALL publication");
        }
        write(at, 4u, site + 5u, prefix);
    } else if (begins("FNSTCW_PREFIX_"))
        write(s - 0x40u, 2u, 0x37Fu, prefix);
    else if (begins("MERGED_CW_PREFIX_"))
        write(s - 0x44u, 2u, 0x37Fu, prefix);
    else if (begins("OWN_READ_"))
        read(backend.own_token, 8u, data.at("read_shape").get<std::string>());
    else if (begins("OWN_ORIGIN_"))
        origins.missing = site_from_id();
}

void Case::on_numeric(const I& i, const CandidateNativeFpReadView& view) {
    if (i.opcode == O::Wait) {
        const U child_bp = short_route ? s - 0x38u : s - 0x3Cu;
        const U current_ecx = is("CAPTURED_ECX_BEFORE_KEY_READ") ? 0xDEADBEEFu : 0x12345678u;
        check(cpu.reg(R::Ebp).read() == child_bp && memory.peek(child_bp - 4u) == current_ecx &&
                  memory.peek(child_bp - 8u) == current_ecx,
              "real child prologue pushes both current ECX DWORDs before WAIT/FNSTCW");
        if (is("WAIT_MISSING_SW"))
            checkpoint(0u, 0u, &view);
    }
    if (i.opcode == O::Fnstcw && is("FNSTCW_MISSING_CW"))
        checkpoint(0u, 0u, &view);
    if (i.opcode == O::Fldcw) {
        const U child_bp = short_route ? s - 0x38u : s - 0x3Cu;
        const U upper = is("CAPTURED_ECX_BEFORE_KEY_READ") ? 0xDEAD0000u : 0x12340000u;
        const U requested = is("FLDCW_BACKEND_THROW") ? 0x27Fu : 0x37Fu;
        check(
            memory.peek(child_bp - 4u) == (upper | 0x37Fu) &&
                memory.peek(child_bp - 8u) == (upper | requested),
            "both exact WORD publications preserve the actual current pushed upperWORD before dispatcher stack reuse");
        if (is("FLDCW_BACKEND_THROW")) {
            check(number(i.captured_operand) == 0x27Fu,
                  "declared throwing request carries independently chosen027F merge");
            checkpoint(*i.origin.memory_token, 2u, &view);
            throw UnsupportedCandidateNativeAbiPath("declared pre-delegation control backend failure");
        }
    }
    if (i.opcode == O::Fld64) {
        if (begins("OWN_BACKEND_") && i.origin.evidence_instruction == site_from_id()) {
            checkpoint(backend.own_token, 8u, &view);
            throw UnsupportedCandidateNativeAbiPath("declared pre-delegation scalar backend failure");
        }
        if (begins("OWN_MISSING_TW_"))
            checkpoint(backend.own_token, 8u, &view);
    }
}
