file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_heroes STATIC ${sources})
target_link_libraries(xmn_heroes PUBLIC xmn_world)
