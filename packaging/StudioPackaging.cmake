include(GNUInstallDirs)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(studio_packaging_dir "${CMAKE_CURRENT_LIST_DIR}")
set(studio_icons "${CMAKE_CURRENT_BINARY_DIR}/studio-icons")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${studio_packaging_dir}/make_icons.py"
  "${CMAKE_CURRENT_SOURCE_DIR}/assets/app-icon.ico"
  "${CMAKE_CURRENT_SOURCE_DIR}/assets/app-icon.icns")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${studio_packaging_dir}/make_icons.py" "${studio_icons}"
  RESULT_VARIABLE icons_result
)
if(NOT icons_result STREQUAL "0")
  message(FATAL_ERROR "Could not prepare ImGui Studio icons: ${icons_result}")
endif()

set(CPACK_PACKAGE_NAME "ImGui Studio")
set(CPACK_PACKAGE_VENDOR "ImGui Studio")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native visual designer for Dear ImGui")
set(CPACK_PACKAGE_VERSION "${STUDIO_VERSION}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "ImGui Studio")
set(CPACK_PACKAGE_FILE_NAME "ImGuiStudio-${STUDIO_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/packages")
set(CPACK_PACKAGE_CHECKSUM SHA256)
set(CPACK_VERBATIM_VARIABLES YES)
get_filename_component(CPACK_RESOURCE_FILE_LICENSE "${studio_packaging_dir}/../LICENSE" ABSOLUTE)

if(WIN32)
  if(CMAKE_VERSION VERSION_LESS 3.21)
    message(FATAL_ERROR "Windows packaging requires CMake 3.21 or later to stage runtime DLLs.")
  endif()
  enable_language(RC)
  file(SHA256 "${studio_icons}/imgui-studio.ico" studio_icon_digest)
  string(CONFIGURE [=[
// Icon content @studio_icon_digest@
1 ICON "@studio_icons@/imgui-studio.ico"
1 VERSIONINFO
FILEVERSION @PROJECT_VERSION_MAJOR@,@PROJECT_VERSION_MINOR@,@PROJECT_VERSION_PATCH@,0
PRODUCTVERSION @PROJECT_VERSION_MAJOR@,@PROJECT_VERSION_MINOR@,@PROJECT_VERSION_PATCH@,0
FILEOS 0x40004
FILETYPE 0x1
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904b0"
    BEGIN
      VALUE "FileDescription", "ImGui Studio"
      VALUE "FileVersion", "@STUDIO_VERSION@"
      VALUE "ProductName", "ImGui Studio"
      VALUE "ProductVersion", "@STUDIO_VERSION@"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x0409, 1200
  END
END
]=] studio_resource @ONLY)
  file(GENERATE OUTPUT "${studio_icons}/imgui-studio.rc" CONTENT "${studio_resource}")
  target_sources(imgui_studio PRIVATE "${studio_icons}/imgui-studio.rc")
  install(TARGETS imgui_studio RUNTIME_DEPENDENCY_SET studio_runtime
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  if(TARGET extension_compiler)
    install(TARGETS extension_compiler RUNTIME_DEPENDENCY_SET studio_runtime
      RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  endif()
  get_filename_component(studio_compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
  set(studio_runtime_dirs "${studio_compiler_bin}")
  if(TARGET CURL::libcurl)
    list(APPEND studio_runtime_dirs "$<TARGET_FILE_DIR:CURL::libcurl>")
  endif()
  install(CODE [[
    if(POLICY CMP0207)
      cmake_policy(SET CMP0207 NEW)
    endif()
  ]])
  install(RUNTIME_DEPENDENCY_SET studio_runtime
    DIRECTORIES ${studio_runtime_dirs}
    PRE_EXCLUDE_REGEXES "^([Aa][Pp][Ii]|[Ee][Xx][Tt])-[Mm][Ss]-"
    POST_EXCLUDE_REGEXES "[/\\\\][Ss][Yy][Ss][Tt][Ee][Mm]32[/\\\\]" "[/\\\\][Ss][Yy][Ss][Ww][Oo][Ww]64[/\\\\]"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION "${CMAKE_INSTALL_BINDIR}")
    include(InstallRequiredSystemLibraries)
  endif()
  set(STUDIO_WINDOWS_RUNTIME_NOTICES "" CACHE PATH
    "Reviewed per-DLL notice directories for non-MSYS2 Windows packages")
  set(studio_msys_bin "")
  if(MINGW AND NOT STUDIO_WINDOWS_RUNTIME_NOTICES)
    set(studio_msys_bin "${studio_compiler_bin}")
  endif()
  set(CPACK_NSIS_COMPRESSOR "zlib")
  set(CPACK_GENERATOR "ZIP")
  set(CPACK_PACKAGE_EXECUTABLES "imgui_studio" "ImGui Studio")
  set(CPACK_CREATE_DESKTOP_LINKS "imgui_studio")
  set(CPACK_NSIS_EXECUTABLES_DIRECTORY "${CMAKE_INSTALL_BINDIR}")
  set(CPACK_NSIS_INSTALLED_ICON_NAME "${CMAKE_INSTALL_BINDIR}\\imgui_studio.exe")
  set(CPACK_NSIS_MUI_ICON "${studio_icons}/imgui-studio.ico")
  set(CPACK_NSIS_MUI_UNIICON "${studio_icons}/imgui-studio.ico")
  set(CPACK_NSIS_MANIFEST_DPI_AWARE ON)
  set(CPACK_NSIS_DISPLAY_NAME "ImGui Studio")
  set(CPACK_NSIS_WELCOME_TITLE "Welcome to ImGui Studio Setup")
  set(CPACK_NSIS_FINISH_TITLE "ImGui Studio is ready")
  set(CPACK_NSIS_BRANDING_TEXT "ImGui Studio ${STUDIO_VERSION}")
  set(studio_setup_logo "${CMAKE_CURRENT_SOURCE_DIR}/assets/ImGui_Studio_Logo_Transparent.png")
  set(studio_setup_art "${studio_icons}/setup-panel.bmp")
  set(studio_setup_header "${studio_icons}/setup-header.bmp")
  set(studio_setup_tabler "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tabler-icons/tabler-outline.ttf")
  set(studio_setup_glyph_map "${CMAKE_CURRENT_SOURCE_DIR}/src/editor/studio_glyphs.inc")
  set(studio_setup_symbols "${studio_packaging_dir}/setup/setup_symbols.inc")
  set(studio_setup_plugin_dir "${CMAKE_CURRENT_BINARY_DIR}/studio-setup-ui/bin")
  set(STUDIO_SETUP_MSVC_GENERATOR "" CACHE STRING
    "Visual Studio CMake generator for the Windows NSIS frontend, or empty to detect Visual Studio")
  configure_file("${studio_packaging_dir}/setup/prepare.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/PrepareStudioSetup.cmake" @ONLY)
  set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_CURRENT_BINARY_DIR}/PrepareStudioSetup.cmake")
  set(studio_setup_generator "${studio_packaging_dir}/make_setup_art.ps1")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${studio_setup_logo}" "${studio_setup_generator}" "${studio_setup_tabler}" "${studio_setup_glyph_map}" "${studio_setup_symbols}")
  find_program(studio_packaging_powershell NAMES powershell.exe pwsh REQUIRED)
  execute_process(COMMAND "${studio_packaging_powershell}" -NoProfile -NonInteractive -File
    "${studio_setup_generator}" -Logo "${studio_setup_logo}" -Destination "${studio_setup_art}"
    -Header "${studio_setup_header}" -Tabler "${studio_setup_tabler}" -GlyphMap "${studio_setup_glyph_map}" -Symbols "${studio_setup_symbols}"
    RESULT_VARIABLE studio_setup_result)
  if(NOT studio_setup_result STREQUAL "0")
    message(FATAL_ERROR "Could not prepare Setup artwork: ${studio_setup_result}")
  endif()
  set(CPACK_NSIS_MUI_WELCOMEFINISHPAGE_BITMAP "${studio_setup_art}")
  set(CPACK_NSIS_MUI_HEADERIMAGE "${studio_setup_header}")
  # Add hooks to the installed CPack template so its payload and uninstall stay in sync.
  set(studio_nsis_template "${CMAKE_ROOT}/Modules/Internal/CPack/NSIS.template.in")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${studio_nsis_template}")
  file(READ "${studio_nsis_template}" studio_nsis)
  string(REPLACE "\r\n" "\n" studio_nsis "${studio_nsis}")
  foreach(hook
      "  noOptionsPage:\nFunctionEnd" "  !insertmacro MUI_PAGE_DIRECTORY"
      "  @CPACK_NSIS_LICENSE_PAGE@\n  Page custom InstallOptionsPage"
      "  !insertmacro MUI_PAGE_STARTMENU Application $STARTMENU_FOLDER"
      "@CPACK_NSIS_FULL_INSTALL@" "@CPACK_NSIS_CREATE_ICONS@"
      [=[Section "-Core installation"]=] "@CPACK_NSIS_EXTRA_INSTALL_COMMANDS@\n\nSectionEnd"
      "!insertmacro MUI_RESERVEFILE_INSTALLOPTIONS")
    string(FIND "${studio_nsis}" "${hook}" hook_position)
    if(hook_position LESS 0)
      message(FATAL_ERROR "The installed CPack NSIS template is missing the Studio upgrade hook: ${hook}")
    endif()
  endforeach()
  string(REPLACE "  noOptionsPage:\nFunctionEnd"
    "  noOptionsPage:\n  Call StudioDetectUpgrade\n  Call StudioInitSetupOptions\nFunctionEnd" studio_nsis "${studio_nsis}")
  string(REPLACE "  !insertmacro MUI_PAGE_DIRECTORY"
    "  !define MUI_PAGE_CUSTOMFUNCTION_PRE StudioSkipUpgradeDirectoryPage\n  !define MUI_PAGE_CUSTOMFUNCTION_SHOW StudioStyleDirectory\n  !insertmacro MUI_PAGE_DIRECTORY"
    studio_nsis "${studio_nsis}")
  string(REPLACE "  @CPACK_NSIS_LICENSE_PAGE@\n  Page custom InstallOptionsPage"
    "  Page custom StudioLicensePage StudioLicenseLeave\n  Page custom StudioComponentsPage"
    studio_nsis "${studio_nsis}")
  string(REPLACE "  !insertmacro MUI_PAGE_INSTFILES"
    "  !define MUI_PAGE_CUSTOMFUNCTION_SHOW StudioStyleProgress\n  !insertmacro MUI_PAGE_INSTFILES"
    studio_nsis "${studio_nsis}")
  string(REPLACE "  !insertmacro MUI_PAGE_WELCOME"
    "  !define MUI_PAGE_CUSTOMFUNCTION_SHOW StudioStyleWelcome\n  !insertmacro MUI_PAGE_WELCOME"
    studio_nsis "${studio_nsis}")
  string(REPLACE "  !insertmacro MUI_PAGE_FINISH"
    "  !define MUI_PAGE_CUSTOMFUNCTION_SHOW StudioStyleFinish\n  !insertmacro MUI_PAGE_FINISH"
    studio_nsis "${studio_nsis}")
  string(REPLACE "  !insertmacro MUI_PAGE_STARTMENU Application $STARTMENU_FOLDER"
    "  !define MUI_PAGE_CUSTOMFUNCTION_PRE StudioSkipStartMenuPage\n  !insertmacro MUI_PAGE_STARTMENU Application $STARTMENU_FOLDER"
    studio_nsis "${studio_nsis}")
  string(REPLACE [=[Section "-Core installation"]=] [=[Section "-Core installation" StudioCoreSection]=]
    studio_nsis "${studio_nsis}")
  string(REPLACE "@CPACK_NSIS_FULL_INSTALL@" [=[File /r /x examples "${INST_DIR}\*.*"]=]
    studio_nsis "${studio_nsis}")
  string(REPLACE "@CPACK_NSIS_CREATE_ICONS@" [=[
  StrCmp $StudioMenu 1 0 +2
    CreateShortCut "$SMPROGRAMS\$STARTMENU_FOLDER\ImGui Studio.lnk" "$INSTDIR\${STUDIO_APP_DIRECTORY}\imgui_studio.exe"
  StrCmp $INSTALL_DESKTOP 1 0 +2
    CreateShortCut "$DESKTOP\ImGui Studio.lnk" "$INSTDIR\${STUDIO_APP_DIRECTORY}\imgui_studio.exe"
]=] studio_nsis "${studio_nsis}")
  string(REPLACE [=[  CreateDirectory "$SMPROGRAMS\$STARTMENU_FOLDER"]=]
    [=[  StrCmp $StudioMenu 1 0 +2
    CreateDirectory "$SMPROGRAMS\$STARTMENU_FOLDER"]=] studio_nsis "${studio_nsis}")
  string(REPLACE [=[  CreateShortCut "$SMPROGRAMS\$STARTMENU_FOLDER\Uninstall.lnk"]=]
    [=[  StrCmp $StudioMenu 1 0 +2
    CreateShortCut "$SMPROGRAMS\$STARTMENU_FOLDER\Uninstall.lnk"]=] studio_nsis "${studio_nsis}")
  string(REPLACE [=[  !insertmacro MUI_INSTALLOPTIONS_READ $INSTALL_DESKTOP "NSIS.InstallOptions.ini" "Field 5" "State"]=]
    "" studio_nsis "${studio_nsis}")
  set(studio_setup_ui "${studio_packaging_dir}/studio_setup_ui.nsh")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${studio_setup_ui}")
  file(READ "${studio_setup_ui}" studio_setup_functions)
  string(REPLACE "@CPACK_NSIS_EXTRA_INSTALL_COMMANDS@\n\nSectionEnd"
    [=[@CPACK_NSIS_EXTRA_INSTALL_COMMANDS@

SectionEnd

Section "-Sample projects" StudioExamplesSection
  SetOutPath "$INSTDIR\${STUDIO_DOC_DIRECTORY}\examples"
  File /r "${INST_DIR}\${STUDIO_DOC_DIRECTORY}\examples\*.*"
SectionEnd

@STUDIO_SETUP_FUNCTIONS@]=] studio_nsis "${studio_nsis}")
  string(REPLACE "@STUDIO_SETUP_FUNCTIONS@" "${studio_setup_functions}" studio_nsis "${studio_nsis}")
  set(studio_nsis_dir "${CMAKE_CURRENT_BINARY_DIR}/studio-nsis")
  file(MAKE_DIRECTORY "${studio_nsis_dir}")
  # Keep CPack placeholders intact for its configure pass.
  file(WRITE "${studio_nsis_dir}/NSIS.template.in" "${studio_nsis}")
  list(APPEND CPACK_MODULE_PATH "${studio_nsis_dir}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${studio_packaging_dir}/studio_upgrade.nsh" "${studio_packaging_dir}/studio_file_associations.nsh")
  file(READ "${studio_packaging_dir}/studio_upgrade.nsh" studio_upgrade_hooks)
  file(READ "${studio_packaging_dir}/studio_file_associations.nsh" studio_association_hooks)
  math(EXPR studio_version_ms "(${PROJECT_VERSION_MAJOR} << 16) | ${PROJECT_VERSION_MINOR}")
  math(EXPR studio_version_ls "${PROJECT_VERSION_PATCH} << 16")
  string(REPLACE "/" "\\" studio_setup_docdir "${CMAKE_INSTALL_DOCDIR}")
  string(REPLACE "/" "\\" studio_setup_font_root "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
  string(REPLACE "/" "\\" studio_setup_art_root "${studio_icons}")
  string(REPLACE "/" "\\" studio_setup_logo_path "${studio_setup_logo}")
  string(REPLACE "/" "\\" studio_setup_plugin_path "${studio_setup_plugin_dir}/StudioSetupUI.dll")
  set(CPACK_NSIS_EXTRA_PREINSTALL_COMMANDS "Call StudioVerifyUpgradeReady")
  set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS "Call StudioRemoveObsoleteFiles\nCall StudioRegisterProjectType")
  set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS "Call un.StudioUnregisterProjectType")
  string(CONCAT CPACK_NSIS_DEFINES
    "  !define STUDIO_VERSION_MS ${studio_version_ms}\n"
    "  !define STUDIO_VERSION_LS ${studio_version_ls}\n"
    "  !define STUDIO_APP_DIRECTORY \"${CMAKE_INSTALL_BINDIR}\"\n"
    "  !define STUDIO_DOC_DIRECTORY \"${studio_setup_docdir}\"\n"
    "  !define STUDIO_SETUP_REGULAR_FONT \"${studio_setup_font_root}\\inter\\studio-regular.ttf\"\n"
    "  !define STUDIO_SETUP_SEMIBOLD_FONT \"${studio_setup_font_root}\\inter\\studio-semibold.ttf\"\n"
    "  !define STUDIO_SETUP_ART_DIRECTORY \"${studio_setup_art_root}\"\n"
    "  !define STUDIO_SETUP_LOGO \"${studio_setup_logo_path}\"\n"
    "  !define STUDIO_SETUP_UI_DLL \"${studio_setup_plugin_path}\"\n"
    [=[
  !define MUI_BGCOLOR "0D1321"
  !define MUI_TEXTCOLOR "F0F3FD"
  !define MUI_INSTFILESPAGE_COLORS "EEF2FC 182236"
  !define MUI_CUSTOMFUNCTION_GUIINIT StudioStyleWindow
  Caption "ImGui Studio Setup"
  SetFont "Segoe UI" 9
  ShowInstDetails hide
  !define MUI_WELCOMEPAGE_TEXT "Set up ImGui Studio ${VERSION}.\r\n\r\nDesign interfaces, edit source code and build with Dear ImGui."
  !define MUI_FINISHPAGE_TEXT "ImGui Studio ${VERSION} was installed in:\r\n\r\n$INSTDIR"
  !define MUI_FINISHPAGE_RUN
  !define MUI_FINISHPAGE_RUN_FUNCTION StudioOpenInstalled
  !define MUI_FINISHPAGE_RUN_TEXT "Launch ImGui Studio"
  !define MUI_FINISHPAGE_RUN_NOTCHECKED
  !define MUI_FINISHPAGE_TEXT_LARGE
]=]
    "${studio_upgrade_hooks}\n"
    "${studio_association_hooks}\n"
    "  VIProductVersion \"${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}.0\"\n"
    "  VIAddVersionKey /LANG=1033 \"ProductName\" \"ImGui Studio\"\n"
    "  VIAddVersionKey /LANG=1033 \"FileDescription\" \"ImGui Studio Installer\"\n"
    "  VIAddVersionKey /LANG=1033 \"ProductVersion\" \"${STUDIO_VERSION}\"\n"
    "  VIAddVersionKey /LANG=1033 \"FileVersion\" \"${STUDIO_VERSION}\"\n")
elseif(APPLE)
  set(studio_icon "${studio_icons}/imgui-studio.icns")
  set_source_files_properties("${studio_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(imgui_studio PRIVATE "${studio_icon}")
  set_target_properties(imgui_studio PROPERTIES MACOSX_BUNDLE_ICON_FILE "imgui-studio.icns")
  install(TARGETS imgui_studio BUNDLE DESTINATION ".")
  set(CPACK_GENERATOR "DragNDrop")
  set(studio_docdir "ImGui Studio.app/Contents/Resources")
  set(STUDIO_MACOS_VULKAN_RUNTIME "" CACHE PATH
    "Audited folder with the Vulkan loader, MoltenVK, its ICD manifest, and redistribution notices")
  if(NOT STUDIO_MACOS_VULKAN_RUNTIME)
    message(FATAL_ERROR "For a macOS package, set STUDIO_MACOS_VULKAN_RUNTIME to an audited Vulkan runtime.")
  endif()
  set(studio_runtime_files libvulkan.1.dylib libMoltenVK.dylib MoltenVK_icd.json)
  foreach(runtime_file IN LISTS studio_runtime_files)
    if(NOT EXISTS "${STUDIO_MACOS_VULKAN_RUNTIME}/${runtime_file}")
      message(FATAL_ERROR "Missing ${runtime_file} in STUDIO_MACOS_VULKAN_RUNTIME.")
    endif()
  endforeach()
  file(GLOB studio_runtime_notices LIST_DIRECTORIES false
    "${STUDIO_MACOS_VULKAN_RUNTIME}/notices/*")
  if(NOT studio_runtime_notices)
    message(FATAL_ERROR "Supply redistribution notices in STUDIO_MACOS_VULKAN_RUNTIME/notices.")
  endif()
  file(READ "${STUDIO_MACOS_VULKAN_RUNTIME}/MoltenVK_icd.json" studio_mvk_manifest)
  set(studio_mvk_path "\"library_path\"[ \t\r\n]*:[ \t\r\n]*\"[^\"]+\"")
  if(NOT studio_mvk_manifest MATCHES "${studio_mvk_path}")
    message(FATAL_ERROR "The MoltenVK manifest is missing ICD.library_path.")
  endif()
  string(REGEX REPLACE "${studio_mvk_path}"
    "\"library_path\": \"../../../Frameworks/libMoltenVK.dylib\"" studio_mvk_manifest "${studio_mvk_manifest}")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/MoltenVK_icd.json" "${studio_mvk_manifest}")
  # Follow SDK symlinks when staging just the two runtime binaries.
  foreach(runtime_file IN ITEMS libvulkan.1.dylib libMoltenVK.dylib)
    get_filename_component(studio_runtime_binary "${STUDIO_MACOS_VULKAN_RUNTIME}/${runtime_file}" REALPATH)
    install(FILES "${studio_runtime_binary}" DESTINATION "ImGui Studio.app/Contents/Frameworks"
      RENAME "${runtime_file}")
  endforeach()
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/MoltenVK_icd.json"
    DESTINATION "${studio_docdir}/vulkan/icd.d")
  install(FILES ${studio_runtime_notices} DESTINATION "${studio_docdir}/third-party/vulkan-macos")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  install(TARGETS imgui_studio RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  configure_file("${studio_packaging_dir}/imgui-studio.desktop"
    "${CMAKE_CURRENT_BINARY_DIR}/imgui-studio.desktop" COPYONLY)
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/imgui-studio.desktop" DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
  install(FILES "${studio_icons}/imgui-studio.png" DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps")
  install(FILES "${studio_packaging_dir}/imgui-studio-isfs.xml" DESTINATION "${CMAKE_INSTALL_DATADIR}/mime/packages")
  install(FILES "${studio_icons}/imgui-studio.png"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/mimetypes"
    RENAME "application-vnd.imguistudio.isfs.png")
  set(STUDIO_PACKAGE_MAINTAINER "ImGui Studio (local build)" CACHE STRING "DEB maintainer name and contact")
  set(CPACK_GENERATOR "DEB")
  set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
  set(CPACK_DEBIAN_PACKAGE_NAME "imgui-studio")
  set(CPACK_DEBIAN_PACKAGE_VERSION "${STUDIO_DEBIAN_VERSION}")
  set(studio_docdir "${CMAKE_INSTALL_DATAROOTDIR}/doc/${CPACK_DEBIAN_PACKAGE_NAME}")
  set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")
  set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${STUDIO_PACKAGE_MAINTAINER}")
  set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
  # GLFW loads these backend libraries at runtime, outside dpkg-shlibdeps' view.
  # Studio discovers the runtime loader through GLFW, so dpkg-shlibdeps cannot find it.
  set(studio_deb_backend_dependencies libvulkan1 shared-mime-info)
  if(GLFW_BUILD_WAYLAND)
    list(APPEND studio_deb_backend_dependencies libwayland-client0 libwayland-cursor0 libwayland-egl1 libxkbcommon0)
  endif()
  if(GLFW_BUILD_X11)
    list(APPEND studio_deb_backend_dependencies libx11-6 libx11-xcb1 libxcursor1 libxi6 libxinerama1 libxrandr2 libxrender1)
  endif()
  if(TARGET PkgConfig::STUDIO_LIBSECRET)
    # dpkg-shlibdeps cannot infer the package name when libsecret comes from an extracted SDK.
    list(APPEND CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS ${STUDIO_LIBSECRET_LIBRARY_DIRS})
    list(APPEND studio_deb_backend_dependencies "libsecret-1-0 (>= 0.19.1)")
  endif()
  if(CPACK_DEBIAN_PACKAGE_DEPENDS)
    list(PREPEND studio_deb_backend_dependencies "${CPACK_DEBIAN_PACKAGE_DEPENDS}")
  endif()
  list(JOIN studio_deb_backend_dependencies ", " CPACK_DEBIAN_PACKAGE_DEPENDS)
else()
  install(TARGETS imgui_studio RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  set(CPACK_GENERATOR "TGZ")
endif()

if(NOT studio_docdir)
  set(studio_docdir "${CMAKE_INSTALL_DOCDIR}")
endif()
if(APPLE)
  set(studio_notices_relative "../Resources")
else()
  get_filename_component(studio_full_docdir "${studio_docdir}" ABSOLUTE
    BASE_DIR "${CMAKE_INSTALL_PREFIX}")
  file(RELATIVE_PATH studio_notices_relative "${CMAKE_INSTALL_FULL_BINDIR}" "${studio_full_docdir}")
endif()
target_compile_definitions(imgui_studio PRIVATE STUDIO_INSTALLED_NOTICES="${studio_notices_relative}")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/.all-contributorsrc"
  DESTINATION "${studio_docdir}" RENAME contributors.json)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  install(FILES "${CPACK_RESOURCE_FILE_LICENSE}" DESTINATION "${studio_docdir}" RENAME copyright)
else()
  install(FILES "${CPACK_RESOURCE_FILE_LICENSE}" DESTINATION "${studio_docdir}" RENAME LICENSE.txt)
endif()
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/README.md" "${CMAKE_CURRENT_SOURCE_DIR}/README.es.md"
  "${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md" "${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.es.md"
  "${CMAKE_CURRENT_SOURCE_DIR}/CONTRIBUTING.md"
  "${CMAKE_CURRENT_SOURCE_DIR}/CONTRIBUTING.es.md" "${CMAKE_CURRENT_SOURCE_DIR}/SECURITY.md"
  "${CMAKE_CURRENT_SOURCE_DIR}/SECURITY.es.md" DESTINATION "${studio_docdir}")
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/docs/" DESTINATION "${studio_docdir}/docs"
  FILES_MATCHING PATTERN "*.md")
set(studio_screenshots "${CMAKE_CURRENT_SOURCE_DIR}/docs/images/screenshots")
install(FILES
  "${studio_screenshots}/welcome.webp"
  "${studio_screenshots}/designer.webp"
  "${studio_screenshots}/ide.webp"
  "${studio_screenshots}/marketplace.webp"
  DESTINATION "${studio_docdir}/docs/images/screenshots")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/include/imguistudio/localization/studio_locale_strings.inc"
  DESTINATION "${studio_docdir}/include/imguistudio/localization")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/examples/barra-y-lienzo-libre.json" DESTINATION "${studio_docdir}/examples")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/examples/tarjeta-de-proceso.widget.json" DESTINATION "${studio_docdir}/examples")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/examples/estado-y-progreso.json" DESTINATION "${studio_docdir}/examples")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/examples/barra-de-titulo.json" DESTINATION "${studio_docdir}/examples")
