#!/usr/bin/env python3
# Project Fuse — two-process launcher/injector.
#
# Architecture (mirrors the known-good Reboot chain):
#   HOST  : headless client (-nullrhi), gets the bypass + gameserver dll.
#           It becomes the listen server on udp 7777.
#   GAME  : visible client, gets the bypass only. It joins the host through
#           LawinServer matchmaking (127.0.0.1:3551 -> 127.0.0.1:7777).
#
# Injecting the gameserver dll into the visible client makes it try to Listen()
# its own map, fail, and RequestExit — that was the crash.
#
# Injection technique: OpenProcess -> VirtualAllocEx -> WriteProcessMemory ->
# CreateRemoteThread(LoadLibraryW). GetProcAddress must declare restype, or
# ctypes truncates the 64-bit pointer and the remote thread jumps to garbage.

import ctypes
import json
import os
import sys
import time
import subprocess
from ctypes import wintypes

HERE = os.path.dirname(os.path.abspath(__file__))
CFG_PATH = os.path.join(HERE, "config.json")
LOG_PATH = os.path.join(HERE, "logs", "injector.log")

# 19.10 will not finish the EAC handshake without this token, and the old
# launcher writes a config.json without it. Add it here rather than fail.
CALDERA_ARG = "-caldera=eyJhbGciOiJFUzI1NiIsInR5cCI6IkpXVCJ9.eyJhY2NvdW50X2lkIjoiYmU5ZGE1YzJmYmVhNDQwN2IyZjQwZWJhYWQ4NTlhZDQiLCJnZW5lcmF0ZWQiOjE2Mzg3MTcyNzgsImNhbGRlcmFHdWlkIjoiMzgxMGI4NjMtMmE2NS00NDU3LTliNTgtNGRhYjNiNDgyYTg2IiwiYWNQcm92aWRlciI6IkVhc3lBbnRpQ2hlYXQiLCJub3RlcyI6IiIsImZhbGxiYWNrIjpmYWxzZX0.VAWQB67RTxhiWOxx7DBjnzDnXyyEnX7OljJm-j2d88G_WgwQ9wrE6lwMEHZHjBd1ISJdUO1UVUqkfLdU5nofBQ"


def abs_path(value):
    """Relative paths in config.json resolve against the injector folder, so a
    server folder can be moved to another machine without editing every path."""
    if not value:
        return value
    return value if os.path.isabs(value) else os.path.join(HERE, value)

os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)

with open(CFG_PATH, "r", encoding="utf-8-sig") as f:
    cfg = json.load(f)


# --mode server : headless host only (the dedicated server box)
# --mode client : the visible game only (joining someone else's server)
# default       : both, which is the single-machine setup
MODE = "all"
for _arg in sys.argv[1:]:
    if _arg.startswith("--mode"):
        MODE = _arg.split("=", 1)[1] if "=" in _arg else sys.argv[sys.argv.index(_arg) + 1]
        MODE = MODE.strip().lower()

k32 = ctypes.WinDLL("kernel32", use_last_error=True)

# ---------------------------------------------------------------- prototypes
k32.OpenProcess.restype = wintypes.HANDLE
k32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
k32.CloseHandle.restype = wintypes.BOOL
k32.CloseHandle.argtypes = [wintypes.HANDLE]
k32.VirtualAllocEx.restype = ctypes.c_void_p
k32.VirtualAllocEx.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_size_t,
                               wintypes.DWORD, wintypes.DWORD]
k32.VirtualFreeEx.restype = wintypes.BOOL
k32.VirtualFreeEx.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD]
k32.WriteProcessMemory.restype = wintypes.BOOL
k32.WriteProcessMemory.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p,
                                   ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.GetModuleHandleW.restype = wintypes.HMODULE
