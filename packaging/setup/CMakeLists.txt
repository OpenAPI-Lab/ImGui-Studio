cmake_minimum_required(VERSION 3.21)
project(StudioSetupPresentation LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "The NSIS setup presentation requires a 32-bit Windows MSVC toolchain.")
endif()

add_library(StudioSetupUI SHARED setup_paint.cpp setup_window.cpp)
target_compile_features(StudioSetupUI PRIVATE cxx_std_20)
target_compile_definitions(StudioSetupUI PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(StudioSetupUI PRIVATE /W4 /utf-8)
target_link_libraries(StudioSetupUI PRIVATE comctl32 gdiplus gdi32 user32 uxtheme)
target_link_options(StudioSetupUI PRIVATE
  "/EXPORT:StudioSetupInitialize=_StudioSetupInitialize@16"
  "/EXPORT:StudioSetupPage=_StudioSetupPage@16")
set_target_properties(StudioSetupUI PROPERTIES
  MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
  RUNTIME_OUTPUT_DIRECTORY_RELEASE "${STUDIO_SETUP_OUTPUT_DIRECTORY}")
