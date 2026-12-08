!include nsDialogs.nsh

!define STUDIO_SETUP_SURFACE "0D1321"
!define STUDIO_SETUP_FIELD "182236"
!define STUDIO_SETUP_TEXT "F0F3FD"
!define STUDIO_SETUP_MUTED "C4CBE0"

; Control IDs from the NSIS stock directory and install-files dialog resources.
!define STUDIO_NSIS_INTRO 1006
!define STUDIO_NSIS_DIRECTORY 1019
!define STUDIO_NSIS_DIRECTORY_GROUP 1020
!define STUDIO_NSIS_SPACE_REQUIRED 1023
!define STUDIO_NSIS_SPACE_AVAILABLE 1024
!define STUDIO_NSIS_STATUS 1030
!define STUDIO_NSIS_PROGRESS 1004
!define STUDIO_MUI_HEADER_TITLE 1037
!define STUDIO_MUI_HEADER_SUBTITLE 1038
!define STUDIO_MUI_HEADER_IMAGE 1046

Var StudioBodyFont
Var StudioHeadingFont
Var StudioDisplayFont

Var StudioSamples
Var StudioMenu
Var StudioLicense
Var StudioSampleCheck
Var StudioDesktopCheck
Var StudioMenuCheck
Var StudioSizeLabel
Var StudioLicenseCheck
Var StudioUiReady
Var StudioUiPage

!macro StudioRenderPage page number coreKiB sampleKiB
  StrCmp $StudioUiReady 1 0 +2
    System::Call '"$PLUGINSDIR\StudioSetupUI.dll"::StudioSetupPage(p ${page}, i ${number}, i ${coreKiB}, i ${sampleKiB})'
!macroend

!macro StudioSetupLabel handle x y width height text color
  ${NSD_CreateLabel} ${x} ${y} ${width} ${height} "${text}"
  Pop ${handle}
  SetCtlColors ${handle} "${color}" "${STUDIO_SETUP_SURFACE}"
  SendMessage ${handle} ${WM_SETFONT} $StudioBodyFont 1
!macroend

!macro StudioSetupCheckbox handle x y width height text state callback
  ${NSD_CreateCheckbox} ${x} ${y} ${width} ${height} "${text}"
  Pop ${handle}
  SetCtlColors ${handle} "${STUDIO_SETUP_TEXT}" "${STUDIO_SETUP_SURFACE}"
  SendMessage ${handle} ${WM_SETFONT} $StudioBodyFont 1
  ${NSD_SetState} ${handle} ${state}
  ${NSD_OnClick} ${handle} ${callback}
!macroend

!macro StudioStyleStockControl id foreground background
  GetDlgItem $1 $0 ${id}
  SetCtlColors $1 "${foreground}" "${background}"
!macroend

!macro StudioSetupStrings language licenseTitle licenseSubtitle notices componentsTitle componentsSubtitle core samples desktop menu size scope
  LangString StudioLicenseTitle ${language} "${licenseTitle}"
  LangString StudioLicenseSubtitle ${language} "${licenseSubtitle}"
  LangString StudioNotices ${language} "${notices}"
  LangString StudioComponentsTitle ${language} "${componentsTitle}"
  LangString StudioComponentsSubtitle ${language} "${componentsSubtitle}"
  LangString StudioCoreLabel ${language} "${core}"
  LangString StudioSamplesLabel ${language} "${samples}"
  LangString StudioDesktopLabel ${language} "${desktop}"
  LangString StudioMenuLabel ${language} "${menu}"
  LangString StudioSizeText ${language} "${size}"
  LangString StudioScopeText ${language} "${scope}"
!macroend

!insertmacro StudioSetupStrings ${LANG_ENGLISH} \
  "License Agreement" "Review the MIT license and third-party notices." "Third-party licenses (offline)..." \
  "Select Components" "Choose the examples and shortcuts to include." \
  "ImGui Studio (required) — Designer, IDE and Marketplace" \
  "Sample projects and widgets" "Desktop shortcut" "Start Menu shortcuts" \
  "Estimated installed size:" "Install for all users (administrator access required)."
