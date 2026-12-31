file(GLOB sources CONFIGURE_DEPENDS *.cpp)
add_library(xmn_world STATIC ${sources})
target_link_libraries(xmn_world PUBLIC xmn_zge xmn_movement xmn_sounds PRIVATE xmn_bodies)
# The classes of the game are laid out by hand: derived structures are not "standard layout", but both compilers place them alike.
target_compile_options(xmn_world PUBLIC $<$<COMPILE_LANGUAGE:CXX>:-Wno-invalid-offsetof>)