k32.GetModuleHandleW.argtypes = [wintypes.LPCWSTR]
k32.GetProcAddress.restype = ctypes.c_void_p
k32.GetProcAddress.argtypes = [wintypes.HMODULE, ctypes.c_char_p]
k32.CreateRemoteThread.restype = wintypes.HANDLE
k32.CreateRemoteThread.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_size_t,
                                   ctypes.c_void_p, ctypes.c_void_p, wintypes.DWORD,
                                   ctypes.POINTER(wintypes.DWORD)]
k32.WaitForSingleObject.restype = wintypes.DWORD
k32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
k32.GetExitCodeThread.restype = wintypes.BOOL
k32.GetExitCodeThread.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
k32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
k32.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
k32.Module32FirstW.restype = wintypes.BOOL
k32.Module32FirstW.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
k32.Module32NextW.restype = wintypes.BOOL
k32.Module32NextW.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
k32.Thread32First.restype = wintypes.BOOL
k32.Thread32First.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
k32.Thread32Next.restype = wintypes.BOOL
k32.Thread32Next.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
k32.OpenThread.restype = wintypes.HANDLE
k32.OpenThread.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
k32.ResumeThread.restype = wintypes.DWORD
k32.ResumeThread.argtypes = [wintypes.HANDLE]

PROCESS_ALL_ACCESS = 0x1F0FFF
MEM_COMMIT_RESERVE = 0x3000
PAGE_READWRITE = 0x04
MEM_RELEASE = 0x8000
TH32CS_SNAPMODULE = 0x08
TH32CS_SNAPMODULE32 = 0x10
WAIT_TIMEOUT = 0x102


class MODULEENTRY32W(ctypes.Structure):
    _fields_ = [
        ("dwSize", wintypes.DWORD), ("th32ModuleID", wintypes.DWORD),
        ("th32ProcessID", wintypes.DWORD), ("GlblcntUsage", wintypes.DWORD),
        ("ProccntUsage", wintypes.DWORD), ("modBaseAddr", ctypes.c_void_p),
        ("modBaseSize", wintypes.DWORD), ("hModule", wintypes.HMODULE),
        ("szModule", wintypes.WCHAR * 256), ("szExePath", wintypes.WCHAR * 260),
    ]


class THREADENTRY32(ctypes.Structure):
    _fields_ = [
        ("dwSize", wintypes.DWORD), ("cntUsage", wintypes.DWORD),
        ("th32ThreadID", wintypes.DWORD), ("th32OwnerProcessID", wintypes.DWORD),
        ("tpBasePri", wintypes.LONG), ("tpDeltaPri", wintypes.LONG),
        ("dwFlags", wintypes.DWORD),
    ]


CREATE_SUSPENDED = 0x00000004
TH32CS_SNAPTHREAD = 0x00000004
THREAD_SUSPEND_RESUME = 0x0002


def resume_primary_threads(pid):
    """Resume every suspended thread of pid. With CREATE_SUSPENDED only the
    primary thread is suspended, so this unblocks the process."""
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)
    if not snap or snap == 0xFFFFFFFFFFFFFFFF:
        log("thread snapshot failed: {}".format(ctypes.get_last_error()))
        return 0
    resumed = 0
    try:
        te = THREADENTRY32()
        te.dwSize = ctypes.sizeof(THREADENTRY32)
        ok = k32.Thread32First(snap, ctypes.byref(te))
        while ok:
            if te.th32OwnerProcessID == pid:
                h = k32.OpenThread(THREAD_SUSPEND_RESUME, False, te.th32ThreadID)
                if h:
                    if k32.ResumeThread(h) != 0xFFFFFFFF:
                        resumed += 1
                    k32.CloseHandle(h)
            ok = k32.Thread32Next(snap, ctypes.byref(te))
    finally:
        k32.CloseHandle(snap)
    return resumed


def log(msg):
    line = "[{}] {}".format(time.strftime("%H:%M:%S"), msg)
    print(line, flush=True)
    try:
        with open(LOG_PATH, "a", encoding="utf-8") as f:
            f.write(line + "\n")
    except OSError:
        pass


