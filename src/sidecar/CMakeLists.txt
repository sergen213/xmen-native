file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_sidecar STATIC ${sources})
target_link_libraries(xmn_sidecar PUBLIC xmn_zge xmn_lua)
