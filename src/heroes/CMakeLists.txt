file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_heroes STATIC ${sources})
target_link_libraries(xmn_heroes PUBLIC xmn_world xmn_movement)
# The layouts of the original are checked with offsetof, and its classes have bases.
target_compile_options(xmn_heroes PUBLIC -Wno-invalid-offsetof)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 15)
    target_compile_options(xmn_heroes PRIVATE -fno-peephole2) # GCC 14 stops with an internal error in iceman_flight.cpp
endif()
