file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_heroes STATIC ${sources})
target_link_libraries(xmn_heroes PUBLIC xmn_world)
# The layouts of the original are checked with offsetof, and its classes have bases.
target_compile_options(xmn_heroes PUBLIC -Wno-invalid-offsetof)
