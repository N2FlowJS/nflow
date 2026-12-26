; NSIS installer script for nflow (Windows x86_64, per-user matching nbase)
; Build:
;   makensis /DVERSION=2.4.7 /DSTAGEDIR=win64-stage /DOUTFILE=nflow-2.4.7-windows-x64-setup.exe packaging\windows\nflow.nsi

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "StrFunc.nsh"
!include "WinMessages.nsh"
${StrStr}

!ifndef VERSION
  !define VERSION "2.4.7"
!endif
!ifndef STAGEDIR
  !define STAGEDIR "win64-stage"
!endif
!ifndef OUTFILE
  !define OUTFILE "nflow-${VERSION}-windows-x64-setup.exe"
!endif

Name "nflow ${VERSION}"
OutFile "${OUTFILE}"
Unicode True
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\nflow"
InstallDirRegKey HKCU "Software\nflow" "InstallDir"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "nflow"
VIAddVersionKey "CompanyName" "N2FlowJS"
VIAddVersionKey "LegalCopyright" "Copyright (c) 2025-2026 N2FlowJS (MIT License)"
VIAddVersionKey "FileDescription" "nflow Setup (Pure C11 AI Gateway, Semantic Cache & Eval Control Plane)"
VIAddVersionKey "FileVersion" "${VERSION}.0"
VIAddVersionKey "ProductVersion" "${VERSION}"

