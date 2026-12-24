find_package(LibArchive REQUIRED)
find_package(ZLIB REQUIRED)
add_executable(xmn_installer_tests installer_test.cpp formats_test.cpp content_test.cpp)
target_link_libraries(xmn_installer_tests PRIVATE xmn_installer LibArchive::LibArchive ZLIB::ZLIB GTest::gtest_main)

gtest_discover_tests(xmn_installer_tests TEST_PREFIX installer. PROPERTIES TIMEOUT 120)
