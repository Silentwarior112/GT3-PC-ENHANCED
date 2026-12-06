find_package(Vulkan 1.4 REQUIRED COMPONENTS glslc)
add_library(gt3_vulkan STATIC ${GT3PC_ROOT}/src/platform/vulkan/context.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/draw.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/targets.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/gs.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/gif.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/models.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/textures.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/texture_key.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/ownership.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/readback.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/effects.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/pgl_commands.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/pgl_state_gs.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/pgl_state_prim.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/pgl_math.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/model_layers.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/vif_model.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/gs_tex_decode.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/gs_tex1.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/gs_imgs.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/gs_tex_format.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/gs_tex_layout.cpp
    ${GT3PC_ROOT}/src/engine/pgl/native/gs_tex_space.cpp)
target_include_directories(gt3_vulkan PUBLIC ${GT3PC_ROOT}/src)
target_link_libraries(gt3_vulkan PUBLIC Vulkan::Vulkan SDL3::SDL3)
include(CMakeDependentOption)
if(GT3PC_X64_COMPONENTS AND GT3PC_FSR4)
    message(FATAL_ERROR "FSR 4.1.2 requires the standalone game build.")
endif()
cmake_dependent_option(GT3PC_FSR4 "Build AMD FSR 4.1.2 upscaling for the standalone x64 game" ON "NOT GT3PC_X64_COMPONENTS" OFF)
if(GT3PC_FSR4)
    include(${GT3PC_ROOT}/cmake/fsr4.cmake)
endif()
set(vk_shader_dir "${CMAKE_BINARY_DIR}/vulkan-shaders")
file(MAKE_DIRECTORY "${vk_shader_dir}")
set(vk_shader_outputs)
if(GT3PC_FSR4)
    set(source "${GT3PC_ROOT}/src/engine/pgl/vulkan/shaders/fsr_motion.comp")
    set(output "${vk_shader_dir}/fsr_motion.spv")
    add_custom_command(OUTPUT "${output}" COMMAND Vulkan::glslc --target-env=vulkan1.4 -O "${source}" -o "${output}"
        DEPENDS "${source}" VERBATIM)
    list(APPEND vk_shader_outputs "${output}")
    find_package(glm CONFIG REQUIRED)
    target_link_libraries(gt3_vulkan PRIVATE glm::glm)
endif()
foreach(stage vert frag)
    set(source "${GT3PC_ROOT}/src/engine/pgl/vulkan/shaders/smoke.${stage}")
    set(output "${vk_shader_dir}/smoke.${stage}.spv")
    add_custom_command(OUTPUT "${output}"
        COMMAND Vulkan::glslc --target-env=vulkan1.4 -O "${source}" -o "${output}"
        DEPENDS "${source}" VERBATIM)
    list(APPEND vk_shader_outputs "${output}")
endforeach()
foreach(stage vert frag)
    set(overlay_source "${GT3PC_ROOT}/src/engine/pgl/vulkan/shaders/overlay.${stage}")
    set(overlay_output "${vk_shader_dir}/overlay.${stage}.spv")
    add_custom_command(OUTPUT "${overlay_output}"
        COMMAND Vulkan::glslc --target-env=vulkan1.4 -O "${overlay_source}" -o "${overlay_output}"
        DEPENDS "${overlay_source}" VERBATIM)
    list(APPEND vk_shader_outputs "${overlay_output}")
endforeach()
find_program(GT3PC_DXC dxc REQUIRED)
find_program(GT3PC_SPIRV_VAL spirv-val REQUIRED)
foreach(stage vs_gs vs_vu1 vs_vu1_direct gs_vu1 ps_main ps_main_flat ps_model ps_main_fb ps_main_flat_fb ps_model_fb ps_snapshot ps_depth_copy ps_depth_color vs_full ps_present ps_pfx_color ps_plane ps_flare ps_fxaa)
    set(variant)
    if(stage STREQUAL vs_gs)
        set(profile vs_6_0)
        set(section SEC_GS)
        set(uniform_base 0)
        set(texture_base 96)
    elseif(stage MATCHES "^vs_vu1")
        set(profile vs_6_0)
        set(section SEC_VU1)
        set(uniform_base 0)
        set(texture_base 96)
    elseif(stage STREQUAL gs_vu1)
        set(profile gs_6_0)
        set(section SEC_VU1)
        set(uniform_base 0)
        set(texture_base 96)
    elseif(stage STREQUAL vs_full)
        set(profile vs_6_0)
        set(section SEC_FULL)
        set(uniform_base 0)
        set(texture_base 96)
    else()
        set(profile ps_6_0)
        set(section SEC_PS)
        if(stage STREQUAL ps_present)
            set(section SEC_PRESENT)
        elseif(stage STREQUAL ps_pfx_color)
            set(section SEC_PFX)
        elseif(stage STREQUAL ps_plane)
            set(section SEC_PLANE)
        elseif(stage STREQUAL ps_flare)
            set(section SEC_FLARE)
        elseif(stage STREQUAL ps_fxaa)
            set(section SEC_FXAA)
        elseif(stage STREQUAL ps_snapshot)
            set(section SEC_SNAPSHOT)
        endif()
        if(stage MATCHES "_fb$")
            # The destination read through the snapshot attached to the pass.
            list(APPEND variant -DFB_INPUT=1)
        endif()
        if(stage MATCHES "^ps_model")
            # Smooth-shaded models: the colour bias stays in the pixel stage.
            list(APPEND variant -DMODEL_PS=1)
        endif()
        set(uniform_base 4)
        set(texture_base 32)
    endif()
    set(source "${GT3PC_ROOT}/src/engine/pgl/native/shaders/pgl.hlsl")
    set(output "${vk_shader_dir}/${stage}.spv")
    # DXC emits SPIR-V 1.6 through its Vulkan 1.3 environment spelling.
    # Validate for 1.4; the device and runtime still require Vulkan 1.4.
    add_custom_command(OUTPUT "${output}"
        COMMAND "${GT3PC_DXC}" -spirv -fspv-target-env=vulkan1.3 -T ${profile} -E ${stage}
            -D${section}=1 -DGT3_VULKAN=1 ${variant} -fvk-use-dx-layout -fvk-stage-io-order=decl -fspv-preserve-interface
            -fvk-b-shift ${uniform_base} 0 -fvk-t-shift ${texture_base} 0 -fvk-s-shift 64 0 "${source}" -Fo "${output}"
        COMMAND "${GT3PC_SPIRV_VAL}" --target-env vulkan1.4 "${output}"
        DEPENDS "${source}" VERBATIM)
    list(APPEND vk_shader_outputs "${output}")
