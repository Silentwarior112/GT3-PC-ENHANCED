# Compile the original disc physics alongside the legacy PC replay arithmetic.
# Only the build machine loads this plugin. The game needs no LLVM runtime.
string(REGEX MATCH "^[0-9]+" clang_major "${CMAKE_CXX_COMPILER_VERSION}")
find_package(LLVM CONFIG REQUIRED)
if(NOT LLVM_VERSION_MAJOR EQUAL clang_major)
    message(FATAL_ERROR "Replay arithmetic needs LLVM development files matching Clang ${clang_major}. Set LLVM_DIR to that installation.")
endif()
add_library(gt3_replay_arithmetic MODULE "${GT3PC_ROOT}/tools/ee_math/replay_arithmetic.cpp")
target_include_directories(gt3_replay_arithmetic SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})
if(TARGET LLVM)
    target_link_libraries(gt3_replay_arithmetic PRIVATE LLVM)
endif()
if(NOT LLVM_ENABLE_RTTI)
    target_compile_options(gt3_replay_arithmetic PRIVATE -fno-rtti)
endif()
set_target_properties(gt3_replay_arithmetic PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/$<0:>")
add_dependencies(gt3_game gt3_replay_arithmetic)
add_dependencies(gt3_engine gt3_replay_arithmetic)

set(replay_sources engine/pdistd/fastmath.cpp)
foreach(source IN LISTS GT3_GAME_SOURCES)
    if(source MATCHES "/(car/physics/T|race/dynamics/T|race/ai/T|common/T|course/T457_|race/core/T153_)")
        list(APPEND replay_sources "${source}")
    endif()
endforeach()
# The strip builder also compiles fastmath.cpp, outside the game.
set(game_target "$<OR:$<STREQUAL:$<TARGET_PROPERTY:NAME>,gt3_game>,$<STREQUAL:$<TARGET_PROPERTY:NAME>,gt3_engine>>")
set_property(SOURCE ${replay_sources} APPEND PROPERTY COMPILE_OPTIONS
    "$<${game_target}:-include${GT3PC_ROOT}/src/engine/pdistd/replay_operations.h>"
    "$<${game_target}:-fpass-plugin=$<TARGET_FILE:gt3_replay_arithmetic>>")
set_property(SOURCE ${replay_sources} APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_BINARY_DIR}/gt3_replay_arithmetic${CMAKE_SHARED_MODULE_SUFFIX}")
