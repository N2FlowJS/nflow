; NSIS installer script for nflow (Windows x86_64)
; Build:
;   makensis /DVERSION=2.3.9 /DSTAGEDIR=win64-stage /DOUTFILE=nflow-v2.3.9-windows-x64-setup.exe packaging\windows\nflow.nsi

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "StrFunc.nsh"
!include "WinMessages.nsh"
${StrStr}

!ifndef VERSION
  !define VERSION "2.3.9"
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
RequestExecutionLevel admin
InstallDir "$PROGRAMFILES64\nflow"
InstallDirRegKey HKLM "Software\nflow" "InstallDir"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "nflow"
VIAddVersionKey "CompanyName" "N2FlowJS"
VIAddVersionKey "LegalCopyright" "Copyright (c) 2025-2026 N2FlowJS (MIT License)"
VIAddVersionKey "FileDescription" "nflow Setup (Pure C11 AI Gateway, Semantic Cache & Eval Control Plane)"
VIAddVersionKey "FileVersion" "${VERSION}.0"
VIAddVersionKey "ProductVersion" "${VERSION}"

!define MUI_ICON "${STAGEDIR}\share\nflow\nflow.ico"
!define MUI_UNICON "${STAGEDIR}\share\nflow\nflow.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Welcome to nflow ${VERSION} Setup"
!define MUI_WELCOMEPAGE_TEXT "This wizard will install nflow (nflowd.exe, nflow-studio.exe, nflow-cli.exe, nflow-mcp.exe), generate mcp.json, and add nflow to your User PATH.$\r$\n$\r$\nClick Next to continue."
!define MUI_FINISHPAGE_RUN "$INSTDIR\bin\nflow-studio.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch nflow Studio"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "nflow (Gateway Service, Studio, CLI & MCP)" SecMain
  SectionIn RO

  nsExec::ExecToLog 'taskkill /IM nflow-studio.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflow-mcp.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflow-cli.exe /F'
  nsExec::ExecToLog '"$INSTDIR\bin\nflowd.exe" --uninstall-service'
  nsExec::ExecToLog 'taskkill /IM nflowd.exe /F'

  SetOutPath "$INSTDIR"
  File /r "${STAGEDIR}\bin"
  File /r "${STAGEDIR}\include"
  File /r "${STAGEDIR}\lib"
  File /r "${STAGEDIR}\share"

  ; Persistent data directory (%PROGRAMDATA%\nflow) - survives upgrades & reinstalls
  SetShellVarContext all
  CreateDirectory "$APPDATA\nflow"
  ; Migrate legacy per-user or install-dir config if present and not yet migrated
  ${IfNot} ${FileExists} "$APPDATA\nflow\providers.conf"
    ${If} ${FileExists} "$INSTDIR\providers.conf"
      CopyFiles /SILENT "$INSTDIR\providers.conf" "$APPDATA\nflow\providers.conf"
    ${ElseIf} ${FileExists} "$LOCALAPPDATA\nflow\providers.conf"
      CopyFiles /SILENT "$LOCALAPPDATA\nflow\providers.conf" "$APPDATA\nflow\providers.conf"
    ${Else}
      CopyFiles /SILENT "$INSTDIR\share\nflow\providers.conf.example" "$APPDATA\nflow\providers.conf"
    ${EndIf}
  ${EndIf}
  ${IfNot} ${FileExists} "$APPDATA\nflow\prompts.tsv"
    ${If} ${FileExists} "$INSTDIR\prompts.tsv"
      CopyFiles /SILENT "$INSTDIR\prompts.tsv" "$APPDATA\nflow\prompts.tsv"
    ${ElseIf} ${FileExists} "$LOCALAPPDATA\nflow\prompts.tsv"
      CopyFiles /SILENT "$LOCALAPPDATA\nflow\prompts.tsv" "$APPDATA\nflow\prompts.tsv"
    ${EndIf}
  ${EndIf}
  ${IfNot} ${FileExists} "$APPDATA\nflow\traces.jsonl"
    ${If} ${FileExists} "$INSTDIR\traces.jsonl"
      CopyFiles /SILENT "$INSTDIR\traces.jsonl" "$APPDATA\nflow\traces.jsonl"
    ${ElseIf} ${FileExists} "$LOCALAPPDATA\nflow\traces.jsonl"
      CopyFiles /SILENT "$LOCALAPPDATA\nflow\traces.jsonl" "$APPDATA\nflow\traces.jsonl"
    ${EndIf}
  ${EndIf}

  ; Generate ready-to-use mcp.json in persistent data dir if not present
  ${IfNot} ${FileExists} "$APPDATA\nflow\mcp.json"
    FileOpen $4 "$APPDATA\nflow\mcp.json" w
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
  SetShellVarContext current

  WriteRegStr HKLM "Software\nflow" "InstallDir" "$INSTDIR"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "nflow"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "DisplayName" "nflow ${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "Publisher" "N2FlowJS"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "DisplayIcon" "$INSTDIR\share\nflow\nflow.ico"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "UninstallString" "$\"$INSTDIR\uninstall.exe$\""
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "NoRepair" 1

  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow" "EstimatedSize" "$0"

  WriteUninstaller "$INSTDIR\uninstall.exe"

  ; Start Menu & Desktop shortcuts
  CreateDirectory "$SMPROGRAMS\nflow"
  CreateShortcut "$SMPROGRAMS\nflow\nflow Studio (Desktop).lnk" "$INSTDIR\bin\nflow-studio.exe" "" "$INSTDIR\share\nflow\nflow.ico" 0
  CreateShortcut "$SMPROGRAMS\nflow\Start nflow Gateway.lnk" "$INSTDIR\bin\nflowd.exe" '--port 8787 --nbase-url http://127.0.0.1:1307' "$INSTDIR\share\nflow\nflow.ico" 0
  CreateShortcut "$SMPROGRAMS\nflow\nflow Control Plane (Web).lnk" "http://127.0.0.1:8787" "" "$INSTDIR\share\nflow\nflow.ico" 0
  CreateShortcut "$SMPROGRAMS\nflow\Uninstall nflow.lnk" "$INSTDIR\uninstall.exe"
  CreateShortcut "$DESKTOP\nflow Studio.lnk" "$INSTDIR\bin\nflow-studio.exe" "" "$INSTDIR\share\nflow\nflow.ico" 0

  ; Add $INSTDIR\bin to System PATH (HKLM) without duplicates
  ReadRegStr $0 HKLM "SYSTEM\CurrentControlSet\Control\Session Manager\Environment" "Path"
  ${StrStr} $2 "$0" "$INSTDIR\bin"
  ${If} $0 == ""
    WriteRegExpandStr HKLM "SYSTEM\CurrentControlSet\Control\Session Manager\Environment" "Path" "$INSTDIR\bin"
  ${ElseIf} $2 == ""
    WriteRegExpandStr HKLM "SYSTEM\CurrentControlSet\Control\Session Manager\Environment" "Path" "$0;$INSTDIR\bin"
  ${EndIf}
  ; Also ensure User PATH (HKCU) contains $INSTDIR\bin without duplicates
  ReadRegStr $0 HKCU "Environment" "Path"
  ${StrStr} $2 "$0" "$INSTDIR\bin"
  ${If} $0 == ""
    WriteRegExpandStr HKCU "Environment" "Path" "$INSTDIR\bin"
  ${ElseIf} $2 == ""
    WriteRegExpandStr HKCU "Environment" "Path" "$0;$INSTDIR\bin"
  ${EndIf}
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000

  ; Install & start nflowd as a real Windows Service pointing at persistent %PROGRAMDATA%\nflow
  SetShellVarContext all
  nsExec::ExecToLog '"$INSTDIR\bin\nflowd.exe" --install-service --port 8787 --config "$APPDATA\nflow\providers.conf" --prompts-file "$APPDATA\nflow\prompts.tsv" --trace-log "$APPDATA\nflow\traces.jsonl" --nbase-url http://127.0.0.1:1307'
  SetShellVarContext current
SectionEnd

Section "Uninstall"
  nsExec::ExecToLog 'taskkill /IM nflow-studio.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflow-mcp.exe /F'
  nsExec::ExecToLog 'taskkill /IM nflow-cli.exe /F'
  nsExec::ExecToLog '"$INSTDIR\bin\nflowd.exe" --uninstall-service'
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

  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\nflow"
  DeleteRegKey HKLM "Software\nflow"
SectionEnd
