add_library(xmn_game STATIC code.cpp films.cpp guards.cpp install.cpp interface.cpp leftovers.cpp loop.cpp menus.cpp physics_probe.cpp rules.cpp settings_bridge.cpp state.cpp view.cpp world.cpp)
target_link_libraries(xmn_game PUBLIC xmn_runtime xmn_win32 xmn_d3d9 xmn_core PRIVATE xmn_port xmn_havok xmn_movement xmn_menus xmn_heroes xmn_films)
