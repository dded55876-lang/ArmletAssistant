$ErrorActionPreference = "SilentlyContinue"
Unregister-ScheduledTask -TaskName "ArmletAssistant-Dota-AutoLaunch" -Confirm:$false
Get-Process -Name "ArmletAssistant" | Stop-Process -Force
Write-Host "Auto-start removed. Application files remain installed."
Read-Host "Press Enter to close"
