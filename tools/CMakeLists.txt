find_package(ZLIB REQUIRED)
find_package(nlohmann_json 3.9 REQUIRED)

add_library(xmn_inspect STATIC common/describe.cpp common/export.cpp common/tool.cpp)
target_include_directories(xmn_inspect PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(xmn_inspect PUBLIC xmn_formats nlohmann_json::nlohmann_json PRIVATE ZLIB::ZLIB)

foreach(tool asset-info archive-inspect texture-inspect mesh-inspect animation-inspect audio-inspect level-inspect save-inspect
        config-validate)
    add_executable(xmen-${tool} ${tool}.cpp)
    target_link_libraries(xmen-${tool} PRIVATE xmn_inspect)
    install(TARGETS xmen-${tool} RUNTIME DESTINATION bin)
endforeach()

if(XMN_BUILD_TESTS)
    add_subdirectory(fake-input)
endif()
