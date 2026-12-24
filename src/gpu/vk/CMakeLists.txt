# The Vulkan loader is opened at run time; only headers are needed to build.
find_path(XMN_VMA_INCLUDE vk_mem_alloc.h PATH_SUFFIXES vma HINTS ${CMAKE_SOURCE_DIR}/build/deps/include REQUIRED)
pkg_check_modules(SHADERC REQUIRED IMPORTED_TARGET shaderc)

set(sources vk_commands.cpp vk_objects.cpp vk_pipeline.cpp vk_rays.cpp vk_setup.cpp vk_shader.cpp vk_window.cpp vma.cpp)
target_sources(xmn_gpu PRIVATE ${sources})
# Vulkan's structures are meant to be filled in partly; the rest is zero.
set_source_files_properties(${sources} TARGET_DIRECTORY xmn_gpu PROPERTIES COMPILE_OPTIONS -Wno-missing-field-initializers)
target_include_directories(xmn_gpu SYSTEM PRIVATE ${XMN_VMA_INCLUDE})
target_link_libraries(xmn_gpu PRIVATE PkgConfig::SHADERC ${CMAKE_DL_LIBS})
