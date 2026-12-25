file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_world STATIC ${sources})
target_link_libraries(xmn_world PUBLIC xmn_zge)
