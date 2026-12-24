add_library(xmn_d3d9 STATIC device.cpp draw.cpp resources.cpp formats.cpp fast.cpp fast32.S)
target_link_libraries(xmn_d3d9 PUBLIC xmn_win32 xmn_shader xmn_gpu xmn_runtime xmn_core)
