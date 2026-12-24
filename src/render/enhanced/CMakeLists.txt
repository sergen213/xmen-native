# Passes of the enhanced picture. Depends on gpu::Device only, so that it can be tested without the game.
file(GLOB enhanced_shaders CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*)
set(enhanced_text ${CMAKE_CURRENT_BINARY_DIR}/enhanced_shaders.cpp)
add_custom_command(OUTPUT ${enhanced_text}
    COMMAND ${CMAKE_COMMAND} -DFOLDER=${CMAKE_CURRENT_SOURCE_DIR} -DOUTPUT=${enhanced_text} -P ${CMAKE_CURRENT_SOURCE_DIR}/embed.cmake
    DEPENDS ${enhanced_shaders} smaa/SMAA.hlsl embed.cmake VERBATIM)

add_library(xmn_render_enhanced STATIC
    toolbox.cpp geometry.cpp surface.cpp character_shadows.cpp occlusion.cpp bounce.cpp volumetrics.cpp grading.cpp anti_aliasing.cpp soft_particles.cpp ice.cpp pipeline.cpp
    ${enhanced_text})
target_link_libraries(xmn_render_enhanced PUBLIC xmn_gpu xmn_core)
