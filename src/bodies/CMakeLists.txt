add_library(xmn_bodies STATIC shape.cpp shape_bounds.cpp shape_compare.cpp shape_jolt.cpp own_bindings_shapes.cpp
    body.cpp body_compare.cpp motion.cpp world.cpp listeners.cpp own_bindings_bodies.cpp
    joint.cpp joint_world.cpp ragdoll_objects.cpp ragdoll_compare.cpp own_bindings_ragdolls.cpp own.cpp step.cpp contacts.cpp step_compare.cpp counts.cpp)
target_link_libraries(xmn_bodies PUBLIC xmn_port xmn_physics PRIVATE xmn_havok xmn_zge xmn_core)
set_source_files_properties(shape.cpp shape_bounds.cpp motion.cpp body.cpp joint.cpp ragdoll_objects.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
