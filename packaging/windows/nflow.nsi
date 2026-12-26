; NSIS installer script for nflow (Windows x86_64)
; Build:
;   makensis /DVERSION=2.2.2 /DSTAGEDIR=win64-stage /DOUTFILE=nflow-v2.2.2-windows-x64-setup.exe packaging\windows\nflow.nsi

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "WinMessages.nsh"

!ifndef VERSION
  !define VERSION "2.2.2"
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

!define MUI_ICON "${STAGEDIR}\share\nflow\nflow.ico"
!define MUI_UNICON "${STAGEDIR}\share\nflow\nflow.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Welcome to nflow ${VERSION} Setup"
!define MUI_WELCOMEPAGE_TEXT "This wizard will install nflow (nflowd.exe, nflow-studio.exe, nflow-cli.exe, nflow-mcp.exe), generate mcp.json, and add nflow to your User PATH.$\r$\n$\r$\nClick Next to continue."
!define MUI_FINISHPAGE_RUN "cmd.exe"
!define MUI_FINISHPAGE_RUN_PARAMETERS "/c start $\"$\" $\"http://127.0.0.1:8787$\""
!define MUI_FINISHPAGE_RUN_TEXT "Open nflow Control Plane in browser (http://127.0.0.1:8787)"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "nflow (Gateway, CLI & MCP Server)" SecMain
  SectionIn RO

  nsExec::ExecToLog 'taskkill /IM nflow-studio.exe /F'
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

  WriteRegStr HKCU "Software\nflow" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "nflow" '$\"$INSTDIR\bin\nflowd.exe$\" --port 8787 --nbase-url http://127.0.0.1:1307'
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

  ; Start nflowd background gateway
  Exec '$\"$INSTDIR\bin\nflowd.exe$\" --port 8787 --nbase-url http://127.0.0.1:1307'
SectionEnd

Section "Uninstall"
  nsExec::ExecToLog 'taskkill /IM nflow-studio.exe /F'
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
