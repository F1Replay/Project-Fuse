'use strict';

const fs = require('fs');
const path = require('path');
const { execFile } = require('child_process');
const os = require('os');

const AUTH_ENV = 'ProjectFuse';

function assetsDir() {
    return path.join(__dirname, '..', 'assets');
}

// Program Files is read-only for a normal user, but the backend writes the daily
// shop and every profile change. Mirror it into the user's app data so those
// writes succeed and survive an upgrade.
function isWritableDir(dir) {
    try {
        fs.mkdirSync(dir, { recursive: true });

        const probe = path.join(dir, '.fuse-write-test');

        fs.writeFileSync(probe, '1');
        fs.unlinkSync(probe);
        return true;
    } catch {
        return false;
    }
}

function copyTree(source, target, { skip = () => false, keepExisting = false } = {}) {
    let copied = 0;
    const stack = [[source, target]];

    while (stack.length) {
        const [from, to] = stack.pop();

        fs.mkdirSync(to, { recursive: true });

        for (const entry of fs.readdirSync(from, { withFileTypes: true })) {
            const src = path.join(from, entry.name);
            const dst = path.join(to, entry.name);
            const rel = path.relative(source, src).split(path.sep).join('/');

            if (skip(rel, entry)) continue;

            if (entry.isDirectory()) {
                stack.push([src, dst]);
                continue;
            }

            if (keepExisting && fs.existsSync(dst)) continue;
            if (fs.existsSync(dst) && fs.statSync(dst).size === fs.statSync(src).size) continue;

            fs.copyFileSync(src, dst);
            copied++;
        }
    }

    return copied;
}

// Writable copy of the lawin backend. profiles/ and Config/ hold user state and
// are never overwritten once the mirror exists.
function backendDataDir(dataDir) {
    return path.join(dataDir || path.join(process.env.APPDATA || os.homedir(), 'project-fuse-launcher'), 'backend', 'lawinserver');
}

function resolveBackendCwd(dataDir) {
    const source = path.resolve(__dirname, '..', '..', '..', 'backend', 'lawinserver');

    if (isWritableDir(source)) return source;

    const target = backendDataDir(dataDir);

    try {
        copyTree(source, target, {
            skip: (rel, entry) =>
                rel === 'profiles' ||
                rel === 'Config' ||
                rel === 'logs' ||
                rel === '.git' ||
                rel.startsWith('profiles-backup') ||
                entry.name.endsWith('.bak'),
        });

        // ship the default Config/shop data only if the user has none yet
        copyTree(path.join(source, 'Config'), path.join(target, 'Config'), { keepExisting: true });

        // first run: seed accounts from the install copy
        if (!fs.existsSync(path.join(target, 'profiles', 'athena.json'))) {
            copyTree(path.join(source, 'profiles'), path.join(target, 'profiles'));
        }

        return target;
    } catch {
        return source;
    }
}


function bundledDlls() {
    const dir = path.join(assetsDir(), 'dlls');

    try {
        return fs.readdirSync(dir).filter((file) => file.toLowerCase().endsWith('.dll'));
    } catch {
        return [];
    }
}

// ------------------------------------------------------------------ inspect

function inspectBuild(gameDir) {
    if (!gameDir) return { ok: false, reason: 'No folder selected.' };

    const normalized = path.resolve(gameDir);
    const exe = path.join(normalized, 'FortniteGame', 'Binaries', 'Win64', 'FortniteClient-Win64-Shipping.exe');
    const altExe = path.join(normalized, 'FortniteClient-Win64-Shipping.exe');

    const actual = fs.existsSync(exe) ? exe : fs.existsSync(altExe) ? altExe : null;

    if (!actual) {
        return {
            ok: false,
            reason: 'FortniteClient-Win64-Shipping.exe not found in that folder.',
            gameDir: normalized,
        };
    }

    const stats = fs.statSync(actual);

    // 19.10's shipping exe is ~50-90 MB; anything far off is a different build
    const plausible = stats.size > 20 * 1024 * 1024;
    const root = path.dirname(path.dirname(path.dirname(path.dirname(actual))));

    return {
        ok: true,
        plausible,
        gameDir: root,
        exe: actual,
        size: stats.size,
        version: '19.10 · CL-18675304',
        installed: fs.existsSync(path.join(root, AUTH_ENV, 'fuse.config.json')),
    };
}

