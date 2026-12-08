THIRD-PARTY NOTICES
===================

Project Fuse is a launcher plus a fork of an existing open-source host DLL,
running a fork of an existing open-source backend. Here is what is what.

LawinServer
  path:   backend/lawinserver/
  author: Lawin-Development
  license: GNU General Public License v3.0 (backend/lawinserver/LICENSE)
  note:   the item shop rotation (src/utils/shop.js), the STW removal, the
          "Project Fuse" news banner and the profile reset are Fuse changes
          made inside a GPL-3.0 program, so they stay under GPL-3.0.

Project Reboot 3.0
  path:   server-src/reboot/
  author: Milxnor (https://github.com/Milxnor/Project-Reboot-3.0)
  license: BSD 3-Clause (server-src/reboot/LICENSE)
  note:   the Fuse modules are ProjectFuse_* in FortPlayerController.cpp
          (storm, warmup, bus parking, loadout, cosmetics, match result),
          plus the admin utilities in dllmain.cpp.

cobalt.dll
  path:   launcher/src/assets/dlls/cobalt.dll
  origin: EOS bypass shipped with Reboot Launcher; redistributed as part of
          this stack. Not written by the Fuse authors.

fuse_client.dll
  path:   launcher/src/assets/dlls/fuse_client.dll
  origin: built from this repository's client sources; shipped but not
          injected.

Runtime bundled in the MSI / portable build
  Node.js 22 (MIT)                    nodejs.org
  CPython 3.12 embeddable (PSF-2.0)    python.org
  Electron 32 (MIT)                    electronjs.org

Build tooling (not redistributed)
  WiX Toolset 3.14 (MS-RL)           used to produce the MSI
  Microsoft Visual Studio 2022        used to build the host DLL

Fortnite
  No game code, assets or firmware are included. "Fortnite" is a trademark of
  Epic Games, Inc. This project is not affiliated with or endorsed by Epic
  Games, and does not contact Epic services.
