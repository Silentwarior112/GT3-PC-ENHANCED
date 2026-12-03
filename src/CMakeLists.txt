# Open Tourist 3: the game, the engine, the platform layer and the executable.

set(GT3_DECOMP_OPTIONS -include ${GT3PC_ROOT}/include/pc_prelude.h
    -fno-threadsafe-statics -fpermissive -Wno-narrowing -w
    # LLVM cannot lower vector operations on mixed-width EE address fields.
    -fno-vectorize -fno-slp-vectorize)

# ---- the game: the decompiled C++ of src/game --------------------------------
file(GLOB_RECURSE GT3_GAME_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/game/*.cpp)
# Files still being ported (VU0 / MMI inline assembly): none left (the
# rewritten asm: docs/asm.md).
set(GT3_GAME_PENDING
)
foreach(f ${GT3_GAME_PENDING})
    list(REMOVE_ITEM GT3_GAME_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/game/${f})
endforeach()

add_library(gt3_game OBJECT ${GT3_GAME_SOURCES})
target_include_directories(gt3_game PUBLIC ${GT3PC_ROOT}/include ${GT3PC_ROOT}/src)
target_compile_options(gt3_game PRIVATE ${GT3_DECOMP_OPTIONS})
target_compile_definitions(gt3_game PRIVATE GT3_PC=1)

# The launcher can install recordings over identically named disc files. Keep
# their sealed headers with the player so it can identify them on an extracted install too.
file(GLOB bundled_demos CONFIGURE_DEPENDS LIST_DIRECTORIES false "${GT3PC_ROOT}/demo/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${bundled_demos})
set(demo_headers "")
foreach(demo IN LISTS bundled_demos)
    file(READ "${demo}" header LIMIT 16 HEX)
    file(SIZE "${demo}" size)
    string(REGEX REPLACE "(..)" "0x\\1, " header "${header}")
    string(APPEND demo_headers "    {${size}, {${header}}},\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/bundled_demo_headers.inc" CONTENT "${demo_headers}")
set_property(SOURCE game/app/pc_pal_demo.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}")

# ---- the engine: Polyphony's libraries, kept where portable --------------------
# The portable C++ of src/engine compiles as the game does; the hardware
# parts (graphics, IOP clients, movies, sound output, memory card, pads) are
# the native replacements under src/engine/*/native and src/platform.
set(GT3_ENGINE_SOURCES
    engine/pdistd/T432_bignum.cpp
    engine/pdistd/T433_safer.cpp
    engine/pdistd/T471_unit_arena.cpp
    engine/pdistd/T497_hash.cpp
    engine/pdistd/T530_allocator.cpp
    engine/pdistd/T530a_printf_tables.cpp
    engine/pdistd/T531_random.cpp
    engine/pdistd/T532_heap.cpp
    engine/pdistd/T533_printf.cpp
    engine/pdistd/T534_sprintf.cpp
    engine/pdistd/T535_vsprintf.cpp
    engine/pdistd/T536_bit_stream_buffer.cpp
    engine/pdistd/T537_gzip_inflate.cpp
    engine/pdistd/T538_fmod_wrap.cpp
    engine/pdistd/T539_print_format.cpp
    engine/io/T500_vol_toc.cpp
    engine/io/T501_memorycard_manager.cpp
    engine/io/T502_file_resolve.cpp
    engine/io/T503_vol_thread.cpp
    engine/io/T504_file_queue.cpp
    engine/io/T505_host_files.cpp
    engine/io/T506_image_pack.cpp
    engine/io/T507_async_loader.cpp
    engine/io/T508_loader_thread.cpp
    engine/io/T509_serialize.cpp
    engine/io/T510_vol_device.cpp
    engine/io/T511_inflate_loader.cpp
    engine/io/T525_sector_cache.cpp
    engine/io/T526_iso9660.cpp
    engine/text/T496_font.cpp
    engine/text/T498_font_print.cpp
    engine/text/T499_font_metrics.cpp
    engine/text/T517_realtime_text.cpp
    engine/gfx/T451_model_set.cpp
    engine/gfx/T452_model_anim.cpp
    engine/gfx/T454_sprite_model.cpp
    engine/gfx/T512_render_context.cpp
    engine/gfx/T513_vram_allocator.cpp
    engine/gfx/T514_gs_buffer.cpp
    engine/gfx/T515_tex_set.cpp
    engine/gfx/pc_model_walk.cpp
    engine/input/T472_analog_curve.cpp
    engine/input/T474_control.cpp
    engine/input/T475_pad_manager.cpp
    engine/input/T476_port_base.cpp
    engine/input/T477_ps_port.cpp
    engine/input/T478_steering_ps_port.cpp
    engine/input/T479_usb_steering_port.cpp
    engine/input/T480_ieee1394_port.cpp
    engine/media/T529_mpegif.cpp
    # the G002 player's interface and pdimpeg over the native movie code
    # (gt3_media below; docs/movies.md)
    engine/media/mpeg_player_pc.cpp
    engine/pdi/T522_pdimpeg.cpp
    engine/system/T473_link_session.cpp
    engine/system/thread_util.cpp
    engine/system/scf_lock.cpp
    engine/io/hostfs_io.cpp
    engine/pdi/pdistd_misc.cpp
    engine/pdi/T519_pdicdvd.cpp
    engine/pdi/T523_pdipipe.cpp
    engine/pdi/T524_iop_load_module_base.cpp
    engine/pdi/T541_pdi1394.cpp
    engine/pdi/pdi1394_rpc.cpp
    engine/input/usb_pc.cpp
    engine/io/mcard_io.cpp
    engine/pdistd/replay_arithmetic.cpp
    engine/pdistd/fastmath.cpp
    engine/io/file_missing.cpp
    # the sound: the EE voice manager / sequencer (decomp) and the IOP clients
    # rewritten over the native SPU2 (engine/sound/native, docs/sound.md)
    engine/sound/sound_driver.cpp
    engine/sound/sound_seq.cpp
    engine/pdi/T520_pdispu2.cpp
    engine/pdi/T521_pdibgm.cpp
    # pgl, the graphics library: the decomp's C with its packet writing
    # replaced by recordings for the native renderer (gt3_render below;
    # docs/pgl.md, docs/renderer.md)
    engine/pgl/pgl_driver.cpp
    engine/pgl/pgl_core.cpp
    engine/pgl/pgl_vu0.cpp
    engine/pgl/pgl_lighting.cpp
    engine/pgl/pgl_prim.cpp
    engine/pgl/pgl_tex1.cpp
    engine/pgl/pgl_font.cpp
    engine/pgl/pgl_flare.cpp
    engine/pgl/pgl_particles.cpp
    engine/pgl/pgl_color_filter.cpp
)
add_library(gt3_engine OBJECT ${GT3_ENGINE_SOURCES})
include(${GT3PC_ROOT}/cmake/replay-arithmetic.cmake)
target_include_directories(gt3_engine PUBLIC ${GT3PC_ROOT}/include ${GT3PC_ROOT}/src)
target_compile_options(gt3_engine PRIVATE ${GT3_DECOMP_OPTIONS})
target_compile_definitions(gt3_engine PRIVATE GT3_PC=1)

include(${GT3PC_ROOT}/cmake/linux.cmake)
