include(${GT3PC_ROOT}/cmake/linux-sdl.cmake)

gt3_linux_fetch(dxvk-native-2.7.1
    https://github.com/doitsujin/dxvk/releases/download/v2.7.1/dxvk-native-2.7.1-steamrt-sniper.tar.gz
    bf0ebbc4bcdee52811b084abbedba51ccaaa304810ec633b76554e91957d2e20 usr/include/dxvk/d3d11.h)
set(GT3_DXVK_ROOT "${dxvk-native-2.7.1_DIR}/usr")
if(NOT EXISTS "${dxvk-native-2.7.1_DIR}/LICENSE")
    file(DOWNLOAD https://raw.githubusercontent.com/doitsujin/dxvk/v2.7.1/LICENSE
        "${dxvk-native-2.7.1_DIR}/LICENSE"
        EXPECTED_HASH SHA256=a5cb1a6ded7d2d7e92d550ba28edd21be2d1d4044662b399887351023e30ce64 TLS_VERIFY ON)
endif()
if(NOT GT3PC_X64_GAME)
foreach(component d3d11 dxgi)
    add_library(gt3_dxvk_${component} SHARED IMPORTED GLOBAL)
    set_target_properties(gt3_dxvk_${component} PROPERTIES
        IMPORTED_LOCATION "${GT3_DXVK_ROOT}/lib32/libdxvk_${component}.so.0"
        INTERFACE_INCLUDE_DIRECTORIES "${GT3_DXVK_ROOT}/include/dxvk")
endforeach()

# Build just the standalone shader compiler. The source distribution ships
# generated Windows type headers and the SPIR-V grammar; neither Wine nor
# widl is needed. Flex and Bison generate its two language parsers.
gt3_linux_fetch(vkd3d-2.2 https://dl.winehq.org/vkd3d/source/vkd3d-2.2.tar.xz
    6f8cdbfc52e36eb74ab6aff42b1e958c3d9af912ab8f23d16d63711f2bab051b include/vkd3d_shader.h)
gt3_linux_fetch(spirv-headers
    https://github.com/KhronosGroup/SPIRV-Headers/archive/refs/tags/vulkan-sdk-1.3.296.0.tar.gz
    1423d58a1171611d5aba2bf6f8c69c72ef9c38a0aca12c3493e4fda64c9b2dc6 include/spirv/unified1/spirv.h)
find_package(BISON 3.0 REQUIRED)
find_package(FLEX REQUIRED)
set(vkd "${vkd3d-2.2_DIR}")
file(READ "${vkd}/libs/vkd3d-shader/hlsl.h" vkd_hlsl)
if(NOT vkd_hlsl MATCHES "HLSL_STORAGE_SAMPLE")
    find_program(GT3_PATCH patch REQUIRED)
    execute_process(COMMAND "${GT3_PATCH}" --batch -p1 -i "${GT3PC_ROOT}/cmake/patches/vkd3d-sample.patch"
        WORKING_DIRECTORY "${vkd}" RESULT_VARIABLE patch_result OUTPUT_QUIET)
    if(NOT patch_result EQUAL 0)
        message(FATAL_ERROR "Could not apply the vkd3d sample interpolation patch")
    endif()
endif()
set(vkd_build "${CMAKE_BINARY_DIR}/deps/vkd3d")
file(MAKE_DIRECTORY "${vkd_build}")
set(vkd_config "#pragma once\n#define _GNU_SOURCE 1\n#define PACKAGE_VERSION \"2.2\"\n")
foreach(feature ATOMIC_EXCHANGE_N BUILTIN_ADD_OVERFLOW BUILTIN_CLZ BUILTIN_POPCOUNT
        DECL_PROGRAM_INVOCATION_NAME DLFCN_H GETTID INTTYPES_H LIBM PTHREAD_H PTHREAD_SETNAME_NP_2
        STDINT_H STDIO_H STDLIB_H STRINGS_H STRING_H SYNC_ADD_AND_FETCH SYNC_BOOL_COMPARE_AND_SWAP
        SYS_STAT_H SYS_TYPES_H UNISTD_H WCHAR_H SPIRV_UNIFIED1_SPIRV_H SPIRV_UNIFIED1_GLSL_STD_450_H)
    string(APPEND vkd_config "#define HAVE_${feature} 1\n")
endforeach()
file(CONFIGURE OUTPUT "${vkd_build}/config.h" CONTENT "${vkd_config}" @ONLY)
file(CONFIGURE OUTPUT "${vkd_build}/vkd3d_version.h" CONTENT "#define VKD3D_VCS_ID \"\"\n" @ONLY)
foreach(parser hlsl preproc)
    bison_target(gt3_${parser} "${vkd}/libs/vkd3d-shader/${parser}.y"
                 "${vkd_build}/${parser}.tab.c" DEFINES_FILE "${vkd_build}/${parser}.tab.h")
    flex_target(gt3_${parser} "${vkd}/libs/vkd3d-shader/${parser}.l" "${vkd_build}/${parser}.yy.c")
    add_flex_bison_dependency(gt3_${parser} gt3_${parser})
