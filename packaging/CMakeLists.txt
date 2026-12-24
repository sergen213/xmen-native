# Install rules for the desktop files; the programs have theirs beside their sources.
#   cmake --install build/linux-release --prefix ~/.local
#   cpack --config build/linux-release/CPackConfig.cmake      portable archive, uses the libraries of the system
include(GNUInstallDirs)
install(FILES xmen-native.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES io.github.sergen213.XmenNative.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES icon/xmen-native.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/xmen-native)
install(DIRECTORY licences/compiled-in DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/xmen-native)

set(CPACK_GENERATOR TXZ)
set(CPACK_PACKAGE_FILE_NAME xmen-native-linux-x86_64-${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY ${PROJECT_DESCRIPTION})
set(CPACK_PACKAGE_CHECKSUM SHA256)
set(CPACK_STRIP_FILES ON)
set(CPACK_VERBATIM_VARIABLES ON)
include(CPack)

if(XMN_BUILD_TESTS)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        foreach(name content_gate collect_sources repository_check scripts)
            add_test(NAME packaging_${name} COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${name}.py)
        endforeach()
    endif()
endif()
