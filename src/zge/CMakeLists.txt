file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_zge STATIC ${sources})
target_link_libraries(xmn_zge PUBLIC xmn_port PRIVATE xmn_formats xmn_shader xmn_win32)
