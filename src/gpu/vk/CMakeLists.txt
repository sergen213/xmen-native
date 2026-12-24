# The Vulkan loader is opened at run time; only headers are needed to build.
find_package(VulkanHeaders CONFIG QUIET)
find_path(XMN_VMA_INCLUDE vk_mem_alloc.h HINTS ${CMAKE_SOURCE_DIR}/build/deps/include REQUIRED)
pkg_check_modules(SHADERC REQUIRED IMPORTED_TARGET shaderc)

target_sources(xmn_gpu PRIVATE
    vk_commands.cpp
    vk_objects.cpp
    vk_pipeline.cpp
    vk_rays.cpp
    vk_setup.cpp
    vk_shader.cpp
    vk_window.cpp
    vma.cpp)
if(TARGET Vulkan::Headers)
    target_link_libraries(xmn_gpu PRIVATE Vulkan::Headers)
endif()
target_include_directories(xmn_gpu SYSTEM PRIVATE ${XMN_VMA_INCLUDE})
target_link_libraries(xmn_gpu PRIVATE PkgConfig::SHADERC ${CMAKE_DL_LIBS})
