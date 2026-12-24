add_library(xmn_audio STATIC mixer.cpp notifier.cpp resample.cpp spatial.cpp)
target_link_libraries(xmn_audio PUBLIC xmn_core SDL3::SDL3)
