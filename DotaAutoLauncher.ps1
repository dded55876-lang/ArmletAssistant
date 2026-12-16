$ErrorActionPreference = "SilentlyContinue"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Overlay = Join-Path $Here "ArmletAssistant.exe"
$Settings = Join-Path $Here "ArmletAssistant.ini"
if (!(Test-Path $Overlay)) { exit 2 }

function Get-AutoWithDota {
    if (!(Test-Path $Settings)) { return $true }
    try {
        $line = Get-Content -LiteralPath $Settings -ErrorAction Stop |
            Where-Object { $_ -match '^\s*AutoWithDota\s*=' } |
            Select-Object -First 1
        if (!$line) { return $true }
        return (($line -split '=',2)[1].Trim() -ne '0')
    } catch { return $true }
}

$overlayProcess = $null
while ($true) {
    $enabled = Get-AutoWithDota
    $game = Get-Process -Name "dota2" -ErrorAction SilentlyContinue | Select-Object -First 1

    if ($enabled -and $game) {
        if (!$overlayProcess -or $overlayProcess.HasExited) {
            try {
                $overlayProcess = Start-Process -FilePath $Overlay -WorkingDirectory $Here -PassThru
            } catch {
                $overlayProcess = $null
            }
        }
    } elseif ($overlayProcess -and !$overlayProcess.HasExited) {
        Stop-Process -Id $overlayProcess.Id -Force -ErrorAction SilentlyContinue
        $overlayProcess = $null
    }

    Start-Sleep -Seconds 2
}
