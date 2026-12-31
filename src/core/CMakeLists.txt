add_library(xmn_core STATIC log.cpp paths.cpp config.cpp atomic_file.cpp c_library.cpp)
target_link_libraries(xmn_core PUBLIC Threads::Threads)
add_dependencies(xmn_core xmn_version) # every module links xmn_core, so version.h is up to date before anything is compiled
