set(MULTIGAUGE_CORE_TEST_SOURCES
  test_main.cpp
  test_file_system.cpp
  test_handle_pool.cpp
  test_package_cache.cpp
  test_runtime_logging.cpp
  test_recording_manager.cpp
  test_recording_reader.cpp
  test_json.cpp
  test_unit_type.cpp
  test_value.cpp
  test_value_ref.cpp
  test_value_view.cpp
  test_value_embed.cpp
  test_text_layout.cpp
  test_image_decode.cpp
  test_graph_history.cpp
  test_properties.cpp
  test_polymorphic_registry.cpp
  test_colors.cpp
  test_sensors.cpp
  test_settings.cpp
  test_controls.cpp
  test_context.cpp
  test_runtime_values.cpp
  test_runtime_lifecycle.cpp
)

if(MULTIGAUGE_BUILD_EDITOR)
  list(APPEND MULTIGAUGE_CORE_TEST_SOURCES
    test_gauge.cpp
    test_assets.cpp
  )
endif()

add_executable(multigauge_core_tests ${MULTIGAUGE_CORE_TEST_SOURCES})

target_include_directories(multigauge_core_tests PRIVATE
  "${MULTIGAUGE_DOCTEST_INCLUDE_DIR}"
  "${clay_SOURCE_DIR}"
)

target_link_libraries(multigauge_core_tests
  PRIVATE
    multigauge
)

add_test(NAME multigauge_core_tests COMMAND multigauge_core_tests)

# Isolated executable: replacement new/delete must not affect the doctest suite.
if(NOT EMSCRIPTEN)
  add_executable(multigauge_runtime_misuse_tests test_runtime_misuse.cpp)
  target_link_libraries(multigauge_runtime_misuse_tests PRIVATE multigauge)
  add_test(NAME multigauge_runtime_misuse_tests
    COMMAND "${CMAKE_COMMAND}" "-DTEST_EXE=$<TARGET_FILE:multigauge_runtime_misuse_tests>"
      "-DEDITOR=$<BOOL:${MULTIGAUGE_BUILD_EDITOR}>" -P "${CMAKE_CURRENT_SOURCE_DIR}/VerifyRuntimeMisuse.cmake")

  # Emscripten consumers choose their own exception-catching mode. This test
  # injects C++ exceptions and is enforced by the native configurations.
  add_executable(multigauge_allocation_failure_tests test_allocation_failure.cpp)
  target_include_directories(multigauge_allocation_failure_tests PRIVATE "${clay_SOURCE_DIR}")
  target_link_libraries(multigauge_allocation_failure_tests PRIVATE multigauge)
  add_test(NAME multigauge_allocation_failure_tests COMMAND multigauge_allocation_failure_tests)
endif()

add_executable(multigauge_render_allocation_tests test_render_allocation.cpp)
target_link_libraries(multigauge_render_allocation_tests PRIVATE multigauge)
add_test(NAME multigauge_render_allocation_tests COMMAND multigauge_render_allocation_tests)
set_tests_properties(multigauge_render_allocation_tests PROPERTIES SKIP_RETURN_CODE 77)

if(NOT EMSCRIPTEN)
  add_executable(multigauge_json_fault_tests test_json_fault.cpp)
  target_link_libraries(multigauge_json_fault_tests PRIVATE multigauge)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(multigauge_json_fault_tests PRIVATE MG_WRAP_C_ALLOCATIONS=1)
    target_link_options(multigauge_json_fault_tests PRIVATE "LINKER:--wrap=malloc" "LINKER:--wrap=realloc")
  endif()
  add_test(NAME multigauge_json_fault_tests COMMAND multigauge_json_fault_tests)
endif()
