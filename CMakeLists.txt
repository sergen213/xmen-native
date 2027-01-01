cmake_minimum_required(VERSION 3.30)
project(xmen_native VERSION 0.2.0
    DESCRIPTION "Native Linux host for X-Men: The Official Game (bring your own copy)"
    HOMEPAGE_URL "https://github.com/sergen213/xmen-native"
    LANGUAGES C CXX ASM)

if(NOT (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64"))
    message(FATAL_ERROR "xmen-native runs the original 32-bit program on the processor itself and therefore needs Linux on x86-64")
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Debug, Release or RelWithDebInfo" FORCE)
endif()
if((CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 14)
    OR (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 18))
    message(FATAL_ERROR "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} is too old for the C++26 code here. "
        "Use GCC 14 or Clang 18 or newer, for example with CC=gcc-14 CXX=g++-14")
endif()

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF) # no modules here, and Ninja 1.13.2 can abort while scanning
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# The guest image is mapped at its fixed base 0x400000, so the host must never live there.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
include(CheckPIESupported)
check_pie_supported()

# In the order of their dependencies. Each src/<module> is a static library xmn_<module>; tests/<module> belongs to it.
set(all_modules core formats saves installer runtime image port lua physics bodies havok zge sidecar sounds movement world heroes effects menus films shader gpu render audio win32 d3d9 game app launcher editor)
set(XMN_MODULES "" CACHE STRING "Modules to build, for work on a part of the project; empty: all")
option(XMN_BUILD_TESTS "Build automated tests" ON)
option(XMN_BUILD_LAUNCHER "Build the Qt 6 launcher" ON)
option(XMN_WERROR "Treat warnings as errors" OFF)

set(modules ${XMN_MODULES})
if(NOT modules)
    set(modules ${all_modules})
endif()
foreach(module IN LISTS modules)
    if(NOT module IN_LIST all_modules)
        message(FATAL_ERROR "XMN_MODULES: there is no module '${module}'. Known: ${all_modules}")
    endif()
endforeach()
if(NOT XMN_BUILD_LAUNCHER)
    list(REMOVE_ITEM modules launcher)
endif()

# GCC 14 stops with an internal error in this pass (change_address_1) at calls into 32-bit code; GCC 16 does not. It is an optimisation only.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 15)
    add_compile_options(-fno-peephole2)
endif()
add_compile_options(-Wall -Wextra)
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    # The tables of known files and of shader texts take Clang more steps at compile time than it allows by default.
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fconstexpr-steps=100000000>)
endif()
if(XMN_WERROR)
    add_compile_options(-Werror)
endif()
include_directories(${CMAKE_SOURCE_DIR}/src ${CMAKE_BINARY_DIR}/generated)

set(version_command ${CMAKE_COMMAND} -D SOURCE_DIR=${CMAKE_SOURCE_DIR} -D OUTPUT=${CMAKE_BINARY_DIR}/generated/version.h
    -D PROJECT_VERSION=${PROJECT_VERSION} -D CMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE} -D CMAKE_CXX_COMPILER_ID=${CMAKE_CXX_COMPILER_ID}
    -D CMAKE_CXX_COMPILER_VERSION=${CMAKE_CXX_COMPILER_VERSION} -P ${CMAKE_SOURCE_DIR}/cmake/version.cmake)
execute_process(COMMAND ${version_command} COMMAND_ERROR_IS_FATAL ANY)
add_custom_target(xmn_version COMMAND ${version_command} BYPRODUCTS ${CMAKE_BINARY_DIR}/generated/version.h VERBATIM)

include(cmake/dependencies.cmake)
if(XMN_BUILD_TESTS)
    enable_testing()
endif()

foreach(module IN LISTS all_modules)
    if(module IN_LIST modules AND EXISTS ${CMAKE_SOURCE_DIR}/src/${module}/CMakeLists.txt)
        add_subdirectory(src/${module})
    endif()
endforeach()
if(TARGET xmn_formats)
    add_subdirectory(tools)
endif()
add_subdirectory(packaging)
if(XMN_BUILD_TESTS)
    add_subdirectory(tests)
endif()
