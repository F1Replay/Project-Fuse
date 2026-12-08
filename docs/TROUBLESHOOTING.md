# Troubleshooting

## The game sits on CONNECTING and never loads

The frontend never initialises when the client is missing its EAC auth token.
Every launch config Fuse generates includes it, so this only happens if
`<build>\ProjectFuse\config.json` was edited or written by an older build.

Check the client's `-caldera=` argument:

```
Get-CimInstance Win32_Process -Filter "Name = 'FortniteClient-Win64-Shipping.exe'" |
  Select-Object ProcessId, @{n='caldera'; e={ $_.CommandLine -match '-caldera=' }}
```

If it is `False`, delete `<build>\ProjectFuse\config.json` and press **Play**
again — the launcher regenerates it.

The same screen also appears if `subgameselectdata` is missing
`saveTheWorld` / `saveTheWorldUnowned` from
`backend/lawinserver/responses/contentpages.json`. Those keys stay in the file as
hidden stubs even though Save the World is disabled; the frontend needs them.

## Play says "Install failed"

The usual causes:

- **build folder wrong** — point at the folder that contains `FortniteGame\`,
  not at `FortniteGame` itself
- **cobalt.dll missing** — Defender removed it. The installer adds an exclusion;
  if you moved the install, add one for the new folder
- **game running** — close Fortnite first, the installer refuses to overwrite
  loaded DLLs

## cobalt.dll keeps disappearing

Windows Defender quarantines it. Either keep the installer's exclusion, or add
one manually:

Windows Security → Virus & threat protection → Manage settings → Exclusions →
Add → Folder → your install folder and your build folder.

Without the bundled copy the launcher falls back to
`C:\Program Files\Reboot Launcher\dlls\cobalt.dll`, which only exists if Reboot
Launcher is installed.

## Backend will not start / port in use

```
Get-NetTCPConnection -State Listen | Where-Object { $_.LocalPort -in 80,3551 }
```

Something already owns 80 or 3551 (usually a leftover `node.exe`):

```
Get-Process node | Stop-Process -Force
```

## `MCP: TIMING OUT TASK [UpdateParty]` in the client log

LawinServer never pushes `PARTY_UPDATED`, so the client times out every 30s.
Harmless in solo play; it is log noise, not a failure.

## The warmup banner stays on screen

The warmup countdown widget only repaints when the `OnWarmupCountdownEndTimeUpdated`
multicast fires, which does not happen reliably on 19.10. The phase itself does
change (the bus spawns on time); only the banner text is stale. Fixing it needs
a client-side widget patch, which crashed this build, so it is left alone.

## Doors say "OPEN IN 3s" forever

Fixed: the bus is positioned once and `DropStartTime` is set to now. If it comes
back, check that only one instance of the injector is running — two hosts fight
over UDP 7777.

## No ranked points after a match

The board fills from `%LOCALAPPDATA%\ProjectFuse\match_result.json`. If that file
does not exist, the host DLL never reported the end of the match (it needs the
`ProjectFuse_WriteMatchResult` path to run, i.e. GamePhase `EndGame` or the
8-minute ceiling). Check `reboot.log` in the build folder for
`match result written`.

V-Bucks are credited into
`<install>\backend\lawinserver\profiles\common_core.json`
(`Currency` → `Currency:MtxPurchased`). Close the game and reopen the locker to
see them.

## Nothing is in the locker / account level is 1

That is the shipped state: profiles in this repository are cleaned for release
(0 V-Bucks, no cosmetics, level 1). Yours becomes whatever you buy and earn.

## Two game windows / two hosts

The injector kills stale clients on start, but a second Play press while a
session is up will race it. Stop first (`Stop` in the launcher), then Play.

## Logs worth reading

```
<build>\ProjectFuse\logs\injector.log        what the injector did
<build>\reboot.log                           host DLL log
%LOCALAPPDATA%\FortniteGame\Saved\Logs\      client logs
```
