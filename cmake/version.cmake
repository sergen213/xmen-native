# Writes generated/version.h; run by the root CMakeLists.txt while configuring and again by every build, so that a program never names
# an older commit than the one it was built from. configure_file leaves an unchanged file alone, so nothing is compiled for nothing.
# XMN_GIT_DESCRIBE: set by packaging/build-in-container.sh, where git cannot see the repository.
set(XMN_REVISION "$ENV{XMN_GIT_DESCRIBE}")
if(NOT XMN_REVISION)
    # No optional locks: a build must not get in the way of somebody who commits at the same time.
    execute_process(COMMAND ${CMAKE_COMMAND} -E env GIT_OPTIONAL_LOCKS=0 git describe --tags --match v[0-9]* --always --dirty
        WORKING_DIRECTORY ${SOURCE_DIR} OUTPUT_VARIABLE XMN_REVISION ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()
configure_file(${SOURCE_DIR}/cmake/version.h.in ${OUTPUT} @ONLY)
