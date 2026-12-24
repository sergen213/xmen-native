# The GL and EGL headers only give types and constants. Functions come from SDL_GL_GetProcAddress or eglGetProcAddress.
target_sources(xmn_gpu PRIVATE gl_context.cpp gl_device.cpp gl_program.cpp)
target_link_libraries(xmn_gpu PRIVATE ${CMAKE_DL_LIBS})