// ------------------------------------------------------------------ install

function copyIfNewer(source, target) {
    try {
        const sourceSize = fs.statSync(source).size;

        if (fs.existsSync(target) && fs.statSync(target).size === sourceSize) {
            return 'unchanged';
        }

        fs.mkdirSync(path.dirname(target), { recursive: true });
        fs.copyFileSync(source, target);
        return 'copied';
    } catch (err) {
        return `failed: ${err.message}`;
    }
}

function writeGameIni(gameDir) {
    const ini = `[/Script/FortniteGame.FortGameInstance]
!FrontEndPlaylistData=ClearArray
+FrontEndPlaylistData=(PlaylistName=Playlist_DefaultSolo, PlaylistAccess=(bEnabled=True, bIsDefaultPlaylist=True, bVisibleWhenDisabled=False, bDisplayAsNew=False, CategoryIndex=0, bDisplayAsLimitedTime=False, DisplayPriority=1))
+FrontEndPlaylistData=(PlaylistName=Playlist_Campaign, PlaylistAccess=(bEnabled=False, bIsDefaultPlaylist=False, bVisibleWhenDisabled=False, bInvisibleWhenEnabled=True))
`;

    const targets = [
        path.join(gameDir, 'FortniteGame', 'Config', 'DefaultGame.ini'),
        path.join(process.env.LOCALAPPDATA || '', 'FortniteGame', 'Saved', 'Config', 'WindowsClient', 'Game.ini'),
    ];

    const results = [];

    for (const target of targets) {
        try {
            fs.mkdirSync(path.dirname(target), { recursive: true });
            fs.writeFileSync(target, ini, 'utf8');
            results.push(target);
        } catch {
            /* ignore */
        }
    }

    return results;
}

// 19.10 hands the client to EAC at startup; without this token the online
// subsystem never finishes initialising and the frontend sits on CONNECTING.
// Taken from config.json so a refreshed token flows through automatically.
const CALDERA_TOKEN =
    'eyJhbGciOiJFUzI1NiIsInR5cCI6IkpXVCJ9.eyJhY2NvdW50X2lkIjoiYmU5ZGE1YzJmYmVhNDQwN2IyZjQwZWJhYWQ4NTlhZDQiLCJnZW5lcmF0ZWQiOjE2Mzg3MTcyNzgsImNhbGRlcmFHdWlkIjoiMzgxMGI4NjMtMmE2NS00NDU3LTliNTgtNGRhYjNiNDgyYTg2IiwiYWNQcm92aWRlciI6IkVhc3lBbnRpQ2hlYXQiLCJub3RlcyI6IiIsImZhbGxiYWNrIjpmYWxzZX0.VAWQB67RTxhiWOxx7DBjnzDnXyyEnX7OljJm-j2d88G_WgwQ9wrE6lwMEHZHjBd1ISJdUO1UVUqkfLdU5nofBQ';

function calderaArg() {
    try {
        const repo = JSON.parse(
            fs.readFileSync(path.resolve(__dirname, '..', '..', '..', 'config.json'), 'utf8')
        );

        for (const proc of repo.processes || []) {
            const found = (proc.args || []).find((arg) => String(arg).startsWith('-caldera='));

            if (found) return found;
        }
    } catch {
        /* shipped default */
    }

    return `-caldera=${CALDERA_TOKEN}`;
}

