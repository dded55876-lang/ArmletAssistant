$ErrorActionPreference = "SilentlyContinue"
Unregister-ScheduledTask -TaskName "DotaHelperByPeell-Dota-AutoLaunch" -Confirm:$false
Unregister-ScheduledTask -TaskName "ArmletAssistant-Dota-AutoLaunch" -Confirm:$false
Get-Process -Name "DotaHelperByPeell" | Stop-Process -Force
$legacy = Join-Path ([Environment]::GetFolderPath("Startup")) "ArmletAssistant Dota Watcher.lnk"
if (Test-Path $legacy) { Remove-Item -LiteralPath $legacy -Force }
Write-Host "DotaHelperByPeell auto-start removed. Application files remain installed."
Read-Host "Press Enter to close"
