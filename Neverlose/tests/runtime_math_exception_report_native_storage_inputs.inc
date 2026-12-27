struct ReadFault {
    U address{}, width{}, occurrence = 1u;
    std::string mode;
};

struct WriteFault {
    U address{}, width{}, occurrence = 1u, prefix{};
    std::optional<W> value;
};

struct Event {
    U at, count, site;
    bool write, inspection;
    std::vector<std::uint8_t> data;
};

struct Memory final : CandidateStorageEffects {
    std::map<U, std::uint8_t> cells;
    std::vector<std::uint8_t> buffer;
    std::vector<Event> events;
    bool inspecting = false;
    U site{}, failed_reads{}, failed_writes{}, matching_writes{};
    std::optional<ReadFault> read_fault;
    std::optional<WriteFault> write_fault;
    std::map<std::pair<U, U>, U> read_occurrences, write_occurrences;
    std::function<void(U, U)> before_read, after_capture;
    std::function<void(U, U)> after_write;
    std::function<void(U, U)> failure_checkpoint;

    void checked_read(U at, U count, std::span<const std::uint8_t> supplied, bool phase) {
        if (!inspecting) {
            const U occurrence = ++read_occurrences[{at, count}];
            if (read_fault && read_fault->address == at && read_fault->width == count &&
                read_fault->occurrence == occurrence) {
                if (failure_checkpoint)
                    failure_checkpoint(at, count);
                ++failed_reads;
                if (read_fault->mode == "throw")
                    throw UnsupportedCandidateNativeAbiPath("authored exact current read failure");
                buffer.assign(supplied.begin(), supplied.end());
                if (read_fault->mode == "short3" || read_fault->mode == "short7")
                    buffer.pop_back();
                else
                    buffer.push_back(0xEEu);
                events.push_back({at, count, site, false, false, {supplied.begin(), supplied.end()}});
                return;
            }
        }
        buffer.assign(supplied.begin(), supplied.end());
        events.push_back({at, count, site, false, inspecting, buffer});
        if (!phase && after_capture && !inspecting)
            after_capture(at, count);
    }

    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no unchecked exception-reporter binding");
    }

    std::span<const std::uint8_t> read_bytes(U at, U count) override {
        if (before_read && !inspecting)
            before_read(at, count);
        std::vector<std::uint8_t> captured;
        captured.reserve(count);
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n)) {
                if (failure_checkpoint && !inspecting)
                    failure_checkpoint(at, count);
                throw UnsupportedCandidateNativeAbiPath("missing current byte");
            }
            captured.push_back(cells.at(at + n));
        }
        checked_read(at, count, captured, false);
        return buffer;
    }

    void write_bytes(U at, std::span<const std::uint8_t> value) override {
        events.push_back({at, U(value.size()), site, true, inspecting, {value.begin(), value.end()}});
        W v{};
        for (U n = 0; n < value.size() && n < 8u; ++n)
            v |= W(value[n]) << (8u * n);
        bool fail = false;
        if (!inspecting) {
            ++write_occurrences[{at, U(value.size())}];
            const bool match = write_fault && write_fault->address == at &&
                               write_fault->width == value.size() &&
                               (!write_fault->value || *write_fault->value == v);
            if (match)
                fail = ++matching_writes == write_fault->occurrence;
        }
        if (fail && failure_checkpoint)
            failure_checkpoint(at, U(value.size()));
        for (U n = 0; n < value.size(); ++n) {
            if (fail && n == write_fault->prefix) {
                ++failed_writes;
                throw UnsupportedCandidateNativeAbiPath("authored exact current publication prefix");
            }
            cells[at + n] = value[n];
        }
        if (after_write && !inspecting)
            after_write(at, U(value.size()));
    }

    void put(U at, W v, U count = 4u) {
        const auto b = bits(v, count);
        for (U n = 0; n < count; ++n)
            cells[at + n] = b.bytes[n];
    }

    W peek(U at, U count = 4u) const {
        W v{};
        for (U n = 0; n < count; ++n)
            v |= W(cells.at(at + n)) << (8u * n);
        return v;
    }

    U allocate_41da7b7c(U) override {
        throw UnsupportedCandidateNativeAbiPath("no allocation outcome selected");
    }

    void copy_4200c9a0(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no copy helper outcome selected");
    }

    void dispose_41da7be5(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no disposal outcome selected");
    }

    void dispose_aligned_41da7bf3(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no aligned disposal outcome selected");
    }
};

