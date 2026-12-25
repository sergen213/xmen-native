# Jolt Physics 5.6.0 (MIT, third_party/JoltPhysics), linked statically into src/physics only. Set up as in golazo99: the cross-platform
# deterministic mode, so that equal inputs give equal runs on every processor, and nothing beyond SSE2.
include_guard(GLOBAL)
function(xmn_add_jolt) # a function, because Jolt's options have common names
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    foreach(option OVERRIDE_CXX_FLAGS INTERPROCEDURAL_OPTIMIZATION ENABLE_ALL_WARNINGS GENERATE_DEBUG_SYMBOLS ENABLE_INSTALL ENABLE_OBJECT_STREAM
            DEBUG_RENDERER_IN_DEBUG_AND_RELEASE PROFILER_IN_DEBUG_AND_RELEASE FLOATING_POINT_EXCEPTIONS_ENABLED BUILD_SHARED_LIBS JPH_BUILD_SHARED_LIBS
            USE_SSE4_1 USE_SSE4_2 USE_AVX USE_AVX2 USE_AVX512 USE_LZCNT USE_TZCNT USE_F16C USE_FMADD JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_CPU_COMPUTE
            TARGET_UNIT_TESTS TARGET_HELLO_WORLD TARGET_PERFORMANCE_TEST TARGET_SAMPLES TARGET_VIEWER)
        set(${option} OFF)
    endforeach()
    set(CROSS_PLATFORM_DETERMINISTIC ON)
    set(OBJECT_LAYER_BITS 32) # layer and group of a body together, see world.cpp
    set(CPP_RTTI_ENABLED ON) # our listeners and filters derive from its classes
    add_subdirectory(${CMAKE_SOURCE_DIR}/third_party/JoltPhysics/Build ${CMAKE_BINARY_DIR}/jolt EXCLUDE_FROM_ALL SYSTEM)
    set_target_properties(Jolt PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_options(Jolt PRIVATE -w) # not ours to correct
endfunction()
xmn_add_jolt()
