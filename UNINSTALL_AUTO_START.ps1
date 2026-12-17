$ErrorActionPreference = "SilentlyContinue"
Unregister-ScheduledTask -TaskName "DotaHelperByPeell-Dota-AutoLaunch" -Confirm:$false
Get-Process -Name "DotaHelperByPeell" | Stop-Process -Force
Write-Host "DotaHelperByPeell auto-start removed. Application files remain installed."
Read-Host "Press Enter to close"
