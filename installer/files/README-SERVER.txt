PROJECT FUSE - DEDICATED SERVER
===============================

WHAT THIS IS
  A headless Project Fuse server. It runs the game in background mode with the
  host DLL and the LawinServer backend - no window, no rendering, no launcher.

  Important: there is no separate "server program". The server *is* the game
  running with -nullrhi, so this machine needs its own Fortnite 19.10 build
  (same CL 18675304). Game files are not included.

WHAT IS IN THIS FOLDER
  FuseServer.exe        starts the server (and restarts it after every match)
  config.json           paths + launch arguments - EDIT THIS FIRST
  custom_injector.py    launches the host, injects the DLLs, supervises
  deps\cobalt.dll       EOS bypass
  deps\reboot_custom3.dll  host DLL (storm, loadout, match results)
  runtime\python        bundled Python 3.12
  runtime\node.exe      bundled Node 22 (backend)
  backend\lawinserver   profiles, item shop, CMS, XMPP
  logs\                 injector.log, lawin.out.log

SETUP (once)
  1. Copy this folder next to your 19.10 build, e.g.
        D:\Fortnite 19.10\
        D:\ProjectFuse-Server\
  2. Open config.json and set fortnite_exe to THIS machine's client:
        "fortnite_exe": "D:\\Fortnite 19.10\\FortniteGame\\Binaries\\Win64\\FortniteClient-Win64-Shipping.exe"
     Every other path is relative and can stay as it is.
  3. Open the firewall for the players:
        netsh advfirewall firewall add rule name="Fuse HTTP" dir=in action=allow protocol=TCP localport=80,3551
        netsh advfirewall firewall add rule name="Fuse Game" dir=in action=allow protocol=UDP localport=7777
     (run as admin)

START
  Double-click FuseServer.exe. It:
    - kills stale game processes
    - starts lawin on ports 80 + 3551
    - starts the headless host on UDP 7777
    - injects the bypass + host DLL
    - when a match ends it writes the result and restarts the server (20s grace)
  Close the window / taskkill FuseServer.exe to stop.

CLIENTS (the other machine)
  1. Point its hosts file at THIS machine's LAN IP instead of 127.0.0.1:
        192.168.1.50   fortnite-public-service-prod11.ol.epicgames.com
        192.168.1.50   fortnitewaitingroom-public-service-prod.ol.epicgames.com
        192.168.1.50   fortnitecontent-website-prod07.ol.epicgames.com
  2. Launch only the visible game, not its own server. Either:
       - use the normal Fuse launcher (its Play also starts a local host, which
         you do not want while the dedicated one is running), or
       - run the injector in client mode from a ProjectFuse folder:
             runtime\python\python.exe custom_injector.py --mode client
         (add FuseClient.exe next to it for a double-click)

  The client still needs its own cobalt bypass - the launcher install already
  puts one in <build>\ProjectFuse\cobalt.dll.

NOTES
  - profiles in backend\lawinserver\profiles are the server's account data;
    whatever you earn there is on that machine.
  - V-Bucks / leaderboard live in the CLIENT launcher, not on the server.
  - the backend must be reachable on TCP 80 and 3551: the client's update check
    and profile calls go through those.
