ARMLET ASSISTANT — WINDOWS EXE BUILD
====================================

This source package is configured to build a standalone Windows x64 installer
named ArmletAssistant_Setup.exe using GitHub Actions.

BUILD THE INSTALLER
-------------------
1. Create a GitHub repository and upload the contents of this folder.
2. Open the repository's Actions tab.
3. Select "Build Windows installer".
4. Click "Run workflow" (or push to main/master).
5. When the workflow finishes, open its run and download the artifact:
   ArmletAssistant-Windows-Installer.
6. Inside the artifact is ArmletAssistant_Setup.exe.

The end user's PC does NOT need CMake, Visual Studio, or a C++ compiler.
The build server compiles the app and bundles it into the installer.

INSTALLER BEHAVIOR
------------------
Installs under %LOCALAPPDATA%\ArmletAssistant, installs the Dota GSI config
when Steam/Dota are found, and registers a per-user logon task that starts
the overlay while dota2.exe is running. Windows system DirectX components
are used; no Visual C++ redistributable is required for this source as written.

CONTROLS
--------
F7 hides/shows the overlay.

LIMITATIONS
-----------
This is an external overlay using Dota Game State Integration. It does not
inject a DLL into Dota 2, read or modify game memory, or reveal hidden
fog-of-war information.

The installer is not digitally signed, so Windows SmartScreen may show an
unknown-publisher warning. Do not run installers from untrusted sources.
