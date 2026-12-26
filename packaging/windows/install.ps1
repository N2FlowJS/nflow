param(
  [string]$InstallDir = "$env:LOCALAPPDATA\nflow",
  [switch]$AutoStart
)

$ErrorActionPreference = "Stop"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RootDir = Split-Path -Parent $ScriptDir

$BinDir = Join-Path $InstallDir "bin"
New-Item -ItemType Directory -Force -Path $BinDir | Out-Null

$SrcDir = $RootDir
if (-not (Test-Path (Join-Path $SrcDir "nflowd.exe")) -and (Test-Path (Join-Path $ScriptDir "nflowd.exe"))) {
  $SrcDir = $ScriptDir
}
if (-not (Test-Path (Join-Path $SrcDir "nflowd.exe"))) {
  throw "nflowd.exe not found in $RootDir or $ScriptDir"
}

Copy-Item -Force (Join-Path $SrcDir "nflowd.exe") (Join-Path $BinDir "nflowd.exe")
if (Test-Path (Join-Path $SrcDir "nflow-cli.exe")) {
  Copy-Item -Force (Join-Path $SrcDir "nflow-cli.exe") (Join-Path $BinDir "nflow-cli.exe")
}
if (Test-Path (Join-Path $SrcDir "nflow-mcp.exe")) {
  Copy-Item -Force (Join-Path $SrcDir "nflow-mcp.exe") (Join-Path $BinDir "nflow-mcp.exe")
}
if (Test-Path (Join-Path $SrcDir "nflow-studio.exe")) {
  Copy-Item -Force (Join-Path $SrcDir "nflow-studio.exe") (Join-Path $BinDir "nflow-studio.exe")
}

$CfgDst = Join-Path $InstallDir "providers.conf"
$CfgSrc = Join-Path $SrcDir "providers.conf.example"
if (-not (Test-Path $CfgDst) -and (Test-Path $CfgSrc)) {
  Copy-Item $CfgSrc $CfgDst
}

# Add to User PATH if missing
$UserPath = [Environment]::GetEnvironmentVariable("Path", "User")
if (-not $UserPath) { $UserPath = "" }
if (($UserPath -split ";") -notcontains $BinDir) {
  $NewPath = ($UserPath.TrimEnd(";") + ";" + $BinDir).TrimStart(";")
  [Environment]::SetEnvironmentVariable("Path", $NewPath, "User")
  Write-Host "Added $BinDir to User PATH."
}

# Create Start Menu shortcut
$MenuDir = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs"
$ShortcutPath = Join-Path $MenuDir "nflow AI Gateway.lnk"
$Wsh = New-Object -ComObject WScript.Shell
$Sc = $Wsh.CreateShortcut($ShortcutPath)
$Sc.TargetPath = Join-Path $BinDir "nflowd.exe"
$Sc.Arguments = "--port 8787 --nbase-url http://127.0.0.1:1307"
$Sc.WorkingDirectory = $InstallDir
$Sc.Description = "nflow v2.0 AI Gateway & Eval Control Plane"
$Sc.Save()

if ($AutoStart) {
  $Action = New-ScheduledTaskAction -Execute (Join-Path $BinDir "nflowd.exe") -Argument "--port 8787 --nbase-url http://127.0.0.1:1307"
  $Trigger = New-ScheduledTaskTrigger -AtLogOn
  Register-ScheduledTask -TaskName "nflowd" -Action $Action -Trigger $Trigger -Description "nflow AI Gateway background daemon" -Force | Out-Null
  Write-Host "Registered auto-start task: nflowd"
}

$McpExe = Join-Path $BinDir "nflow-mcp.exe"
$McpJsonPath = Join-Path $InstallDir "mcp.json"
if ((Test-Path $McpExe) -and (-not (Test-Path $McpJsonPath))) {
  $McpExeEsc = $McpExe.Replace("\", "\\")
  $McpJson = @"
{
  "mcpServers": {
    "nflow": {
      "command": "$McpExeEsc",
      "args": ["--url", "http://127.0.0.1:8787"]
    }
  }
}
"@
  Set-Content -Path $McpJsonPath -Value $McpJson -Encoding UTF8
  Write-Host "MCP config generated: $McpJsonPath"
}

Write-Host "Installed nflowd.exe, nflow-cli.exe, nflow-mcp.exe to $BinDir"
Write-Host "Config: $CfgDst"
Write-Host "Verify: nflow-cli --version && nflow-mcp --version"
Write-Host "Dashboard URL after launch: http://127.0.0.1:8787"
