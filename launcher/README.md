# Project Fuse Launcher

Desktop launcher for Project Fuse: Liquid Glass UI, Discord sign-in (OAuth2 + PKCE),
build install, ranked leaderboard, and one-click session start.

```
launcher/src/
  main.js                 Electron main: window, IPC, name sync, wiring
  preload.js              contextBridge API
  modules/
    config.js             settings.json (userData)
    auth.js               Discord OAuth2 + PKCE, DPAPI session storage
    installer.js          build detection + runtime install into the build
    leaderboard.js        ranked scoring + persistence
    processes.js          lawin + injector supervision
  renderer/               index.html, styles.css, app.js
  assets/dlls/            cobalt.dll, reboot_custom3.dll, fuse_client.dll
```

## Run

```
cd launcher && npm install
node node_modules/electron/install.js     # if the binary did not download
npm start
```

`ProjectFuse_Launcher.bat` in the repo root does the same.

Flags: `--capture` renders the current page to `capture.png` and exits;
`--view=ranked|library|news|settings` opens that tab.

## What Play does

1. `build:inspect` - finds the 19.10 install (auto-adopts whatever `config.json`
   already points at, or you pick a folder).
2. `build:install` - copies `cobalt.dll`, `reboot_custom3.dll`, `fuse_client.dll`,
   `custom_injector.py` and a generated `fuse.config.json` into
   `<build>/ProjectFuse/`, writes the playlist `DefaultGame.ini` + user `Game.ini`.
3. starts lawin (`backend/lawinserver`) if it is not already listening,
4. runs the injector from the installed folder.

No Reboot Launcher dependency: the bypass DLL ships inside `assets/dlls`.

## Discord

PKCE only, public client, loopback `http://127.0.0.1:53682/callback`.
Set the client ID in Settings (or `FUSE_DISCORD_CLIENT_ID`). On sign-in the
launcher also writes your Discord display name into lawin's `config.ini`
(`bUseConfigDisplayName=true`), so the in-game name matches the account.

## Ranked

Points: kill +10, win +60, 2nd +45, 3rd +35, top5 +25, top10 +15, else +5.
Economy mirror: 100 V-Bucks per kill, 300 per win. Stored in
`%APPDATA%/project-fuse-launcher/leaderboard.json`.

The board is complete; it fills once match results are reported. That reporter
(host -> `leaderboard:record`) is the next piece.
