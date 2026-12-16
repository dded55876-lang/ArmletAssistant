$ErrorActionPreference = "SilentlyContinue"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Overlay = Join-Path $Here "ArmletAssistant.exe"
if (!(Test-Path $Overlay)) { exit 2 }
$overlayProcess = $null
while ($true) {
    $game = Get-Process -Name "dota2" -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($game -and (!$overlayProcess -or $overlayProcess.HasExited)) {
        $overlayProcess = Start-Process -FilePath $Overlay -WorkingDirectory $Here -PassThru
    } elseif (!$game -and $overlayProcess -and !$overlayProcess.HasExited) {
        Stop-Process -Id $overlayProcess.Id -Force -ErrorAction SilentlyContinue
        $overlayProcess = $null
    }
    Start-Sleep -Seconds 2
}
