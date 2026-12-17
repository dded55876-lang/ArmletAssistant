# Optional Electron overlay

This folder contains the optional transparent GSI overlay for DotaHelperByPeell.

## Requirements

- Windows 10/11
- Node.js 20 LTS or newer (includes npm)
- DotaHelperByPeell.exe running

## Start

Open a terminal in this folder and run:

```powershell
npm install
npm start
```

The native DotaHelperByPeell app is the only listener on GSI port 3000. It forwards each received GSI JSON packet to this Electron overlay on 127.0.0.1:3001. Do not change either port unless you also update the C++ bridge and Electron server.

The installer copies `gamestate_integration_overplus.cfg` into Dota 2's `game/dota/cfg/gamestate_integration` directory. If you use the project without the installer, copy that file there manually.

## Hotkeys

- F8: manually mark a Roshan death and start the estimated 8–11 minute respawn window.
- F9: hide/show the overlay.
- F10: quit the Electron overlay.

The overlay is click-through and uses only public GSI fields sent by Dota 2. Rune timers are schedule estimates; Roshan's timer is manual and does not detect a kill automatically.
