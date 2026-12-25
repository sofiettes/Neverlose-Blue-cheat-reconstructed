#pragma once
#include "locale.hpp"

namespace fc::text_detail {
// Extra writes made by the bounded length code above the checked
// 128-bit XMM fields. Only slots marked in 'written' have new values.
struct UpperWrites {
    std::array<CandidateNativeXmmBits, 8> high{};
    U written{};
    // Direction for string operations. Ordinary callers start with DF clear.
    // An interrupted descending copy can leave this set before CLD.
    bool backward = false;
    bool operator==(const UpperWrites&) const = default;
};
// Supplied conversions are retained only for reproducing prior fixtures.
enum class ConversionSource {
    Reconstructed,
    MemoryOnly,
    UnicodeOnly,
    ConversionOnly,
    BackendOnly,
    Supplied
};
enum class StreamflushSource { Reconstructed, Supplied };
enum class BytemapSource { Reconstructed, Supplied };
enum class MbtableSource { Reconstructed, Supplied };
enum class CollationSource { Reconstructed, Supplied };
enum class EnvironmentSource { Reconstructed, BlocksOnly, TablesOnly, Supplied };

struct NameEngine : LocaleEngine {
    UpperWrites& upper_writes;
    ConversionSource conversion_source;
    EnvironmentSource environment_source;
    CollationSource collation_source;
    MbtableSource mbtable_source;
    BytemapSource bytemap_source;
    StreamflushSource streamflush_source;
    void bytemap_step(U site, U target) const;
    void mbtable_step(U site, U target) const;
    void collation_step(U site, U target) const;
    void invoke(U entry, const Call&) const;
    void child(U site, U target) const;
    void block_child(U site, U target) const;
    void row_child(U site, U target) const;
    void runtime(U site, U target) const;
    [[noreturn]] void terminal(U site, U trap) const;

    U word(R r) const {
        return cpu.reg(r).read_masked(0xffff);
    }

    void part(R r, U value, U bits) const {
        const U mask = (1u << bits) - 1;
        cpu.reg(r).write_masked(mask, value & mask);
    }

    void cmp16(U a, U b) const {
        arithmetic(a & 0xffff, b & 0xffff, (a - b) & 0xffff, false, false, 0x8000);
    }

    void sar1(R r) const {
        const U old = reg(r), result = (old >> 1) | (old & 0x80000000u);
        set(r, result);
        flags.apply({all & ~af, value_flags(result, 0x80000000u) | (old & 1), af});
    }

    bool signed_le() const {
        const U f = flags.read(sf | of | zf);
        return (f & zf) || bool(f & sf) != bool(f & of);
    }

    void bit_test(R r, U bit) const {
        flags.apply({cf, (reg(r) >> bit) & 1, of | sf | af | pf});
    }

    void region_callback(const Call&) const;
    void language_callback(const Call&) const;
    void bounded_entry(const Call&) const;
    void bounded_locale(const Call&) const;
    void bounded_ascii(const Call&) const;
    void enumerate(const Call&) const;
    void get_default(const Call&) const;
    void lookup_enum(const Call&) const;
    void lookup_info(const Call&) const;
    void lookup_default(const Call&) const;
    void id_to_name(const Call&) const;
    void name_to_id(const Call&) const;
    void lookup_id_to_name(const Call&) const;
    void lookup_name_to_id(const Call&) const;
    void id_from_table(const Call&) const;
    void name_from_table(const Call&) const;
    void index_by_name(const Call&) const;
    void bounded_length(const Call&) const;
    void copy_terminated(const Call&) const;
    void format_entry(const Call&) const;
    void format_checked(const Call&) const;
    void format_digits(const Call&) const;
    void parse_entry(const Call&) const;
    void parse_integer(const Call&) const;
    void check_source(const Call&) const;
    void unread_unit(const Call&) const;
    void range_error(const Call&) const;
    void classify_unit(const Call&) const;
    void classify_external(const Call&) const;
    void number_init(const Call&) const;
    void number_finish(const Call&) const;
    void number_thread(const Call&) const;
    void number_acquire(const Call&) const;
    void number_primary(const Call&) const;
    void number_secondary(const Call&) const;
    void lower_default(const Call&) const;
    void lower_locale(const Call&) const;
    void upper_default(const Call&) const;
    void upper_locale(const Call&) const;
    void map_counted(const Call&) const;
    void map_wide(const Call&) const;
    void lookup_map(const Call&) const;
    void enumerate_legacy(const Call&) const;
    void enumeration_unlock(const Call&) const;
    void parameter_default(const Call&) const;
    void parameter_terminal(const Call&) const;
    void parameter_context(const Call&) const;
    void parameter_handler(const Call&) const;
    void parameter_index(const Call&) const;
    void parameter_thread(const Call&) const;
    void legacy_qualify(const Call&) const;
    void legacy_alias(const Call&) const;
    void legacy_pair(const Call&) const;
    void legacy_pair_callback(const Call&) const;
    void legacy_language(const Call&) const;
    void legacy_language_callback(const Call&) const;
    void legacy_country(const Call&) const;
    void legacy_country_callback(const Call&) const;
    void legacy_code(const Call&) const;
    void legacy_primary(const Call&) const;
    void legacy_default_language(const Call&) const;
    void legacy_parse_id(const Call&) const;
    void legacy_prefix(const Call&) const;

