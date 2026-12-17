; Inno Setup installer for DotaHelperByPeell
#define AppName "DotaHelperByPeell"
#define AppVersion "1.0.0"
[Setup]
AppId={{E7B2D981-8B48-4C88-8C16-1B8A1B1B2F51}
AppName={#AppName}
AppVersion={#AppVersion}
DefaultDirName={localappdata}\ArmletAssistant
DefaultGroupName={#AppName}
OutputDir=dist
OutputBaseFilename=DotaHelperByPeell_Setup
ArchitecturesInstallIn64BitMode=x64
ArchitecturesAllowed=x64
PrivilegesRequired=lowest
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=resources\DotaHelperByPeell.ico
UninstallDisplayIcon={app}\DotaHelperByPeell.exe

[Files]
Source: "build\Release\DotaHelperByPeell.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\overlay\DotaHelperOverlay-win32-x64\*"; DestDir: "{app}\overlay"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "config\gamestate_integration_armletassistant.cfg"; DestName: "gamestate_integration_armletassistant.cfg"; DestDir: "{app}"; Flags: ignoreversion
Source: "config\\gamestate_integration_overplus.cfg"; DestName: "gamestate_integration_overplus.cfg"; DestDir: "{app}"; Flags: ignoreversion
Source: "DotaAutoLauncher.ps1"; DestDir: "{app}"; Flags: ignoreversion
Source: "setup.ps1"; DestDir: "{app}"; Flags: ignoreversion
Source: "UNINSTALL_AUTO_START.ps1"; DestDir: "{app}"; Flags: ignoreversion
Source: "README.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\DotaHelperByPeell"; Filename: "{app}\DotaHelperByPeell.exe"
Name: "{group}\Remove auto-start"; Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\UNINSTALL_AUTO_START.ps1"""
Name: "{autodesktop}\DotaHelperByPeell"; Filename: "{app}\DotaHelperByPeell.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"

[Run]
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\setup.ps1"""; StatusMsg: "Configuring Dota 2 integration and auto-start..."; Flags: runhidden waituntilterminated
Filename: "{app}\DotaHelperByPeell.exe"; Description: "Launch DotaHelperByPeell"; Flags: postinstall nowait skipifsilent
