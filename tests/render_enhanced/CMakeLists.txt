# Hand-made scenes with known answers, on both interfaces; the harness is that of tests/gpu (software drivers unless
# XMN_TEST_HARDWARE=1). XMN_FX_PICTURES=folder saves what the tests drew.
set(sources scene.cpp geometry_test.cpp light_test.cpp grading_test.cpp anti_aliasing_test.cpp pipeline_test.cpp window_test.cpp ../gpu/harness.cpp)
add_executable(xmn_render_enhanced_tests ${sources})
target_include_directories(xmn_render_enhanced_tests PRIVATE ../gpu)
target_link_libraries(xmn_render_enhanced_tests PRIVATE xmn_render GTest::gtest)
set(environment "")
if(DEFINED ENV{LVP_ICD})
    set(environment LVP_ICD=$ENV{LVP_ICD})
endif()
foreach(api Vulkan OpenGL)
    add_test(NAME render_enhanced_${api} COMMAND xmn_render_enhanced_tests --gtest_filter=*/${api})
    set_tests_properties(render_enhanced_${api} PROPERTIES ENVIRONMENT "${environment}" RESOURCE_LOCK gpu TIMEOUT 300)
endforeach()

# Measurement on the graphics card, not run by ctest: scripts/gpu.sh .../enhanced_bench vulkan 2560 1440
add_executable(enhanced_bench enhanced_bench.cpp scene.cpp)
target_link_libraries(enhanced_bench PRIVATE xmn_render_enhanced)

# The part that reads the frames of the game; no GPU.
add_executable(xmn_scene_reader_tests scene_reader_test.cpp ../shader/asm.cpp)
target_link_libraries(xmn_scene_reader_tests PRIVATE xmn_render GTest::gtest_main)
gtest_discover_tests(xmn_scene_reader_tests TEST_PREFIX render_enhanced.)
