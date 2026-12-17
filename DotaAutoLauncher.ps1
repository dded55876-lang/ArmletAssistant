$ErrorActionPreference = "SilentlyContinue"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Overlay = Join-Path $Here "DotaHelperByPeell.exe"
$Settings = Join-Path $Here "ArmletAssistant.ini"
$Log = Join-Path $Here "DotaHelperByPeell-launcher.log"
$Mutex = $null
$MutexOwned = $false

function Write-LauncherLog([string]$Message) {
    try {
        Add-Content -LiteralPath $Log -Value ("[{0}] {1}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $Message)
    } catch {}
}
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
function Test-OverlayRunning {
    return [bool](Get-Process -Name "DotaHelperByPeell" -ErrorAction SilentlyContinue | Select-Object -First 1)
}

if (!(Test-Path $Overlay)) { Write-LauncherLog "Overlay executable missing: $Overlay"; exit 2 }

try {
    $Mutex = New-Object System.Threading.Mutex($false, "Local\DotaHelperByPeell-Dota-Watcher")
    try { $MutexOwned = $Mutex.WaitOne(0, $false) } catch [System.Threading.AbandonedMutexException] { $MutexOwned = $true }
    if (!$MutexOwned) { exit 0 }

    Write-LauncherLog "Watcher started."
    $lastLaunchAttempt = [datetime]::MinValue
    $managedOverlayPid = $null
    while ($true) {
        $enabled = Get-AutoWithDota
        $game = Get-Process -Name "dota2" -ErrorAction SilentlyContinue | Select-Object -First 1

        if ($enabled -and $game) {
            if (!(Test-OverlayRunning) -and ((Get-Date) - $lastLaunchAttempt).TotalSeconds -ge 5) {
                $lastLaunchAttempt = Get-Date
                try {
                    $started = Start-Process -FilePath $Overlay -WorkingDirectory $Here -PassThru
                    $managedOverlayPid = $started.Id
                    Write-LauncherLog "Overlay started (PID $managedOverlayPid); Dota 2 process detected."
                } catch {
                    Write-LauncherLog ("Overlay launch failed: " + $_.Exception.Message)
                }
            }
        } elseif ($managedOverlayPid) {
            $managed = Get-Process -Id $managedOverlayPid -ErrorAction SilentlyContinue
            if ($managed) {
                Stop-Process -Id $managedOverlayPid -Force -ErrorAction SilentlyContinue
                Write-LauncherLog "Stopped watcher-launched overlay because Dota 2 is not running or auto-launch is disabled."
            }
            $managedOverlayPid = $null
        }

        Start-Sleep -Seconds 2
    }
} finally {
    if ($MutexOwned -and $Mutex) { try { $Mutex.ReleaseMutex() } catch {} }
    if ($Mutex) { $Mutex.Dispose() }
}