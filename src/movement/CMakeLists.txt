file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_movement STATIC ${sources})
target_link_libraries(xmn_movement PUBLIC xmn_zge)
# The layouts of the original are checked with offsetof, and its classes have bases.
target_compile_options(xmn_movement PUBLIC -Wno-invalid-offsetof)