install(FILES
  "${CMAKE_CURRENT_SOURCE_DIR}/examples/title-bar-action/README.md"
  "${CMAKE_CURRENT_SOURCE_DIR}/examples/title-bar-action/README.es.md"
  "${CMAKE_CURRENT_SOURCE_DIR}/examples/title-bar-action/title_bar_help.hpp"
  DESTINATION "${studio_docdir}/examples/title-bar-action")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/examples/vulkan-imagenes.json" DESTINATION "${studio_docdir}/examples")
install(FILES "${imgui_SOURCE_DIR}/LICENSE.txt" DESTINATION "${studio_docdir}/third-party" RENAME Dear-ImGui.txt)
install(FILES "${studio_knobs}/LICENSE" DESTINATION "${studio_docdir}/third-party" RENAME imgui-knobs.txt)
install(FILES "${glfw_SOURCE_DIR}/LICENSE.md" DESTINATION "${studio_docdir}/third-party" RENAME GLFW.md)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tabler-icons/LICENSE"
  DESTINATION "${studio_docdir}/third-party" RENAME Tabler-Icons.txt)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/third_party/inter/OFL.txt"
  DESTINATION "${studio_docdir}/third-party" RENAME Inter-OFL.txt)
install(FILES "${stb_SOURCE_DIR}/LICENSE" DESTINATION "${studio_docdir}/third-party" RENAME stb.txt)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nlohmann/LICENSE.MIT"
  DESTINATION "${studio_docdir}/third-party" RENAME nlohmann-json.txt)

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tree-sitter/"
  DESTINATION "${studio_docdir}/third-party/tree-sitter")

