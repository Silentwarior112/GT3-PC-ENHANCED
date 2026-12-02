# Use the packaged SDL and FFmpeg libraries, including FFmpeg's transitive dependencies.
foreach(program gt3pc_vk gt3launcher)
    target_link_options(${program} PRIVATE LINKER:--disable-new-dtags)
    set_target_properties(${program} PROPERTIES INSTALL_RPATH "$ORIGIN/../lib/gt3pc")
endforeach()
install(TARGETS gt3pc_vk gt3launcher RUNTIME DESTINATION bin)
install(PROGRAMS "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/gt3pc" DESTINATION bin)
install(TARGETS SDL3-shared LIBRARY DESTINATION lib/gt3pc)
install(FILES ${vk_shader_outputs} DESTINATION share/gt3pc/vulkan-shaders)
install(DIRECTORY "${ff_install}/lib/" DESTINATION lib/gt3pc FILES_MATCHING PATTERN "*.so*")
install(DIRECTORY "${GT3PC_ROOT}/lang" "${GT3PC_ROOT}/demo" DESTINATION share/gt3pc)

set(GT3PC_SDL3_DIR "${SDL3-source_DIR}")
set(GT3PC_SDL3_VERSION 3.2.26)
include(${GT3PC_ROOT}/cmake/licences.cmake)
gt3pc_licences(gt3pc_vk)
gt3pc_licences(gt3launcher)
set(native_licences "${GT3PC_LICENCES_DIR}/native")
file(MAKE_DIRECTORY "${native_licences}")
configure_file("${freetype-2.13.3_DIR}/docs/FTL.TXT" "${native_licences}/FreeType.txt" COPYONLY)
configure_file("${ffmpeg-7.1.1_DIR}/COPYING.LGPLv2.1" "${native_licences}/FFmpeg.txt" COPYONLY)
file(WRITE "${native_licences}/README.txt"
    "FreeType 2.13.3 uses the FreeType licence. FFmpeg 7.1.1 uses LGPL 2.1 or later.\n"
    "FFmpeg is built as shared libraries without GPL or nonfree components. See cmake/linux-dependencies.cmake for its sources and build options.\n")
install(FILES ${GT3PC_LICENCE_OUTPUTS} DESTINATION share/doc/gt3pc/licences)
install(FILES "${native_licences}/README.txt" "${native_licences}/FreeType.txt" "${native_licences}/FFmpeg.txt"
    DESTINATION share/doc/gt3pc/licences/native)
install(FILES "${GT3PC_ROOT}/README.md" DESTINATION share/doc/gt3pc)