function buildRuntimeConfig(gameDir, dllTargets, backendCwd) {
    return {
        fortnite_exe: path.join(gameDir, 'FortniteGame', 'Binaries', 'Win64', 'FortniteClient-Win64-Shipping.exe'),
        http_port: 3551,
        udp_port: 7777,
        env: { OPENSSL_ia32cap: '~0x20000000' },
        kill_conflicts: [
            'FortniteClient-Win64-Shipping.exe',
            'FortniteClient-Win64-Shipping_EAC.exe',
            'FortniteLauncher.exe',
        ],
        dlls: dllTargets,
        backend: {
            auto_start: true,
            cmd: 'node index.js',
            cwd: backendCwd,
            port: 3551,
        },
        processes: [
            {
                role: 'host',
                args: [
                    '-epicapp=Fortnite',
                    '-epicenv=Prod',
                    '-epiclocale=en-us',
                    '-epicportal',
                    '-skippatchcheck',
                    '-nobe',
                    '-fromfl=eac',
                    '-fltoken=3db3ba5dcbd2e16703f3978d',
                    calderaArg(),
                    '-AUTH_LOGIN=Host@projectreboot.dev',
                    '-AUTH_PASSWORD=Rebooted',
                    '-AUTH_TYPE=epic',
                    '-nosplash',
                    '-nosound',
                    '-nullrhi',
                ],
                inject: { bypass: 1.0, reboot_dll: 11.0 },
                next_after: 14,
            },
            {
                role: 'game',
                args: [
                    '-epicapp=Fortnite',
                    '-epicenv=Prod',
                    '-epiclocale=en-us',
                    '-epicportal',
                    '-skippatchcheck',
                    '-nobe',
                    '-fromfl=eac',
                    '-fltoken=3db3ba5dcbd2e16703f3978d',
                    calderaArg(),
                    '-AUTH_LOGIN=Host@projectreboot.dev',
                    '-AUTH_PASSWORD=Rebooted',
                    '-AUTH_TYPE=epic',
                    '-nosplash',
                ],
                inject: { bypass: 1.0 },
            },
        ],
        // the host exits when the match ends, the supervisor relaunches it
        loop: true,
        restart_delay: 5,
        max_sessions: 0,
        suspended: false,
        inject_gap: 0.5,
        launcher_chain: ['FortniteLauncher.exe', 'FortniteClient-Win64-Shipping_EAC.exe'],
    };
}

/**
 * Copies the Project Fuse runtime (DLLs, injector, configs) into the user's
 * build folder. Nothing game-related is shipped - only our files.
 */
