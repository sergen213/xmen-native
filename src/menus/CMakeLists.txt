file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_menus STATIC ${sources})
target_link_libraries(xmn_menus PUBLIC xmn_heroes xmn_sidecar)
