# Installing Project Fuse

Two ways: the **MSI** (recommended) or the **portable zip**.

Either way you need a Fortnite 19.10 build. Any working 19.10-CL-18675304
install does; the game files are not part of this project.

## MSI

```
ProjectFuse-Setup-1.0.0.msi        ~140 MB
```

1. Double-click it. Windows asks for admin — it needs it for the hosts file.
2. Pick a folder (default `C:\Program Files\Project Fuse`) and press Install.
3. Leave "Launch Project Fuse" ticked on the last page.

What the installer does:

| step | detail |
| --- | --- |
| files | launcher, backend, DLLs, `custom_injector.py` |
| runtimes | bundled Node 22 + Python 3.12 (nothing to install) |
| hosts | adds `fortnite-public-service-prod11.ol.epicgames.com`, `fortnitewaitingroom-public-service-prod.ol.epicgames.com`, `fortnitecontent-website-prod07.ol.epicgames.com` → `127.0.0.1` |
| Defender | exclusion for the install folder, so `cobalt.dll` is not quarantined |
| shortcuts | desktop + Start Menu |

Uninstalling removes the folder and the hosts block. The Defender exclusion
stays behind — drop it in Windows Security → Virus & threat protection →
Exclusions.

## Portable zip

```
ProjectFuse-Portable-1.0.0.zip     ~100 MB
```

1. Extract anywhere that is not `Program Files` (it writes next to itself).
2. Run `Start Project Fuse.bat`.
3. Add the three hosts entries yourself (see below).
4. Optional but recommended: add a Defender exclusion for the folder, otherwise
   `cobalt.dll` disappears on the next scan and the launcher falls back to
   `C:\Program Files\Reboot Launcher\dlls\cobalt.dll`.

Hosts entries, one per line, in
`C:\Windows\System32\drivers\etc\hosts` (edit as admin):

```
127.0.0.1	fortnite-public-service-prod11.ol.epicgames.com
127.0.0.1	fortnitewaitingroom-public-service-prod.ol.epicgames.com
127.0.0.1	fortnitecontent-website-prod07.ol.epicgames.com
```

## First run

1. **Sign in with Discord.** You need your own Discord application — it takes a
   minute, see [DISCORD.md](DISCORD.md).
2. **Home → Choose folder** and pick your `Fortnite 19.10` folder (the one that
   contains `FortniteGame\`). The panel shows `Build found` when it is valid.
3. **Play.**

Play copies the runtime into the build — nothing else touches your game:

```
<build>\ProjectFuse\config.json
<build>\ProjectFuse\custom_injector.py
<build>\ProjectFuse\reboot_custom3.dll
<build>\ProjectFuse\fuse_client.dll
<build>\FortniteGame\Config\DefaultGame.ini
%LOCALAPPDATA%\FortniteGame\Saved\Config\WindowsClient\Game.ini
```

then starts the backend (ports 80 + 3551), the headless host (UDP 7777) and the
game client.

## What a session looks like

```
warmup 60s          ->  lobby, waiting
bus parks           ->  above the island centre or a side
doors open          ->  drop immediately, where the bus is
storm               ->  6000 / 3000 / 1500 / 700 / 250 / 0, moving
match ends          ->  result written, server restarts in ~20s
```

The server restarts itself: when the match ends the host writes
`%LOCALAPPDATA%\ProjectFuse\match_result.json` and exits, the supervisor
relaunches host + client, and the launcher scores the match and credits
V-Bucks.

## Where your data lives

```
%APPDATA%\project-fuse-launcher\settings.json     launcher settings, build folder
%APPDATA%\project-fuse-launcher\session.bin       encrypted Discord session (DPAPI)
%APPDATA%\project-fuse-launcher\leaderboard.json  ranked board
%LOCALAPPDATA%\ProjectFuse\match_result.json      last match result
<install>\backend\lawinserver\profiles\           server profiles
```
