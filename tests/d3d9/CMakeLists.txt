add_executable(test_d3d9 guest_d3d.cpp object_test.cpp resource_test.cpp draw_test.cpp state_test.cpp)
target_link_libraries(test_d3d9 PRIVATE xmn_d3d9 GTest::gtest_main)
gtest_discover_tests(test_d3d9)

# The same calls drawn by the renderer on llvmpipe and compared as pixels.
if(TARGET xmn_render)
    add_executable(test_d3d9_pixels guest_d3d.cpp pixel_test.cpp)
    target_link_libraries(test_d3d9_pixels PRIVATE xmn_d3d9 xmn_render GTest::gtest)
    gtest_discover_tests(test_d3d9_pixels PROPERTIES RESOURCE_LOCK gpu TIMEOUT 120)
endif()