endforeach()
add_custom_target(gt3_vulkan_shaders DEPENDS ${vk_shader_outputs})
add_library(gt3_strip_builder STATIC
    ${GT3PC_ROOT}/src/game/car/model/T448_strip_builder.cpp
    ${GT3PC_ROOT}/src/game/car/model/brake_geometry.cpp
    ${GT3PC_ROOT}/src/game/car/model/tire_geometry.cpp
    ${GT3PC_ROOT}/src/engine/pdistd/fastmath.cpp)
target_include_directories(gt3_strip_builder PUBLIC ${GT3PC_ROOT}/include ${GT3PC_ROOT}/src)
add_executable(vulkan_test ${GT3PC_ROOT}/tools/vulkan/main.cpp ${GT3PC_ROOT}/tools/vulkan/commands.cpp
    ${GT3PC_ROOT}/tools/vulkan/models.cpp)
target_sources(vulkan_test PRIVATE ${GT3PC_ROOT}/tools/vulkan/effects.cpp ${GT3PC_ROOT}/tools/vulkan/car.cpp)
target_include_directories(vulkan_test PRIVATE ${GT3PC_ROOT}/include)
target_link_libraries(vulkan_test PRIVATE gt3_vulkan gt3_strip_builder)
target_compile_definitions(vulkan_test PRIVATE GT3PC_VULKAN_SHADER_DIR="${vk_shader_dir}")
add_dependencies(vulkan_test gt3_vulkan_shaders)

if(BUILD_TESTING)
    add_executable(model_layers_test ${GT3PC_ROOT}/tools/vulkan/model_layers_test.cpp)
    target_link_libraries(model_layers_test PRIVATE gt3_strip_builder gt3_vulkan)
    add_test(NAME model_packet_layers COMMAND model_layers_test)
    add_executable(strip_builder_test ${GT3PC_ROOT}/tools/vulkan/strip_builder_test.cpp)
    target_link_libraries(strip_builder_test PRIVATE gt3_strip_builder gt3_vulkan)
    add_test(NAME generated_strip_packets COMMAND strip_builder_test)

    add_executable(wheel_geometry_test ${GT3PC_ROOT}/tools/vulkan/wheel_geometry_test.cpp)
    target_link_libraries(wheel_geometry_test PRIVATE gt3_strip_builder gt3_vulkan)
    add_test(NAME generated_wheel_geometry COMMAND wheel_geometry_test)

    add_executable(asset_view_test ${GT3PC_ROOT}/tools/vulkan/asset_view_test.cpp)
    target_include_directories(asset_view_test PRIVATE ${GT3PC_ROOT}/include)
    target_link_libraries(asset_view_test PRIVATE gt3_vulkan)
    add_test(NAME renderer_asset_addresses COMMAND asset_view_test)

    # CPU-only cache identity checks: do not acquire the display or a GPU.
    add_executable(vulkan_texture_key_test ${GT3PC_ROOT}/tools/vulkan/texture_key_test.cpp
        ${GT3PC_ROOT}/src/engine/pgl/vulkan/texture_key.cpp
        ${GT3PC_ROOT}/src/engine/pgl/native/gs_tex_decode.cpp
        ${GT3PC_ROOT}/src/engine/pgl/native/gs_tex_format.cpp
        ${GT3PC_ROOT}/src/engine/pgl/native/gs_tex_layout.cpp
        ${GT3PC_ROOT}/src/engine/pgl/native/gs_tex_space.cpp)
    target_include_directories(vulkan_texture_key_test PRIVATE ${GT3PC_ROOT}/src)
    add_test(NAME vulkan_texture_cache COMMAND vulkan_texture_key_test)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME metrics_exporter COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${GT3PC_ROOT}/tools/metrics -v)
    endif()
endif()
