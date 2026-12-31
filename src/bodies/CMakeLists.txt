add_library(xmn_bodies STATIC shape.cpp shape_bounds.cpp shape_compare.cpp shape_jolt.cpp own_bindings_shapes.cpp)
target_link_libraries(xmn_bodies PUBLIC xmn_port xmn_physics PRIVATE xmn_zge)
set_source_files_properties(shape.cpp shape_bounds.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