!insertmacro StudioSetupStrings ${LANG_SPANISH} \
  "Acuerdo de licencia" "Revisa la licencia MIT y los avisos de terceros." "Licencias de terceros (sin conexión)..." \
  "Seleccionar componentes" "Elige los ejemplos y accesos directos que quieras incluir." \
  "ImGui Studio (obligatorio) — Diseñador, IDE y Marketplace" \
  "Proyectos y widgets de ejemplo" "Acceso directo en el escritorio" "Accesos en el menú Inicio" \
  "Tamaño estimado de instalación:" "Instalación para todos los usuarios (requiere permisos de administrador)."
!insertmacro StudioSetupStrings ${LANG_SPANISHINTERNATIONAL} \
  "Acuerdo de licencia" "Revisa la licencia MIT y los avisos de terceros." "Licencias de terceros (sin conexión)..." \
  "Seleccionar componentes" "Elige los ejemplos y accesos directos que quieras incluir." \
  "ImGui Studio (obligatorio) — Diseñador, IDE y Marketplace" \
  "Proyectos y widgets de ejemplo" "Acceso directo en el escritorio" "Accesos en el menú Inicio" \
  "Tamaño estimado de instalación:" "Instalación para todos los usuarios (requiere permisos de administrador)."

!macro StudioFinishStrings language installed samples desktop menu
  LangString StudioInstalledIn ${language} "${installed}"
  LangString StudioExamplesPresent ${language} "${samples}"
  LangString StudioDesktopPresent ${language} "${desktop}"
  LangString StudioMenuPresent ${language} "${menu}"
!macroend

!insertmacro StudioFinishStrings ${LANG_ENGLISH} " was installed in:" \
  "Sample projects included." "Desktop shortcut available." "Start Menu shortcuts available."
!insertmacro StudioFinishStrings ${LANG_SPANISH} " se instaló en:" \
  "Proyectos de ejemplo incluidos." "Acceso directo disponible en el escritorio." "Accesos disponibles en el menú Inicio."
!insertmacro StudioFinishStrings ${LANG_SPANISHINTERNATIONAL} " se instaló en:" \
  "Proyectos de ejemplo incluidos." "Acceso directo disponible en el escritorio." "Accesos disponibles en el menú Inicio."

Function StudioInitSetupOptions
  StrCpy $StudioSamples ${BST_CHECKED}
  StrCpy $StudioMenu ${BST_CHECKED}
  StrCpy $INSTALL_DESKTOP ${BST_CHECKED}
  StrCpy $STARTMENU_FOLDER "ImGui Studio"
  StrCmp $StudioUpgradeDir "" done
  ReadRegStr $0 HKLM "Software\ImGui Studio\ImGui Studio" "Start Menu Folder"
  StrCmp $0 "" +2
    StrCpy $STARTMENU_FOLDER $0
  IfFileExists "$SMPROGRAMS\$STARTMENU_FOLDER\ImGui Studio.lnk" +2 0
    StrCpy $StudioMenu ${BST_UNCHECKED}
  IfFileExists "$DESKTOP\ImGui Studio.lnk" +2 0
    StrCpy $INSTALL_DESKTOP ${BST_UNCHECKED}
  IfFileExists "$StudioUpgradeDir\${STUDIO_DOC_DIRECTORY}\examples\barra-de-titulo.json" done
  StrCpy $StudioSamples ${BST_UNCHECKED}
  SectionSetFlags ${StudioExamplesSection} 0
done:
FunctionEnd

Function StudioLicensePage
  !insertmacro MUI_HEADER_TEXT "$(StudioLicenseTitle)" "$(StudioLicenseSubtitle)"
  Push "license"
  Call StudioShowHeading
  nsDialogs::Create 1018
  Pop $0
  StrCmp $0 error 0 +2
    Abort
  StrCpy $StudioUiPage $0
  SetCtlColors $0 "" "${STUDIO_SETUP_SURFACE}"
  ${NSD_CreateLabel} 0 0 100% 11u "MIT License"
  Pop $0
  SetCtlColors $0 "${STUDIO_SETUP_TEXT}" "${STUDIO_SETUP_SURFACE}"
  SendMessage $0 ${WM_SETFONT} $StudioHeadingFont 1
  nsDialogs::CreateControl EDIT ${DEFAULT_STYLES}|${WS_TABSTOP}|${WS_VSCROLL}|${ES_MULTILINE}|${ES_READONLY} ${WS_EX_CLIENTEDGE} 0 14u 100% 86u ""
  Pop $2
  SetCtlColors $2 "${STUDIO_SETUP_TEXT}" "${STUDIO_SETUP_FIELD}"
  SendMessage $2 ${WM_SETFONT} $StudioBodyFont 1

  InitPluginsDir
  SetOutPath "$PLUGINSDIR"
  ClearErrors
  File /oname=Studio-MIT.txt "${INST_DIR}\${STUDIO_DOC_DIRECTORY}\LICENSE.txt"
  IfErrors license_error
  ClearErrors
  FileOpen $0 "$PLUGINSDIR\Studio-MIT.txt" r
  IfErrors license_error
  SendMessage $2 ${EM_SETLIMITTEXT} 32767 0