set(studio_legal "${CMAKE_CURRENT_SOURCE_DIR}/third_party/licenses")
if(TARGET extension_compiler)
  if(NOT WIN32)
    install(TARGETS extension_compiler RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  endif()
  install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/imguistudio/isep/"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/imguistudio/isep" FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
  install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/imguistudio/isep/"
    DESTINATION "${studio_docdir}/isep" FILES_MATCHING PATTERN "*.md")
  set(ISEP_SODIUM_LICENSE "" CACHE FILEPATH "License from the selected libsodium distribution")
  if(NOT EXISTS "${ISEP_SODIUM_LICENSE}")
    message(FATAL_ERROR "Set ISEP_SODIUM_LICENSE to the license for the selected libsodium 1.0.22 distribution.")
  endif()
  install(FILES "${ISEP_SODIUM_LICENSE}" DESTINATION "${studio_docdir}/third-party" RENAME libsodium.txt)
  install(FILES "${isep_zstd_SOURCE_DIR}/LICENSE" DESTINATION "${studio_docdir}/third-party" RENAME Zstandard.txt)
  install(FILES "${isep_double_SOURCE_DIR}/LICENSE" DESTINATION "${studio_docdir}/third-party" RENAME double-conversion.txt)
endif()
install(FILES
  "${studio_legal}/INDEX.md"
  "${studio_legal}/PicoSHA2.txt"
  "${studio_legal}/CC-BY-4.0.txt"
  "${studio_legal}/Dear-ImGui-OpenGL-loader.txt"
  "${studio_legal}/Dear-ImGui-stb.txt"
  "${studio_legal}/GLFW-Wayland-Protocols.txt"
  "${studio_legal}/ProggyClean.txt"
  DESTINATION "${studio_docdir}/third-party")