    // Snapshot both inputs before the backing provider is entered.
    void compare_unit(R base, U offset, R other, bool memory_left) const {
        const auto address = cpu.reg(base), source = cpu.reg(other);
        const U effective = address.read() + offset, value = source.read_masked(0xffff);
        const U data = load(effective, 2);
        if (memory_left)
            cmp16(data, value);
        else
            cmp16(value, data);
    }

    void ctype_table(const Call&) const;
    void ctype_mask(const Call&) const;
    void expand_name(const Call&) const;
    void append_part(const Call&) const;
    void join_name(const Call&) const;
    void split_name(const Call&) const;
    void part_letters(const Call&) const;
    void part_language(const Call&) const;
    void part_region(const Call&) const;
    void part_mixed(const Call&) const;
    void part_suffix(const Call&) const;
    void split_tag(const Call&) const;
    void expand_page(const Call&) const;
    void cache_begin(const Call&) const;
    void cache_end(const Call&) const;
    void cache_store(const Call&) const;
    void cache_copy(const Call&) const;
    void validate_name(const Call&) const;
    void has_modern(const Call&) const;
    void lookup_modern(const Call&) const;
    void lookup_valid(const Call&) const;
    void append_text(const Call&) const;
    void append_counted(const Call&) const;
    void discard_buffer(const Call&) const;
    void release_buffer(const Call&) const;
    void find_delimiter(const Call&) const;
    void duplicate_identifier(const Call&) const;
    void set_category(const Call&) const;
    void join_categories(const Call&) const;
    void dispatch_category(const Call&) const;
    void classify_bytes(const Call&) const;
    void activate_locale(const Call&) const;
    void set_locale(const Call&) const;
    void reset_public(const Call&) const;
    void copy_state(const Call&) const;
    void prepare_state(const Call&) const;
    void publish_state(const Call&) const;
    void reset_locked(const Call&) const;
    void reset_unlock(const Call&) const;
    void publish_locked(const Call&) const;
    void publish_unlock(const Call&) const;
    void publication_frame(const Call&) const;
    void publication_clear(const Call&) const;
    void prime_lookups(const Call&) const;
    void lookup_four(const Call&) const;
    void lookup_eleven(const Call&) const;
    void from_bytes(const Call&) const;
    void from_bytes_checked(const Call&) const;
    void narrow_entry(const Call&) const;
    void narrow_set(const Call&) const;
    void narrow_publish(const Call&) const;
    void narrow_locked(const Call&) const;
    void narrow_unlock(const Call&) const;
    void to_bytes(const Call&) const;
    void to_bytes_checked(const Call&) const;
    void decode_bytes(const Call&) const;
    void encode_bytes(const Call&) const;
    void output_bytes(const Call&) const;
    void output_flags(const Call&) const;
    void utf8_decode(const Call&) const;
    void utf8_window(const Call&) const;
    void utf8_encode(const Call&) const;
    void unicode_scalar(const Call&) const;
    void unicode_decode(const Call&) const;
    void unicode_encode(const Call&) const;
    void unicode_error(const Call&) const;
    void unicode_finish(const Call&) const;
    void move_bytes(const Call&) const;
    void fill_bytes(const Call&) const;
    void compare_bytes(const Call&) const;
    void format64_entry(const Call&) const;
    void format64_checked(const Call&) const;
    void format64_digits(const Call&) const;
    void remainder64(const Call&) const;
    void quotient64(const Call&) const;
    void parse_bytes32(const Call&) const;
    void parse_bytes64(const Call&) const;
    void parse_s32(const Call&) const;
    void parse_s64(const Call&) const;
    void parse_u32(const Call&) const;
    void parse_u64(const Call&) const;
    void byte_source(const Call&) const;
    void unread_byte(const Call&) const;
    void byte_range64(const Call&) const;
    void multiply64(const Call&) const;
    void byte_mask(const Call&) const;
    void classify_pair(const Call&) const;
    void parse_ws32(const Call&) const;
    void parse_wu64(const Call&) const;
    void parse_wide64(const Call&) const;
    void decimal32(const Call&) const;
    void decimal64(const Call&) const;
    void daylight_addr(const Call&) const;
    void bias_addr(const Call&) const;
    void offset_addr(const Call&) const;
    void zone_bytes(const Call&) const;
    void get_daylight(const Call&) const;
    void get_bias(const Call&) const;
    void get_offset(const Call&) const;
    void zone_units(const Call&) const;
    void zone_name(const Call&) const;
    void parse_zone(const Call&) const;
    void active_page(const Call&) const;
    void zone_defaults(const Call&) const;
    void zone_lookup(const Call&) const;
    void system_name(const Call&) const;
    void system_zone(const Call&) const;
    void choose_zone(const Call&) const;
    void leap_year(const Call&) const;
    void leap_adjustment(const Call&) const;
    void transition(const Call&) const;
    void daylight_status(const Call&) const;
    void locked_daylight(const Call&) const;
    void daylight_unlock(const Call&) const;
    void ensure_zone(const Call&) const;
    void zone_unlock(const Call&) const;
    void signed_quotient(const Call&) const;
    void signed_remainder(const Call&) const;
    void utc_static(const Call&) const;
    void time_buffer(const Call&) const;
    void split_year(const Call&) const;
    void utc_fields(const Call&) const;
    void utc_forward(const Call&) const;
    void local_static(const Call&) const;
    void local_forward(const Call&) const;
    void local_fields(const Call&) const;
    void wide_table_entry(const Call&) const;
    void prepare_wide_table(const Call&) const;
    void release_wide_table(const Call&) const;
    void query_wide_table(const Call&) const;
    void build_wide_table(const Call&) const;
    void widen_table(const Call&) const;
    void wide_value_entry(const Call&) const;
    void locked_wide_value(const Call&) const;
    void wide_value_unlock(const Call&) const;
    void lookup_wide_value(const Call&) const;
    void copy_wide_value(const Call&) const;
    void compare_names(const Call&) const;
    void compare_names_locale(const Call&) const;
    void byte_table_init_entry(const Call&) const;
    void byte_table_entry(const Call&) const;
    void prepare_byte_table(const Call&) const;
    void release_byte_slot(const Call&) const;
    void release_wide_slot(const Call&) const;
    void query_byte_table(const Call&) const;
    void build_byte_table(const Call&) const;
    void narrow_table(const Call&) const;
    void compare_byte_prefix(const Call&) const;
    void compare_byte_prefix_locale(const Call&) const;
    void byte_value_entry(const Call&) const;
    void byte_duplicate_entry(const Call&) const;
    void locked_byte_value(const Call&) const;
    void byte_value_unlock(const Call&) const;
    void locked_byte_duplicate(const Call&) const;
    void byte_duplicate_unlock(const Call&) const;
    void lookup_byte_value(const Call&) const;
    void duplicate_byte_value(const Call&) const;
    void copy_byte_string(const Call&) const;
    void bounded_byte_length(const Call&) const;
    void initialize_byte_settings(const Call&) const;
    void compare_byte_ascii(const Call&) const;
    void compare_byte_names(const Call&) const;
    void compare_byte_names_locale(const Call&) const;
    void acquire_byte_block(const Call&) const;
    void acquire_wide_block(const Call&) const;
    void end_of_block(const Call&) const;
    void update_byte_entry(const Call&) const;
    void update_wide_entry(const Call&) const;
    void update_byte_table(const Call&) const;
    void update_wide_table(const Call&) const;
    void detach_byte_table(const Call&) const;
    void find_byte_row(const Call&) const;
    void detach_wide_table(const Call&) const;
    void find_wide_row(const Call&) const;
    void clone_byte_table(const Call&) const;
    void clone_wide_table(const Call&) const;
    void find_byte_unit(const Call&) const;
    void find_last_byte_unit(const Call&) const;
    void reject_byte_growth(const Call&) const;
    void reset_byte_buffer(const Call&) const;
    void encode_request(const Call&) const;
    void encode_into_buffer(const Call&) const;
    void encode_buffer(const Call&) const;
    void allocation_size(const Call&) const;
    void resize_and_clear(const Call&) const;
    void resize_storage(const Call&) const;
    void byte_limit(const Call&) const;
    void compare_api(const Call&) const;
    void compare_wide(const Call&) const;
    void collate_bytes(const Call&) const;
    void compare_narrow(const Call&) const;
    void mb_copy(const Call&) const;
    void mb_build(const Call&) const;
    void mb_select(const Call&) const;
    void mb_reset(const Call&) const;
    void mb_install(const Call&) const;
    void mb_publish(const Call&) const;
    void mb_token(const Call&) const;
    void mb_case(const Call&) const;
    void mb_lock(const Call&) const;
    void mb_unlock(const Call&) const;
    void byte_map_entry(const Call&) const;
    void byte_map(const Call&) const;
    void byte_upper_default(const Call&) const;
    void byte_lower_default(const Call&) const;
    void byte_lower_locale(const Call&) const;
    void byte_upper_locale(const Call&) const;
    void char_string(const Call&) const;
    void char_output(const Call&) const;
    void char_encode(const Call&) const;
    void char_input(const Call&) const;
    void char_input_locale(const Call&) const;
    void char_decode(const Call&) const;
    void char_unit(const Call&) const;
    void wide_ordinal(const Call&) const;
    void wide_length(const Call&) const;
    void stream_lock(const Call&) const;
    void stream_unlock(const Call&) const;
    void stream_descriptor(const Call&) const;
    void pushback(const Call&) const;
    void pushback_cleanup(const Call&) const;
    void pushback_worker(const Call&) const;
    void stream_buffer(const Call&) const;
    void stream_byte(const Call&) const;
    void stream_put(const Call&) const;
    void stream_cleanup(const Call&) const;
    void stream_wide(const Call&) const;
    void stream_unit(const Call&) const;
    void flush_byte(const Call&) const;
    void flush_unit(const Call&) const;
    void flush_check(const Call&) const;
    void flush_narrow(const Call&) const;
    void flush_wide(const Call&) const;
    void copy_entry(const Call&) const;
    void copy_counted(const Call&) const;
    void span(const Call&) const;
    void compare_entry(const Call&) const;
    void compare_locale(const Call&) const;
    void compare_ascii(const Call&) const;
    void fold(const Call&) const;
    void language_region(const Call&) const;
    void language_only(const Call&) const;
    void default_name(const Call&) const;
    void name_matches(const Call&) const;
    void leading_letters(const Call&) const;
    void qualify(const Call&) const;
    void alias(const Call&) const;
    void code_page_name(const Call&) const;
    void information(const Call&) const;
    void compare_prefix(const Call&) const;
};

void run_names(U entry, const Call&, CandidateNativeAbiState&, CandidateNativeFpState&,
               CandidateNativeConditionState&, const Components&, WidePairTrace* trace = nullptr,
               UpperWrites* high = nullptr,
               ConversionSource conversion = ConversionSource::Reconstructed,
               EnvironmentSource environment = EnvironmentSource::Reconstructed,
               CollationSource collation = CollationSource::Reconstructed,
               MbtableSource mbtable = MbtableSource::Reconstructed,
               BytemapSource bytemap = BytemapSource::Reconstructed,
               StreamflushSource streamflush = StreamflushSource::Reconstructed);
} // namespace fc::text_detail
