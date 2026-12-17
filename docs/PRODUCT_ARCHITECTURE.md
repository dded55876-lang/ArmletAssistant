# DotaHelperByPeell — Product Architecture

Status: proposed target architecture, not yet a code migration.
Product direction: a Windows desktop companion for Dota 2, inspired by the usefulness of Overwolf and Dota Plus without copying their UI or using prohibited game access.

## 1. Product principles

- Fair-play first: use public APIs, user-provided Steam IDs, and Dota 2 Game State Integration (GSI) fields that Valve exposes.
- Never inject into the Dota process, inspect or modify process memory, hook game functions, bypass fog of war, reveal hidden wards, or automate gameplay input.
- Separate facts from estimates. Every unavailable, stale, estimated, or manually entered value must be labelled.
- Work offline for static hero/item/reference data and retain the last successful profile/match cache.
- Ship a useful standalone Windows application before considering a hosted backend.

## 2. Recommended stack

### Desktop shell: Tauri 2
Tauri is the recommended target because this is a Windows desktop product, not a browser-first service. It packages a native desktop shell with a web UI and is generally lighter than Electron. It provides a path to native window controls, system tray, auto-start, global hotkeys, and installer packaging. The transparent/topmost overlay must be validated on Windows with Dota 2 in borderless-window mode; exclusive fullscreen overlay support must not be promised.

### UI: React + TypeScript + Vite
Use React for multi-page navigation, reusable cards, player/hero pages, responsive layouts, charts, and accessible controls. TypeScript helps keep API models and UI state consistent. Use a restrained dark design system with CSS variables; choose a chart library only when the first analytics screen is implemented.

### Native services: Rust (Tauri commands)
Rust owns the local GSI HTTP listener, application lifecycle, provider clients, data validation, caching, and secure access to local storage. Keep provider/network logic out of React components. Expose typed commands/events to the UI.

### Local storage: SQLite
Use SQLite for cached player profiles, match summaries, match details, saved searches, preferences, and versioned static game data. Keep API keys/tokens out of source control; use Windows Credential Manager or the OS secure-store integration if a secret is needed.

### Backend: not in v1
Do not introduce a cloud backend until a concrete need exists (cross-device sync, accounts, shared data, or scheduled jobs). A local-first product is cheaper, simpler, and avoids operating a service. If a backend becomes necessary, add a small TypeScript service with authentication, rate limiting, and provider-key protection.

## 3. Data sources and trust boundaries

- OpenDota API: primary source for public player profiles, public match history, parsed match details, hero/player statistics, and public aggregate data. Respect API limits and identify fields that are missing or stale. Some endpoints/features may require an API key or parsing availability.
- Steam Web API: supplementary identity/profile information and only those statistics Steam makes available. Do not promise MMR from Steam; public MMR availability is not guaranteed.
- Dota 2 GSI: local live state sent by the game to 127.0.0.1. Use only fields actually present in the GSI payload. GSI is not a source for the full enemy draft during pick phase or hidden enemy information.
- Hero/item reference data: versioned static data derived from a maintained public game-data source, cached locally and updated independently.
- Dotabuff/other community sites: do not make brittle HTML scraping the critical data path. Prefer documented/public APIs and licensed integrations. If a provider blocks or limits access, show unavailable rather than fabricating values.

For every displayed statistic store/display its source, fetched-at time, and status where relevant. Distinguish MMR estimate from verified value; show “not publicly available” when no reliable source exists.

## 4. Logical architecture

React UI
  -> typed Tauri commands/events
  -> application services (Player, Draft, Match, LiveGame, GameData)
  -> provider adapters (OpenDota, Steam, static game data)
  -> repository/cache layer
  -> SQLite

GSI flow:
Dota 2 -> localhost GSI HTTP endpoint in Rust -> validated LiveGameState event -> React live dashboard/overlay.
The GSI listener must bind to loopback only, validate payload size and shape, and never accept commands that control the game.