license_line:
  ClearErrors
  FileRead $0 $1
  IfErrors license_read
  SendMessage $2 ${EM_REPLACESEL} 0 "STR:$1"
  Goto license_line
license_read:
  FileClose $0
  SendMessage $2 ${EM_SETSEL} 0 0
  SendMessage $2 ${EM_SCROLLCARET} 0 0

  !insertmacro StudioSetupCheckbox $StudioLicenseCheck 0 105u 100% 12u "$(^AcceptBtn)" $StudioLicense StudioLicenseChanged
  ${NSD_CreateButton} 0 122u 170u 15u "$(StudioNotices)"
  Pop $0
  ${NSD_OnClick} $0 StudioBrowseNotices
  Call StudioLicenseNext
  !insertmacro StudioRenderPage $StudioUiPage 1 0 0
  nsDialogs::Show
  Return
license_error:
  MessageBox MB_OK|MB_ICONSTOP "Could not read the bundled MIT license."
  Quit
FunctionEnd

Function StudioSkipStartMenuPage
  Abort
FunctionEnd

Function StudioStyleWindow
  SetCtlColors $HWNDPARENT "" "${STUDIO_SETUP_SURFACE}"
  System::Call 'dwmapi::DwmSetWindowAttribute(p $HWNDPARENT, i 20, *i 1, i 4)'
  System::Call 'dwmapi::DwmSetWindowAttribute(p $HWNDPARENT, i 35, *i 0x21130D, i 4)'
  System::Call 'dwmapi::DwmSetWindowAttribute(p $HWNDPARENT, i 36, *i 0xFDF3F0, i 4)'
  InitPluginsDir
  SetOutPath "$PLUGINSDIR"
  File /oname=setup-regular.ttf "${STUDIO_SETUP_REGULAR_FONT}"
  File /oname=setup-semibold.ttf "${STUDIO_SETUP_SEMIBOLD_FONT}"
  File "${STUDIO_SETUP_ART_DIRECTORY}\setup-symbols.png"
  File /oname=studio-setup-logo.png "${STUDIO_SETUP_LOGO}"
  File "${STUDIO_SETUP_UI_DLL}"
  File "${STUDIO_SETUP_ART_DIRECTORY}\setup-license.bmp"
  File "${STUDIO_SETUP_ART_DIRECTORY}\setup-components.bmp"
  File "${STUDIO_SETUP_ART_DIRECTORY}\setup-location.bmp"
  File "${STUDIO_SETUP_ART_DIRECTORY}\setup-progress.bmp"
  System::Call 'gdi32::AddFontResourceExW(w "$PLUGINSDIR\setup-regular.ttf", i 0x10, p 0) i.r0'
  System::Call 'gdi32::AddFontResourceExW(w "$PLUGINSDIR\setup-semibold.ttf", i 0x10, p 0) i.r1'
  StrCmp $0 0 stock_body
  CreateFont $StudioBodyFont "Studio Interface Text" 9 400
  Goto heading_font
stock_body:
  CreateFont $StudioBodyFont "Segoe UI" 9 400
heading_font:
  StrCmp $1 0 stock_heading
  CreateFont $StudioHeadingFont "Studio Interface Text SemiBold" 11 400
  CreateFont $StudioDisplayFont "Studio Interface Text SemiBold" 15 400
  Goto custom_ui
stock_heading:
  CreateFont $StudioHeadingFont "Segoe UI" 11 600
  CreateFont $StudioDisplayFont "Segoe UI" 15 600
custom_ui:
  System::Call '"$PLUGINSDIR\StudioSetupUI.dll"::StudioSetupInitialize(p $HWNDPARENT, w "$PLUGINSDIR", w "${VERSION}", i $LANGUAGE) i.s'
  Pop $StudioUiReady
FunctionEnd

