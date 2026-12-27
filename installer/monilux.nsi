; Per-user installer: no administrator rights, silent with /S.
; makensis /DVERSION=0.1.0 installer\monilux.nsi   (after the release build)
;
; To sign the uninstaller as well it has to exist first: /DUNINSTALLER_ONLY makes a program that
; only writes uninstall.exe beside itself, and /DUNINSTALLER=<path> packs the signed one.
Unicode true
!include "MUI2.nsh"

!ifndef VERSION
  !error "Pass the version: /DVERSION=x.y.z"
!endif
!define APP "Monilux"
!ifndef PROGRAM
  !define PROGRAM "..\build\Release\${APP}.exe"
!endif
!define UNINSTALL "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP}"
!define RUN "Software\Microsoft\Windows\CurrentVersion\Run"

Name "${APP}"
!ifdef UNINSTALLER_ONLY
  OutFile "..\build\write-uninstaller.exe"
  SilentInstall silent
!else
  OutFile "..\build\${APP}-${VERSION}-setup.exe"
!endif
InstallDir "$LOCALAPPDATA\Programs\${APP}"
RequestExecutionLevel user
SetCompressor /SOLID lzma

VIProductVersion "${VERSION}.0"
VIFileVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APP}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "${APP} Setup"
VIAddVersionKey "CompanyName" "Muhammet Ali Songur"
VIAddVersionKey "LegalCopyright" "Copyright (c) Muhammet Ali Songur, MIT License"

!define MUI_ICON "..\res\monilux.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP}.exe"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\LICENSE"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!ifndef UNINSTALLER
  !insertmacro MUI_UNPAGE_CONFIRM
  !insertmacro MUI_UNPAGE_INSTFILES
!endif
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Turkish"
!insertmacro MUI_LANGUAGE "German"
!insertmacro MUI_LANGUAGE "French"
!insertmacro MUI_LANGUAGE "Spanish"
!insertmacro MUI_LANGUAGE "PortugueseBR"
!insertmacro MUI_LANGUAGE "Russian"
!insertmacro MUI_LANGUAGE "Japanese"
!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "Hindi"
!insertmacro MUI_LANGUAGE "Arabic"

; A running copy holds its file open; its hidden window closes it cleanly.
!macro CloseRunning
  FindWindow $0 "Monilux.Main"
  ${If} $0 <> 0
    SendMessage $0 0x10 0 0 /TIMEOUT=5000
    Sleep 1000
  ${EndIf}
!macroend

!ifdef UNINSTALLER_ONLY
Function .onInit
  WriteUninstaller "$EXEDIR\uninstall.exe"
  Quit
FunctionEnd
!endif

Section
  !insertmacro CloseRunning
  SetOutPath "$INSTDIR"
  File "/oname=${APP}.exe" "${PROGRAM}"
  File "..\LICENSE"
  !ifdef UNINSTALLER
    File "/oname=uninstall.exe" "${UNINSTALLER}"
  !else
    WriteUninstaller "$INSTDIR\uninstall.exe"
  !endif
  CreateShortcut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\${APP}.exe"
  WriteRegStr HKCU "${UNINSTALL}" "DisplayName" "${APP}"
  WriteRegStr HKCU "${UNINSTALL}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL}" "DisplayIcon" "$INSTDIR\${APP}.exe"
  WriteRegStr HKCU "${UNINSTALL}" "Publisher" "Muhammet Ali Songur"
  WriteRegStr HKCU "${UNINSTALL}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${UNINSTALL}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINSTALL}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL}" "NoRepair" 1
SectionEnd

; With /DUNINSTALLER the finished one is packed, so its script is left out.
!ifndef UNINSTALLER
; Settings in %APPDATA%\Monilux stay: they are the user's.
Section "Uninstall"
  !insertmacro CloseRunning
  Delete "$INSTDIR\${APP}.exe"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${APP}.lnk"
  DeleteRegValue HKCU "${RUN}" "${APP}"
  DeleteRegKey HKCU "${UNINSTALL}"
SectionEnd
!endif
