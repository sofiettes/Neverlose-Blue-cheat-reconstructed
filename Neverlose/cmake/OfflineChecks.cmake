# Keep the build dependencies and the CTest selection together. These tests
# use synthetic inputs and do not load an external core or start the runtime.
add_custom_target(fc_offline_checks)

function(fc_register_offline_check suite target)
  add_dependencies(fc_offline_checks "${target}")
  set_property(TEST "${suite}" APPEND PROPERTY LABELS offline)
endfunction()

foreach(component IN LISTS FC_ORDINARY_COMPONENTS)
  if(component MATCHES "^(resolver|antiaim)(_|$)")
    fc_register_offline_check("research.${component}" "fc_${component}_tests")
  endif()
endforeach()

foreach(component IN ITEMS
    antiaim_prepare antiaim_nested_prepare antiaim_veto
    candidate_dispatch candidate_entry_state
    candidate_entry_state_constructor_shared_native
    candidate_history_controller_shared_native candidate_movement_shared_native
    native_power_parent_joins native_power_sample_join
    point_calculator point_construction point_parameter point_policy_adjust
    point_ray_test point_sample_bank point_worker prediction_join shot_pair_selection)
  fc_register_offline_check("research.${component}" "fc_${component}_tests")
endforeach()

fc_register_offline_check(features.straight_throw fc_straight_throw_tests)
fc_register_offline_check(research.text_setting_import fc_text_setting_import_tests)
fc_register_offline_check(research.text_setting_replay fc_text_setting_replay)
fc_register_offline_check(research.text_setting_fields fc_text_setting_fields_tests)
fc_register_offline_check(research.point_worker_leaf_join fc_point_worker_leaf_join_tests)
fc_register_offline_check(research.point_worker_filter_join fc_point_worker_filter_join_tests)
fc_register_offline_check(research.candidate_selection_corridor fc_candidate_selection_corridor_tests)
fc_register_offline_check(foundation.contracts fc_foundation_tests)
if(NOT FC_BUILD_FULL_CORE)
  fc_register_offline_check(research.uniform_random_base fc_uniform_random_base_tests)
endif()
