add_library(xmn_port STATIC port.cpp device_calls.cpp sound_calls.cpp journal.cpp coverage.cpp order.cpp direct.cpp)
target_link_libraries(xmn_port PUBLIC xmn_runtime xmn_core xmn_image) # image: every module writes its start values
