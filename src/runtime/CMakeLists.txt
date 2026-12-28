add_library(xmn_runtime STATIC switch.S seh32.S seh.cpp thread.cpp memory.cpp loader.cpp hook.cpp sync.cpp stack_fill.cpp)
target_link_libraries(xmn_runtime PUBLIC xmn_core)
# Guest transitions switch stacks, which a CET shadow stack would reject.
target_compile_options(xmn_runtime PRIVATE -fcf-protection=none)
