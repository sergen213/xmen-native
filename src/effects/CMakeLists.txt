file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_effects STATIC ${sources})
target_link_libraries(xmn_effects PUBLIC xmn_heroes)
