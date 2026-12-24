# Without a GPU: rules of the pass builder, threads, interpolation. fake_device.cpp takes the place of both backends.
add_compile_options(-Wno-missing-field-initializers) # commands are written with the fields they use
add_library(xmn_render_frames STATIC frames.cpp)
target_link_libraries(xmn_render_frames PUBLIC xmn_render)
add_library(xmn_render_fake STATIC fake_device.cpp)
target_link_libraries(xmn_render_fake PUBLIC xmn_render_frames)

add_executable(xmn_render_tests $<TARGET_OBJECTS:xmn_render_fake> test_executor.cpp test_interpolate.cpp test_renderer.cpp)
target_link_libraries(xmn_render_tests PRIVATE xmn_render_frames GTest::gtest_main)
gtest_discover_tests(xmn_render_tests TEST_PREFIX render. PROPERTIES TIMEOUT 120)

# Pictures from the real backends with software drivers; LVP_ICD names a lavapipe outside the system folders.
add_executable(xmn_render_picture_tests test_pictures.cpp)
target_link_libraries(xmn_render_picture_tests PRIVATE xmn_render_frames GTest::gtest)
foreach(api Vulkan OpenGL)
    add_test(NAME render_pictures_${api} COMMAND xmn_render_picture_tests --gtest_filter=*/${api})
    set_tests_properties(render_pictures_${api} PROPERTIES RESOURCE_LOCK gpu TIMEOUT 300)
    if(DEFINED ENV{LVP_ICD})
        set_tests_properties(render_pictures_${api} PROPERTIES ENVIRONMENT LVP_ICD=$ENV{LVP_ICD})
    endif()
endforeach()

add_executable(xmn_render_bench bench.cpp $<TARGET_OBJECTS:xmn_render_fake>)
target_link_libraries(xmn_render_bench PRIVATE xmn_render_frames)
