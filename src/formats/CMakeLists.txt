find_package(ZLIB REQUIRED)
add_library(xmn_formats STATIC
    animation.cpp archive.cpp audio.cpp chunk.cpp image.cpp interface.cpp lzo.cpp mesh.cpp movie.cpp mpeg_video.cpp picture_file.cpp program_stream.cpp save.cpp scene.cpp texture.cpp
    xbf.cpp xml.cpp)
target_link_libraries(xmn_formats PRIVATE ZLIB::ZLIB)