if(WIN32)
  install(FILES "${studio_legal}/NSIS.txt" DESTINATION "${studio_docdir}/third-party")
  string(CONFIGURE [=[
    execute_process(
      COMMAND "@Python3_EXECUTABLE@" "@studio_packaging_dir@/windows_runtime_licenses.py" stage
        --bin "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/@CMAKE_INSTALL_BINDIR@"
        --notices "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/@studio_docdir@/third-party"
        --asset "@CPACK_PACKAGE_FILE_NAME@-CorrespondingSource.zip"
        --msys-bin "@studio_msys_bin@" --custom "@STUDIO_WINDOWS_RUNTIME_NOTICES@"
      RESULT_VARIABLE status
    )
    if(NOT status STREQUAL "0")
      message(FATAL_ERROR "Could not stage the legal files for the Windows runtime.")
    endif()
  ]=] studio_runtime_licenses @ONLY)
  install(CODE "${studio_runtime_licenses}")
endif()

# CPack stages binary targets. A source archive must come from a reviewed Git tree.
set(CPACK_SOURCE_INSTALLED_DIRECTORIES "")
include(CPack)
file(WRITE "${CPACK_SOURCE_OUTPUT_CONFIG_FILE}" [=[
message(FATAL_ERROR "Create source archives with git archive from a reviewed commit.")
]=])