Function StudioShowHeading
  Pop $0
  GetDlgItem $1 $HWNDPARENT ${STUDIO_MUI_HEADER_TITLE}
  SendMessage $1 ${WM_SETFONT} $StudioHeadingFont 1
  GetDlgItem $1 $HWNDPARENT ${STUDIO_MUI_HEADER_SUBTITLE}
  SendMessage $1 ${WM_SETFONT} $StudioBodyFont 1
  SetBrandingImage /IMGID=${STUDIO_MUI_HEADER_IMAGE} /RESIZETOFIT "$PLUGINSDIR\setup-$0.bmp"
FunctionEnd

Function StudioStyleBrandPage
  GetDlgItem $0 $MUI_HWND 1201
  SendMessage $0 ${WM_SETFONT} $StudioDisplayFont 1
  GetDlgItem $0 $MUI_HWND 1202
  SendMessage $0 ${WM_SETFONT} $StudioBodyFont 1
FunctionEnd

Function StudioStyleWelcome
  Call StudioStyleBrandPage
  !insertmacro StudioRenderPage $MUI_HWND 0 0 0
FunctionEnd

Function StudioStyleFinish
  Call StudioStyleBrandPage
  IfRebootFlag done
  GetDlgItem $0 $MUI_HWND 1203
  SendMessage $0 ${WM_SETFONT} $StudioBodyFont 1
  StrCpy $1 "ImGui Studio ${VERSION}$(StudioInstalledIn)$\r$\n$INSTDIR"
  StrCmp $StudioSamples ${BST_CHECKED} 0 desktop
  IfFileExists "$INSTDIR\${STUDIO_DOC_DIRECTORY}\examples\barra-de-titulo.json" 0 desktop
  StrCpy $1 "$1$\r$\n$(StudioExamplesPresent)"
desktop:
  StrCmp $INSTALL_DESKTOP ${BST_CHECKED} 0 start_menu
  IfFileExists "$DESKTOP\ImGui Studio.lnk" 0 start_menu
  StrCpy $1 "$1$\r$\n$(StudioDesktopPresent)"
start_menu:
  StrCmp $StudioMenu ${BST_CHECKED} 0 show_summary
  IfFileExists "$SMPROGRAMS\$STARTMENU_FOLDER\ImGui Studio.lnk" 0 show_summary
  StrCpy $1 "$1$\r$\n$(StudioMenuPresent)"
show_summary:
  GetDlgItem $0 $MUI_HWND 1202
  ${NSD_SetText} $0 "$1"
done:
  !insertmacro StudioRenderPage $MUI_HWND 5 0 0
FunctionEnd

Function StudioStyleDirectory
  Push "location"
  Call StudioShowHeading
  FindWindow $0 "#32770" "" $HWNDPARENT
  SetCtlColors $0 "${STUDIO_SETUP_TEXT}" "${STUDIO_SETUP_SURFACE}"
  !insertmacro StudioStyleStockControl ${STUDIO_NSIS_INTRO} ${STUDIO_SETUP_MUTED} ${STUDIO_SETUP_SURFACE}
  !insertmacro StudioStyleStockControl ${STUDIO_NSIS_DIRECTORY_GROUP} ${STUDIO_SETUP_TEXT} ${STUDIO_SETUP_SURFACE}
  !insertmacro StudioStyleStockControl ${STUDIO_NSIS_DIRECTORY} ${STUDIO_SETUP_TEXT} ${STUDIO_SETUP_FIELD}
  !insertmacro StudioStyleStockControl ${STUDIO_NSIS_SPACE_REQUIRED} ${STUDIO_SETUP_TEXT} ${STUDIO_SETUP_SURFACE}
  !insertmacro StudioStyleStockControl ${STUDIO_NSIS_SPACE_AVAILABLE} ${STUDIO_SETUP_TEXT} ${STUDIO_SETUP_SURFACE}
  !insertmacro StudioRenderPage $0 3 0 0
FunctionEnd

Function StudioStyleProgress
  Push "progress"
  Call StudioShowHeading
  FindWindow $0 "#32770" "" $HWNDPARENT
  SetCtlColors $0 "${STUDIO_SETUP_TEXT}" "${STUDIO_SETUP_SURFACE}"
  !insertmacro StudioStyleStockControl ${STUDIO_NSIS_STATUS} ${STUDIO_SETUP_TEXT} ${STUDIO_SETUP_SURFACE}
  GetDlgItem $1 $0 ${STUDIO_NSIS_PROGRESS}
  System::Call 'uxtheme::SetWindowTheme(p r1, w "", w "")'
  SendMessage $1 0x0409 0 0xE95F84 ; PBM_SETBARCOLOR in COLORREF order
  SendMessage $1 0x2001 0 0x362218 ; PBM_SETBKCOLOR
  !insertmacro StudioRenderPage $0 4 0 0