def kill_image(name):
    try:
        r = subprocess.run(["taskkill", "/F", "/IM", name],
                           capture_output=True, text=True, timeout=15)
        out = (r.stdout + r.stderr).strip().splitlines()
        log("kill {}: {}".format(name, out[0] if out else "?"))
    except Exception as e:
        log("kill {}: {}".format(name, e))


def remote_module_base(pid, module_name):
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid)
    if not snap or snap == 0xFFFFFFFFFFFFFFFF:
        return None
    try:
        me = MODULEENTRY32W()
        me.dwSize = ctypes.sizeof(MODULEENTRY32W)
        ok = k32.Module32FirstW(snap, ctypes.byref(me))
        while ok:
            if me.szModule.lower() == module_name.lower():
                return me.modBaseAddr
            ok = k32.Module32NextW(snap, ctypes.byref(me))
    finally:
        k32.CloseHandle(snap)
    return None


def inject(pid, dll_path):
    if not dll_path or not os.path.isfile(dll_path):
        log("skip (missing): {}".format(dll_path))
        return False

    name = os.path.basename(dll_path)
    dll_path = os.path.abspath(dll_path)

    proc = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid)
    if not proc:
        log("OpenProcess failed for {} (pid {}): {}".format(name, pid, ctypes.get_last_error()))
        return False

    addr = None
    try:
        buf = dll_path.encode("utf-16-le") + b"\x00\x00"
        addr = k32.VirtualAllocEx(proc, None, len(buf), MEM_COMMIT_RESERVE, PAGE_READWRITE)
        if not addr:
            log("VirtualAllocEx failed for {}: {}".format(name, ctypes.get_last_error()))
            return False

        written = ctypes.c_size_t(0)
        if not k32.WriteProcessMemory(proc, addr, buf, len(buf), ctypes.byref(written)):
            log("WriteProcessMemory failed for {}: {}".format(name, ctypes.get_last_error()))
            return False

        local_k32 = k32.GetModuleHandleW("kernel32.dll")
        remote_k32 = remote_module_base(pid, "kernel32.dll") or local_k32
        if not local_k32:
            log("could not resolve kernel32 base")
            return False

        local_loadlib = k32.GetProcAddress(local_k32, b"LoadLibraryW")
        if not local_loadlib:
            log("GetProcAddress(LoadLibraryW) failed: {}".format(ctypes.get_last_error()))
            return False

        remote_loadlib = remote_k32 + (local_loadlib - local_k32)
        tid = wintypes.DWORD(0)
        thread = k32.CreateRemoteThread(proc, None, 0, remote_loadlib, addr, 0,
                                        ctypes.byref(tid))
        if not thread:
            log("CreateRemoteThread failed for {}: {}".format(name, ctypes.get_last_error()))
            return False

        try:
            if k32.WaitForSingleObject(thread, 15000) == WAIT_TIMEOUT:
                log("{}: remote thread still running after 15s".format(name))
                return True
            code = wintypes.DWORD(0)
            k32.GetExitCodeThread(thread, ctypes.byref(code))
            if code.value == 0:
                log("{}: LoadLibraryW returned NULL inside target".format(name))
                return False
            log("{}: loaded at 0x{:X}".format(name, code.value))
            return True
        finally:
            k32.CloseHandle(thread)
    finally:
        if addr:
            k32.VirtualFreeEx(proc, addr, 0, MEM_RELEASE)
        k32.CloseHandle(proc)


def resolve_dll(key):
    return abs_path(cfg.get("dlls", {}).get(key))


