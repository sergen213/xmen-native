file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_sounds STATIC ${sources})
target_link_libraries(xmn_sounds PUBLIC xmn_zge PRIVATE xmn_win32)
