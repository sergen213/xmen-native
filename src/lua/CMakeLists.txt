file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_lua STATIC ${sources})
target_link_libraries(xmn_lua PUBLIC xmn_port PRIVATE xmn_sidecar xmn_zge) # the allocator of the scripts is the menu library's; the list of atexit is the engine's
# The layouts of the original are checked with offsetof, and its classes have bases.
target_compile_options(xmn_lua PUBLIC -Wno-invalid-offsetof)
