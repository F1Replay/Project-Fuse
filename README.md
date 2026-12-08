# Project Fuse

A **Fortnite 19.10 (Chapter 3 Season 1)** endgame server with a desktop launcher.

Fuse runs the *Project Reboot* host DLL as a local listen server and gives you a
full client you can play on: a launcher with Discord sign-in, a build installer,
a ranked leaderboard, and a scripted moving storm on a small endgame map cycle.
Everything runs on your own machine — no Epic services, no external server.

```
launcher/              Electron launcher (Liquid Glass UI)
  src/main.js          window, IPC, match-result watcher, ingame-name sync
  src/modules/auth.js  Discord OAuth2 + PKCE, DPAPI session storage
  src/modules/installer.js  build detection + runtime install into the build
  src/modules/leaderboard.js ranked scoring + persistence
  src/modules/processes.js backend + host/client supervision
  src/renderer/        HTML/CSS/JS UI
  src/assets/dlls/     cobalt.dll, reboot_custom3.dll, fuse_client.dll

backend/lawinserver/   LawinServer: profiles, item shop, CMS, XMPP, matchmaker
server-src/reboot/     host DLL source (Project Reboot 3.0 fork)
installer/             WiX definition + build script for the MSI
tools/                 release helpers (profile scrub, build scripts)
custom_injector.py     launches host + client, injects the DLLs, supervises
```

## What it does

**Server**

- Solo Arena Lategame playlist, solo drop, one life
- 60s warmup, then the bus parks over the island centre (or a side) and the
  doors open immediately — you drop where the bus is
- scripted storm: 6,000 → 3,000 → 1,500 → 700 → 250 → 0 radius, 30s holds,
  20-25s shrinks, moves across the map every phase, damages health only (2-10 hp/s)
- loadout on spawn: legendary MK-Seven, epic Striker Pump, 3 shockwave grenades,
  one heal, one shield slot, 500/500/500 mats
- **no infinite ammo, materials or consumables** — they deplete normally
- match end (or an 8-minute ceiling) writes the result and restarts the server;
  the supervisor brings host + client straight back up for the next game
- daily item shop: 24 outfits / 16 pickaxes / 8 gliders / 3 wraps priced by
  rarity, rotates at 00:00 UTC
- V-Bucks start at 0 and are earned: 100 per kill, 300 per win
- Save the World disabled

**Launcher**

- Liquid Glass UI, six views: Home, Library, Ranked, News, Settings
- Discord OAuth2 with PKCE (public client, no secret) — external browser,
  loopback callback, session encrypted with DPAPI
- your Discord display name is written into the server config, so the in-game
  name matches your account
- pick your 19.10 build folder once; **Play** installs the runtime into
  `<build>\ProjectFuse\` and starts everything
- ranked leaderboard: kill +10 / win +60 +30 / 2nd +45 / 3rd +35 / top5 +25 /
  top10 +15 / else +5, mirrored to V-Bucks
- match results are read from the host DLL's result file and scored
  automatically when a match ends

## Requirements

- Windows 10/11, x64
- a **Fortnite 19.10** build (any working 19.10-CL-18675304 install). Game
  files are **not** included.
- the MSI/release ships Node and Python, so nothing else is needed

## Install

1. Download `ProjectFuse-Setup-<version>.msi` from Releases.
2. Run it (admin — it edits the hosts file and adds a Defender exclusion).
3. Launch **Project Fuse** from the desktop shortcut.
4. Sign in with Discord — see [docs/DISCORD.md](docs/DISCORD.md) for the
   60-second app setup (you need your own client ID).
5. Home → **Choose folder** → pick your 19.10 folder (the one with `FortniteGame\`).
6. **Play**.

Portable zip: unpack anywhere, run `Start Project Fuse.bat`.

Full walkthrough: [docs/INSTALL.md](docs/INSTALL.md).
Something broken: [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md).

## Build from source

```
cd launcher
npm install
npm start
```

The host DLL needs Visual Studio 2022 (x64) and the Project Reboot solution:

```
build.bat                     # server-src\reboot -> x64\Release\Project Reboot 3.0.dll
```

Release packaging (MSI + portable zip + checksums):

```
tools\build-release.bat
```

## Notes

- `cobalt.dll` is the EOS bypass. Windows Defender likes to quarantine it, which
  is why the installer adds an exclusion; the launcher also falls back to
  `C:\Program Files\Reboot Launcher\dlls\cobalt.dll` when the bundled copy is gone.
- `fuse_client.dll` is built but **not injected** — client-side patches crashed
  the game on this build. It stays opt-in.
- Nothing here contains Fortnite assets, and no Battle Royale services are
  contacted. You supply the game build.

## Credits

- [LawinServer](https://github.com/Lawin-Development/LawinServer) — backend (GPL-3.0)
- [Project Reboot](https://github.com/Milxnor/Project-Reboot-3.0) by Milxnor —
  host DLL base (BSD-3-Clause)
- Launcher, injector, installer, storm/loadout/report modules — Project Fuse

See [THIRD-PARTY.md](THIRD-PARTY.md). Licensed MIT, see [LICENSE](LICENSE).
