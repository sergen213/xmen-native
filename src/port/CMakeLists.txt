add_library(xmn_port STATIC port.cpp journal.cpp coverage.cpp)
target_link_libraries(xmn_port PUBLIC xmn_runtime xmn_core)
