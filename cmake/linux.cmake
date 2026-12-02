# Native Linux game targets. Both architectures support the direct Vulkan backend.
find_package(Threads REQUIRED)
add_subdirectory(${GT3PC_ROOT}/tools/schedtest ${CMAKE_BINARY_DIR}/tools/schedtest)
include(${GT3PC_ROOT}/cmake/linux-dependencies.cmake)
include(${GT3PC_ROOT}/cmake/vulkan.cmake)
add_library(gt3_linux_host STATIC platform/linux/host.cpp platform/linux/keys.cpp)
target_include_directories(gt3_linux_host PUBLIC
    ${GT3PC_ROOT}/src/platform/linux/compat ${GT3PC_ROOT}/src ${GT3_DXVK_ROOT}/include/dxvk)
target_compile_options(gt3_linux_host PUBLIC -include ${GT3PC_ROOT}/src/platform/linux/crt.h)
target_compile_definitions(gt3_linux_host PUBLIC _FILE_OFFSET_BITS=64 _TIME_BITS=64)
target_link_libraries(gt3_linux_host PUBLIC SDL3::SDL3 Threads::Threads)

include(${GT3PC_ROOT}/cmake/sqlite.cmake)
include(${GT3PC_ROOT}/cmake/chd.cmake)
add_subdirectory(engine/sound/native)

