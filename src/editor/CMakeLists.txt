# The editor needs these modules; while one is missing the rest of the project still builds.
set(needed core formats installer shader gpu audio)
set(absent ${needed})
foreach(module IN LISTS needed)
    if(TARGET xmn_${module})
        list(REMOVE_ITEM absent ${module})
    endif()
endforeach()
if(absent OR NOT TARGET xmn_imgui)
    message(WARNING "xmen-editor is not built, because these modules are not: ${absent} (and render, for Dear ImGui)")
    return()
endif()

# xmn_inspect comes from tools/: it names, describes and exports the game's files.
add_library(xmn_editor STATIC
    add_model.cpp app.cpp cli.cpp dump_tab.cpp game_test.cpp level.cpp level_tab.cpp library.cpp model_import.cpp model_tab.cpp picture.cpp
    picture_tab.cpp project.cpp renderer.cpp shader_text.cpp sound_tab.cpp text_tabs.cpp viewport.cpp views.cpp widgets.cpp window.cpp write.cpp)
target_link_libraries(xmn_editor PUBLIC xmn_inspect xmn_formats xmn_core xmn_shader xmn_gpu xmn_audio xmn_imgui nlohmann_json::nlohmann_json SDL3::SDL3 Threads::Threads
    PRIVATE xmn_installer ZLIB::ZLIB)

add_executable(xmen-editor main.cpp)
target_link_libraries(xmen-editor PRIVATE xmn_editor)
install(TARGETS xmen-editor RUNTIME DESTINATION bin)
include(GNUInstallDirs)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/xmen-editor.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/io.github.sergen213.XmenNative.Editor.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
