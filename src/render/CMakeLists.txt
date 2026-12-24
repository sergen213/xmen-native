# Dear ImGui, unchanged; only the developer overlay uses it. imgui_demo.cpp is left out.
set(imgui ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/imgui)
add_library(xmn_imgui STATIC ${imgui}/imgui.cpp ${imgui}/imgui_draw.cpp ${imgui}/imgui_tables.cpp ${imgui}/imgui_widgets.cpp)
target_include_directories(xmn_imgui SYSTEM PUBLIC ${imgui})
target_compile_definitions(xmn_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_DISABLE_DEMO_WINDOWS)
target_compile_options(xmn_imgui PRIVATE -w)

add_subdirectory(enhanced)
add_library(xmn_render STATIC renderer.cpp enhance.cpp scene.cpp ray_scene.cpp executor.cpp pipelines.cpp present.cpp interpolate.cpp picture.cpp dump.cpp overlay.cpp)
target_link_libraries(xmn_render PUBLIC xmn_gpu xmn_shader xmn_core SDL3::SDL3 Threads::Threads xmn_render_enhanced PRIVATE xmn_imgui)

option(XMN_TRACY "Zones for the Tracy profiler (needs an installed Tracy client)" OFF)
if(XMN_TRACY)
    find_package(Tracy REQUIRED CONFIG)
    target_link_libraries(xmn_render PUBLIC Tracy::TracyClient)
    target_compile_definitions(xmn_render PRIVATE XMN_TRACY)
endif()
