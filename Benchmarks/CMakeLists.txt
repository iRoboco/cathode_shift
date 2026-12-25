# Оптимизируем измеряемый код, сохраняя совместимость с Debug-библиотеками Axmol.
if(MSVC)
  string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
  string(REPLACE "/Od" "/O2" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
  string(REPLACE "/Ob0" "/Ob2" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()

add_executable(chunk_mesh_benchmark chunk_mesh_benchmark.cpp
  ../Source/Rendering/ChunkMeshBuilder.cpp ../Source/Rendering/ChunkMeshRenderer.cpp)
target_include_directories(chunk_mesh_benchmark PRIVATE
  ../Source ../Source/World ../Source/Generation ../Source/Rendering "${_AX_ROOT}/3rdparty")
target_link_libraries(chunk_mesh_benchmark PRIVATE ${_AX_CORE_LIB})
if(WIN32)
  ax_sync_target_dlls(chunk_mesh_benchmark)
endif()
