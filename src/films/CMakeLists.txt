file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_films STATIC ${sources})
target_link_libraries(xmn_films PUBLIC xmn_zge PRIVATE xmn_formats xmn_win32)
