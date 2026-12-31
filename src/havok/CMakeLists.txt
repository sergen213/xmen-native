add_library(xmn_havok STATIC areas.cpp bindings.cpp boxes.cpp collectors.cpp compare.cpp containers.cpp files.cpp own_bindings.cpp phantoms.cpp pose_pull.cpp ragdoll.cpp shapes.cpp twin.cpp)
target_link_libraries(xmn_havok PUBLIC xmn_port xmn_physics PRIVATE xmn_movement xmn_zge)

set_source_files_properties(pose_pull.cpp ragdoll.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