if(NOT CMAKE_CROSSCOMPILING)
  set(studio_package_test "${Python3_EXECUTABLE}" "${studio_packaging_dir}/verify_package.py"
    --build "${CMAKE_BINARY_DIR}" --cpack "${CMAKE_CPACK_COMMAND}" "--config=$<CONFIG>")
  if(WIN32)
    add_test(NAME WindowsZipPackageTest COMMAND ${studio_package_test} --format ZIP)
    set_tests_properties(WindowsZipPackageTest PROPERTIES TIMEOUT 150)
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_program(STUDIO_DPKG dpkg)
    find_program(STUDIO_DPKG_DEB dpkg-deb)
    find_program(STUDIO_FAKEROOT fakeroot)
    if(STUDIO_DPKG AND STUDIO_DPKG_DEB AND STUDIO_FAKEROOT)
      if(TARGET PkgConfig::STUDIO_LIBSECRET)
        list(APPEND studio_package_test --require-libsecret)
      endif()
      add_test(NAME LinuxDebPackageTest COMMAND ${studio_package_test} --format DEB
        --dpkg "${STUDIO_DPKG}" --dpkg-deb "${STUDIO_DPKG_DEB}" --fakeroot "${STUDIO_FAKEROOT}")
      set_tests_properties(LinuxDebPackageTest PROPERTIES TIMEOUT 180)
    else()
      message(STATUS "DEB package lifecycle test requires dpkg, dpkg-deb and fakeroot")
    endif()
  endif()
endif()
