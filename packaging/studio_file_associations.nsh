!define STUDIO_ISFS_PROGID "ImGuiStudio.Project"
!define STUDIO_ISFS_OPENKEY "Software\Classes\${STUDIO_ISFS_PROGID}\shell\open\command"
!define STUDIO_ISFS_CHOICE "Software\Classes\.isfs\OpenWithProgids"

Function StudioRegisterProjectType
  Push $0
  Push $1
  StrCpy $1 '"$INSTDIR\${STUDIO_APP_DIRECTORY}\imgui_studio.exe" --open "%1"'
  ReadRegStr $0 HKLM "${STUDIO_ISFS_OPENKEY}" ""
  StrCmp $0 "" register
  StrCmp $0 $1 register done
register:
  WriteRegStr HKLM "Software\Classes\${STUDIO_ISFS_PROGID}" "" "ImGui Studio Project"
  WriteRegStr HKLM "Software\Classes\${STUDIO_ISFS_PROGID}" "AllowSilentDefaultTakeOver" ""
  WriteRegStr HKLM "Software\Classes\${STUDIO_ISFS_PROGID}\DefaultIcon" "" '"$INSTDIR\${STUDIO_APP_DIRECTORY}\imgui_studio.exe",0'
  WriteRegStr HKLM "${STUDIO_ISFS_OPENKEY}" "" "$1"
  WriteRegStr HKLM "${STUDIO_ISFS_CHOICE}" "${STUDIO_ISFS_PROGID}" ""
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
done:
  Pop $1
  Pop $0
FunctionEnd

Function un.StudioUnregisterProjectType
  Push $0
  Push $1
  StrCpy $1 '"$INSTDIR\${STUDIO_APP_DIRECTORY}\imgui_studio.exe" --open "%1"'
  ReadRegStr $0 HKLM "${STUDIO_ISFS_OPENKEY}" ""
  StrCmp $0 $1 0 done
  DeleteRegValue HKLM "${STUDIO_ISFS_CHOICE}" "${STUDIO_ISFS_PROGID}"
  DeleteRegKey /ifempty HKLM "${STUDIO_ISFS_CHOICE}"
  DeleteRegValue HKLM "${STUDIO_ISFS_OPENKEY}" ""
  DeleteRegKey /ifempty HKLM "${STUDIO_ISFS_OPENKEY}"
  DeleteRegKey /ifempty HKLM "Software\Classes\${STUDIO_ISFS_PROGID}\shell\open"
  DeleteRegKey /ifempty HKLM "Software\Classes\${STUDIO_ISFS_PROGID}\shell"
  StrCpy $1 '"$INSTDIR\${STUDIO_APP_DIRECTORY}\imgui_studio.exe",0'
  ReadRegStr $0 HKLM "Software\Classes\${STUDIO_ISFS_PROGID}\DefaultIcon" ""
  StrCmp $0 $1 0 skip_icon
  DeleteRegValue HKLM "Software\Classes\${STUDIO_ISFS_PROGID}\DefaultIcon" ""
  DeleteRegKey /ifempty HKLM "Software\Classes\${STUDIO_ISFS_PROGID}\DefaultIcon"
skip_icon:
  ReadRegStr $0 HKLM "Software\Classes\${STUDIO_ISFS_PROGID}" ""
  StrCmp $0 "ImGui Studio Project" 0 skip_name
  DeleteRegValue HKLM "Software\Classes\${STUDIO_ISFS_PROGID}" ""
skip_name:
  DeleteRegValue HKLM "Software\Classes\${STUDIO_ISFS_PROGID}" "AllowSilentDefaultTakeOver"
  DeleteRegKey /ifempty HKLM "Software\Classes\${STUDIO_ISFS_PROGID}"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
done:
  Pop $1
  Pop $0
FunctionEnd
