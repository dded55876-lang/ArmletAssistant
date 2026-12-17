# Post-install configuration. The application is already compiled and bundled.
$ErrorActionPreference = "Stop"
$InstallRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$Exe = Join-Path $InstallRoot "DotaHelperByPeell.exe"
$Watcher = Join-Path $InstallRoot "DotaAutoLauncher.ps1"
$Config = Join-Path $InstallRoot "gamestate_integration_armletassistant.cfg"
$OverlayConfig = Join-Path $InstallRoot "gamestate_integration_overplus.cfg"
$TaskName = "DotaHelperByPeell-Dota-AutoLaunch"
$LegacyTaskName = "ArmletAssistant-Dota-AutoLaunch"

function Find-DotaFolder {
    $roots = @()
    foreach ($rp in @("HKCU:\Software\Valve\Steam","HKLM:\SOFTWARE\WOW6432Node\Valve\Steam","HKLM:\SOFTWARE\Valve\Steam")) {
        if (Test-Path $rp) {
            $p = Get-ItemProperty $rp -ErrorAction SilentlyContinue
            foreach ($v in @($p.SteamPath,$p.InstallPath)) { if ($v -and (Test-Path $v)) { $roots += ($v -replace '/','\') } }
        }
    }
    $roots += @("${env:ProgramFiles(x86)}\Steam","$env:ProgramFiles\Steam")
    $roots = @($roots | Where-Object { $_ -and (Test-Path $_) } | Select-Object -Unique)
    foreach ($steam in @($roots)) {
        $vdf = Join-Path $steam "steamapps\libraryfolders.vdf"
        if (Test-Path $vdf) {
            $content = Get-Content $vdf -Raw
            foreach ($m in [regex]::Matches($content,'"path"\s*"([^"]+)"')) {
                $p = $m.Groups[1].Value -replace '\\\\','\'
                if (Test-Path $p) { $roots += $p }
            }
        }
    }
    foreach ($r in ($roots | Select-Object -Unique)) {
        $candidate = Join-Path $r "steamapps\common\dota 2 beta\game\dota"
        if (Test-Path $candidate) { return $candidate }
    }
    return $null
}
if (!(Test-Path $Exe)) { throw "DotaHelperByPeell.exe is missing from $InstallRoot" }
# Remove legacy auto-start entries after upgrading in the same install directory.
Unregister-ScheduledTask -TaskName $LegacyTaskName -Confirm:$false -ErrorAction SilentlyContinue
$legacyStartup = Join-Path ([Environment]::GetFolderPath("Startup")) "ArmletAssistant Dota Watcher.lnk"
if (Test-Path $legacyStartup) { Remove-Item -LiteralPath $legacyStartup -Force }
if (!(Test-Path $Watcher) -or !(Test-Path $Config) -or !(Test-Path $OverlayConfig)) { throw "Installer files are incomplete." }

$dota = Find-DotaFolder
if ($dota) {
    $gsi = Join-Path $dota "cfg\gamestate_integration"
    New-Item -ItemType Directory -Force -Path $gsi | Out-Null
    Copy-Item -LiteralPath $Config -Destination (Join-Path $gsi "gamestate_integration_armletassistant.cfg") -Force
    Copy-Item -LiteralPath $OverlayConfig -Destination (Join-Path $gsi "gamestate_integration_overplus.cfg") -Force
} else {
    Write-Warning "Dota 2 was not found in Steam libraries. GSI config is kept in the app folder."
}

$ps = Join-Path $env:SystemRoot "System32\WindowsPowerShell\v1.0\powershell.exe"
$action = New-ScheduledTaskAction -Execute $ps -Argument "-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$Watcher`""
$trigger = New-ScheduledTaskTrigger -AtLogOn
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew
Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger -Settings $settings -Description "Starts DotaHelperByPeell when Dota 2 launches." -Force | Out-Null

# Startup-folder fallback: keeps the watcher available if Task Scheduler does not start the task.
$startup = [Environment]::GetFolderPath("Startup")
$shortcutPath = Join-Path $startup "DotaHelperByPeell Dota Watcher.lnk"
$wsh = New-Object -ComObject WScript.Shell
$shortcut = $wsh.CreateShortcut($shortcutPath)
$shortcut.TargetPath = $ps
$shortcut.Arguments = "-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$Watcher`""
$shortcut.WorkingDirectory = $InstallRoot
$shortcut.Description = "Starts DotaHelperByPeell when Dota 2 launches."
$shortcut.Save()

# Start the watcher immediately after installation; a named mutex prevents duplicate watchers.
Start-ScheduledTask -TaskName $TaskName
Write-Host "DotaHelperByPeell setup completed. Auto-launch watcher and Startup fallback configured." -ForegroundColor Green
