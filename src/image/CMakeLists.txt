file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_image STATIC ${sources})
target_link_libraries(xmn_image PUBLIC xmn_runtime)
