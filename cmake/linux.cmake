# Native Linux game targets.
find_package(Threads REQUIRED)
add_subdirectory(${GT3PC_ROOT}/tools/schedtest ${CMAKE_BINARY_DIR}/tools/schedtest)
include(${GT3PC_ROOT}/cmake/linux-dependencies.cmake)
include(${GT3PC_ROOT}/cmake/vulkan.cmake)
add_library(gt3_linux_host STATIC platform/linux/host.cpp platform/linux/keys.cpp)
target_include_directories(gt3_linux_host PUBLIC
    ${GT3PC_ROOT}/src/platform/linux/compat ${GT3PC_ROOT}/src)
target_compile_options(gt3_linux_host PUBLIC -include ${GT3PC_ROOT}/src/platform/linux/crt.h)
target_compile_definitions(gt3_linux_host PUBLIC _FILE_OFFSET_BITS=64 _TIME_BITS=64)
target_link_libraries(gt3_linux_host PUBLIC SDL3::SDL3 Threads::Threads)

include(${GT3PC_ROOT}/cmake/sqlite.cmake)
include(${GT3PC_ROOT}/cmake/chd.cmake)
add_subdirectory(engine/sound/native)

file(GLOB platform_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/platform/*.cpp")
foreach(name audio audio_ks crash file_alert log paths png_image sample_prof window)
    list(REMOVE_ITEM platform_sources "${CMAKE_CURRENT_SOURCE_DIR}/platform/${name}.cpp")
endforeach()
include(${CMAKE_CURRENT_SOURCE_DIR}/engine/media/native/sources.cmake)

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
# The EE address space also names built-in packets and static game data.
target_link_options(gt3pc_vk PRIVATE -rdynamic -no-pie)
add_dependencies(gt3pc_vk gt3_vulkan_shaders)
add_custom_command(TARGET gt3pc_vk POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GT3PC_ROOT}/lang" "$<TARGET_FILE_DIR:gt3pc_vk>/lang")

# Existing Linux shortcuts and scripts may still use the original command name.
add_custom_command(OUTPUT "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/gt3pc"
    COMMAND ${CMAKE_COMMAND} -E create_symlink gt3pc_vk "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/gt3pc"
    DEPENDS gt3pc_vk VERBATIM)
add_custom_target(gt3pc ALL DEPENDS "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/gt3pc")

add_executable(gt3launcher launcher/linux_main.cpp launcher/install.cpp launcher/disc_files.cpp
    launcher/gameconf.cpp launcher/databases.cpp launcher/music.cpp launcher/stills.cpp launcher/image_packs.cpp)
target_link_libraries(gt3launcher PRIVATE -Wl,--start-group gt3_platform_vk gt3_media_vk gt3_render_vk -Wl,--end-group)
add_dependencies(gt3launcher gt3pc)
add_custom_command(TARGET gt3launcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GT3PC_ROOT}/demo" "$<TARGET_FILE_DIR:gt3launcher>/demo"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GT3PC_ROOT}/lang" "$<TARGET_FILE_DIR:gt3launcher>/lang")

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
        target_link_options(${target} PRIVATE -no-pie)
    endfunction()
    add_executable(sndgame ${sound_tools}/sndgame.cpp ${sound_tools}/banks.cpp $<TARGET_OBJECTS:sndgame_driver>)
    link_game_driver(sndgame)
    set(layout_tools ${GT3PC_ROOT}/tools/linux_host)
    add_executable(controller_tick_test ${layout_tools}/controller_tick.cpp)
    link_game_driver(controller_tick_test)
    add_test(NAME controller_tick COMMAND controller_tick_test)
    add_executable(car_box_pose_test ${layout_tools}/car_box_pose_test.cpp)
    set_source_files_properties(${layout_tools}/car_box_pose_test.cpp PROPERTIES
        COMPILE_OPTIONS "${GT3_DECOMP_OPTIONS}" COMPILE_DEFINITIONS GT3_PC=1)
    link_game_driver(car_box_pose_test)
    add_test(NAME car_box_pose COMMAND car_box_pose_test)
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
    add_executable(meter_packet_test ${layout_tools}/meter_packet.cpp)
    link_game_driver(meter_packet_test)
    add_test(NAME meter_packets COMMAND meter_packet_test)
    add_executable(disc_layout_test ${layout_tools}/disc_layout_test.cpp ${layout_tools}/disc_layout_driver.cpp)
    set_source_files_properties(${layout_tools}/disc_layout_driver.cpp PROPERTIES
        COMPILE_OPTIONS "${GT3_DECOMP_OPTIONS}" COMPILE_DEFINITIONS GT3_PC=1)
    link_game_driver(disc_layout_test)
    target_link_options(disc_layout_test PRIVATE -no-pie "-Wl,-T,${layout_tools}/disc_layout.ld")
    set_property(TARGET disc_layout_test APPEND PROPERTY LINK_DEPENDS ${layout_tools}/disc_layout.ld)
    add_test(NAME disc_layout COMMAND disc_layout_test)
    add_executable(linux_host_test ${GT3PC_ROOT}/tools/linux_host/main.cpp launcher/databases.cpp)
    target_link_libraries(linux_host_test PRIVATE -Wl,--start-group gt3_platform_vk gt3_media_vk gt3_render_vk -Wl,--end-group)
    add_test(NAME linux_video_backends COMMAND gt3pc_vk --video-info)
    if(GT3PC_WAYLAND)
        set_tests_properties(linux_video_backends PROPERTIES PASS_REGULAR_EXPRESSION "  wayland\n")
    endif()
    add_test(NAME linux_host COMMAND linux_host_test)
    add_test(NAME scheduler COMMAND schedtest)
    set_tests_properties(linux_host scheduler linux_video_backends controller_tick PROPERTIES TIMEOUT 30)

    set(GT3PC_TEST_PAL_DISC "" CACHE PATH "PAL SCES-50294 disc folder for the S-7 and R-1 replay regressions")
    function(add_disc_replay_test case_id disc)
        add_test(NAME pcsx2_disc_${case_id} COMMAND python3 "${GT3PC_ROOT}/tools/verify_disc_replay.py"
            "${disc}" --binary $<TARGET_FILE:gt3pc_vk> --case "${case_id}")
        set_tests_properties(pcsx2_disc_${case_id} PROPERTIES LABELS retail RUN_SERIAL TRUE TIMEOUT 120
            ENVIRONMENT "SDL_VIDEO_DRIVER=kmsdrm;SDL_AUDIO_DRIVER=dummy")
    endfunction()
    if(GT3PC_TEST_PAL_DISC)
        add_disc_replay_test(pal_s8 "${GT3PC_TEST_PAL_DISC}")
        add_disc_replay_test(pal_tt1 "${GT3PC_TEST_PAL_DISC}")
        add_test(NAME pcsx2_pal_s7 COMMAND python3 "${GT3PC_ROOT}/tools/verify_pal_demo.py"
            "${GT3PC_TEST_PAL_DISC}" --binary $<TARGET_FILE:gt3pc_vk>)
        add_test(NAME pcsx2_pal_r1 COMMAND python3 "${GT3PC_ROOT}/tools/verify_pal_demo.py"
            "${GT3PC_TEST_PAL_DISC}" --binary $<TARGET_FILE:gt3pc_vk> --demo R-1)
        set_tests_properties(pcsx2_pal_s7 pcsx2_pal_r1 PROPERTIES LABELS retail RUN_SERIAL TRUE TIMEOUT 120
            ENVIRONMENT "SDL_VIDEO_DRIVER=kmsdrm;SDL_AUDIO_DRIVER=dummy")
    endif()

    set(GT3PC_TEST_DISC "" CACHE PATH "Installed US v1.10 disc for the PCSX2 S-5 regression")
    if(GT3PC_TEST_DISC AND EXISTS "${GT3PC_TEST_DISC}/gt3pc_install.txt")
        file(STRINGS "${GT3PC_TEST_DISC}/gt3pc_install.txt" replay_image REGEX "^image ")
        if(replay_image)
            add_disc_replay_test(us_a1 "${GT3PC_TEST_DISC}")
            add_disc_replay_test(menu_ia4 "${GT3PC_TEST_DISC}")
        endif()
        add_disc_replay_test(bundled_tt1 "${GT3PC_TEST_DISC}")
        add_disc_replay_test(bundled_b4 "${GT3PC_TEST_DISC}")
    endif()
    set(GT3PC_PCSX2_S5_VIDEO "" CACHE FILEPATH "S-5 recording in the PCSX2 software capture profile's videos directory")
    set(GT3PC_PCSX2_LOG "" CACHE FILEPATH "Capture session log, if stored outside the PCSX2 profile's logs/emulog.txt")
    if(GT3PC_PCSX2_S5_VIDEO)
        if(NOT GT3PC_TEST_DISC)
            message(FATAL_ERROR "Set GT3PC_TEST_DISC to the native disc installation for the PCSX2 recording.")
        endif()
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        set(capture_args)
        if(GT3PC_PCSX2_LOG)
            list(APPEND capture_args --pcsx2-log "${GT3PC_PCSX2_LOG}")
        endif()
        add_test(NAME pcsx2_software_s5 COMMAND "${Python3_EXECUTABLE}" "${GT3PC_ROOT}/tools/verify_pcsx2_replay.py"
            "${GT3PC_TEST_DISC}" "${GT3PC_PCSX2_S5_VIDEO}" --binary $<TARGET_FILE:gt3pc_vk> ${capture_args})
        set_tests_properties(pcsx2_software_s5 PROPERTIES LABELS retail RUN_SERIAL TRUE TIMEOUT 300
            ENVIRONMENT "SDL_VIDEO_DRIVER=kmsdrm;SDL_AUDIO_DRIVER=dummy")
    endif()
endif()

include(${GT3PC_ROOT}/cmake/linux-install.cmake)
