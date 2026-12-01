# Keep the installed tree relocatable, including dependencies of the native
# DXVK and FFmpeg libraries. RPATH also applies to their indirect dependencies.
foreach(program gt3pc gt3launcher)
    target_link_options(${program} PRIVATE LINKER:--disable-new-dtags)
    set_target_properties(${program} PROPERTIES INSTALL_RPATH "$ORIGIN/../lib/gt3pc")
endforeach()
set_target_properties(gt3_vkd3d_shader PROPERTIES INSTALL_RPATH "$ORIGIN")
install(TARGETS gt3pc gt3launcher RUNTIME DESTINATION bin)
install(TARGETS SDL3-shared gt3_vkd3d_shader LIBRARY DESTINATION lib/gt3pc)
foreach(component d3d11 dxgi)
    get_target_property(library gt3_dxvk_${component} IMPORTED_LOCATION)
    file(REAL_PATH "${library}" library)
    install(FILES "${library}" DESTINATION lib/gt3pc RENAME "libdxvk_${component}.so.0")
endforeach()
install(DIRECTORY "${ff_install}/lib/" DESTINATION lib/gt3pc FILES_MATCHING PATTERN "*.so*")
install(DIRECTORY "${GT3PC_ROOT}/lang" "${GT3PC_ROOT}/demo" DESTINATION share/gt3pc)

set(GT3PC_SDL3_DIR "${SDL3-source_DIR}")
set(GT3PC_SDL3_VERSION 3.2.26)
include(${GT3PC_ROOT}/cmake/licences.cmake)
gt3pc_licences(gt3pc)
gt3pc_licences(gt3launcher)
set(native_licences "${GT3PC_LICENCES_DIR}/native")
file(MAKE_DIRECTORY "${native_licences}")
configure_file("${dxvk-native-2.7.1_DIR}/LICENSE" "${native_licences}/DXVK.txt" COPYONLY)
configure_file("${vkd3d-2.2_DIR}/COPYING" "${native_licences}/vkd3d.txt" COPYONLY)
configure_file("${freetype-2.13.3_DIR}/docs/FTL.TXT" "${native_licences}/FreeType.txt" COPYONLY)
configure_file("${ffmpeg-7.1.1_DIR}/COPYING.LGPLv2.1" "${native_licences}/FFmpeg.txt" COPYONLY)
file(WRITE "${native_licences}/README.txt"
    "Native Linux additions: DXVK Native 2.7.1 (zlib), vkd3d-shader 2.2 (LGPL 2.1), FreeType 2.13.3 (FreeType licence), FFmpeg 7.1.1 (LGPL 2.1 or later).\n"
    "The exact source URLs, checksums and build flags are in cmake/linux-dependencies.cmake.\n"
    "vkd3d-shader has the sample-interpolation change in cmake/patches/vkd3d-sample.patch.\n"
    "FFmpeg is built without GPL or nonfree components. SDL, DXVK, vkd3d-shader and FFmpeg are shared libraries.\n")
install(DIRECTORY "${GT3PC_LICENCES_DIR}/" DESTINATION share/doc/gt3pc/licences)
install(FILES "${GT3PC_ROOT}/README.md" DESTINATION share/doc/gt3pc)