FunctionEnd

Function StudioLicenseChanged
  Pop $0
  ${NSD_GetState} $StudioLicenseCheck $StudioLicense
  Call StudioLicenseNext
FunctionEnd

Function StudioLicenseNext
  GetDlgItem $0 $HWNDPARENT 1
  EnableWindow $0 $StudioLicense
FunctionEnd

Function StudioLicenseLeave
  StrCmp $StudioLicense ${BST_CHECKED} +2
    Abort
FunctionEnd

Function StudioBrowseNotices
  Pop $0
  InitPluginsDir
  SetOutPath "$PLUGINSDIR\Studio third-party licenses"
  ClearErrors
  File /r "${INST_DIR}\${STUDIO_DOC_DIRECTORY}\third-party\*.*"
  IfErrors notices_error
  ClearErrors
  ExecShell "open" "$PLUGINSDIR\Studio third-party licenses"
  IfErrors notices_error
  Return
notices_error:
  MessageBox MB_OK|MB_ICONEXCLAMATION "Could not open the bundled third-party licenses."
FunctionEnd

Function StudioComponentsPage
  !insertmacro MUI_HEADER_TEXT "$(StudioComponentsTitle)" "$(StudioComponentsSubtitle)"
  Push "components"
  Call StudioShowHeading
  nsDialogs::Create 1018
  Pop $0
  StrCmp $0 error 0 +2
    Abort
  StrCpy $StudioUiPage $0
  SetCtlColors $0 "" "${STUDIO_SETUP_SURFACE}"
  !insertmacro StudioSetupLabel $0 0 3u 100% 21u "$(StudioCoreLabel)" "${STUDIO_SETUP_TEXT}"
  SendMessage $0 ${WM_SETFONT} $StudioHeadingFont 1
  !insertmacro StudioSetupCheckbox $StudioSampleCheck 4u 30u 100% 13u "$(StudioSamplesLabel)" $StudioSamples StudioOptionsChanged
  !insertmacro StudioSetupCheckbox $StudioDesktopCheck 4u 52u 100% 13u "$(StudioDesktopLabel)" $INSTALL_DESKTOP StudioOptionsChanged
  !insertmacro StudioSetupCheckbox $StudioMenuCheck 4u 74u 100% 13u "$(StudioMenuLabel)" $StudioMenu StudioOptionsChanged
  !insertmacro StudioSetupLabel $StudioSizeLabel 0 105u 100% 13u "" "${STUDIO_SETUP_TEXT}"
  !insertmacro StudioSetupLabel $0 0 122u 100% 16u "$(StudioScopeText)" "${STUDIO_SETUP_MUTED}"
  Call StudioShowSize
  SectionGetSize ${StudioCoreSection} $1
  SectionGetSize ${StudioExamplesSection} $2
  !insertmacro StudioRenderPage $StudioUiPage 2 $1 $2
  nsDialogs::Show
FunctionEnd

Function StudioOptionsChanged
  Pop $0
  ${NSD_GetState} $StudioSampleCheck $StudioSamples
  ${NSD_GetState} $StudioDesktopCheck $INSTALL_DESKTOP
  ${NSD_GetState} $StudioMenuCheck $StudioMenu
  SectionSetFlags ${StudioExamplesSection} $StudioSamples
  Call StudioShowSize
FunctionEnd

Function StudioShowSize
  SectionGetSize ${StudioCoreSection} $0
  StrCmp $StudioSamples ${BST_CHECKED} 0 size_label
  SectionGetSize ${StudioExamplesSection} $1
  IntOp $0 $0 + $1
size_label:
  IntOp $0 $0 + 1023
  IntOp $0 $0 / 1024
  ${NSD_SetText} $StudioSizeLabel "$(StudioSizeText) $0 MiB"
FunctionEnd

Function StudioOpenInstalled
  ; Ask the desktop shell to open the editor from the installed path.
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\${STUDIO_APP_DIRECTORY}\imgui_studio.exe"'
FunctionEnd

