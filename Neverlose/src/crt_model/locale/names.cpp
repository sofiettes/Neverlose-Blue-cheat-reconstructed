#include "context.hpp"
#include "fc/runtime_math_context_allocation_mode_native.hpp"
#include "names.hpp"
#include "wide_search.hpp"
#include "fc/runtime_math_error_context_composed_source.hpp"

namespace fc::text_detail {
void run_names(U entry, const Call& entered, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
               CandidateNativeConditionState& flags, const Components& components, WidePairTrace* trace,
               UpperWrites* high, ConversionSource conversion, EnvironmentSource environment,
               CollationSource collation, MbtableSource mbtable, BytemapSource bytemap,
               StreamflushSource streamflush) {
    UpperWrites scratch{};
    NameEngine{{{cpu, flags, trace}, fp, components},
               high ? *high : scratch,
               conversion,
               environment,
               collation,
               mbtable,
               bytemap,
               streamflush}
        .invoke(entry, entered);
}

// Keep each address beside its handler. These identifiers select operations
// on the checked virtual state. They are never converted to function pointers.
void NameEngine::invoke(U entry, const Call& call) const {
    enter(call);
    switch (entry) {
        // Wide strings and locale name lookup
        case 0x4204d88d:
            return copy_entry(call);
        case 0x4204d898:
            return copy_counted(call);
        case 0x4204d966:
            return span(call);
        case 0x4202de0b:
            return compare_entry(call);
        case 0x4202de54:
            return compare_locale(call);
        case 0x4202df0c:
            return compare_ascii(call);
        case 0x4202df49:
            return fold(call);
        case 0x4204dc6b:
            return language_region(call);
        case 0x4204dfe5:
            return language_only(call);
        case 0x4204e0fd:
            return default_name(call);
        case 0x4204e274:
            return name_matches(call);
        case 0x4204e2c1:
            return leading_letters(call);
        case 0x4204d9f9:
            return qualify(call);
        case 0x4204dbfe:
            return alias(call);
        case 0x4204e184:
            return code_page_name(call);
        case 0x4203fb6a:
            return information(call);
        case 0x4204d9bf:
            return compare_prefix(call);
        case 0x4204dd04:
            return region_callback(call);
        case 0x4204e03e:
            return language_callback(call);
        case 0x4202df88:
            return bounded_entry(call);
        case 0x4202dfd4:
            return bounded_locale(call);
        case 0x4202e0a7:
            return bounded_ascii(call);
        case 0x4203f97e:
            return enumerate(call);
        case 0x4203fbee:
            return get_default(call);
        case 0x42040069:
            return lookup_enum(call);
        case 0x4204009d:
            return lookup_info(call);
        case 0x420400d1:
            return lookup_default(call);
        case 0x4203fd0a:
            return id_to_name(call);
        case 0x4203fd49:
            return name_to_id(call);
        case 0x4204011f:
            return lookup_id_to_name(call);
        case 0x42040139:
            return lookup_name_to_id(call);
        case 0x4204ec55:
            return id_from_table(call);
        case 0x4204ec81:
            return name_from_table(call);
        case 0x4204ed24:
            return index_by_name(call);
        case 0x42034fb2:
            return bounded_length(call);
        case 0x4203f854:
            return copy_terminated(call);

        // Numeric formatting and parsing
        case 0x4204c0b0:
            return format_entry(call);
        case 0x4204c258:
            return format_checked(call);
        case 0x4204c2ca:
            return format_digits(call);
        case 0x4202ffbe:
            return parse_entry(call);
        case 0x4202cf65:
            return parse_integer(call);
        case 0x42019a2a:
            return check_source(call);
        case 0x42019a45:
            return unread_unit(call);
        case 0x4201b174:
            return range_error(call);
        case 0x42042faa:
            return classify_unit(call);
        case 0x420505c6:
            return classify_external(call);
        case 0x420103d0:
            return number_init(call);
        case 0x42010430:
            return number_finish(call);
        case 0x42010470:
            return number_thread(call);
        case 0x420104d0:
            return number_acquire(call);
        case 0x4203e12d:
            return number_primary(call);
        case 0x4203e15e:
            return number_secondary(call);

        // Case mapping and argument checking
        case 0x42034b0e:
            return lower_default(call);
        case 0x42034b21:
            return lower_locale(call);
        case 0x42034bf5:
            return upper_default(call);
        case 0x42034c08:
            return upper_locale(call);
        case 0x4204c4b4:
            return map_counted(call);
        case 0x4203fcad:
            return map_wide(call);
        case 0x42040105:
            return lookup_map(call);
        case 0x42040193:
            return enumerate_legacy(call);
        case 0x42040203:
            return enumeration_unlock(call);
        case 0x42028cdf:
            return parameter_default(call);
        case 0x42028cef:
            return parameter_terminal(call);
        case 0x42028f2e:
            return parameter_context(call);
        case 0x42028e88:
            return parameter_handler(call);
        case 0x42028f05:
            return parameter_index(call);
        case 0x42010530:
            return parameter_thread(call);

        // Legacy locale identifiers
        case 0x4204e2f5:
            return legacy_qualify(call);
        case 0x4204e4e5:
            return legacy_alias(call);
        case 0x4204e546:
            return legacy_pair(call);
        case 0x4204e5e1:
            return legacy_pair_callback(call);
        case 0x4204e834:
            return legacy_language(call);
        case 0x4204e893:
            return legacy_language_callback(call);
        case 0x4204e968:
            return legacy_country(call);
        case 0x4204e9b3:
            return legacy_country_callback(call);
        case 0x4204ea5a:
            return legacy_code(call);
        case 0x4204eb3b:
            return legacy_primary(call);
        case 0x4204eb60:
            return legacy_default_language(call);
        case 0x4204ebd5:
            return legacy_parse_id(call);
        case 0x4204ec29:
            return legacy_prefix(call);
        case 0x4200fd1d:
            return ctype_table(call);
        case 0x4200fd41:
            return ctype_mask(call);

        // Expansion, category selection and publication
        case 0x4203e27d:
            return expand_name(call);
        case 0x4203e643:
            return append_part(call);
        case 0x4203e684:
            return join_name(call);
        case 0x4203e6f4:
            return split_name(call);
        case 0x4203f23a:
            return part_letters(call);
        case 0x4203f279:
            return part_language(call);
        case 0x4203f2eb:
            return part_region(call);
        case 0x4203f35b:
            return part_mixed(call);
        case 0x4203f419:
            return part_suffix(call);
        case 0x4203f458:
            return split_tag(call);
        case 0x4203f632:
            return expand_page(call);
        case 0x4203f661:
            return cache_begin(call);
        case 0x4203f6ab:
            return cache_end(call);
        case 0x4203f6db:
            return cache_store(call);
        case 0x4203f71f:
            return cache_copy(call);
        case 0x4203fc75:
            return validate_name(call);
        case 0x4203fea3:
            return has_modern(call);
        case 0x4204004f:
            return lookup_modern(call);
        case 0x420400eb:
            return lookup_valid(call);
        case 0x4204636e:
            return append_text(call);
        case 0x4204d79a:
            return append_counted(call);
        case 0x41e02c3c:
            return discard_buffer(call);
        case 0x4203168a:
            return release_buffer(call);
        case 0x42035284:
            return find_delimiter(call);
        case 0x4203e18f:
            return duplicate_identifier(call);
        case 0x4203e831:
            return set_category(call);
        case 0x4203ebf1:
            return join_categories(call);
        case 0x4203ed8c:
            return dispatch_category(call);
        case 0x42040f42:
            return classify_bytes(call);
        case 0x4203e1ef:
            return activate_locale(call);
        case 0x4203e1fa:
            return set_locale(call);
        case 0x4203f07c:
            return reset_public(call);
        case 0x4203f0a3:
            return copy_state(call);
        case 0x4203f0d2:
            return prepare_state(call);
        case 0x4203f13c:
            return publish_state(call);
        case 0x4203f754:
            return reset_locked(call);
        case 0x4203f7b6:
            return reset_unlock(call);
        case 0x4203f7c2:
            return publish_locked(call);
        case 0x4203f803:
            return publish_unlock(call);
        case 0x4203f80f:
            return publication_frame(call);
        case 0x4203f845:
            return publication_clear(call);
        case 0x4203feae:
            return prime_lookups(call);
        case 0x42040083:
            return lookup_four(call);
        case 0x420400b7:
            return lookup_eleven(call);

        // Byte, wide and Unicode conversions
        case 0x4203249e:
            return from_bytes(call);
        case 0x420326a2:
            return from_bytes_checked(call);
        case 0x42033444:
            return narrow_entry(call);
        case 0x4203347c:
            return narrow_set(call);
        case 0x42033517:
            return narrow_publish(call);
        case 0x42033676:
            return narrow_locked(call);
        case 0x420336c5:
            return narrow_unlock(call);
        case 0x42035309:
            return to_bytes(call);
        case 0x420355ee:
            return to_bytes_checked(call);
        case 0x420324db:
            return decode_bytes(call);
        case 0x42035347:
            return encode_bytes(call);
        case 0x4203d982:
            return output_bytes(call);
        case 0x4203d9ee:
            return output_flags(call);
        case 0x42047487:
            return utf8_decode(call);
        case 0x4204758f:
            return utf8_window(call);
        case 0x4204c54e:
            return utf8_encode(call);
        case 0x42050516:
            return unicode_scalar(call);
        case 0x420511c8:
            return unicode_decode(call);
        case 0x42051d7f:
            return unicode_encode(call);
        case 0x42051f3e:
            return unicode_error(call);
        case 0x42051f60:
            return unicode_finish(call);

        // Memory operations
        case 0x4200c9a0:
            return move_bytes(call);
        case 0x4200cf20:
            return fill_bytes(call);
        case 0x4200b31d:
            return compare_bytes(call);

        // Integer formatting and conversion
        case 0x4204c0e3:
            return format64_entry(call);
        case 0x4204c103:
            return format64_checked(call);
        case 0x4204c176:
            return format64_digits(call);
        case 0x41e03110:
            return remainder64(call);
        case 0x41da7e00:
            return quotient64(call);
        case 0x4202ca56:
            return parse_bytes32(call);
        case 0x4202cc9d:
            return parse_bytes64(call);
        case 0x4202c932:
            return parse_s32(call);
        case 0x4202c978:
            return parse_s64(call);
        case 0x4202c9c4:
            return parse_u32(call);
        case 0x4202ca0a:
            return parse_u64(call);
        case 0x42019a0f:
            return byte_source(call);
        case 0x4201a046:
            return unread_byte(call);
        case 0x42023dab:
            return byte_range64(call);
        case 0x41e3c440:
            return multiply64(call);
        case 0x4201b1c1:
            return byte_mask(call);
        case 0x42043013:
            return classify_pair(call);
        case 0x4202c8a0:
            return parse_ws32(call);
        case 0x4202c8e6:
            return parse_wu64(call);
        case 0x4202d573:
            return parse_wide64(call);
        case 0x4202fffd:
            return decimal32(call);
        case 0x4203003c:
            return decimal64(call);

        // Time zones and calendar conversion
        case 0x4204020f:
            return daylight_addr(call);
        case 0x42040215:
            return bias_addr(call);
        case 0x4204021b:
            return offset_addr(call);
        case 0x42040221:
            return zone_bytes(call);
        case 0x42040227:
            return get_daylight(call);
        case 0x42040253:
            return get_bias(call);
        case 0x4204027f:
            return get_offset(call);
        case 0x420402ab:
            return zone_units(call);
        case 0x420405aa:
            return zone_name(call);
        case 0x420405f1:
            return parse_zone(call);
        case 0x4200f9a4:
            return active_page(call);
        case 0x420402b1:
            return zone_defaults(call);
        case 0x42040397:
            return zone_lookup(call);
        case 0x4204040e:
            return system_name(call);
        case 0x42040450:
            return system_zone(call);
        case 0x42040883:
            return choose_zone(call);
        case 0x4200dc01:
            return leap_year(call);
        case 0x42028632:
            return leap_adjustment(call);
        case 0x420408f9:
            return transition(call);
        case 0x42040a3c:
            return daylight_status(call);
        case 0x420402e6:
            return locked_daylight(call);
        case 0x42040331:
            return daylight_unlock(call);
        case 0x4204033a:
            return ensure_zone(call);
        case 0x4204038e:
            return zone_unlock(call);
        case 0x41da7d50:
            return signed_quotient(call);
        case 0x41e3c480:
            return signed_remainder(call);
        case 0x42028509:
            return utc_static(call);
        case 0x4202853b:
            return time_buffer(call);
        case 0x42028579:
            return split_year(call);
        case 0x4202866c:
            return utc_fields(call);
        case 0x42028530:
            return utc_forward(call);
        case 0x42029e50:
            return local_static(call);
        case 0x42029e77:
            return local_forward(call);
        case 0x42029e82:
            return local_fields(call);

        // Environment tables and variables
        case 0x420287c0:
            return wide_table_entry(call);
        case 0x42028870:
            return prepare_wide_table(call);
        case 0x420288fb:
            return release_wide_table(call);
        case 0x42028956:
            return query_wide_table(call);
        case 0x42028a64:
            return build_wide_table(call);
        case 0x42028c05:
            return widen_table(call);
        case 0x42031ad9:
            return wide_value_entry(call);
        case 0x42031b8c:
            return locked_wide_value(call);
        case 0x42031be2:
            return wide_value_unlock(call);
        case 0x42031cbd:
            return lookup_wide_value(call);
        case 0x42031d41:
            return copy_wide_value(call);
        case 0x42049d0f:
            return compare_names(call);
        case 0x42049d7c:
            return compare_names_locale(call);
        case 0x420287b6:
            return byte_table_init_entry(call);
        case 0x420287bb:
            return byte_table_entry(call);
        case 0x42028816:
            return prepare_byte_table(call);
        case 0x420288c5:
            return release_byte_slot(call);
        case 0x420288e0:
            return release_wide_slot(call);
        case 0x4202892a:
            return query_byte_table(call);
        case 0x42028982:
            return build_byte_table(call);
        case 0x42028b82:
            return narrow_table(call);
        case 0x4202c768:
            return compare_byte_prefix(call);
        case 0x4202c7d5:
            return compare_byte_prefix_locale(call);
        case 0x42031ae4:
            return byte_value_entry(call);
        case 0x42031aef:
            return byte_duplicate_entry(call);
        case 0x42031b0d:
            return locked_byte_value(call);
        case 0x42031b83:
            return byte_value_unlock(call);
        case 0x42031beb:
            return locked_byte_duplicate(call);
        case 0x42031c47:
            return byte_duplicate_unlock(call);
        case 0x42031c50:
            return lookup_byte_value(call);
        case 0x42031def:
            return duplicate_byte_value(call);
        case 0x420339bc:
            return copy_byte_string(call);
        case 0x42035162:
            return bounded_byte_length(call);
        case 0x420414b4:
            return initialize_byte_settings(call);
        case 0x420471a0:
            return compare_byte_ascii(call);
        case 0x42049e3c:
            return compare_byte_names(call);
        case 0x42049e65:
            return compare_byte_names_locale(call);
        case 0x42045781:
            return acquire_byte_block(call);
        case 0x42045821:
            return acquire_wide_block(call);
        case 0x4204586f:
            return end_of_block(call);
        case 0x420458a6:
            return update_byte_entry(call);
        case 0x420458b1:
            return update_wide_entry(call);
        case 0x420458bc:
            return update_byte_table(call);
        case 0x42045b1c:
            return update_wide_table(call);
        case 0x42045da7:
            return detach_byte_table(call);
        case 0x42045dc1:
            return find_byte_row(call);
        case 0x42045e16:
            return detach_wide_table(call);
        case 0x42045e30:
            return find_wide_row(call);
        case 0x42045e88:
            return clone_byte_table(call);
        case 0x42045f38:
            return clone_wide_table(call);

        // Byte search, encoding buffers and allocation
        case 0x4200d080:
            return find_byte_unit(call);
        case 0x4200d1b0:
            return find_last_byte_unit(call);
        case 0x4200da11:
            return reject_byte_growth(call);
        case 0x4200da38:
            return reset_byte_buffer(call);
        case 0x4200da4c:
            return encode_request(call);
        case 0x4200db1b:
            return encode_into_buffer(call);
        case 0x4200db3f:
            return encode_buffer(call);
        case 0x420434a2:
            return allocation_size(call);
        case 0x4204411c:
            return resize_and_clear(call);
        case 0x4204b130:
            return resize_storage(call);
        case 0x42025cd3:
            return byte_limit(call);

        // Collation, multibyte settings and character mapping
        case 0x4203f921:
            return compare_api(call);
        case 0x42051610:
            return compare_wide(call);
        case 0x42051675:
            return collate_bytes(call);
        case 0x420516bb:
            return compare_narrow(call);
        case 0x4201b218:
            return mb_copy(call);
        case 0x420414fc:
            return mb_build(call);
        case 0x42041701:
            return mb_select(call);
        case 0x42041772:
            return mb_reset(call);
        case 0x42041875:
            return mb_install(call);
        case 0x420419ca:
            return mb_publish(call);
        case 0x42041a4d:
            return mb_token(call);
        case 0x42041a8b:
            return mb_case(call);
        case 0x42041c30:
            return mb_lock(call);
        case 0x42041c71:
            return mb_unlock(call);
        case 0x42041043:
            return byte_map_entry(call);
        case 0x4204108c:
            return byte_map(call);
        case 0x420348b2:
            return byte_upper_default(call);
        case 0x420348e2:
            return byte_lower_default(call);
        case 0x42034912:
            return byte_lower_locale(call);
        case 0x42034a10:
            return byte_upper_locale(call);

        // Character input and output
        case 0x420352d2:
            return char_string(call);
        case 0x42042ae3:
            return char_output(call);
        case 0x42042b1d:
            return char_encode(call);
        case 0x42042c87:
            return char_input(call);
        case 0x42042cbe:
            return char_input_locale(call);
        case 0x42042cf6:
            return char_decode(call);
        case 0x42047444:
            return char_unit(call);
        case 0x42034e4a:
            return wide_ordinal(call);
        case 0x42034e8a:
            return wide_length(call);

        // Stream access and pushback
        case 0x4200fbc5:
            return stream_lock(call);
        case 0x4200fbd9:
            return stream_unlock(call);
        case 0x420278ba:
            return stream_descriptor(call);
        case 0x42034ce3:
            return pushback(call);
        case 0x42034d4e:
            return pushback_cleanup(call);
        case 0x42034d56:
            return pushback_worker(call);

        // Buffered output and exhaustion
        case 0x4204c4f2:
            return stream_buffer(call);
        case 0x420310a3:
            return stream_byte(call);
        case 0x420310d0:
            return stream_put(call);
        case 0x420311fc:
            return stream_cleanup(call);
        case 0x42042e3e:
            return stream_wide(call);
        case 0x42042f76:
            return stream_unit(call);
        case 0x420498de:
            return flush_byte(call);
        case 0x420498e9:
            return flush_unit(call);
        case 0x420498f4:
            return flush_check(call);
        case 0x42049979:
            return flush_narrow(call);
        case 0x42049a6f:
            return flush_wide(call);
        default:
            throw Reject("outside the selected name entries");
    }
}

void NameEngine::child(U site, U target) const {
    at(site);
    const auto nested = cpu.begin_call(site, 5);
    invoke(target, nested);
}

void NameEngine::bytemap_step(U site, U target) const {
    if (bytemap_source == BytemapSource::Reconstructed)
        return child(site, target);
    runtime(site, target);
}

void NameEngine::mbtable_step(U site, U target) const {
    if (mbtable_source == MbtableSource::Reconstructed)
        return child(site, target);
    runtime(site, target);
}

void NameEngine::collation_step(U site, U target) const {
    if (collation_source == CollationSource::Reconstructed)
        return child(site, target);
    runtime(site, target);
}

void NameEngine::row_child(U site, U target) const {
    if (environment_source == EnvironmentSource::Reconstructed)
        return child(site, target);
    runtime(site, target);
}

void NameEngine::block_child(U site, U target) const {
    if (environment_source == EnvironmentSource::Reconstructed ||
        environment_source == EnvironmentSource::BlocksOnly)
        return child(site, target);
    runtime(site, target);
}

void NameEngine::runtime(U site, U target) const {
    at(site);
    const auto nested = cpu.begin_call(site, 5);
    switch (target) {
        case 0x420498de:
        case 0x420498e9:
            if (streamflush_source == StreamflushSource::Reconstructed)
                return invoke(target, nested);
            return external(nested, target, true);
        case 0x4203db7f:
            if (mbtable_source != MbtableSource::Reconstructed)
                return external(nested, target, true);
            return run_context(target, nested, cpu, fp, flags, components);
        case 0x420417d5:
            return run_locale_ordinary(target, nested, cpu, fp, flags, components);
        case 0x42050bab:
            if (environment_source != EnvironmentSource::Reconstructed)
                return external(nested, target, true);
            return run_wide_pair_ordinary(WidePairEntry::Pair, nested, cpu, fp, flags, components);
        case 0x42026fda:
            return run_wide_pair_ordinary(WidePairEntry::PropagateError, nested, cpu, fp, flags,
                                          components);
        case 0x42025f67:
            return handle_runtime_math_allocation_42025f67_ordinary(nested, cpu, fp, flags, components);
        case 0x4204c914:
            return query_runtime_math_allocation_mode_4204c914_ordinary(nested, cpu, fp, flags);
        case 0x42031ad9:
            if (environment_source == EnvironmentSource::Supplied)
                return external(nested, target, true);
            return invoke(target, nested);
        case 0x4200b31d:
            if (conversion_source != ConversionSource::Reconstructed)
                return external(nested, target, true);
            return invoke(target, nested);
        case 0x4200c9a0:
        case 0x4200cf20:
            if (conversion_source != ConversionSource::Reconstructed &&
                conversion_source != ConversionSource::MemoryOnly)
                return external(nested, target, true);
            return invoke(target, nested);
        case 0x420511c8:
        case 0x42051d7f:
            if (conversion_source == ConversionSource::ConversionOnly ||
                conversion_source == ConversionSource::BackendOnly ||
                conversion_source == ConversionSource::Supplied)
                return external(nested, target, true);
            return invoke(target, nested);
        case 0x4203d982:
        case 0x42047487:
        case 0x4204c54e:
            if (conversion_source == ConversionSource::BackendOnly ||
                conversion_source == ConversionSource::Supplied)
                return external(nested, target, true);
            return invoke(target, nested);
        case 0x420324db:
        case 0x42035347:
            if (conversion_source == ConversionSource::Supplied)
                return external(nested, target, true);
            return invoke(target, nested);
        case 0x4202baae:
            return run_wide_pair_ordinary(WidePairEntry::CodePage, nested, cpu, fp, flags, components);
        case 0x4200d7bb:
            return run_wide_pair_ordinary(WidePairEntry::Locale, nested, cpu, fp, flags, components);
        case 0x4203d872:
            return run_wide_pair_ordinary(WidePairEntry::Heap, nested, cpu, fp, flags, components);
        case 0x4203d8c0:
            return run_wide_pair_ordinary(WidePairEntry::Translate, nested, cpu, fp, flags, components);
        case 0x4203d838:
            return apply_runtime_math_context_storage_release_4203d838_ordinary(nested, cpu, fp, flags,
                                                                                components);
        case 0x4203dc15:
            return resolve_runtime_math_context_4203dc15_ordinary(nested, cpu, fp, flags, components);
        case 0x42026fb4:
            return resolve_runtime_math_error_slot_42026fb4_ordinary(nested, cpu, fp, flags, components);
        case 0x4203dcf2:
            return run_context(target, nested, cpu, fp, flags, components);
        case 0x42040035:
        case 0x4204cc65:
        case 0x4204c91b:
        case 0x4204c998:
        case 0x4204cbe4:
        case 0x420414a1:
        case 0x4203e0d3:
        case 0x4203dac4:
            return run_locale_ordinary(target, nested, cpu, fp, flags, components);
        case 0x42050afc:
            return find_wide_unit_42050afc_ordinary(nested, cpu, fp, flags);
        default:
            return external(nested, target, true);
    }
}

[[noreturn]] void NameEngine::terminal(U site, U trap) const {
    runtime(site, 0x42028d0c);
    at(trap);
    throw LocaleTrap{trap};
}
} // namespace fc::text_detail
