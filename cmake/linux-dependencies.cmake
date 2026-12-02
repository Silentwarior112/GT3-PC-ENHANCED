include(${GT3PC_ROOT}/cmake/linux-sdl.cmake)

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
