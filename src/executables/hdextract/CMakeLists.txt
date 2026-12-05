# hdextract: exports every image of the game archives as PNG with the names used by the HD
# replacement (src/engine/HDReplace.h). Command line only, no window.
add_executable (hdextract main.cpp)
target_include_directories(hdextract PUBLIC ${SDL2_INCLUDE_DIRS})
target_include_directories(hdextract PUBLIC ${OPENGL_INCLUDE_DIR})
target_link_libraries(hdextract PRIVATE strike_commander engine realspace commons)
target_link_libraries(hdextract PUBLIC ${SDL2_LIBRARIES})
target_link_libraries(hdextract PRIVATE imgui::imgui )
target_link_libraries(hdextract PUBLIC ${OPENGL_LIBRARIES})
if(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    target_link_options(hdextract PRIVATE "-Wl,-no_fixup_chains")
endif()
