find_package(LibArchive REQUIRED)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
find_package(ZLIB REQUIRED)
find_package(nlohmann_json 3.9 REQUIRED)

add_library(xmn_installer STATIC archive.cpp cabinet.cpp cli.cpp detect.cpp image.cpp import.cpp inno.cpp installation.cpp known.cpp manifest.cpp media.cpp mods.cpp saves.cpp util.cpp)
target_link_libraries(xmn_installer PUBLIC xmn_core PRIVATE LibArchive::LibArchive OpenSSL::Crypto ZLIB::ZLIB nlohmann_json::nlohmann_json)
