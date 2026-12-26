if(IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/axmol")
  set(_AX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/axmol")
  set(_is_axmol_embed TRUE)
  message(STATUS "Building isolated project: ${APP_NAME}")
else()
  set(_AX_ROOT "$ENV{AX_ROOT}")

  if(NOT(_AX_ROOT STREQUAL ""))
    file(TO_CMAKE_PATH ${_AX_ROOT} _AX_ROOT)
    message(STATUS "Using system env var _AX_ROOT=${_AX_ROOT}")
  else()
    message(FATAL_ERROR "Please run setup.ps1 add system env var 'AX_ROOT' to specific the engine root")
  endif()
endif()

list(APPEND CMAKE_MODULE_PATH
  ${_AX_ROOT}/cmake/Modules/
)

include(AXBuildSet)

if(NOT _is_axmol_embed)
  if((WIN32 OR LINUX) AND DEFINED AX_PREBUILT_DIR AND IS_DIRECTORY ${_AX_ROOT}/${AX_PREBUILT_DIR})
    set(_AX_USE_PREBUILT TRUE)
  endif()
endif()

if(_AX_USE_PREBUILT)
  # Prebuilt engine: AX_USE_GL / AX_GLES_PROFILE / AX_USE_METAL normally arrive from the engine cache
  # through load_cache() inside ax_link_cxx_prebuilt() (AXLinkHelpers.cmake), but that one runs in
  # AXGameFinalSetup, i.e. after ax_setup_app_config() has already created the shader compile
  # commands. Without those variables ax_target_compile_shaders() cannot pick --lang for axslcc
  # ("Shader language is not specified"), so load the prebuilt cache here, before any shader target.
  # AXSLCC_OUT_DIR belongs to this project, keep it across the load (the engine cache has its own).
  set(_AXSLCC_OUT_DIR_APP "${AXSLCC_OUT_DIR}")
  load_cache("${_AX_ROOT}/${AX_PREBUILT_DIR}" INCLUDE_INTERNALS _NUGET_PACKAGE_DIR EXCLUDE thirdparty_LIB_DEPENDS CMAKE_CXX_FLAGS_DEBUG CMAKE_C_FLAGS_DEBUG)
  set(AXSLCC_OUT_DIR "${_AXSLCC_OUT_DIR_APP}" CACHE STRING "" FORCE)
  unset(_AXSLCC_OUT_DIR_APP)
endif()

if(NOT _AX_USE_PREBUILT)
  add_subdirectory(${_AX_ROOT}/core ${ENGINE_BINARY_PATH}/axmol/core)
endif()
