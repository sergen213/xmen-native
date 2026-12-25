add_executable(xmn_editor_tests write_test.cpp project_test.cpp app_test.cpp ../render/fake_device.cpp)
target_link_libraries(xmn_editor_tests PRIVATE xmn_editor GTest::gtest_main)
gtest_discover_tests(xmn_editor_tests TEST_PREFIX editor. DISCOVERY_TIMEOUT 60)