struct Inspect {
    Memory& memory;
    bool previous;

    explicit Inspect(Memory& m) : memory(m), previous(m.inspecting) { memory.inspecting = true; }

    ~Inspect() { memory.inspecting = previous; }
};

U field_id(K key) {
    return U(key.field) * 8u + key.index;
}

struct Packet {
    CandidateNativeCallPhase identity{};
    std::map<R, U> gp;
    std::map<U, std::uint8_t> stack;
    std::map<U, B> fp;
};

struct Inputs final : CandidateNativeAbiInputs, CandidateNativeFpInputs {
    Memory& memory;
    bool running = false;
    std::map<W, Packet> packets;
    U fs_queries{};

    struct GpRead {
        CandidateNativeCallPhase phase;
        R reg;
        bool inspection;
    };

    struct StackRead {
        CandidateNativeCallPhase phase;
        U at, count;
        bool inspection;
    };

    struct FpRead {
        CandidateNativeCallPhase phase;
        K key;
        U at, count;
        bool entry, inspection;
    };

    std::vector<GpRead> gp_reads;
    std::vector<StackRead> stack_reads;
    std::vector<FpRead> fp_reads;

    explicit Inputs(Memory& m) : memory(m) {}

    Packet& get(CandidateNativeCallPhase p) {
        if (!packets.contains(p.ordinal) || packets.at(p.ordinal).identity != p)
            throw UnsupportedCandidateNativeAbiPath("missing exact issued opaque phase");
        return packets.at(p.ordinal);
    }

    U register_after_call(CandidateNativeCallPhase p, R reg) override {
        if (running)
            gp_reads.push_back({p, reg, memory.inspecting});
        const auto& reply = get(p);
        if (!reply.gp.contains(reg))
            throw UnsupportedCandidateNativeAbiPath("missing declared returned current GP");
        return reply.gp.at(reg);
    }

    std::span<const std::uint8_t> stack_bytes_after_call(CandidateNativeCallPhase p, U at,
                                                         U count) override {
        if (running)
            stack_reads.push_back({p, at, count, memory.inspecting});
        const auto& reply = get(p);
        std::vector<std::uint8_t> captured;
        captured.reserve(count);
        for (U n = 0; n < count; ++n) {
            if (!reply.stack.contains(at + n)) {
                if (memory.failure_checkpoint && !memory.inspecting)
                    memory.failure_checkpoint(at, count);
                throw UnsupportedCandidateNativeAbiPath("missing exact current phase stack byte");
            }
            captured.push_back(reply.stack.at(at + n));
        }
        memory.checked_read(at, count, captured, true);
        return memory.buffer;
    }

    U exception_chain_head_at_entry() override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("no FS0 input");
    }

    U exception_chain_head_after_call(CandidateNativeCallPhase) override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("no returned FS0 input");
    }

    std::span<const std::uint8_t> bytes_at_entry(K key, U at, U count) override {
        if (running)
            fp_reads.push_back({{}, key, at, count, true, memory.inspecting});
        throw UnsupportedCandidateNativeAbiPath("unavailable unrelated or sparse entry FP field");
    }

    std::span<const std::uint8_t> bytes_after_call(CandidateNativeCallPhase p, K key, U at,
                                                   U count) override {
        if (running)
            fp_reads.push_back({p, key, at, count, false, memory.inspecting});
        const auto& reply = get(p);
        const U id = field_id(key);
        if (!reply.fp.contains(id) || at + count > reply.fp.at(id).size)
            throw UnsupportedCandidateNativeAbiPath("missing declared current phase FP bytes");
        const auto& b = reply.fp.at(id);
        return {b.bytes.data() + at, count};
    }
};
