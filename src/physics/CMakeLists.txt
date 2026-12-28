include(${CMAKE_SOURCE_DIR}/cmake/jolt.cmake)
add_library(xmn_physics STATIC broad_phase.cpp shapes.cpp world.cpp)
target_link_libraries(xmn_physics PRIVATE Jolt) # nobody else sees its headers
set_source_files_properties(broad_phase.cpp shapes.cpp world.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
