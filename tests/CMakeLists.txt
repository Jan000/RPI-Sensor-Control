find_package(GTest REQUIRED)
include(GoogleTest)

add_executable(destillator_tests
  test_max31865.cpp
  test_bmp280.cpp
  test_config.cpp
  test_executor.cpp
  test_rule_engine.cpp
  test_storage.cpp
  test_system.cpp
  test_wifi_supervisor.cpp
)
target_link_libraries(destillator_tests PRIVATE
  destillator_hal destillator_storage destillator_notify destillator_system GTest::gtest_main)
destillator_set_warnings(destillator_tests)
gtest_discover_tests(destillator_tests)
