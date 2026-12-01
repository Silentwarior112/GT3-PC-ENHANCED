# The new renderer uses Vulkan directly. Keep its dependency graph separate
# from the existing D3D11 backend during the migration.
find_library(GT3PC_VULKAN_LIBRARY vulkan HINTS ${CMAKE_C_IMPLICIT_LINK_DIRECTORIES} /usr/lib32 /usr/lib/i386-linux-gnu REQUIRED)
set(Vulkan_LIBRARY "${GT3PC_VULKAN_LIBRARY}" CACHE FILEPATH "Vulkan loader for the target architecture" FORCE)
find_package(Vulkan 1.4 REQUIRED COMPONENTS glslc)
add_library(gt3_vulkan STATIC ${GT3PC_ROOT}/src/platform/vulkan/context.cpp
    ${GT3PC_ROOT}/src/engine/pgl/vulkan/draw.cpp)
target_include_directories(gt3_vulkan PUBLIC ${GT3PC_ROOT}/src)
target_link_libraries(gt3_vulkan PUBLIC Vulkan::Vulkan SDL3::SDL3)
set(vk_shader_dir "${CMAKE_BINARY_DIR}/vulkan-shaders")
file(MAKE_DIRECTORY "${vk_shader_dir}")
set(vk_shader_outputs)
foreach(stage vert frag)
    set(source "${GT3PC_ROOT}/src/engine/pgl/vulkan/shaders/smoke.${stage}")
    set(output "${vk_shader_dir}/smoke.${stage}.spv")
    add_custom_command(OUTPUT "${output}"
        COMMAND Vulkan::glslc --target-env=vulkan1.4 -O "${source}" -o "${output}"
        DEPENDS "${source}" VERBATIM)
    list(APPEND vk_shader_outputs "${output}")
endforeach()
find_program(GT3PC_DXC dxc REQUIRED)
find_program(GT3PC_SPIRV_VAL spirv-val REQUIRED)
foreach(stage vs_gs ps_main)
    if(stage STREQUAL vs_gs)
        set(profile vs_6_0)
        set(section SEC_GS)
        set(uniform_base 0)
    else()
        set(profile ps_6_0)
        set(section SEC_PS)
        set(uniform_base 4)
    endif()
    set(source "${GT3PC_ROOT}/src/engine/pgl/native/shaders/pgl.hlsl")
    set(output "${vk_shader_dir}/${stage}.spv")
    # DXC emits SPIR-V 1.6 through its Vulkan 1.3 environment spelling.
    # Validate for 1.4; the device and runtime still require Vulkan 1.4.
    add_custom_command(OUTPUT "${output}"
        COMMAND "${GT3PC_DXC}" -spirv -fspv-target-env=vulkan1.3 -T ${profile} -E ${stage}
            -D${section}=1 -DGT3_VULKAN=1 -fvk-use-dx-layout -fvk-stage-io-order=decl -fspv-preserve-interface
            -fvk-b-shift ${uniform_base} 0 -fvk-t-shift 32 0 -fvk-s-shift 64 0 "${source}" -Fo "${output}"
        COMMAND "${GT3PC_SPIRV_VAL}" --target-env vulkan1.4 "${output}"
        DEPENDS "${source}" VERBATIM)
    list(APPEND vk_shader_outputs "${output}")
endforeach()
add_custom_target(gt3_vulkan_shaders DEPENDS ${vk_shader_outputs})
add_executable(vulkan_test ${GT3PC_ROOT}/tools/vulkan/main.cpp)
target_link_libraries(vulkan_test PRIVATE gt3_vulkan)
target_compile_definitions(vulkan_test PRIVATE GT3PC_VULKAN_SHADER_DIR="${vk_shader_dir}")
add_dependencies(vulkan_test gt3_vulkan_shaders)