function installBuild(gameDir, dataDir) {
    const inspection = inspectBuild(gameDir);

    if (!inspection.ok) return { ok: false, reason: inspection.reason };

    const root = inspection.gameDir;
    const fuseDir = path.join(root, AUTH_ENV);
    const steps = [];

    fs.mkdirSync(fuseDir, { recursive: true });

    // lawin writes the daily shop and the profiles; Program Files is read-only
    // for a normal user, so it runs from a mirror in %APPDATA% instead.
    const backendCwd = resolveBackendCwd(dataDir);

    // The backend reads Cosmetics.txt out of the build to roll the daily shop.
    try {
        const backendConfig = path.join(backendCwd, 'Config');

        fs.mkdirSync(backendConfig, { recursive: true });
        fs.writeFileSync(
            path.join(backendConfig, 'shop_paths.json'),
            JSON.stringify({ gameDir }, null, 4),
            'utf8'
        );
        steps.push({ step: 'shop_paths.json', result: 'written' });
    } catch {
        steps.push({ step: 'shop_paths.json', result: 'failed' });
    }

    // 1. our DLLs
    const sourceDlls = path.join(assetsDir(), 'dlls');
    const dllTargets = {};

    // cobalt.dll is a bypass binary and Windows Defender likes to quarantine it
    // out of user folders, so fall back to the Reboot Launcher copy if our
    // bundled one vanished.
    // 1. our bundled copy  2. our base64 copy  3. an installed Reboot Launcher
    let bypassSource = path.join(sourceDlls, 'cobalt.dll');

    if (!fs.existsSync(bypassSource)) {
        bypassSource = null;

        // Windows Defender deletes the bypass out of user folders, so the
        // release ships it base64-encoded and decodes it straight into the
        // build folder (which the installer adds a Defender exclusion for).
        const encoded = path.join(sourceDlls, 'cobalt.dll.b64');

        if (fs.existsSync(encoded)) {
            const target = path.join(fuseDir, 'cobalt.dll');

            fs.mkdirSync(fuseDir, { recursive: true });
            fs.writeFileSync(target, Buffer.from(fs.readFileSync(encoded, 'utf8'), 'base64'));
            bypassSource = target;
            steps.push({ step: 'cobalt.dll (decoded)', result: 'written' });
        }
    }

    if (!bypassSource) {
        const rebootCopy = 'C:\\Program Files\\Reboot Launcher\\dlls\\cobalt.dll';

        if (fs.existsSync(rebootCopy)) bypassSource = rebootCopy;
    }

    if (!bypassSource) {
        const encoded = path.join(sourceDlls, 'cobalt.dll.b64');

        if (fs.existsSync(encoded)) {
            const target = path.join(fuseDir, 'cobalt.dll');

            fs.mkdirSync(fuseDir, { recursive: true });
            fs.writeFileSync(target, Buffer.from(fs.readFileSync(encoded, 'utf8'), 'base64'));
            bypassSource = target;
            steps.push({ step: 'cobalt.dll (decoded)', result: 'written' });
        }
    }

    if (!bypassSource) {
        return {
            ok: false,
            reason: 'Bypass DLL (cobalt.dll) is missing from the launcher assets.',
        };
    }

    dllTargets.bypass = bypassSource;

    for (const file of bundledDlls()) {
        const target = path.join(fuseDir, file);
        steps.push({ step: file, result: copyIfNewer(path.join(sourceDlls, file), target) });

        const key = file.replace(/\.dll$/i, '');

        if (key === 'cobalt') continue;
        if (key === 'fuse_client') dllTargets.client_dll = target;
        else dllTargets.reboot_dll = target;
    }

    // 2. injector next to the runtime
    const injectorSource = path.resolve(__dirname, '..', '..', '..', 'custom_injector.py');
    const injectorTarget = path.join(fuseDir, 'custom_injector.py');

    if (fs.existsSync(injectorSource)) {
        steps.push({ step: 'custom_injector.py', result: copyIfNewer(injectorSource, injectorTarget) });
    }

    // 2b. one-click wrappers (server / client mode)
    for (const exe of ['FuseServer.exe', 'FuseClient.exe']) {
        const source = path.resolve(__dirname, '..', '..', '..', exe);

        if (fs.existsSync(source)) {
            steps.push({ step: exe, result: copyIfNewer(source, path.join(fuseDir, exe)) });
        }
    }

    // 3. runtime config
    const runtimeConfig = buildRuntimeConfig(root, dllTargets, backendCwd);
    const configJson = JSON.stringify(runtimeConfig, null, 4);

    // custom_injector.py reads config.json from its own folder
    fs.writeFileSync(path.join(fuseDir, 'config.json'), configJson, 'utf8');
    fs.writeFileSync(path.join(fuseDir, 'fuse.config.json'), configJson, 'utf8');
    steps.push({ step: 'config.json', result: 'written' });

    // 4. playlist + hud ini
    const iniTargets = writeGameIni(root);
    steps.push({ step: 'Game.ini', result: iniTargets.length ? `written (${iniTargets.length})` : 'failed' });

    return {
        ok: true,
        gameDir: root,
        fuseDir,
        dlls: dllTargets,
        steps,
        configPath: path.join(fuseDir, 'config.json'),
    };
}

function countInstalledFiles(gameDir) {
    try {
        const fuseDir = path.join(gameDir, AUTH_ENV);

        return fs.readdirSync(fuseDir).length;
    } catch {
        return 0;
    }
}

module.exports = {
    inspectBuild,
    installBuild,
    countInstalledFiles,
    bundledDlls,
    assetsDir,
    resolveBackendCwd,
    AUTH_ENV,
};
