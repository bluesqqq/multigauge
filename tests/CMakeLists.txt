set(MULTIGAUGE_CORE_TEST_SOURCES
  test_main.cpp
  test_file_system.cpp
  test_recording_manager.cpp
  test_json.cpp
  test_unit_type.cpp
  test_value.cpp
  test_value_ref.cpp
  test_value_view.cpp
  test_value_embed.cpp
  test_properties.cpp
  test_polymorphic_registry.cpp
  test_colors.cpp
  test_sensors.cpp
  test_settings.cpp
  test_controls.cpp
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
)

target_link_libraries(multigauge_core_tests
  PRIVATE
    multigauge
)

add_test(NAME multigauge_core_tests COMMAND multigauge_core_tests)

# Isolated executable: replacement new/delete must not affect the doctest suite.
add_executable(multigauge_json_allocation_tests test_json_allocation.cpp)
target_link_libraries(multigauge_json_allocation_tests PRIVATE multigauge)
add_test(NAME multigauge_json_allocation_tests COMMAND multigauge_json_allocation_tests)
