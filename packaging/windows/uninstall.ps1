param(
  [string]$InstallDir = "$env:LOCALAPPDATA\nflow",
  [switch]$Purge
)

$ErrorActionPreference = "SilentlyContinue"
Unregister-ScheduledTask -TaskName "nflowd" -Confirm:$false
Stop-Process -Name "nflowd" -Force

$BinDir = Join-Path $InstallDir "bin"
Remove-Item (Join-Path $BinDir "nflowd.exe") -Force
Remove-Item (Join-Path $BinDir "nflow-cli.exe") -Force
Remove-Item (Join-Path $BinDir "nflow-mcp.exe") -Force
Remove-Item (Join-Path $BinDir "nflow-studio.exe") -Force

$ShortcutPath = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs\nflow AI Gateway.lnk"
Remove-Item $ShortcutPath -Force

$UserPath = [Environment]::GetEnvironmentVariable("Path", "User")
if ($UserPath) {
  $Clean = ($UserPath -split ";" | Where-Object { $_ -and $_ -ne $BinDir }) -join ";"
  [Environment]::SetEnvironmentVariable("Path", $Clean, "User")
}

if ($Purge) {
  Remove-Item $InstallDir -Recurse -Force
}

Write-Host "Uninstalled nflow from $InstallDir"