file(GLOB platform_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/platform/*.cpp")
foreach(name audio audio_ks crash file_alert gpu log memstat paths png_image sample_prof window)
    list(REMOVE_ITEM platform_sources "${CMAKE_CURRENT_SOURCE_DIR}/platform/${name}.cpp")
endforeach()
include(${CMAKE_CURRENT_SOURCE_DIR}/engine/media/native/sources.cmake)
list(REMOVE_ITEM GT3_MEDIA_SERVICE_SOURCES
    "${GT3_MEDIA_NATIVE_DIR}/mp4_movie.cpp" "${GT3_MEDIA_NATIVE_DIR}/mp4_gpu.cpp")

if(NOT GT3PC_X64_GAME)
add_library(gt3_platform STATIC ${platform_sources}
    platform/linux/audio.cpp platform/linux/crash.cpp platform/linux/file_alert.cpp
    platform/linux/gpu.cpp platform/linux/log.cpp platform/linux/memstat.cpp platform/linux/paths.cpp
    platform/linux/png_image.cpp platform/linux/sample_prof.cpp platform/linux/window.cpp
    platform/linux/shader.cpp platform/linux/util.cpp
    launcher/iso9660.cpp launcher/chd_image.cpp launcher/volume.cpp launcher/inflate.cpp)
target_include_directories(gt3_platform PUBLIC ${GT3PC_ROOT}/include ${GT3PC_ROOT}/src)
target_link_libraries(gt3_platform PUBLIC gt3_linux_host gt3_sqlite gt3_chd gt3_sound_native
    gt3_vkd3d_shader gt3_ffmpeg freetype ${CMAKE_DL_LIBS})
target_link_libraries(gt3_platform PUBLIC gt3_dxvk_d3d11 gt3_dxvk_dxgi)
add_dependencies(gt3_platform gt3_ffmpeg_build)

add_library(gt3_media STATIC ${GT3_MEDIA_NATIVE_SOURCES} ${GT3_MEDIA_SERVICE_SOURCES}
    platform/linux/mp4_movie.cpp platform/linux/mp4_gpu.cpp)
target_link_libraries(gt3_media PUBLIC gt3_platform)

file(GLOB render_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/engine/pgl/native/*.cpp")
add_library(gt3_render STATIC ${render_sources})
include(${GT3PC_ROOT}/cmake/pgl-shaders.cmake)
gt3pc_embed_pgl_shaders(gt3_render)
target_link_libraries(gt3_render PUBLIC gt3_platform)

add_executable(gt3pc main/linux_main.cpp main/static_inits.cpp
    $<TARGET_OBJECTS:gt3_game> $<TARGET_OBJECTS:gt3_engine>)
target_link_libraries(gt3pc PRIVATE -Wl,--start-group gt3_platform gt3_media gt3_render -Wl,--end-group)
target_link_options(gt3pc PRIVATE -rdynamic)
set_target_properties(gt3pc PROPERTIES INSTALL_RPATH "$ORIGIN/../lib/gt3pc")
add_custom_command(TARGET gt3pc POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GT3PC_ROOT}/lang" "$<TARGET_FILE_DIR:gt3pc>/lang")

add_executable(gt3launcher launcher/linux_main.cpp launcher/install.cpp launcher/disc_files.cpp
    launcher/gameconf.cpp launcher/databases.cpp launcher/music.cpp launcher/stills.cpp launcher/image_packs.cpp)
target_link_libraries(gt3launcher PRIVATE -Wl,--start-group gt3_platform gt3_media gt3_render -Wl,--end-group)
set_target_properties(gt3launcher PROPERTIES INSTALL_RPATH "$ORIGIN/../lib/gt3pc")
add_custom_command(TARGET gt3launcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GT3PC_ROOT}/demo" "$<TARGET_FILE_DIR:gt3launcher>/demo"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GT3PC_ROOT}/lang" "$<TARGET_FILE_DIR:gt3launcher>/lang")

endif()

# Bring up the direct renderer independently while retaining the existing
# executable for comparisons. No DXVK or D3D runtime is linked by this target.
add_library(gt3_platform_vk STATIC ${platform_sources}
    platform/linux/metrics.cpp
    platform/linux/audio.cpp platform/linux/crash.cpp platform/linux/file_alert.cpp
    platform/vulkan/gpu.cpp platform/linux/log.cpp platform/linux/memstat.cpp platform/linux/paths.cpp
    platform/linux/png_image.cpp platform/linux/sample_prof.cpp platform/linux/window.cpp
    platform/linux/util.cpp
    launcher/iso9660.cpp launcher/chd_image.cpp launcher/volume.cpp launcher/inflate.cpp)
target_include_directories(gt3_platform_vk PUBLIC ${GT3PC_ROOT}/include ${GT3PC_ROOT}/src)
target_compile_definitions(gt3_platform_vk PUBLIC GT3PC_NATIVE_VULKAN=1)
target_link_libraries(gt3_platform_vk PUBLIC gt3_linux_host gt3_sqlite gt3_chd gt3_sound_native
    gt3_vulkan gt3_ffmpeg freetype ${CMAKE_DL_LIBS})
add_dependencies(gt3_platform_vk gt3_ffmpeg_build)
add_library(gt3_media_vk STATIC ${GT3_MEDIA_NATIVE_SOURCES} ${GT3_MEDIA_SERVICE_SOURCES}
    platform/linux/mp4_movie.cpp platform/linux/mp4_gpu.cpp)
target_link_libraries(gt3_media_vk PUBLIC gt3_platform_vk)
add_library(gt3_render_vk STATIC engine/pgl/vulkan/bridge.cpp engine/pgl/vulkan/host_images.cpp
    engine/pgl/native/pgl_vfont.cpp)
target_link_libraries(gt3_render_vk PUBLIC gt3_platform_vk)
add_executable(gt3pc_vk main/linux_main.cpp main/static_inits.cpp
    $<TARGET_OBJECTS:gt3_game> $<TARGET_OBJECTS:gt3_engine>)
target_link_libraries(gt3pc_vk PRIVATE -Wl,--start-group gt3_platform_vk gt3_media_vk gt3_render_vk -Wl,--end-group)
target_link_options(gt3pc_vk PRIVATE -rdynamic)
if(GT3PC_X64_GAME)
    # The EE address space also names built-in packets and static game data.
    target_link_options(gt3pc_vk PRIVATE -no-pie)
endif()
add_dependencies(gt3pc_vk gt3_vulkan_shaders)
add_custom_command(TARGET gt3pc_vk POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GT3PC_ROOT}/lang" "$<TARGET_FILE_DIR:gt3pc_vk>/lang")

if(BUILD_TESTING)
    add_executable(pssdump ${GT3PC_ROOT}/tools/pssdump/main.cpp)
    target_link_libraries(pssdump PRIVATE gt3_media_vk)
    add_test(NAME movie_decoder COMMAND pssdump selftest)

    set(sound_tools ${GT3PC_ROOT}/tools/sndtest)
    add_library(sndgame_driver OBJECT ${sound_tools}/game_side.cpp)
    target_include_directories(sndgame_driver PRIVATE ${GT3PC_ROOT}/include ${GT3PC_ROOT}/src)
    target_compile_options(sndgame_driver PRIVATE ${GT3_DECOMP_OPTIONS})
    target_compile_definitions(sndgame_driver PRIVATE GT3_PC=1)

    function(link_game_driver target)
        target_sources(${target} PRIVATE main/static_inits.cpp
            $<TARGET_OBJECTS:gt3_game> $<TARGET_OBJECTS:gt3_engine>)
        target_link_libraries(${target} PRIVATE -Wl,--start-group gt3_platform_vk gt3_media_vk gt3_render_vk -Wl,--end-group)
        if(GT3PC_X64_GAME)
            target_link_options(${target} PRIVATE -no-pie)
        endif()
    endfunction()
    add_executable(sndgame ${sound_tools}/sndgame.cpp ${sound_tools}/banks.cpp $<TARGET_OBJECTS:sndgame_driver>)
    link_game_driver(sndgame)
    set(layout_tools ${GT3PC_ROOT}/tools/linux_host)
    add_executable(model_draw_test ${layout_tools}/model_draw.cpp ${layout_tools}/model_scene.cpp)
    set_source_files_properties(${layout_tools}/model_scene.cpp PROPERTIES
        COMPILE_OPTIONS "${GT3_DECOMP_OPTIONS}" COMPILE_DEFINITIONS GT3_PC=1)
    link_game_driver(model_draw_test)
    add_dependencies(model_draw_test gt3_vulkan_shaders)
    add_executable(replay_camera_test ${layout_tools}/replay_camera_test.cpp)
    set_source_files_properties(${layout_tools}/replay_camera_test.cpp PROPERTIES
        COMPILE_OPTIONS "${GT3_DECOMP_OPTIONS}" COMPILE_DEFINITIONS GT3_PC=1)
    link_game_driver(replay_camera_test)
    add_test(NAME replay_camera_cuts COMMAND replay_camera_test)
    add_executable(disc_layout_test ${layout_tools}/disc_layout_test.cpp ${layout_tools}/disc_layout_driver.cpp)
    set_source_files_properties(${layout_tools}/disc_layout_driver.cpp PROPERTIES
        COMPILE_OPTIONS "${GT3_DECOMP_OPTIONS}" COMPILE_DEFINITIONS GT3_PC=1)
    link_game_driver(disc_layout_test)
    target_link_options(disc_layout_test PRIVATE -no-pie "-Wl,-T,${layout_tools}/disc_layout.ld")
    set_property(TARGET disc_layout_test APPEND PROPERTY LINK_DEPENDS ${layout_tools}/disc_layout.ld)
    add_test(NAME disc_layout COMMAND disc_layout_test)
    add_executable(linux_host_test ${GT3PC_ROOT}/tools/linux_host/main.cpp)
    if(GT3PC_X64_GAME)
        target_link_libraries(linux_host_test PRIVATE -Wl,--start-group gt3_platform_vk gt3_media_vk gt3_render_vk -Wl,--end-group)
        add_test(NAME kms_backend COMMAND gt3pc_vk --video-info)
    else()
        target_link_libraries(linux_host_test PRIVATE -Wl,--start-group gt3_platform gt3_media gt3_render -Wl,--end-group)
        add_test(NAME kms_backend COMMAND gt3pc --video-info)
    endif()
    add_test(NAME linux_host COMMAND linux_host_test)
    add_test(NAME scheduler COMMAND schedtest)
    set_tests_properties(linux_host scheduler kms_backend PROPERTIES TIMEOUT 30)
endif()

if(NOT GT3PC_X64_GAME)
    include(${GT3PC_ROOT}/cmake/linux-install.cmake)
endif()