endforeach()
file(GLOB vkd_sources "${vkd}/libs/vkd3d-shader/*.c")
add_library(gt3_vkd3d_shader SHARED ${vkd_sources}
    "${vkd}/libs/vkd3d-common/debug.c" "${vkd}/libs/vkd3d-common/error.c"
    "${vkd}/libs/vkd3d-common/memory.c" "${vkd}/libs/vkd3d-common/string.c"
    ${BISON_gt3_hlsl_OUTPUTS} ${FLEX_gt3_hlsl_OUTPUTS}
    ${BISON_gt3_preproc_OUTPUTS} ${FLEX_gt3_preproc_OUTPUTS})
target_include_directories(gt3_vkd3d_shader PUBLIC "${vkd}/include"
    PRIVATE "${vkd_build}" "${vkd}/include/private" "${vkd}/libs/vkd3d-shader" "${spirv-headers_DIR}/include")
target_compile_definitions(gt3_vkd3d_shader PRIVATE _GNU_SOURCE LIBVKD3D_SHADER_SOURCE)
target_compile_options(gt3_vkd3d_shader PRIVATE -w)
target_link_libraries(gt3_vkd3d_shader PRIVATE Threads::Threads m ${CMAKE_DL_LIBS})

endif()

gt3_linux_fetch(freetype-2.13.3
    https://download.savannah.gnu.org/releases/freetype/freetype-2.13.3.tar.xz
    0550350666d427c74daeb85d5ac7bb353acba5f76956395995311a9c6f063289 CMakeLists.txt)
foreach(dep ZLIB BZIP2 PNG HARFBUZZ BROTLI)
    set(FT_DISABLE_${dep} ON CACHE BOOL "" FORCE)
endforeach()
add_subdirectory(${freetype-2.13.3_DIR} ${CMAKE_BINARY_DIR}/deps/freetype EXCLUDE_FROM_ALL)

gt3_linux_fetch(ffmpeg-7.1.1 https://ffmpeg.org/releases/ffmpeg-7.1.1.tar.xz
    733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1 configure)
include(ExternalProject)
find_program(GT3_MAKE make REQUIRED)
set(ff_install "${CMAKE_BINARY_DIR}/deps/ffmpeg-install")
file(MAKE_DIRECTORY "${ff_install}/include")
if(GT3PC_X64_GAME)
    set(ff_arch --arch=x86_64)
else()
    set(ff_arch --arch=x86 --cpu=i686 --enable-cross-compile --extra-cflags=-m32 --extra-ldflags=-m32)
endif()
ExternalProject_Add(gt3_ffmpeg_build
    SOURCE_DIR "${ffmpeg-7.1.1_DIR}" BINARY_DIR "${CMAKE_BINARY_DIR}/deps/ffmpeg"
    CONFIGURE_COMMAND "${ffmpeg-7.1.1_DIR}/configure" --prefix=${ff_install}
        --cc=${CMAKE_C_COMPILER} ${ff_arch} --target-os=linux --disable-x86asm
        --disable-everything --disable-autodetect --disable-doc --disable-programs --disable-network
        --enable-shared --disable-static --enable-pic --enable-zlib --enable-protocol=file
        --enable-avformat --enable-avcodec --enable-avutil --enable-swscale --enable-swresample
        --enable-decoder=h264,hevc,aac,mp3,mp3float,pcm_s16le,pcm_s24le,pcm_f32le,mpeg4,png,mjpeg,flac,vorbis
        --enable-encoder=png --enable-demuxer=mov,mp3,wav,flac,ogg
        --enable-parser=h264,aac,mpegaudio,mpeg4video,png,mjpeg
    BUILD_COMMAND "${GT3_MAKE}" -j8
    INSTALL_COMMAND "${GT3_MAKE}" install-libs install-headers
    BUILD_BYPRODUCTS "${ff_install}/lib/libavformat.so" "${ff_install}/lib/libavcodec.so"
        "${ff_install}/lib/libavutil.so" "${ff_install}/lib/libswscale.so" "${ff_install}/lib/libswresample.so"
    LOG_CONFIGURE ON LOG_BUILD ON LOG_INSTALL ON)
add_library(gt3_ffmpeg INTERFACE)
target_include_directories(gt3_ffmpeg INTERFACE "${ff_install}/include")
foreach(component avformat avcodec avutil swscale swresample)
    add_library(gt3_${component} SHARED IMPORTED GLOBAL)
    set_target_properties(gt3_${component} PROPERTIES IMPORTED_LOCATION "${ff_install}/lib/lib${component}.so")
    add_dependencies(gt3_${component} gt3_ffmpeg_build)
    target_link_libraries(gt3_ffmpeg INTERFACE gt3_${component})
endforeach()
