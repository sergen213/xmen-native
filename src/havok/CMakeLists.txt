add_library(xmn_havok STATIC areas.cpp bindings.cpp boxes.cpp compare.cpp shapes.cpp twin.cpp)
target_link_libraries(xmn_havok PUBLIC xmn_port xmn_physics)
