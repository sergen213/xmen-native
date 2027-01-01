add_library(xmn_shader STATIC assemble.cpp build.cpp bytecode.cpp translate.cpp fixed.cpp glsl.cpp)
target_link_libraries(xmn_shader PUBLIC xmn_core)
