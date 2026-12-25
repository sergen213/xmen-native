include(${CMAKE_SOURCE_DIR}/cmake/jolt.cmake)
add_library(xmn_physics STATIC shapes.cpp world.cpp)
target_link_libraries(xmn_physics PRIVATE Jolt) # nobody else sees its headers
set_source_files_properties(shapes.cpp world.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
