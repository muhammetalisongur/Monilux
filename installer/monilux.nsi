; Per-user installer: no administrator rights, silent with /S. With /UPDATE, as Monilux itself
; runs it, only the progress is shown and the new program is started.
; Built by tools\package.ps1, which also draws the picture of the first and the last page.
;
; To sign the uninstaller as well it has to exist first: /DUNINSTALLER_OUT=<path> puts a copy of it
; there while compiling, and /DUNINSTALLER=<path> packs the signed one.
Unicode true
!include "MUI2.nsh"
!include "FileFunc.nsh"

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
OutFile "..\build\${APP}-${VERSION}-setup.exe"
!ifdef UNINSTALLER_OUT
  !uninstfinalize 'cmd /c copy /y "%1" "${UNINSTALLER_OUT}"' = 0
!endif
InstallDir "$LOCALAPPDATA\Programs\${APP}"
RequestExecutionLevel user
ManifestDPIAware true
ShowInstDetails nevershow
BrandingText "${APP} ${VERSION}"
SetCompressor /SOLID lzma

VIProductVersion "${VERSION}.0"
VIFileVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APP}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "${APP} Setup"
VIAddVersionKey "CompanyName" "Muhammet Ali Songur"
VIAddVersionKey "LegalCopyright" "Copyright (c) Muhammet Ali Songur, GPL-3.0-or-later"

!define MUI_ICON "..\res\monilux.ico"
!define MUI_UNICON "..\res\monilux.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "..\build\setup-side.bmp"
!define MUI_WELCOMEPAGE_TITLE "$(WelcomeTitle)"
!define MUI_WELCOMEPAGE_TEXT "$(WelcomeText)"
!define MUI_FINISHPAGE_TITLE "$(FinishTitle)"
!define MUI_FINISHPAGE_TEXT "$(FinishText)"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP}.exe"
!define MUI_FINISHPAGE_RUN_TEXT "$(FinishRun)"
Var Update
!define MUI_PAGE_CUSTOMFUNCTION_PRE SkipInUpdate
!insertmacro MUI_PAGE_WELCOME
!define MUI_PAGE_CUSTOMFUNCTION_PRE SkipInUpdate
!insertmacro MUI_PAGE_LICENSE "..\LICENSE"
!insertmacro MUI_PAGE_INSTFILES
!define MUI_PAGE_CUSTOMFUNCTION_PRE SkipInUpdate
!insertmacro MUI_PAGE_FINISH
!ifndef UNINSTALLER
  Var DeleteBox
  Var DeleteSettings
  !define MUI_UNWELCOMEFINISHPAGE_BITMAP "..\build\setup-side.bmp"
  !define MUI_WELCOMEPAGE_TITLE "$(RemoveTitle)"
  !define MUI_WELCOMEPAGE_TEXT " "
  !define MUI_PAGE_CUSTOMFUNCTION_SHOW un.ShowRemove
  !define MUI_PAGE_CUSTOMFUNCTION_LEAVE un.LeaveRemove
  !insertmacro MUI_UNPAGE_WELCOME
  !insertmacro MUI_UNPAGE_INSTFILES
  !define MUI_FINISHPAGE_TITLE "$(RemovedTitle)"
  !define MUI_FINISHPAGE_TEXT "$(RemovedText)"
  !insertmacro MUI_UNPAGE_FINISH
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
!include "texts.nsh"

Function .onInit
  StrCpy $Update 0
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/UPDATE" $1
  ${IfNot} ${Errors}
    StrCpy $Update 1
  ${EndIf}
  ClearErrors
  ${GetOptions} $0 "/LANG=" $1  ; the language chosen in Monilux
  ${IfNot} ${Errors}
    StrCpy $LANGUAGE $1
  ${EndIf}
  ClearErrors
FunctionEnd

Function SkipInUpdate
  ${If} $Update = 1
    Abort
  ${EndIf}
FunctionEnd

Function .onInstSuccess
  ${If} $Update = 1
    Exec '"$INSTDIR\${APP}.exe"'
  ${EndIf}
FunctionEnd

; A running copy holds its file open; its hidden window closes it cleanly.
!macro CloseRunning
  FindWindow $0 "Monilux.Main"
  ${If} $0 <> 0
    SendMessage $0 0x10 0 0 /TIMEOUT=5000
    Sleep 1000
  ${EndIf}
  ; It can be held up by a monitor that has yet to answer; until then its file cannot be replaced.
  StrCpy $1 0
  ${DoWhile} $1 < 60
    ${IfNot} ${FileExists} "$INSTDIR\${APP}.exe"
      ${ExitDo}
    ${EndIf}
    ClearErrors
    FileOpen $0 "$INSTDIR\${APP}.exe" a
    ${IfNot} ${Errors}
      FileClose $0
      ${ExitDo}
    ${EndIf}
    Sleep 250
    IntOp $1 $1 + 1
  ${Loop}
  ClearErrors
!macroend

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
; The page's own text would cover the box, so a shorter one takes its place.
Function un.ShowRemove
  ShowWindow $mui.WelcomePage.Text ${SW_HIDE}
  ${NSD_CreateLabel} 120u 45u 195u 58u "$(RemoveText)"
  Pop $0
  SetCtlColors $0 "" "${MUI_BGCOLOR}"
  ${NSD_CreateCheckbox} 120u 108u 195u 10u "$(RemoveSettings)"
  Pop $DeleteBox
  SetCtlColors $DeleteBox "" "${MUI_BGCOLOR}"
  ${NSD_SetState} $DeleteBox $DeleteSettings
FunctionEnd

Function un.LeaveRemove
  ${NSD_GetState} $DeleteBox $DeleteSettings
FunctionEnd

; Settings in %APPDATA%\Monilux stay unless the box is ticked; a silent removal keeps them.
Section "Uninstall"
  !insertmacro CloseRunning
  Delete "$INSTDIR\${APP}.exe"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${APP}.lnk"
  DeleteRegValue HKCU "${RUN}" "${APP}"
  DeleteRegKey HKCU "${UNINSTALL}"
  ${If} $DeleteSettings = ${BST_CHECKED}
    Delete "$APPDATA\${APP}\settings.ini"
    Delete "$APPDATA\${APP}\settings.bak.ini"
    Delete "$APPDATA\${APP}\settings.bad.ini"
    Delete "$APPDATA\${APP}\settings.tmp"
    RMDir "$APPDATA\${APP}"
  ${EndIf}
SectionEnd
!endif
