struct Event {
    U at, count, site;
    bool write;
    std::vector<std::uint8_t> data;
};

struct Memory final : CandidateStorageEffects {
    std::map<U, std::uint8_t> cells;
    std::vector<std::uint8_t> buffer;
    std::vector<Event> events;
    U site{}, prefix{}, failed_writes{};
    std::optional<U> short_address, failed_address;
    std::optional<W> failed_value;
    U failed_width{};
    std::function<void(U, U)> on_read, after_write;
    std::function<void(U, U)> after_capture;

    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no unchecked SSE reporter binding");
    }

    std::span<const std::uint8_t> read_bytes(U at, U count) override {
        if (on_read)
            on_read(at, count);
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing current byte");
            buffer.push_back(cells.at(at + n));
        }
        if (after_capture)
            after_capture(at, count);
        events.push_back({at, count, site, false, buffer});
        if (short_address == at && !buffer.empty())
            buffer.pop_back();
        return buffer;
    }

    void write_bytes(U at, std::span<const std::uint8_t> value) override {
        events.push_back({at, U(value.size()), site, true, {value.begin(), value.end()}});
        W v{};
        for (U n = 0; n < value.size() && n < 8u; ++n)
            v |= W(value[n]) << (8u * n);
        const bool fail = failed_address == at && failed_width == value.size() &&
                          (!failed_value || *failed_value == v);
        for (U n = 0; n < value.size(); ++n) {
            if (fail && n == prefix) {
                ++failed_writes;
                throw UnsupportedCandidateNativeAbiPath("declared checked publication prefix");
            }
            cells[at + n] = value[n];
        }
        if (after_write)
            after_write(at, U(value.size()));
    }

    void put(U at, W value, U count = 4) {
        auto b = bits(value, count);
        for (U n = 0; n < count; ++n)
            cells[at + n] = b.bytes[n];
    }

    W peek(U at, U count = 4) const {
        W v = 0;
        for (U n = 0; n < count; ++n)
            v |= W(cells.at(at + n)) << (8u * n);
        return v;
    }

    U allocate_41da7b7c(U) override { throw UnsupportedCandidateNativeAbiPath("no allocator outcome"); }

    void copy_4200c9a0(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no copy helper outcome");
    }

    void dispose_41da7be5(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no disposal outcome");
    }

    void dispose_aligned_41da7bf3(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no aligned disposal outcome");
    }
};

U key_id(K key) {
    return U(key.field) * 8u + key.index;
}

struct Packet {
    CandidateNativeCallPhase identity{};
    std::map<R, U> gp;
    std::map<U, std::uint8_t> stack;
    std::map<U, B> fp;
};

struct Inputs final : CandidateNativeAbiInputs, CandidateNativeFpInputs {
    bool running = false;
    std::map<W, Packet> packets;
    std::vector<std::uint8_t> buffer;
    U fs_queries{}, entry_fp_queries{};

    struct GpRead {
        CandidateNativeCallPhase phase;
        R reg;
    };

    struct StackRead {
        CandidateNativeCallPhase phase;
        U at, count;
    };

    struct FpRead {
        CandidateNativeCallPhase phase;
        K key;
        U at, count;
    };

    std::vector<GpRead> gp_reads;
    std::vector<StackRead> stack_reads;
    std::vector<FpRead> fp_reads;
    std::vector<K> entry_reads;
    std::function<void(U, U)> on_stack_read;

    Packet& get(CandidateNativeCallPhase phase) {
        if (!packets.contains(phase.ordinal) || packets.at(phase.ordinal).identity != phase)
            throw UnsupportedCandidateNativeAbiPath("missing exact actual call phase");
        return packets.at(phase.ordinal);
    }

    U register_after_call(CandidateNativeCallPhase phase, R reg) override {
        if (running)
            gp_reads.push_back({phase, reg});
        const auto& p = get(phase);
        if (!p.gp.contains(reg))
            throw UnsupportedCandidateNativeAbiPath("missing declared returned GP word");
        return p.gp.at(reg);
    }

    std::span<const std::uint8_t> stack_bytes_after_call(CandidateNativeCallPhase phase, U at,
                                                         U count) override {
        if (running)
            stack_reads.push_back({phase, at, count});
        if (on_stack_read)
            on_stack_read(at, count);
        const auto& p = get(phase);
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!p.stack.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing declared current stack byte");
            buffer.push_back(p.stack.at(at + n));
        }
        return buffer;
    }

    U exception_chain_head_at_entry() override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("no FS input");
    }

    U exception_chain_head_after_call(CandidateNativeCallPhase) override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("no returned FS input");
    }

    std::span<const std::uint8_t> bytes_at_entry(K key, U, U) override {
        if (running) {
            ++entry_fp_queries;
            entry_reads.push_back(key);
        }
        throw UnsupportedCandidateNativeAbiPath("unavailable unrelated or sparse entry FP field");
    }

    std::span<const std::uint8_t> bytes_after_call(CandidateNativeCallPhase phase, K key, U at,
                                                   U count) override {
        if (running)
            fp_reads.push_back({phase, key, at, count});
        const auto& p = get(phase);
        const U id = key_id(key);
        if (!p.fp.contains(id) || at + count > p.fp.at(id).size)
            throw UnsupportedCandidateNativeAbiPath("missing declared current FP field");
        const auto& b = p.fp.at(id);
        return {b.bytes.data() + at, count};
    }
};