!define MUI_ICON "..\..\assets\nflow.ico"
!define MUI_UNICON "..\..\assets\nflow.ico"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "header.bmp"
!define MUI_HEADERIMAGE_UNBITMAP "header.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP "wizard.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "wizard.bmp"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Welcome to nflow ${VERSION} Setup"
!define MUI_WELCOMEPAGE_TEXT "This wizard will install nflow (nflowd.exe, nflow-studio.exe, nflow-cli.exe, nflow-mcp.exe) for the current user, generate mcp.json, and add nflow to your User PATH.$\r$\n$\r$\nClick Next to continue."
!define MUI_FINISHPAGE_RUN "$INSTDIR\bin\nflow-studio.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch nflow Studio"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "nflow (Gateway, Studio, CLI & MCP)" SecMain
  SectionIn RO

  ; Stop running nflow binaries (NO /T — otherwise killing nflow-studio kills this installer!)
  nsExec::ExecToLog 'taskkill /IM nflow-studio.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflow-mcp.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflow-cli.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflowd.exe /F'
  Sleep 1200

  ; Clean up any previous .old files, then rename locked EXEs aside (NTFS allows rename even while AV/handle lingers)
  Delete /REBOOTOK "$INSTDIR\bin\*.old"
  IfFileExists "$INSTDIR\bin\nflowd.exe" 0 +2
    Rename "$INSTDIR\bin\nflowd.exe" "$INSTDIR\bin\nflowd.exe.old"
  IfFileExists "$INSTDIR\bin\nflow-studio.exe" 0 +2
    Rename "$INSTDIR\bin\nflow-studio.exe" "$INSTDIR\bin\nflow-studio.exe.old"
  IfFileExists "$INSTDIR\bin\nflow-cli.exe" 0 +2
    Rename "$INSTDIR\bin\nflow-cli.exe" "$INSTDIR\bin\nflow-cli.exe.old"
  IfFileExists "$INSTDIR\bin\nflow-mcp.exe" 0 +2
    Rename "$INSTDIR\bin\nflow-mcp.exe" "$INSTDIR\bin\nflow-mcp.exe.old"
  Delete /REBOOTOK "$INSTDIR\bin\*.old"

  SetOutPath "$INSTDIR"
  SetOverwrite on
  File /r "${STAGEDIR}\bin"
  File /r "${STAGEDIR}\include"
  File /r "${STAGEDIR}\lib"
  File /r "${STAGEDIR}\share"

  ; Persistent per-user data directory (%LOCALAPPDATA%\nflow\data) - survives upgrades
  CreateDirectory "$LOCALAPPDATA\nflow\data"
  ${IfNot} ${FileExists} "$LOCALAPPDATA\nflow\data\providers.conf"
    ${If} ${FileExists} "$COMMONPROGRAMDATA\nflow\providers.conf"
      CopyFiles /SILENT "$COMMONPROGRAMDATA\nflow\providers.conf" "$LOCALAPPDATA\nflow\data\providers.conf"
    ${ElseIf} ${FileExists} "$INSTDIR\providers.conf"
      CopyFiles /SILENT "$INSTDIR\providers.conf" "$LOCALAPPDATA\nflow\data\providers.conf"
    ${Else}
      CopyFiles /SILENT "$INSTDIR\share\nflow\providers.conf.example" "$LOCALAPPDATA\nflow\data\providers.conf"
    ${EndIf}
  ${EndIf}
  ${IfNot} ${FileExists} "$LOCALAPPDATA\nflow\data\prompts.tsv"
    ${If} ${FileExists} "$COMMONPROGRAMDATA\nflow\prompts.tsv"
      CopyFiles /SILENT "$COMMONPROGRAMDATA\nflow\prompts.tsv" "$LOCALAPPDATA\nflow\data\prompts.tsv"
    ${ElseIf} ${FileExists} "$INSTDIR\prompts.tsv"
      CopyFiles /SILENT "$INSTDIR\prompts.tsv" "$LOCALAPPDATA\nflow\data\prompts.tsv"
    ${EndIf}
  ${EndIf}
  ${IfNot} ${FileExists} "$LOCALAPPDATA\nflow\data\traces.jsonl"
    ${If} ${FileExists} "$COMMONPROGRAMDATA\nflow\traces.jsonl"
      CopyFiles /SILENT "$COMMONPROGRAMDATA\nflow\traces.jsonl" "$LOCALAPPDATA\nflow\data\traces.jsonl"
    ${ElseIf} ${FileExists} "$INSTDIR\traces.jsonl"
      CopyFiles /SILENT "$INSTDIR\traces.jsonl" "$LOCALAPPDATA\nflow\data\traces.jsonl"
    ${EndIf}
  ${EndIf}

  ; Generate ready-to-use mcp.json if not present
  ${IfNot} ${FileExists} "$LOCALAPPDATA\nflow\data\mcp.json"
    FileOpen $4 "$LOCALAPPDATA\nflow\data\mcp.json" w
    FileWrite $4 '{$\r$\n'
    FileWrite $4 '  "servers": {$\r$\n'
    FileWrite $4 '    "nflow": {$\r$\n'
    FileWrite $4 '      "type": "stdio",$\r$\n'
    FileWrite $4 '      "command": "nflow-mcp.exe",$\r$\n'
    FileWrite $4 '      "args": ["--url", "http://127.0.0.1:8787"]$\r$\n'
    FileWrite $4 '    }$\r$\n'
    FileWrite $4 '  }$\r$\n'
    FileWrite $4 '}$\r$\n'
    FileClose $4
  ${EndIf}

  WriteRegStr HKCU "Software\nflow" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "nflow" '$\"$INSTDIR\bin\nflowd.exe$\" --port 8787 --config $\"$LOCALAPPDATA\nflow\data\providers.conf$\" --prompts-file $\"$LOCALAPPDATA\nflow\data\prompts.tsv$\" --trace-log $\"$LOCALAPPDATA\nflow\data\traces.jsonl$\" --nbase-url http://127.0.0.1:1307'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "DisplayName" "nflow ${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "Publisher" "N2FlowJS"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "DisplayIcon" "$INSTDIR\share\nflow\nflow.ico"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "UninstallString" "$\"$INSTDIR\uninstall.exe$\""
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "NoRepair" 1

  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "EstimatedSize" "$0"

  WriteUninstaller "$INSTDIR\uninstall.exe"

  ; Start Menu & Desktop shortcuts
  CreateDirectory "$SMPROGRAMS\nflow"
  CreateShortcut "$SMPROGRAMS\nflow\nflow Studio (Desktop).lnk" "$INSTDIR\bin\nflow-studio.exe" "" "$INSTDIR\share\nflow\nflow.ico" 0
  CreateShortcut "$SMPROGRAMS\nflow\Start nflow Gateway.lnk" "$INSTDIR\bin\nflowd.exe" '--port 8787 --config "$LOCALAPPDATA\nflow\data\providers.conf" --prompts-file "$LOCALAPPDATA\nflow\data\prompts.tsv" --trace-log "$LOCALAPPDATA\nflow\data\traces.jsonl" --nbase-url http://127.0.0.1:1307' "$INSTDIR\share\nflow\nflow.ico" 0
  CreateShortcut "$SMPROGRAMS\nflow\nflow Control Plane (Web).lnk" "http://127.0.0.1:8787" "" "$INSTDIR\share\nflow\nflow.ico" 0
  CreateShortcut "$SMPROGRAMS\nflow\Uninstall nflow.lnk" "$INSTDIR\uninstall.exe"
  CreateShortcut "$DESKTOP\nflow Studio.lnk" "$INSTDIR\bin\nflow-studio.exe" "" "$INSTDIR\share\nflow\nflow.ico" 0

  ; Add $INSTDIR\bin to User PATH (HKCU) without duplicates
  ReadRegStr $0 HKCU "Environment" "Path"
  ${StrStr} $2 "$0" "$INSTDIR\bin"
  ${If} $0 == ""
    WriteRegExpandStr HKCU "Environment" "Path" "$INSTDIR\bin"
  ${ElseIf} $2 == ""
    WriteRegExpandStr HKCU "Environment" "Path" "$0;$INSTDIR\bin"
  ${EndIf}
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000

  ; Launch nflowd silently in the background (WIN32_EXECUTABLE = no console window)
  Exec '$\"$INSTDIR\bin\nflowd.exe$\" --port 8787 --config $\"$LOCALAPPDATA\nflow\data\providers.conf$\" --prompts-file $\"$LOCALAPPDATA\nflow\data\prompts.tsv$\" --trace-log $\"$LOCALAPPDATA\nflow\data\traces.jsonl$\" --nbase-url http://127.0.0.1:1307'
SectionEnd

Section "Uninstall"
  nsExec::ExecToLog 'taskkill /IM nflow-studio.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflow-mcp.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflow-cli.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflowd.exe /F'
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "nflow"

  Delete "$DESKTOP\nflow Studio.lnk"
  Delete "$SMPROGRAMS\nflow\nflow Studio (Desktop).lnk"
  Delete "$SMPROGRAMS\nflow\Start nflow Gateway.lnk"
  Delete "$SMPROGRAMS\nflow\nflow Control Plane (Web).lnk"
  Delete "$SMPROGRAMS\nflow\Uninstall nflow.lnk"
  RMDir "$SMPROGRAMS\nflow"

  RMDir /r "$INSTDIR\bin"
  RMDir /r "$INSTDIR\include"
  RMDir /r "$INSTDIR\lib"
  RMDir /r "$INSTDIR\share"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow"
  DeleteRegKey HKCU "Software\nflow"
SectionEnd