Suggested feature modules:
- dashboard: recent profile, live connection state, quick links
- players: Steam ID search, profile, recent matches, hero trends
- draft: manual/visible picks, roles, counters, synergies, confidence/sample size
- heroes: abilities, talents, items, builds, matchup data
- live: GSI status/freshness, local player HP/mana/level/clock/economy, K/D/A, last hits/denies, buyback and respawn data, and supported hero-state flags when provided
- post-match: farm, KDA, participation, economy, timelines when provider data exists
- settings: data providers, refresh, overlay, privacy, appearance

## 5. Draft and recommendation design

The draft advisor must state which picks are known and where they came from. It may analyse manually entered or legitimately visible picks. It should return a small ranked list with explanations: matchup evidence, team synergy, role fit, and sample size/confidence. It must not auto-pick, auto-confirm, or claim to know picks that are not exposed by a permitted source.

## 6. UI/UX direction

Visual direction: dark graphite surfaces, restrained teal accent, readable typography, compact data density, clear hierarchy, and subtle motion. Avoid copying Overwolf, Dotabuff, or Dota Plus layouts.

Primary desktop navigation:
- Overview
- Players
- Draft Lab
- Heroes & Builds
- Match Analysis
- Live Companion
- Settings

Player page: identity header, public rank/MMR status, win rate/KDA, hero pool, recent-match table, and hero-specific trend charts.
Draft Lab: two team columns, visible/manual hero selection, role slots, synergy/counter summaries, and ranked suggestions with evidence.
Match Analysis: match summary, economy/farm charts, item/skill progression, and actionable improvement notes.
Live Companion: compact GSI-driven status cards and optional always-on-top panel; no gameplay control.
Responsive behaviour: desktop-first, supports smaller windows by collapsing navigation and stacking cards. Use keyboard navigation and readable contrast.

## 7. Delivery plan

1. Architecture and data-source validation (this document).
2. Repository cleanup and application skeleton: Tauri 2 + React + TypeScript + Rust, lint/typecheck/build CI.
3. Design system and navigation shell with mock data; agree on visual direction before connecting APIs.
4. Provider layer and SQLite cache; implement OpenDota player lookup with loading, empty, rate-limit, and error states.
5. Player profile and recent-match history; validate real responses and missing-data handling.
6. Draft Lab with manual/visible picks, counters, synergy, role fit, and transparent confidence.
7. Hero/item/build reference pages using versioned static data.
8. Match analysis using available parsed match fields and clear “not available” states.
9. Live Companion: port the current GSI listener and safe coach reminders; test alongside Dota in borderless mode.
10. Windows packaging, upgrade/uninstall, logging, crash handling, performance, privacy review, and release testing.

Each step ends with a working build and a short acceptance checklist before the next step begins.

## 8. Migration strategy

The current DotaHelperByPeell repository is a small C++17/Win32/DX11/ImGui GSI overlay. It already contains useful live-state parsing, a local GSI configuration, safe Armlet Coach reminders, player economy estimates, and a Dotabuff draft prototype. It is not yet a full player-statistics product.

Do not delete the current implementation in one pass. Keep it as a reference and preserve the GSI contract/known-good behaviour while building the new shell in a separate app directory or migration branch. Once the Tauri live companion is proven stable beside Dota 2, retire the old executable. Port features by module, not by copying the monolithic main.cpp.

## 9. Initial acceptance criteria

- The Windows app launches without Dota 2 and displays its navigation shell.
- Player search accepts a SteamID64 and handles invalid, private, missing, rate-limited, and successful responses.
- Profile/match statistics show source and freshness; no invented MMR or missing values.
- Draft analysis only uses known picks and explains recommendations.
- Live data is sourced only from the local GSI payload; disconnect state is obvious.
- No injection, process-memory access, game hooks, fog-of-war bypass, or automated gameplay input exists in the codebase.
- CI builds a signed/unsigned clearly labelled Windows installer and produces reproducible build logs.