def start_chain(spec_dir):
    """Start the launcher/EAC stubs the way the retail chain does.

    Fortnite's LauncherCheck refuses a bare FortniteClient-Win64-Shipping.exe
    with "Fortnite was not started correctly and needs to be closed". The retail
    chain is FortniteLauncher.exe -> EAC stub -> shipping exe, and every private
    server launcher (Reboot, Reload, Neonite) reproduces it. DllMain runs before
    CREATE_SUSPENDED takes effect, so leaving these suspended keeps their
    process image and any named objects alive without spawning a second game.
    """
    stubs = []
    for name in cfg.get("launcher_chain") or []:
        path = os.path.join(spec_dir, name)
        if not os.path.isfile(path):
            log("chain: missing {}".format(name))
            continue
        try:
            p = subprocess.Popen([path], cwd=spec_dir, close_fds=True,
                                 creationflags=CREATE_SUSPENDED)
            stubs.append(p)
            log("chain: {} suspended (pid {})".format(name, p.pid))
        except OSError as e:
            log("chain: {} failed: {}".format(name, e))
    return stubs


def launch(spec):
    exe = abs_path(cfg["fortnite_exe"])
    env = os.environ.copy()
    env.update({k: str(v) for k, v in cfg.get("env", {}).items()})

    args = list(spec.get("args") or [])
    flags = CREATE_SUSPENDED if cfg.get("suspended") else 0
    log("launch [{}]: {} args, suspended={}".format(spec["role"], len(args), bool(flags)))
    proc = subprocess.Popen([exe] + args, cwd=os.path.dirname(exe), env=env,
                            creationflags=flags, close_fds=True)
    return proc


def run_spec(spec):
    """Launch one client instance and inject its dlls on their own schedules."""
    started = time.time()

    stubs = []
    if cfg.get("launcher_chain"):
        stubs = start_chain(os.path.dirname(cfg["fortnite_exe"]))

    proc = launch(spec)
    pid = proc.pid
    log("[{}] pid {}".format(spec["role"], pid))

    schedule = sorted(spec.get("inject", {}).items(), key=lambda kv: kv[1])
    suspended = bool(cfg.get("suspended"))

    for key, at in schedule:
        # While suspended there is no clock: everything lands pre-engine-init.
        if not suspended:
            wait = (started + float(at)) - time.time()
            if wait > 0:
                time.sleep(wait)
        if proc.poll() is not None and proc.returncode is not None:
            log("[{}] process died before injecting {}".format(spec["role"], key))
            return proc
        log("[{}] injecting {}".format(spec["role"], key))
        inject(pid, resolve_dll(key))
        if not suspended:
            time.sleep(cfg.get("inject_gap", 0.5))

    if suspended:
        n = resume_primary_threads(pid)
        log("[{}] resumed {} thread(s)".format(spec["role"], n))

    # Keep stub references on the process object so they are not garbage
    # collected (which would leave them running detached anyway, but explicit).
    proc._fuse_stubs = stubs
    return proc


def wait_port(port, timeout):
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            out = subprocess.run(["netstat", "-ano", "-p", "tcp"],
                                 capture_output=True, text=True, timeout=10).stdout
            if any((":" + str(port)) in ln and "LISTENING" in ln for ln in out.splitlines()):
                return True
        except Exception:
            pass
        time.sleep(1)
    return False


def start_backend():
    """LawinServer serves everything Malium redirects (127.0.0.1:3551)."""
    be = cfg.get("backend") or {}
    if not be.get("auto_start"):
        return
    if wait_port(be.get("port", 3551), 1):
        log("backend already listening on {}".format(be.get("port", 3551)))
        return
    cwd = abs_path(be["cwd"])
    log("starting backend: {}".format(be.get("cmd")))
    out = open(os.path.join(HERE, "logs", "lawin.out.log"), "a", encoding="utf-8")
    err = open(os.path.join(HERE, "logs", "lawin.err.log"), "a", encoding="utf-8")
    subprocess.Popen(be["cmd"], cwd=cwd, stdout=out, stderr=err, shell=True,
                     close_fds=True, creationflags=0x00000008)
    if wait_port(be.get("port", 3551), 40):
        log("backend up on {}".format(be.get("port", 3551)))
    else:
        log("backend did not open port {}".format(be.get("port", 3551)))


