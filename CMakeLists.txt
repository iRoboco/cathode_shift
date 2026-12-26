# /****************************************************************************
# Copyright (c) 2013-2014 cocos2d-x.org
# Copyright (c) 2019-present Axmol Engine contributors (see AUTHORS.md).
#
# https://axmol.dev/
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:

# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.

# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
# THE SOFTWARE.
# ****************************************************************************/

cmake_minimum_required(VERSION 3.22...4.1)

set(APP_NAME cathode_shift)

project(${APP_NAME})

if(XCODE)
  set(CMAKE_XCODE_GENERATE_TOP_LEVEL_PROJECT_ONLY TRUE)
endif()


set(_is_axmol_embed FALSE)
set(_AX_USE_PREBUILT FALSE)

set(CMAKE_MODULE_PATH
  ${CMAKE_CURRENT_SOURCE_DIR}/cmake/modules
)

# NOTE: The order of the cmake module "include(AXGame...)" statements matters
include(AXGameEngineOptions)
include(AXGameEngineSetup)

# The common cross-platforms source files and header files
file(GLOB_RECURSE GAME_HEADER
  Source/*.h Source/*.hpp
)

file(GLOB_RECURSE GAME_SOURCE
  Source/*.cpp Source/*.c
)

set(GAME_INC_DIRS
  "${CMAKE_CURRENT_SOURCE_DIR}/Source"
  "${CMAKE_CURRENT_SOURCE_DIR}/Source/World"
  "${CMAKE_CURRENT_SOURCE_DIR}/Source/Generation"
  "${CMAKE_CURRENT_SOURCE_DIR}/Source/Rendering"
  "${CMAKE_CURRENT_SOURCE_DIR}/Source/Gameplay"
  "${CMAKE_CURRENT_SOURCE_DIR}/Source/Scenes"
  "${CMAKE_CURRENT_SOURCE_DIR}/Source/UI"
  "${CMAKE_CURRENT_SOURCE_DIR}/Source/Persistence"
  "${CMAKE_CURRENT_SOURCE_DIR}/Source/3rdparty/voro++"
)

set(content_folder
  "${CMAKE_CURRENT_SOURCE_DIR}/Content"
)

if(APPLE)
  ax_mark_multi_resources(common_content_files RES_TO "Resources" FOLDERS ${content_folder})
elseif(WINDOWS)
  ax_mark_multi_resources(common_content_files RES_TO "Content" FOLDERS ${content_folder})
endif()

include(AXGameSourceSetup)

# mark app complie info and libs info
set(APP_SOURCES
  ${GAME_HEADER}
  ${GAME_SOURCE}
)

include(AXGameTargetSetup)

# mark app resources, resource will be copy auto after mark
ax_setup_app_config(${APP_NAME})

# Компиляция кастомных шейдеров в рантайм-формат (SPIR-V/MSL/GLSL)
ax_target_compile_shaders(${APP_NAME}
    FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/water.vert
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/water.frag
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/terrain.vert
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/terrain.frag
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/voronoi_terrain.vert
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/voronoi_terrain.frag
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/trace.vert
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/trace.frag
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/highlight.vert
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/preview.frag
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/glow_mask.vert
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/glow_mask.frag
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/glow_blur.vert
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/glow_blur.frag
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/glow_add.vert
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/shaders/glow_add.frag
)

# Add any libraries you need to link to the project after this point

# Default Platform-specific setup
include(AXGamePlatformSetup)

# Make sure the AXGameFinalSetup is included at the end of this file
include(AXGameFinalSetup)

# Тесты запускаются отдельно от игрового приложения.
option(CATHODE_BUILD_TESTS "Build CATHODE SHIFT tests" ON)
if(CATHODE_BUILD_TESTS)
  enable_testing()
  add_executable(chunk_data_tests Tests/chunk_data_tests.cpp Tests/chunk_task_queue_tests.cpp Source/World/ChunkJobScheduler.cpp
    Tests/chunk_store_tests.cpp Source/World/ChunkStore.cpp Tests/chunk_streaming_tests.cpp Tests/voxel_collision_tests.cpp Source/Gameplay/VoxelCollisionResolver.cpp Tests/player_motion_tests.cpp Tests/block_interactor_tests.cpp Tests/voxel_raycast_tests.cpp Tests/save_data_tests.cpp Tests/world_edits_tests.cpp Tests/chunk_work_revision_tests.cpp Tests/voxel_data_tests.cpp Tests/chunk_mesh_tests.cpp Tests/voronoi_mesh_tests.cpp Tests/chunk_mesh_pipeline_tests.cpp
    Source/Gameplay/BlockInteractor.cpp Source/Persistence/SaveData.cpp Source/Persistence/SaveFileStore.cpp Tests/save_file_store_tests.cpp Source/World/WorldEdits.cpp Source/Rendering/ChunkMeshBuilder.cpp Source/Rendering/ChunkMeshRenderer.cpp Source/World/ChunkMeshPipeline.cpp
    Source/Rendering/VoronoiMeshBuilder.cpp Source/Rendering/VoronoiMeshRenderer.cpp
    Tests/world_config_tests.cpp
    Source/3rdparty/voro++/cell.cpp Source/3rdparty/voro++/common.cpp
    "${_AX_ROOT}/3rdparty/doctest/doctest.cpp")
  target_compile_definitions(chunk_data_tests PRIVATE DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
    CATHODE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  if(MSVC)
    # Тесты тоже включают шапки axmol/fmt: без /utf-8 fmt не собирается.
    target_compile_options(chunk_data_tests PRIVATE /utf-8)
  endif()
  use_ax_compile_define(chunk_data_tests)
  target_include_directories(chunk_data_tests PRIVATE Source Source/World Source/Generation Source/Rendering Source/Gameplay Source/Persistence Source/3rdparty/voro++ "${_AX_ROOT}/3rdparty" "${_AX_ROOT}/3rdparty/doctest")
  target_link_libraries(chunk_data_tests PRIVATE ${_AX_CORE_LIB})
  if(_AX_USE_PREBUILT)
    # В prebuilt-режиме движок не собирается из исходников (add_subdirectory нет):
    # даём тестам те же include-пути, define'ы и библиотеки, что и приложению,
    # иначе не находится axmol.h.
    ax_link_cxx_prebuilt(chunk_data_tests ${_AX_ROOT} ${AX_PREBUILT_DIR})
  endif()
  if(WIN32 AND NOT _AX_USE_PREBUILT)
    ax_sync_target_dlls(chunk_data_tests)
  endif()
  add_test(NAME chunk_data COMMAND chunk_data_tests)
  set_tests_properties(chunk_data PROPERTIES TIMEOUT 30)
endif()

# CPU-замеры мешинга запускаются отдельно от игры и тестов.
option(CATHODE_BUILD_BENCHMARKS "Build CPU mesh benchmarks" OFF)
if(CATHODE_BUILD_BENCHMARKS)
  add_subdirectory(Benchmarks)
endif()
