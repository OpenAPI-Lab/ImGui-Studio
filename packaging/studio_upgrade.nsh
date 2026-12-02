Var StudioUpgradeDir

Function StudioDetectUpgrade
  ; Published NSIS installers run elevated and use the default 32-bit registry view.
  ReadRegStr $StudioUpgradeDir HKLM "Software\ImGui Studio\ImGui Studio" ""
  StrCmp $StudioUpgradeDir "" done
  IfFileExists "$StudioUpgradeDir\Uninstall.exe" 0 stale
  IfFileExists "$StudioUpgradeDir\bin\imgui_studio.exe" 0 stale

  StrCpy $INSTDIR $StudioUpgradeDir
  ClearErrors
  GetDLLVersion "$INSTDIR\bin\imgui_studio.exe" $0 $1
  IfErrors unknown
  IntCmpU $0 ${STUDIO_VERSION_MS} compare_low allow downgrade
compare_low:
  IntCmpU $1 ${STUDIO_VERSION_LS} same allow downgrade
allow:
  MessageBox MB_YESNO|MB_ICONQUESTION "ImGui Studio is already installed in $INSTDIR.$\r$\n$\r$\nUpdate this installation? Close ImGui Studio before continuing." /SD IDYES IDYES done
  Goto stop
same:
  MessageBox MB_YESNO|MB_ICONQUESTION "This version of ImGui Studio is already installed in $INSTDIR.$\r$\n$\r$\nReinstall it? Close ImGui Studio before continuing." /SD IDYES IDYES done
  Goto stop
downgrade:
  MessageBox MB_OK|MB_ICONSTOP "A newer version of ImGui Studio is already installed." /SD IDOK
  Goto stop
unknown:
  MessageBox MB_OK|MB_ICONSTOP "The installed ImGui Studio version could not be read." /SD IDOK
  Goto stop
stale:
  StrCpy $StudioUpgradeDir ""
done:
  Return
stop:
  SetErrorLevel 2
  Abort
FunctionEnd

Function StudioSkipUpgradeDirectoryPage
  StrCmp $StudioUpgradeDir "" fresh
  Abort
fresh:
FunctionEnd

Function StudioVerifyUpgradeReady
  StrCmp $StudioUpgradeDir "" done
  ; Image files in use by the editor cannot be opened for writing.
  System::Call 'kernel32::CreateFileW(w "$StudioUpgradeDir\bin\imgui_studio.exe", i 0x40000000, i 0, p 0, i 3, i 0, p 0) p.r0'
  StrCmp $0 -1 busy
  System::Call 'kernel32::CloseHandle(p r0)'
done:
  Return
busy:
  MessageBox MB_OK|MB_ICONSTOP "Close ImGui Studio before updating and run this installer again." /SD IDOK
  SetErrorLevel 3
  Quit
FunctionEnd

Function StudioRemoveObsoleteFiles
  StrCmp $StudioUpgradeDir "" done
  ; The original package put this localization listing one level too high.
  Delete "$INSTDIR\share\doc\ImGuiStudioNative\include\studio_locale_strings.inc"
done:
FunctionEnd
