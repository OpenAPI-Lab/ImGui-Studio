cmake_minimum_required(VERSION 3.21)
project(StudioPortableSetup LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT APPLE)
  message(FATAL_ERROR "This software-rendered Setup target is for Linux and macOS.")
endif()

get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
include("${root}/cmake/StudioVersion.cmake")

include(FetchContent)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(imgui URL https://codeload.github.com/ocornut/imgui/tar.gz/refs/tags/v1.93.1
  URL_HASH SHA256=ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af)
FetchContent_Declare(stb URL https://codeload.github.com/nothings/stb/tar.gz/f0569113c93ad095470c54bf34a17b36646bbbb5
  URL_HASH SHA256=4d05c96640ae3a8cbdafdad8d344b50ce610802f78aee80154acdb8e266282e0)
FetchContent_MakeAvailable(imgui stb)
find_package(SDL2 2.0.18 CONFIG REQUIRED)
find_package(Threads REQUIRED)

add_executable(studio_setup setup_main.cpp setup_files.cpp
  "${imgui_SOURCE_DIR}/imgui.cpp" "${imgui_SOURCE_DIR}/imgui_draw.cpp"
  "${imgui_SOURCE_DIR}/imgui_widgets.cpp" "${imgui_SOURCE_DIR}/imgui_tables.cpp"
  "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp"
  "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer2.cpp")
target_compile_features(studio_setup PRIVATE cxx_std_20)
target_compile_definitions(studio_setup PRIVATE SDL_MAIN_HANDLED STUDIO_SETUP_VERSION="${STUDIO_VERSION}")
target_include_directories(studio_setup PRIVATE "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends" "${stb_SOURCE_DIR}")
target_link_libraries(studio_setup PRIVATE Threads::Threads)
set_target_properties(studio_setup PROPERTIES OUTPUT_NAME "ImGui Studio Setup")
if(APPLE)
  if(NOT TARGET SDL2::SDL2-static)
    message(FATAL_ERROR "The macOS setup bundle needs the SDL2::SDL2-static SDK target.")
  endif()
  target_link_libraries(studio_setup PRIVATE SDL2::SDL2-static)
  set(app_icon "${root}/assets/app-icon.icns")
  set_source_files_properties("${app_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(studio_setup PRIVATE "${app_icon}")
  set_target_properties(studio_setup PROPERTIES MACOSX_BUNDLE ON
    MACOSX_BUNDLE_BUNDLE_NAME "ImGui Studio Setup"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.imguistudio.setup"
    MACOSX_BUNDLE_BUNDLE_VERSION "${STUDIO_VERSION_CORE}"
    MACOSX_BUNDLE_INFO_STRING "ImGui Studio Setup ${STUDIO_VERSION}"
    MACOSX_BUNDLE_ICON_FILE "app-icon.icns"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${STUDIO_VERSION_CORE}")
  set(asset_dir "ImGui Studio Setup.app/Contents/Resources/SetupAssets")
  set(payload_dir "ImGui Studio Setup.app/Contents/Resources/Payload/ImGui Studio.app")
  set(payload_entry "Contents/MacOS/ImGui Studio")
  set(CPACK_GENERATOR DragNDrop)
else()
  target_link_libraries(studio_setup PRIVATE SDL2::SDL2)
  set(asset_dir SetupAssets)
  set(payload_dir Payload)
  set(payload_entry bin/imgui_studio)
  set(CPACK_GENERATOR TGZ)
endif()
install(TARGETS studio_setup RUNTIME DESTINATION "." BUNDLE DESTINATION ".")
install(FILES "${root}/assets/ImGui_Studio_Logo_Transparent.png" "${root}/assets/app-icon.png"
  "${root}/third_party/inter/studio-regular.ttf" "${root}/third_party/inter/studio-semibold.ttf"
  "${root}/third_party/tabler-icons/tabler-outline.ttf" DESTINATION "${asset_dir}")
install(FILES "${root}/LICENSE" DESTINATION "${asset_dir}" RENAME LICENSE.txt)
install(FILES "${imgui_SOURCE_DIR}/LICENSE.txt" DESTINATION "${asset_dir}/Licenses" RENAME Dear-ImGui.txt)
install(FILES "${stb_SOURCE_DIR}/LICENSE" DESTINATION "${asset_dir}/Licenses" RENAME stb.txt)
install(FILES "${root}/third_party/inter/OFL.txt" DESTINATION "${asset_dir}/Licenses" RENAME Inter-OFL.txt)
install(FILES "${root}/third_party/tabler-icons/LICENSE" DESTINATION "${asset_dir}/Licenses" RENAME Tabler-Icons.txt)
if(EXISTS "/usr/share/doc/libsdl2-2.0-0/copyright")
  install(FILES "/usr/share/doc/libsdl2-2.0-0/copyright" DESTINATION "${asset_dir}/Licenses" RENAME SDL2-system.txt)
endif()
set(STUDIO_SETUP_PAYLOAD "" CACHE PATH "Installed editor tree or macOS app to embed in the Setup package")
set(STUDIO_SETUP_SDL_NOTICE_FILE "" CACHE FILEPATH "Reviewed notice for the selected static SDL2 SDK")
if(APPLE AND STUDIO_SETUP_PAYLOAD AND NOT EXISTS "${STUDIO_SETUP_SDL_NOTICE_FILE}")
  message(FATAL_ERROR "Set STUDIO_SETUP_SDL_NOTICE_FILE to the notice for the selected SDL2 archive before packaging.")
endif()
if(STUDIO_SETUP_SDL_NOTICE_FILE)
  install(FILES "${STUDIO_SETUP_SDL_NOTICE_FILE}" DESTINATION "${asset_dir}/Licenses" RENAME SDL2.txt)
endif()
if(STUDIO_SETUP_PAYLOAD)
  if(NOT EXISTS "${STUDIO_SETUP_PAYLOAD}/${payload_entry}")
    message(FATAL_ERROR "The Setup payload must contain ${payload_entry}.")
  endif()
  install(DIRECTORY "${STUDIO_SETUP_PAYLOAD}/" DESTINATION "${payload_dir}" USE_SOURCE_PERMISSIONS
    PATTERN ".git" EXCLUDE PATTERN ".local" EXCLUDE)
  install(FILES README.md README.es.md DESTINATION ".")
  set(CPACK_PACKAGE_NAME "ImGuiStudioSetup")
  set(CPACK_PACKAGE_VERSION "${STUDIO_VERSION}")
  set(CPACK_PACKAGE_FILE_NAME "ImGuiStudioSetup-${STUDIO_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
  set(CPACK_PACKAGE_CHECKSUM SHA256)
  include(CPack)
endif()
