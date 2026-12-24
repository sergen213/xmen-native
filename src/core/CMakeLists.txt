add_library(xmn_core STATIC log.cpp paths.cpp config.cpp atomic_file.cpp)
target_link_libraries(xmn_core PUBLIC Threads::Threads)
