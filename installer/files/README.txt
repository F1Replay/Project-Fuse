PROJECT FUSE
============

Fuse is a 19.10 (Chapter 3 Season 1) endgame server plus its launcher.

START
  Desktop shortcut "Project Fuse", or Start Menu -> Project Fuse.
  First run: sign in with Discord, then Home -> Choose folder -> pick your
  Fortnite 19.10 folder (the one containing FortniteGame\), then Play.

  Play installs the runtime into <build>\ProjectFuse\ and launches the match:
    config.json, custom_injector.py, reboot_custom3.dll, fuse_client.dll
    FortniteGame\Config\DefaultGame.ini
    %LOCALAPPDATA%\FortniteGame\Saved\Config\WindowsClient\Game.ini

WHAT IS IN THIS FOLDER
  launcher\            Electron launcher (Discord login, build install, ranked)
  backend\lawinserver\ server: profiles, item shop, CMS, XMPP
  runtime\node.exe     bundled Node 22 - the server runs on this
  runtime\python\      bundled Python 3.12 - the injector runs on this
  custom_injector.py   launches host + client and injects the DLLs
  ProjectFuse.exe      what the shortcuts point at
  hosts-helper.exe     hosts file + Defender exclusion helper

  You do not need Node.js or Python installed. Nothing is downloaded at runtime.

REQUIREMENTS
  Windows 10/11, and a Fortnite 19.10 build. Game files are not included.

GAMEPLAY
  - Solo Arena Lategame playlist
  - 60s warmup, then the bus parks over the island centre or a side
  - doors open immediately, you drop where the bus is
  - storm: 6,000 -> 3,000 -> 1,500 -> 700 -> 250 -> 0, 30s holds, moves every
    phase, damages health only (2-10 hp/s)
  - loadout: legendary MK-Seven, epic Striker Pump, Spider-Man web shooters,
    one health slot, one shield slot, 500/500/500 mats
  - daily item shop: 24 outfits / 16 pickaxes / 8 gliders / 3 wraps, priced by
    rarity, rotates at 00:00 UTC
  - V-Bucks start at 0 (earned per kill / win)

DISCORD
  Public client + PKCE, redirect http://127.0.0.1:53682/callback.
  Client ID goes in Settings (or FUSE_DISCORD_CLIENT_ID). Your Discord display
  name is written into the server config, so the in-game name matches.

DATA
  settings + Discord session:  %APPDATA%\project-fuse-launcher
  ranked leaderboard:          %APPDATA%\project-fuse-launcher\leaderboard.json
  server profiles:             backend\lawinserver\profiles

UNINSTALL
  Settings -> Apps -> Project Fuse -> Uninstall.
  Removes the folder and the hosts entries. The Defender exclusion stays; drop
  it from Windows Security -> Virus & threat protection -> Exclusions.