def check_args():
    """The -caldera token is the EAC handshake; without it the client boots to
    "Fortnite was not started correctly". Catch it before launching anything."""
    missing = []

    for spec in cfg["processes"]:
        args = spec.get("args") or []
        if not any(str(a).startswith("-caldera=") for a in args):
            missing.append(spec["role"])

    if missing:
        log("config.json has no -caldera for: {} - adding it".format(", ".join(missing)))
        for spec in cfg["processes"]:
            args = spec.get("args") or []
            if not any(str(a).startswith("-caldera=") for a in args):
                args.append(CALDERA_ARG)
                spec["args"] = args
        try:
            with open(CFG_PATH, "w", encoding="utf-8") as f:
                json.dump(cfg, f, indent=4)
        except OSError as exc:
            log("could not rewrite config.json ({}) - using it in memory".format(exc))

    return True


def run_session():
    """One launch: host first, then the visible client, honouring next_after."""
    procs = []

    for spec in cfg["processes"]:
        p = run_spec(spec)
        procs.append(p)
        delay = spec.get("next_after")

        if delay:
            log("[{}] waiting {}s before next instance".format(spec["role"], delay))
            time.sleep(delay)

    return procs


def stop_session(procs):
    for p in procs:
        if p.poll() is None:
            try:
                p.kill()
            except OSError:
                pass

    for name in cfg.get("kill_conflicts", []):
        kill_image(name)


def main():
    log("=== project fuse ===")

    exe = cfg["fortnite_exe"]
    if not os.path.isfile(exe):
        log("fatal: client exe missing: {}".format(exe))
        return 1

    # loop: the host dll writes the match result and exits when the game ends,
    # so the server comes straight back up for the next match.
    loop = bool(cfg.get("loop", False))
    restart_delay = float(cfg.get("restart_delay", 5))
    max_sessions = int(cfg.get("max_sessions", 0))  # 0 = unlimited

    wanted = {"all": {"host", "game"}, "server": {"host"}, "client": {"game"}}.get(MODE, {"host", "game"})

    cfg["processes"] = [s for s in cfg["processes"] if s.get("role") in wanted]

    if not cfg["processes"]:
        log("fatal: no processes match mode {}".format(MODE))
        return 1

    log("mode: {} ({})".format(MODE, ", ".join(s["role"] for s in cfg["processes"])))

    check_args()

    for name in cfg.get("kill_conflicts", []):
        kill_image(name)

    if MODE != "client":
        start_backend()
    else:
        log("client mode: expecting a backend elsewhere")

    session = 0
    quick_failures = 0

    while True:
        session += 1
        started = time.time()

        log("=== session {} ===".format(session))

        procs = run_session()
        alive = [p for p in procs if p.poll() is None]

        if not alive:
            log("nothing stayed alive")
            return 2

        if not loop:
            log("done: {} instance(s) running".format(len(alive)))
            return 0

        log("supervising {} instance(s) - waiting for the match to end".format(len(alive)))

        # host going down = match over. a dead client restarts the pair too.
        while all(p.poll() is None for p in procs):
            time.sleep(1)

        lived = time.time() - started
        roles = ", ".join("{}={}".format(spec["role"], p.returncode)
                          for spec, p in zip(cfg["processes"], procs))
        log("session over after {:.0f}s ({})".format(lived, roles))

        stop_session(procs)

        if lived < 45:
            quick_failures += 1
        else:
            quick_failures = 0

        if max_sessions and session >= max_sessions:
            log("session limit reached ({}), stopping".format(max_sessions))
            return 0

        delay = restart_delay

        if quick_failures >= 3:
            delay = max(delay, 30.0)
            log("launches keep dying early, backing off")

        log("server restarts in {:.0f}s".format(delay))
        time.sleep(delay)

        if MODE != "client":
            start_backend()


if __name__ == "__main__":
    sys.exit(main())
