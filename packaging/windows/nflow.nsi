; NSIS installer script for nflow (Windows x86_64)
; Build:
;   makensis /DVERSION=2.2.8 /DSTAGEDIR=win64-stage /DOUTFILE=nflow-v2.2.8-windows-x64-setup.exe packaging\windows\nflow.nsi

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "WinMessages.nsh"

!ifndef VERSION
  !define VERSION "2.2.8"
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
  nsExec::ExecToLog '"$INSTDIR\bin\nflowd.exe" --uninstall-service'
  nsExec::ExecToLog 'taskkill /IM nflowd.exe /F'

  SetOutPath "$INSTDIR"
  File /r "${STAGEDIR}\bin"
  File /r "${STAGEDIR}\include"
  File /r "${STAGEDIR}\lib"
  File /r "${STAGEDIR}\share"

  ; Copy default providers.conf if not present
  ${IfNot} ${FileExists} "$INSTDIR\providers.conf"
    CopyFiles /SILENT "$INSTDIR\share\nflow\providers.conf.example" "$INSTDIR\providers.conf"
  ${EndIf}

  ; Generate ready-to-use mcp.json if not present
  ${IfNot} ${FileExists} "$INSTDIR\mcp.json"
    FileOpen $4 "$INSTDIR\mcp.json" w
    FileWrite $4 '{$\r$\n'
    FileWrite $4 '  "mcpServers": {$\r$\n'
    FileWrite $4 '    "nflow": {$\r$\n'
    FileWrite $4 '      "command": "nflow-mcp.exe",$\r$\n'
    FileWrite $4 '      "args": ["--url", "http://127.0.0.1:8787"]$\r$\n'
    FileWrite $4 '    }$\r$\n'
    FileWrite $4 '  }$\r$\n'
    FileWrite $4 '}$\r$\n'
    FileClose $4
  ${EndIf}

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

  ; Add $INSTDIR\bin to User PATH
  ReadRegStr $0 HKCU "Environment" "Path"
  ${If} $0 == ""
    WriteRegExpandStr HKCU "Environment" "Path" "$INSTDIR\bin"
  ${Else}
    StrCpy $1 "$0;$INSTDIR\bin"
    WriteRegExpandStr HKCU "Environment" "Path" "$1"
  ${EndIf}
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000

  ; Install & start nflowd as a real Windows Service (no console window, auto-start)
  nsExec::ExecToLog '"$INSTDIR\bin\nflowd.exe" --install-service --port 8787 --config "$INSTDIR\providers.conf" --nbase-url http://127.0.0.1:1307'
SectionEnd

Section "Uninstall"
  nsExec::ExecToLog 'taskkill /IM nflow-studio.exe /F'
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
