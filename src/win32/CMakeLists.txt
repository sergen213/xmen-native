add_library(xmn_win32 STATIC kernel32.cpp fast32.S files.cpp locale.cpp registry.cpp user32.cpp misc.cpp dsound.cpp dinput8.cpp)
target_link_libraries(xmn_win32 PUBLIC xmn_runtime xmn_audio xmn_core)
