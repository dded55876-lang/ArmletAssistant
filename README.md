# DotaHelperByPeell

**Author:** Peell  
**Windows app:** `DotaHelperByPeell.exe`  
**Installer:** `DotaHelperByPeell_Setup.exe`

> Product direction and migration plan: [docs/PRODUCT_ARCHITECTURE.md](docs/PRODUCT_ARCHITECTURE.md). The current release remains the C++/DX11 GSI prototype; the proposed Tauri application has not been implemented yet.

A standalone Windows DX11 overlay for Dota 2 that uses the official Game State Integration (GSI) feed on localhost. It does not inject into Dota 2, inspect its process memory, or automate gameplay input.

## Included features

- Live player HP, mana, level, game clock, K/D/A, last hits, denies, buyback cost/cooldown, respawn timer, and supported hero-state flags from GSI.
- Live GSI freshness indicator: the connection is marked waiting when no packet has arrived recently.
- Scheduled Wisdom Rune reminders (a schedule reminder, not confirmation that a rune was collected).
- Armlet Coach: configurable low-HP reminder, a manual ON/OFF marker, and an optional rhythm timer with audio cues.
- Teal, Purple, and Graphite themes, UI scale and opacity controls.
- Optional launcher integration that starts and closes the overlay with Dota 2.
- F7 hide/show hotkey.
- Live Dotabuff meta snapshot (win rate and pick rate) with automatic 30-minute refresh and manual refresh.
- Draft Lab: enter visible enemy picks and known allied picks manually, choose a preferred role, and compare Dotabuff “Worst Versus” counters and “Best With” allied synergy tables. Role is shown as planning context; current counter/synergy ranking is not role-filtered.
- Automatic Radiant/Dire identification from the GSI `player.team` field.
- Player economy panel: current gold, GPM, XPM (ОПМ), and estimated net worth from current gold plus known inventory item prices.

## Ultimate modules (new prototype features)

- Smart Build Advisor 2.0: role-aware situational item ideas based on manually selected enemy threat types; suggestions are not a fixed build order.
- Draft Lab 3.0: manual win-condition planning, composition checklist (initiation/frontline/disable/wave clear), and team notes alongside existing Dotabuff counter/synergy data.
- Live Match Analytics 2.0: in-session GSI samples, GPM/XPM trend plots, peak values, tracked last-hit and current-gold changes. Samples are currently memory-only and reset for a new match.
- Personal Coach 2.0: lightweight GSI-based prompts for farm pace, economy, deaths, low HP and respawn downtime; not replay analysis or pro benchmarks.
- Overlay layout controls: compact spacing and visibility toggles for analytics, coach and build panels.

- Steam Dota 2 launcher: the PLAY DOTA 2 button opens the official Steam protocol for app 570; Steam must be installed and signed in.
- Persistent match history: GSI samples are appended locally every 30 game seconds to %LOCALAPPDATA%\\DotaHelperByPeell\\match_history.csv; the UI shows the saved sample count.
- VPK Mod Manager: opens the Dota2PornFx catalogue and category pages, imports downloaded `.vpk` files into a separate `game/dota_russian` or `game/dota_123` language folder, backs up same-name managed mods before replacement, lists installed VPKs, and restores the previous version or removes the selected managed mod. It never overwrites the base game VPK archives. ZIP downloads must be extracted manually before import.

## Source integrations

### Armlet Abuse script

The supplied Lua script contains automatic Armlet toggling based on attack orders, projectile damage, unit animations, and damage-over-time modifiers. Those gameplay-control callbacks are intentionally not integrated. The safe training concepts retained in the C++ app are the configurable HP reminder and user-controlled practice rhythm. The app does not issue Dota commands or press item hotkeys.

### SilkMemory

The supplied SilkMemory project includes a DLL injector, process-memory scanner, breakpoint/function hooks, and a DX9 injected overlay. Those components are not part of this application. The project only adds a small, self-contained bounded FIFO utility to support local coach cue bookkeeping; it has no process, memory, injection, or hook APIs.

## Build

Use Windows 10/11 with Visual Studio 2022 C++ tools and CMake 3.20+. The GitHub Actions workflow builds the x64 Release executable as `DotaHelperByPeell.exe` and packages `dist/DotaHelperByPeell_Setup.exe`. The existing install directory and settings filename are retained to support in-place upgrades and preserve preferences.

## GSI

Install `config/gamestate_integration_armletassistant.cfg` into Dota 2's `game/dota/cfg/gamestate_integration` directory. The overlay listens on `127.0.0.1:3000`.

## Important limitations

Economy limitation: GSI supplies current gold, GPM, XPM and item slot data, but not the authoritative net-worth total. The displayed net worth is therefore an estimate based on current gold plus a local item-price table; unknown items are excluded and flagged. GPM/XPM depend on the values Dota sends in GSI.

Draft limitation: the standard GSI feed does not provide the complete enemy draft during the pick phase. The side is detected from the local player's GSI team field, but enemy heroes must be entered manually in the draft advisor. Dotabuff may rate-limit or block automated page requests; when that happens the app shows an unavailable status rather than inventing statistics.

GSI exposes only the game-state fields provided by Dota 2. The app cannot reveal hidden or undetected wards, enemy fog-of-war information, item toggle state, incoming projectile details, or other unavailable game internals. Wisdom Shrine reminders are based on the expected schedule and do not verify the objective's actual state.

### VPK mods

Select the Dota 2 `dota 2 beta` folder (the folder containing `game`), choose the target language folder, open Dota2PornFx in your browser, download a `.vpk`, then use **IMPORT / INSTALL VPK**. The Russian folder uses `-language russian`; the custom `dota_123` folder uses `-language 123` as described by the community guide. Backups are stored under `%LOCALAPPDATA%\\DotaHelperByPeell\\vpk_backups`. Community VPKs are third-party files: inspect downloads, read their installation notes, and use at your own risk. This manager does not modify the original base archives or bypass anti-cheat/protection systems.
