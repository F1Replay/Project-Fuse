# Changelog

## 1.0.0

First public release.

Server
- 19.10 solo endgame playlist, scripted moving storm (6000 -> 0)
- 60s warmup, bus parked over the island, doors open immediately
- loadout: MK-Seven, Striker Pump, 3 shockwave grenades, heal + shield, 500 mats
- infinite ammo / materials / consumables are **off** by default
- match end writes a result file and the supervisor restarts the server
  (host + client) for the next game, with crash-loop backoff
- daily item shop rotation by rarity, V-Bucks start at 0, Save the World disabled

Launcher
- Discord OAuth2 + PKCE sign-in, DPAPI-encrypted session
- build picker + one-click runtime install, Play installs then launches
- ranked leaderboard fed by match results, V-Bucks credited per match
- Liquid Glass UI, six views, custom branding
- bundled Node + Python so no dependencies are installed

Installer
- single-file MSI: hosts entries, Defender exclusion, shortcuts, silent mode
- portable zip build
