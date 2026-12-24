file(GLOB parts CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cmake)
foreach(part IN LISTS parts)
    include(${part})
endforeach()
